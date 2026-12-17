// SPDX-License-Identifier: LicenseRef-Terminal-Damage-Attribution-1.0
//
// The damage panel in the game's own HUD (0.77).
//
// Textual fragment of terminal_damage_probe.cpp: included there, in order, inside the anonymous
// namespace. It is not a standalone header; it uses what the fragments before it define.

// The addon's archives add a HUD element, terminal_damage (tools/native_hud/build.py), that the game draws itself. Its
// parts show while their view_model_data.hud_td_* leaves are true. The panel names what is broken and shows in colour
// how badly; it has no values. tools/native_hud/leaves.txt is the list of the leaves the element reads
// (tests/native_panel_test.cpp compares the two).
// The core's queue holds 64 writes for all addons and Project Halo takes up to 40 a frame: only changed leaves are
// written, at most native_budget a frame, and the true ones again every native_refresh_ms, because the game can rebuild
// its view model. When the game HUD refuses a write, the overlay draws the old tiles for the rest of the game run.
inline constexpr int native_rows = dicons::n_icons;
inline constexpr int native_budget = 12;
inline constexpr uint64_t native_refresh_ms = 2000;

struct native_leaf {
    char path[40] = {};
    bool text = false;
    bool want = false, sent = false, known = false;
    const char *want_text = "", *sent_text = "";
};

struct native_panel_state {
    std::vector<native_leaf> leaves;
    size_t refresh_at_leaf = 0;  // the refresh goes on from here; leaves.size(): done
    uint64_t next_refresh = 0;
    int last_note = -1;
};
native_panel_state native_panel;
std::atomic<bool> native_panel_refused{false};
std::atomic<bool> native_panel_ready{false};  // the game HUD takes writes

// Upper case: the game's HUD text. In dicons::icon's order.
inline constexpr const char *native_part_name[dicons::n_icons] = {"ENGINE", "ERS",        "GEARBOX",
                                                                  "BRAKES", "SUSPENSION", "POWER"};

// The panel's look: the option, or Halo's while Project Halo is loaded.
bool native_halo_look()
{
    std::string_view style = damage_panel_style;
    return style == "halo" || (style != "game" && GetModuleHandleW(L"halo_hud.dll"));
}

// Sets what every leaf has to be. all: the six badges in icon order (damage_badges(all, true)); show: the panel is up.
void native_panel_want(const dicons::badge *all, bool show, bool strip, bool halo)
{
    using namespace dicons;
    // The leaves come in the same order every time; the first call makes the list.
    size_t at = 0;
    auto slot = [&](bool text, const char *fmt, int a = 0, int b = 0) -> native_leaf & {
        auto &leaves = native_panel.leaves;
        if (at == leaves.size()) {
            native_leaf &l = leaves.emplace_back();
            int k = snprintf(l.path, sizeof l.path, "view_model_data.hud_td_");
            snprintf(l.path + k, sizeof l.path - size_t(k), fmt, a, b);
            l.text = text;
        }
        return leaves[at++];
    };
    auto flag = [&](bool v, const char *fmt, int a = 0, int b = 0) { slot(false, fmt, a, b).want = v; };
    // Worst first, the parts' own order on a tie.
    int row[native_rows], n = 0, worst = fine;
    for (int level = broken; level > fine; --level)
        for (int i = 0; i < n_icons; ++i)
            if (all[i].level == level) {
                row[n++] = i;
                worst = std::max(worst, level);
            }
    flag(strip, "strip");
    flag(strip, "rows_s");
    flag(!strip, "rows_a");
    flag(!halo, "game");
    flag(halo, "halo");
    for (int level = fine; level <= broken; ++level)
        flag(level == worst, "w%d", level);
    for (int i = 0; i < n_icons; ++i)
        for (int level = fine; level <= broken; ++level)
            flag(all[i].level == level, "p%dl%d", i, level);
    for (int r = 0; r <= native_rows; ++r)
        flag(r == n, "n%d", r);
    for (int r = 0; r < native_rows; ++r) {
        int part = r < n ? row[r] : -1;
        flag(part >= 0, "r%d", r);
        for (int level = minor; level <= broken; ++level)
            flag(part >= 0 && all[part].level == level, "r%dl%d", r, level);
        for (int i = 0; i < n_icons; ++i)
            flag(part == i, "r%dp%d", r, i);
        slot(true, "r%dt", r).want_text = part >= 0 ? native_part_name[part] : "";
    }
    flag(show, "on");  // last: the parts are in place when it comes up
}

