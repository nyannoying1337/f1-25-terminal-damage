// The damage panel in the game's HUD (0.77): the leaves the addon writes are the ones the HUD element reads, the rows,
// colours and looks follow the car's state, and the writes stay within the frame's budget. No game.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../mod/native/src/terminal_damage_probe.cpp"
#include <cassert>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include "test_util.hpp"

namespace di = dicons;

static std::string leaf(const std::string &key)
{
    for (const native_leaf &l : native_panel.leaves)
        if (l.path == "view_model_data.hud_td_" + key)
            return l.text ? std::string(l.want_text) : l.want ? "1" : "0";
    assert(!"no such leaf");
    return {};
}

int main()
{
    SwoftyApi api{};
    api.log = tu::quiet_log;
    swofty::api = &api;

    di::badge all[di::n_icons];
    reset_session();
    damage_badges(all, true);
    native_panel_want(all, true, true, false);

    // The same leaves as the built element (tools/native_hud/leaves.txt), each once.
    {
        std::ifstream f("tools/native_hud/leaves.txt", std::ios::binary);
        assert(f);
        std::map<std::string, std::string> file;
        for (std::string kind, name; f >> kind >> name;)
            file["view_model_data." + name] = kind;
        std::map<std::string, std::string> code;
        for (const native_leaf &l : native_panel.leaves) {
            assert(strlen(l.path) < sizeof l.path - 1);
            assert(code.emplace(l.path, l.text ? "text" : "bool").second);
        }
        assert(code == file);
        // The view model finds a leaf by the djb2 of its name: no two may share one.
        std::set<uint32_t> hashes;
        for (const auto &[path, kind] : code) {
            uint32_t h = 5381;
            for (char ch : path.substr(path.find('.') + 1))
                h = h * 33 + uint8_t(ch);
            assert(hashes.insert(h).second);
        }
        assert(std::string_view(native_panel.leaves.back().path) == "view_model_data.hud_td_on");
    }

    // Nothing wrong: the strip is all fine, no rows.
    assert(leaf("on") == "1" && leaf("game") == "1" && leaf("halo") == "0" && leaf("strip") == "1" &&
           leaf("rows_s") == "1" && leaf("rows_a") == "0" && leaf("w0") == "1" && leaf("n0") == "1" && leaf("r0") == "0");
    for (int i = 0; i < di::n_icons; ++i)
        assert(leaf("p" + std::to_string(i) + "l0") == "1");

    // A broken gearbox (red), a weak suspension corner (orange), less power (orange): worst first, names only.
    terminal_mask = 4;
    shown_power_loss = 0.1f;
    susp::corner_view = 2u;
    damage_badges(all, true);
    native_panel_want(all, true, false, true);
    assert(leaf("halo") == "1" && leaf("game") == "0" && leaf("strip") == "0" && leaf("rows_a") == "1");
    assert(leaf("w3") == "1" && leaf("w0") == "0" && leaf("n3") == "1" && leaf("n0") == "0");
    assert(leaf("r0t") == "GEARBOX" && leaf("r0l3") == "1" && leaf("r0p2") == "1" && leaf("r0p4") == "0");
    assert(leaf("r1t") == "SUSPENSION" && leaf("r1l2") == "1" && leaf("r1p4") == "1");
    assert(leaf("r2t") == "POWER" && leaf("r2l2") == "1" && leaf("r3") == "0" && leaf("r3t").empty());
    assert(leaf("p2l3") == "1" && leaf("p2l0") == "0" && leaf("p0l0") == "1");

    // The game's own damage (Contact Physics writes there) counts too; the worse of the two decides.
    assert(game_corner_level(0.2f) == 0 && game_corner_level(0.5f) == 1 && game_corner_level(0.85f) == 2 &&
           game_corner_level(1.02f) == 3 && game_corner_level(NAN) == 0);
    game_corner_view = 3u << 2;
    damage_badges(all, true);
    assert(all[di::suspension].level == di::broken);
    game_corner_view = 1u;
    damage_badges(all, true);
    assert(all[di::suspension].level == di::problem);  // the model's weak corner stays
    susp::corner_view = 0;
    damage_badges(all, true);
    assert(all[di::suspension].level == di::minor);
    {
        // Read from the car as the game keeps it: the limit is XOR-keyed.
        static uint8_t car[0x600], comp[0x200];
        uintptr_t c = uintptr_t(car), o = uintptr_t(comp);
        uint32_t key = 0x5a5a1234u, w = std::bit_cast<uint32_t>(1.0f) ^ key;
        float d[4] = {0.1f, 1.02f, 0.5f, 0.85f};
        memcpy(car + 0x5d0, &o, 8), memcpy(comp + 8, &c, 8), memcpy(comp + 0x58, &key, 4), memcpy(comp + 0x60, &w, 4);
        memcpy(comp + 0x130, d, sizeof d);
        read_game_suspension(c);
        assert(game_corner_view.load() == (3u << 2 | 1u << 4 | 2u << 6));
        reset_session();
        assert(game_corner_view.load() == 0);
    }

    // Every part broken: six rows.
    for (di::badge &b : all)
        b.level = di::broken;
    native_panel_want(all, true, true, false);
    assert(leaf("n6") == "1" && leaf("r5") == "1" && leaf("r5t") == "POWER" && leaf("r0t") == "ENGINE");

    // The option for the look. Project Halo is not loaded in this test.
    assert(!native_halo_look());

    // Writes: at most the budget a frame, all of them in the end, then only the true ones every 2 s.
    static int writes = 0;
    static std::map<std::string, std::string> game;
    struct game_hud {
        bool refuse = false;
        swofty::hud::Result operator()(const char *path, std::string_view v) { return put(path, std::string(v)); }
        swofty::hud::Result operator()(const char *path, bool v) { return put(path, v ? "1" : "0"); }
        swofty::hud::Result put(const char *path, std::string v)
        {
            if (refuse)
                return swofty::hud::Result::invalid;
            ++writes;
            game[path] = std::move(v);
            return swofty::hud::Result::ok;
        }
    } hud;
    uint64_t now = 100000;
    for (int frame = 0; frame < 40; ++frame) {
        writes = 0;
        assert(native_panel_flush(now += 16, hud));
        assert(writes <= native_budget);
        // The panel comes up only when everything else is written.
        if (game.count("view_model_data.hud_td_on"))
            assert(game.size() == native_panel.leaves.size());
    }
    for (const native_leaf &l : native_panel.leaves)
        assert(game.at(l.path) == (l.text ? std::string(l.want_text) : l.want ? "1" : "0"));
    writes = 0;
    assert(native_panel_flush(now += 16, hud) && writes == 0);
    game.clear();  // the game rebuilt its view model
    now += native_refresh_ms;
    for (int frame = 0; frame < 20; ++frame)
        native_panel_flush(now += 16, hud);
    for (const native_leaf &l : native_panel.leaves)
        assert(game.count(l.path) == size_t(l.text ? l.want_text[0] != 0 : l.want));
    // Down: one write, then silence, also past the refresh time.
    native_panel_want(all, false, true, false);
    writes = 0;
    for (int frame = 0; frame < 300; ++frame)
        native_panel_flush(now += 16, hud);
    assert(writes == 1 && game["view_model_data.hud_td_on"] == "0");
    // A refusal is reported, so that the overlay takes over.
    hud.refuse = true;
    native_panel_want(all, true, true, false);
    assert(!native_panel_flush(now += 16, hud));

    // When it is hidden.
    int code = 0;
    session_ended = true;
    assert(damage_panel_hidden(&code) && code == 1);
    session_ended = false;
    player_vehicle = 3;
    player_controller_flags = 1u << 3;
    assert(damage_panel_hidden(&code) && code == 2);
    player_controller_flags = 0;
    player_update_ms = 0;
    assert(damage_panel_hidden(&code) && code == 4);
    player_update_ms = GetTickCount64();
    assert(!damage_panel_hidden(&code) && code == 5);
    puts("ok");
}
