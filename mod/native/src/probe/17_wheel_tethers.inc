// SPDX-License-Identifier: LicenseRef-Terminal-Damage-Attribution-1.0
//
// Wheel detach hook and the wheel tether options.
//
// Textual fragment of terminal_damage_probe.cpp: included there, in order, inside the anonymous
// namespace. It is not a standalone header; it uses what the fragments before it define.

// Optional workaround: use the stock missing-tether-node path ONLY during
// creation of a fresh detached wheel in the selected player/AI scope. Never destroy a body/constraint
// or alter an already connected wheel. The node is restored before returning.
uintptr_t wheel_part_vtable = 0;
bool wheel_tether_test_active = false; // immutable after hook installation
bool ai_wheel_tethers_active = false; // independent opt-in, immutable after installation
bool tether_collision_active = false;
uintptr_t wheel_joint_vtable = 0;
std::atomic<unsigned> tether_collision_failures{0};
void (*orig_wheel_detach)(void *, uint8_t) = nullptr;

// Fresh live joint only. The stock pair rejection predicate follows body+350
// joints and rejects endpoint pairs when +78==0 and +79!=0. Verify BOTH exact
// endpoints so no road/barrier/other-car pair is excluded by this change.
bool exclude_fresh_wheel_chassis_pair(uintptr_t car,uintptr_t body,uintptr_t connection)
{
    uintptr_t native=0,native_again=0,vt=0,wheel=0,physics=0,chassis_wrapper=0,chassis=0,a=0,b=0;
    uint8_t wrapper[0x28],joint[0x80];
    if (!car || !body || !connection || !wheel_joint_vtable ||
        !guarded_copy(connection,wrapper,sizeof wrapper)) return false;
    memcpy(&native,wrapper+0x18,8);memcpy(&native_again,wrapper+0x20,8);
    if (!native || native_again!=native || !guarded_copy(native,joint,sizeof joint)) return false;
    memcpy(&vt,joint,8);memcpy(&a,joint+8,8);memcpy(&b,joint+0x10,8);
    if (vt!=wheel_joint_vtable || joint[0x30] || joint[0x78] || joint[0x79] ||
        !guarded_read(body+0x18,wheel) || !wheel || a!=wheel ||
        !guarded_read(car+0x558,physics) || !physics ||
        !guarded_read(physics+0x340,chassis_wrapper) || !chassis_wrapper ||
        !guarded_read(chassis_wrapper+0x18,chassis) || !chassis ||
        wheel==chassis || b!=chassis) return false;
    // Same freshly-created writable native joint the original just wrote.
    *reinterpret_cast<volatile uint8_t *>(native+0x79)=1;
    return true;
}