// Writes what changed, at most native_budget leaves. false: the game HUD refused one. set: swofty::hud::set (the test
// has its own).
template <class Set> bool native_panel_flush(uint64_t now, Set set)
{
    auto &p = native_panel;
    int budget = native_budget;
    auto write = [&](native_leaf &l) {
        auto r = l.text ? set(l.path, std::string_view(l.want_text)) : set(l.path, l.want);
        if (r != swofty::hud::Result::ok) {
            swofty::log("[td-probe] damage panel: the game HUD refused %s (%s), the overlay draws it for this game run",
                        l.path, swofty::hud::name(r));
            return false;
        }
        l.sent = l.want;
        l.sent_text = l.want_text;
        l.known = true;
        --budget;
        return true;
    };
    bool behind = false;
    for (native_leaf &l : p.leaves) {
        if (l.known && l.sent == l.want && !strcmp(l.sent_text, l.want_text))
            continue;
        if (budget <= 0) {
            behind = true;
            break;
        }
        if (!write(l))
            return false;
    }
    if (behind || !p.leaves.back().want)  // the last leaf is "on": nothing to keep alive while the panel is down
        return true;
    if (now >= p.next_refresh) {
        p.next_refresh = now + native_refresh_ms;
        p.refresh_at_leaf = 0;
    }
    for (; p.refresh_at_leaf < p.leaves.size() && budget > 0; ++p.refresh_at_leaf) {
        native_leaf &l = p.leaves[p.refresh_at_leaf];
        if ((l.text ? l.want_text[0] != 0 : l.want) && !write(l))
            return false;
    }
    return true;
}

// Why the panel is not up, or nullptr. Shared by the game HUD element and the overlay.
const char *damage_panel_hidden(int *code)
{
    auto why = [&](int c, const char *what) {
        *code = c;
        return what;
    };
    if (std::string_view(damage_panel) == "off")
        return why(0, "the option is off");
    if (session_ended || player_vehicle.load() < 0)
        return why(1, session_ended ? "no session" : "your car is not known yet");
    // The session is over for you (NOT_IN_SESSION: finished or retired, the results and the replays after them):
    // no panel (0.51.124: it stayed up after the finish and over the replay).
    if (player_controller_flags.load() & (1u << 3))
        return why(2, "your session is over: NOT_IN_SESSION");
    // The game updates your car every frame while it drives: no update means the pause menu, the flashback view or a replay.
    if (uint64_t at = player_update_ms.load(); !at || GetTickCount64() > at + 500)
        return why(4, "paused or a replay");
    *code = 5;
    return nullptr;
}

// Every frame on the game's thread (on_frame, also in the menus and the pause).
void native_panel_tick(uint64_t now)
{
    if (native_panel_refused.load(std::memory_order_relaxed))
        return;
    bool ready = swofty::hud::available();
    native_panel_ready.store(ready, std::memory_order_relaxed);
    if (!ready)
        return;
    int code = 0;
    const char *hidden = damage_panel_hidden(&code);
    bool strip = std::string_view(damage_panel) == "always", halo = native_halo_look();
    dicons::badge all[dicons::n_icons];
    damage_badges(all, true);
    int problems = 0;
    for (const dicons::badge &b : all)
        problems += b.level != dicons::fine;
    if (!hidden && !problems && !strip) {
        hidden = "nothing wrong with the car";
        code = 3;
    }
    native_panel_want(all, !hidden, strip, halo);
    int note = hidden ? code : 8 + problems * 2 + halo;
    if (note != native_panel.last_note) {
        native_panel.last_note = note;
        if (hidden)
            swofty::log("[td-probe] damage panel: not shown (%s)", hidden);
        else
            swofty::log("[td-probe] damage panel: shown in the game HUD, %s look, %d problem(s)", halo ? "Halo" : "game",
                        problems);
    }
    if (!native_panel_flush(now, [](const char *path, auto value) { return swofty::hud::set(path, value); }))
        native_panel_refused = true;
}

// The overlay's panel: only when the game HUD is not there or refused a write.
void paint_damage_panel(SwoftyPaint *paint, void *)
{
    namespace ov = swofty::overlay;
    if (native_panel_ready.load(std::memory_order_relaxed) && !native_panel_refused.load(std::memory_order_relaxed))
        return;
    int code = 0;
    if (damage_panel_hidden(&code))
        return;
    dicons::badge b[dicons::n_icons];
    int n = damage_badges(b, std::string_view(damage_panel) == "always");
    if (n == 0)
        return;
    static bool logged = false;  // render thread only
    if (!logged) {
        logged = true;
        swofty::log("[td-probe] damage panel: drawn on the overlay");
    }
    // Top right, under the lap timing box (21 % down the safe area).
    ov::Rect safe = ov::safe_area(paint);
    overlay_pen pen{paint};
    dicons::draw_panel(pen, safe.x + safe.w, safe.y + safe.h * 0.21f, ov::ui_scale(paint), b, n);
}