void on_wheel_detach(void *self, uint8_t notify)
{
    td_perf::Scope before(td_perf::wheel_before);
    uintptr_t part=reinterpret_cast<uintptr_t>(self), vt=0, car=0, body=0, connection=0;
    uint8_t vehicle=255, active=1;
    int32_t node=-1;
    int player=player_vehicle.load();
    uint8_t snapshot[0x110];
    bool eligible=(wheel_tether_test_active || ai_wheel_tethers_active || tether_collision_active) && part && wheel_part_vtable &&
        player>=0 && player<max_vehicles && !session_ended.load() &&
        guarded_copy(part,snapshot,sizeof snapshot);
    if (eligible) {
        memcpy(&vt,snapshot,sizeof vt);
        memcpy(&car,snapshot+0x10,sizeof car);
        memcpy(&body,snapshot+0x40,sizeof body);
        memcpy(&node,snapshot+0xe0,sizeof node);
        memcpy(&connection,snapshot+0x100,sizeof connection);
        active=snapshot[0x10c];
    }
    eligible=eligible && vt==wheel_part_vtable && car && !body && !connection && !active && node>=0 &&
        guarded_read(car+0xe8,vehicle) && vehicle<max_vehicles &&
        (int(vehicle)==player ? ((wheel_tether_test_active || tether_collision_active) && car==throttle_hook.car) :
                               (ai_wheel_tethers_active && car!=throttle_hook.car));
    bool remove=eligible && (int(vehicle)!=player || wheel_tether_test_active);
    // This is the game's live, writable self object, validated above, not a
    // cached pointer. The original function also writes it and never frees self.
    // Avoid WriteProcessMemory's protection/bookkeeping overhead in this hot
    // replay path. Only this established field is written.
    auto *node_field=reinterpret_cast<volatile int32_t *>(part+0xe0);
    if (remove) *node_field=-1;
    before.finish();
    {
        td_perf::Scope original(td_perf::wheel_original);
        orig_wheel_detach(self,notify);
    }
    if (!eligible) return;
    td_perf::Scope after(int(vehicle)==player ? td_perf::wheel_player_after : td_perf::wheel_ai_after);
    if (remove) *node_field=node;
    bool restored=*node_field==node;
    uintptr_t live_body=0, live_connection=0;
    uint8_t live_active=1;
    memcpy(&live_body,reinterpret_cast<const void *>(part+0x40),sizeof live_body);
    memcpy(&live_connection,reinterpret_cast<const void *>(part+0x100),sizeof live_connection);
    live_active=*reinterpret_cast<const volatile uint8_t *>(part+0x10c);
    if (!remove) {
        bool applied=live_active && int(vehicle)==player_vehicle.load() && car==throttle_hook.car &&
            !session_ended.load() && exclude_fresh_wheel_chassis_pair(car,live_body,live_connection);
        if (log_telemetry || (!applied && tether_collision_failures.fetch_add(1)<4))
            swofty::log("[td-probe] tether collision experiment: vehicle=%u own_chassis_excluded=%d body=%d joint=%d active=%u",
                unsigned(vehicle),int(applied),int(live_body!=0),int(live_connection!=0),unsigned(live_active));
        return;
    }
    if (!restored || live_connection || live_active || log_telemetry)
        swofty::log("[td-probe] wheel tethers: vehicle=%u node_restored=%d inspected=%d body=%d connection=%d active=%u",
            unsigned(vehicle),int(restored),1,int(live_body!=0),int(live_connection!=0),unsigned(live_active));
}

// The detach function through the core's wrap, as the suspension hit hook (suspension_damage.hpp): an addon that uses the
// core's Car_WheelPart_Detach (Contact Physics' loose wheels) changes its first bytes before this addon loads, so the
// signature below found 0 hits and the tether options were off. The signature stays for a core without the binding.
void (*wheel_detach_next)(void *, uint8_t) = nullptr;  // the next wrap or the game's function, filled by the core
void wheel_detach_chain(void *self, uint8_t notify)
{
    if (wheel_detach_next) wheel_detach_next(self,notify);
}
void wheel_detach_wrap(void *self, uint8_t notify)
{
    if (orig_wheel_detach) on_wheel_detach(self,notify);
    else wheel_detach_chain(self,notify);  // no tether option is on: the game's own only
}
const ::swofty::detail::mixin wheel_detach_mixin{"Car_WheelPart_Detach", SWOFTY_MIXIN_WRAP, 0,
                                                 reinterpret_cast<void *>(&wheel_detach_wrap),
                                                 reinterpret_cast<void **>(&wheel_detach_next)};
uintptr_t wheel_detach_core()  // the function when the core wraps it for this addon, else 0
{
    return wheel_detach_next && swofty::api->resolve ? swofty::api->resolve("Car_WheelPart_Detach") : 0;
}

void configure_player_wheels(std::string_view mode)
{
    wheel_tether_test=mode=="loose";
    bool reduced=mode=="reduced";
    tether_plane_experiment=reduced;
    tether_distance_experiment=reduced;
    tether_collision_experiment=reduced;
}

// The wheel part's functions, found from its detach function's signature (issue #21: these were fixed addresses of one
// game build, so the next update turned the tether options off). The vtable is the one that holds detach at +0xa0; its
// +0x68 is the per-frame update the tether stubs patch. Looked up once, before the detach hook changes the signature.
struct WheelPart { uintptr_t detach=0, vtable=0, update=0; };
const WheelPart &wheel_part()
{
    static const WheelPart found=[] {
        WheelPart w;
        constexpr const char *sig=
            "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC 38 03 00 00 C5 78 29 BC 24 20 03 00 00 C5 78 29 B4 24 10 03 00 00 C5 78 29 AC 24 00 03 00 00 C5 78 29 A4 24 F0 02 00 00 C5 78 29 9C 24 E0 02 00 00 C5 78 29 94 24 D0 02 00 00 C5 78 29 8C 24 C0 02 00 00 C5 78 29 84 24 B0 02 00 00 C5 F8 29 BC 24 A0 02 00 00 C5 F8 29 B4 24 90 02 00 00 48 83 79 40 00 74 6E";
        uintptr_t at=0,slot=0,update=0;
        int n=1;
        at=wheel_detach_core();
        if (!at) n=swofty::api->scan(".xtls",sig,&at);
        if (n!=1 || !at) {
            swofty::log("[td-probe] tether options: wheel detach signature has %d hits",n);
            return w;
        }
        n=find_pointer(at,&slot);
        if (n!=1 || !slot || !guarded_read(slot-0xa0+0x68,update) || update>=at || at-update>0x10000) {
            swofty::log("[td-probe] tether options: %d wheel vtable(s) hold %p, update %p",n,
                        reinterpret_cast<void *>(at),reinterpret_cast<void *>(update));
            return w;
        }
        w.detach=at;w.vtable=slot-0xa0;w.update=update;
        return w;
    }();
    return found;
}

// The vtable of the joint between a detached wheel and the car: detach calls the constructor (the call whose result
// goes to part+0x100), which writes the vtable right before it fills the joint's fields. 0 when either is not found.
uintptr_t find_wheel_joint_vtable(uintptr_t detach)
{
    uintptr_t call=0,load=0;
    if (swofty::api->scan(".xtls","E8 ?? ?? ?? ?? 48 89 86 00 01 00 00 48 85 C0 C5 F8 28 B4 24 40 02 00 00 74 0F 48 8B 40 18 C6 40 79 00",&call)!=1 ||
        call<detach || call-detach>0x2000) return 0;
    int32_t rel=0;
    if (!guarded_read(call+1,rel)) return 0;
    uintptr_t create=call+5+int64_t(rel);
    if (swofty::api->scan(".xtls","48 8D 05 ?? ?? ?? ?? 48 89 07 48 8D 87 70 01 00 00 C7 87 D0 02 00 00 00 00 00 00 80 67 32 FD",&load)!=1 ||
        load<create || load-create>0x2000 || !guarded_read(load+3,rel)) return 0;
    return load+7+int64_t(rel);
}

void hook_wheel_tether_test()
{
    if (!wheel_tether_test && !ai_wheel_tethers && !tether_collision_experiment) return;
    constexpr uint8_t prologue[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,
                                  0x48,0x81,0xec,0x38,0x03,0x00,0x00};
    const WheelPart &wheel=wheel_part();
    if (!wheel.vtable) {
        swofty::log("[td-probe] tether test: the wheel part was not found (other game build?); stock behavior retained");
        return;
    }
    bool collision=bool(tether_collision_experiment) && !wheel_tether_test;
    wheel_joint_vtable=collision ? find_wheel_joint_vtable(wheel.detach) : 0;
    if (collision && !wheel_joint_vtable)
        swofty::log("[td-probe] tether collision experiment: the wheel joint was not found (other game build?), off");
    wheel_part_vtable=wheel.vtable;
    wheel_tether_test_active=bool(wheel_tether_test);
    ai_wheel_tethers_active=bool(ai_wheel_tethers);
    tether_collision_active=collision && wheel_joint_vtable;
    if (!wheel_tether_test_active && !ai_wheel_tethers_active && !tether_collision_active) return;
    bool core=wheel.detach==wheel_detach_core();
    if (core) {
        orig_wheel_detach=wheel_detach_chain;
        swofty::log("[td-probe] hooked wheel tether options through the core's wrap (Car_WheelPart_Detach)");
    }
    if (!core && !detour_at("wheel tether options",wheel.detach,prologue,sizeof prologue,
                   reinterpret_cast<void *>(&on_wheel_detach),reinterpret_cast<void **>(&orig_wheel_detach))) {
        wheel_tether_test_active=false;
        ai_wheel_tethers_active=false;
        tether_collision_active=false;
        wheel_part_vtable=0;
    } else {
        swofty::log("[td-probe] wheel tethers: player=%d AI=%d; restart required to change",
                    int(wheel_tether_test_active),int(ai_wheel_tethers_active));
        swofty::log("[td-probe] tether collision experiment: enabled=%d (player removal takes precedence)",int(tether_collision_active));
    }
}
