// NoMoreForcedWalk 1.1.0
// by KRT BRT
//
// Jason and Lucia can run and sprint everywhere, also in the places where the game only lets
// them walk: hotels, shops, apartments, clubs, restricted areas.
// Switches: VISE's menu (Insert or F4), "Extensions & Custom Menus", page "NoMoreForcedWalk".
//
// How the game holds them back (build 1.0.2.1):
//   * A place puts a tag on the player: "shop", "apartment", "busyinterior", "restrictedarea",
//     "dance" and others. The tag picks a movement profile, and most of those stop at a walk.
//     PCF_CanSprintInInterior (config flag 535) makes the game use the "default" profile, the
//     one for the street, whatever the tag says, and lets them sprint indoors.
//   * A script can also cap the speed itself (SET_PED_MAX_MOVE_BLEND_RATIO). The game's own
//     "clear" only turns the cap's switch off and leaves the old limit in place, so the limit is
//     set back to a full sprint (3.0) first.
// This plugin keeps the flag on for whoever is being played, and takes script caps off outside
// missions. A mission's own caps stay unless the menu says otherwise: some scenes need the
// player to keep to a pace.
//
// Why a plugin and not a script: updating a ready-made Vodka replaces its whole "scripts" folder,
// and every script that was added goes with it. The "plugins" folder is kept.
//
// What keeps it safe:
//   * Game functions are called from VISE's script tick only.
//   * Only the character being played is touched. The one the player has just switched away from
//     may already be gone from memory, so nothing is ever asked about them again.
//   * Functions are looked up by name, so a newer VISE can point them at a newer game. A name
//     VISE doesn't know falls back to the function's id in build 1.0.2.1, and a function the game
//     doesn't have is simply not used.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "vise.h"
#include "vise_menu_ext.h"

namespace {

constexpr char kName[] = "NoMoreForcedWalk";
constexpr char kVersion[] = "1.1.0";
constexpr char kAuthor[] = "KRT BRT";

constexpr int32_t kCanSprintInInterior = 535;  // PCF_CanSprintInInterior
constexpr float kFullSprint = 3.0f;            // walk 1.0, run 2.0, sprint 3.0
constexpr uint32_t kPlaceKey = 0xEACEA4DEu;    // the note on the player that holds the place's tag
constexpr uint32_t kStandStill = 0xF9F0402Du;  // the one profile with no movement: left to the game
constexpr double kEvery = 0.1;                 // seconds between looks at the place and the flag

struct Place {
    uint32_t tag;
    const char* name;
};
constexpr Place kPlaces[] = {
    {0xE4DF46D5u, "default"},        {0xDBE4BF79u, "shop"},           {0xE2906FC5u, "apartment"},
    {0x823AAD82u, "busyinterior"},   {0x7748019Au, "restrictedarea"}, {0x44AAC91Au, "dance"},
    {0xC44A908Au, "robbery"},        {0x2E74C622u, "actionmode"},     {kStandStill, "stand still"},
};

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick = {};

vise_str_view_t view(const char* text)
{
    return {text, strlen(text)};
}

void say(vise_log_level_t level, const char* text)
{
    char line[256];
    snprintf(line, sizeof line, "%s: %s", kName, text);
    g_host->log(g_host->ctx, level, view(line));
}

// ---- the two switches ---------------------------------------------------------------------------
// The menu changes them from its own thread, the script tick only reads them.

std::atomic<bool> g_everywhere{true};
std::atomic<bool> g_in_missions{false};
wchar_t g_ini[MAX_PATH] = L"";  // NoMoreForcedWalk.ini beside this plugin, made on the first change

void load_switches(HMODULE self)
{
    const DWORD length = GetModuleFileNameW(self, g_ini, MAX_PATH);
    wchar_t* end = length != 0 && length < MAX_PATH ? wcsrchr(g_ini, L'\\') : nullptr;
    if (end) {
        *end = L'\0';
        // With VISE's plugin watch on, this is a copy running from plugins\.vise-hot.
        wchar_t* folder = wcsrchr(g_ini, L'\\');
        if (folder && _wcsicmp(folder, L"\\.vise-hot") == 0)
            *folder = L'\0';
    }
    if (!end || wcscat_s(g_ini, L"\\NoMoreForcedWalk.ini") != 0) {
        g_ini[0] = L'\0';
        return;
    }
    g_everywhere = GetPrivateProfileIntW(L"settings", L"run_everywhere", 1, g_ini) != 0;
    g_in_missions = GetPrivateProfileIntW(L"settings", L"walking_scenes_in_missions", 0, g_ini) != 0;
}

void save_switch(const wchar_t* key, bool on)
{
    if (g_ini[0])
        WritePrivateProfileStringW(L"settings", key, on ? L"1" : L"0", g_ini);
}

// ---- calling the game ---------------------------------------------------------------------------

struct Ped {  // the game's reference to a character
    uint64_t lo = 0;
    uint64_t hi = 0;
    bool valid() const { return lo != 0 || hi != 0; }
    bool operator==(const Ped& other) const { return lo == other.lo && hi == other.hi; }
};

struct Function {
    const char* name;
    uint64_t id;  // in build 1.0.2.1, replaced by what VISE has for the name
};
enum { kPlayerPed, kPlaceTag, kGetFlag, kSetFlag, kCapSpeed, kUncapSpeed, kFunctionCount };
Function g_functions[kFunctionCount] = {
    {"PLAYER::PLAYER_PED_ID", 0x6471F11FF69D8A77ull},
    {"PED::_GET_PED_BLACKBOARD_HASH", 0x4406F5C340A186E4ull},
    {"PED::GET_PED_CONFIG_FLAG", 0x376D4AEC811ACEE7ull},
    {"PED::SET_PED_CONFIG_FLAG", 0x40BE3B9CE6EC01B3ull},
    {"PED::SET_PED_MAX_MOVE_BLEND_RATIO", 0xBD882D146BFE0D2Dull},
    {"PED::_CLEAR_PED_MAX_MOVE_BLEND_RATIO", 0x213B0A1D34B279B2ull},
};

void look_up_functions()
{
    for (Function& f : g_functions) {
        uint64_t id = 0;
        if (g_host->resolve_native_name(g_host->ctx, view(f.name), &id) == VISE_OK && id != 0)
            f.id = id;
    }
}

struct Call {
    vise_native_ctx_v1 c = {};

    Call& add(uint64_t value)
    {
        c.args[c.arg_count++] = value;
        return *this;
    }
    Call& add(const Ped& ped) { return add(ped.lo).add(ped.hi); }
    Call& add(float value)
    {
        uint32_t bits = 0;
        memcpy(&bits, &value, sizeof bits);
        return add(uint64_t{bits});
    }
    // False when the game doesn't have the function or it gave back less than expected.
    bool run(int function, uint32_t results)
    {
        c.size = sizeof c;
        return g_host->invoke_native(g_host->ctx, g_functions[function].id, &c) == VISE_OK &&
               c.return_count >= results;
    }
    uint32_t number() const { return static_cast<uint32_t>(c.returns[0]); }
};

bool player(Ped& out)
{
    Call call;
    if (!call.run(kPlayerPed, 2))
        return false;
    out.lo = call.c.returns[0];
    out.hi = call.c.returns[1];
    return out.valid();
}

uint32_t place_of(const Ped& ped)  // 0: no tag
{
    Call call;
    return call.add(ped).add(uint64_t{kPlaceKey}).run(kPlaceTag, 1) ? call.number() : 0u;
}

bool read_flag(const Ped& ped, bool& on)
{
    Call call;
    if (!call.add(ped).add(uint64_t{kCanSprintInInterior}).run(kGetFlag, 1))
        return false;
    on = call.number() != 0;
    return true;
}

bool set_flag(const Ped& ped, bool on)
{
    Call call;
    return call.add(ped).add(uint64_t{kCanSprintInInterior}).add(uint64_t{on}).run(kSetFlag, 0);
}

void lift_speed_cap(const Ped& ped)
{
    Call set, clear;
    if (set.add(ped).add(kFullSprint).run(kCapSpeed, 0))
        clear.add(ped).run(kUncapSpeed, 0);
}

// ---- is a mission running? ----------------------------------------------------------------------
// The game has no function for it. VISE can tell (0.5.2 and newer), and hands it out in its game
// UI table. Only the start of that table is needed here; VISE only ever adds to its end.

struct GameUi {
    uint32_t size;
    uint32_t version;
    uint32_t available;
    uint32_t reserved;
    void* ctx;
    void* not_used_here[46];
    vise_status_t(VISE_CALL* mission_flag_get)(void* ctx, int32_t* out_on);
};
static_assert(offsetof(GameUi, mission_flag_get) == 392, "VISE's table, version 1");

GameUi g_game_ui = {};
bool g_told_no_mission_flag = false;

void find_mission_flag()
{
    using Get = int(VISE_CALL*)(void* out_api, uint32_t api_size);
    if (g_game_ui.mission_flag_get)
        return;
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const Get get = core ? reinterpret_cast<Get>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
    GameUi table = {};
    // It answers 0 until VISE is ready, so this is asked again until it works.
    if (get && get(&table, sizeof table) == 1 && table.size >= sizeof table && table.version == 1)
        g_game_ui = table;
}

// True only when it is certain that no mission is running.
bool free_roam()
{
    int32_t mission = 1;
    if (!g_game_ui.mission_flag_get)
        return false;
    if (g_game_ui.mission_flag_get(g_game_ui.ctx, &mission) == VISE_OK)
        return mission == 0;
    if (!g_told_no_mission_flag) {
        g_told_no_mission_flag = true;
        say(VISE_LOG_WARN, "VISE can't tell if a mission is running, so speed limits set by scripts stay on");
    }
    return false;
}

// ---- the page in VISE's menu --------------------------------------------------------------------

constexpr char kPage[] = "nomoreforcedwalk";
constexpr char kWaiting[] = "Waiting for the game";
constexpr char kOn[] = "On";
constexpr char kOff[] = "Off";
constexpr char kStill[] = "Paused: the game wants the character to stand still";
constexpr char kNoFunctions[] = "This game version isn't supported yet";

const vise_menu_ext_v1* g_menu = nullptr;
vise_menu_ext_handle_t g_page = 0;
vise_menu_ext_handle_t g_rows[3] = {};  // status, everywhere, missions
const char* g_status = kWaiting;
double g_menu_wait = 0.0;

void VISE_CALL everywhere_changed(void*, int32_t on)
{
    g_everywhere = on != 0;
    save_switch(L"run_everywhere", on != 0);
}

void VISE_CALL in_missions_changed(void*, int32_t on)
{
    g_in_missions = on != 0;
    save_switch(L"walking_scenes_in_missions", on != 0);
}

// vise-menu.asi may load after this plugin, so it is looked for once a second until it is there.
void add_menu_page(double dt)
{
    if (g_menu || (g_menu_wait -= dt) > 0.0)
        return;
    g_menu_wait = 1.0;
    const HMODULE module = GetModuleHandleW(L"vise-menu.asi");
    const auto get = module ? reinterpret_cast<vise_menu_get_ext_v1_fn>(
                                  GetProcAddress(module, "vise_menu_get_ext_v1"))
                            : nullptr;
    const vise_menu_ext_v1* menu = get ? get() : nullptr;
    if (!vise_menu_ext_compatible(menu) ||
        menu->register_submenu(kPage, kName, "Run and sprint in hotels, shops and other walk-only places. By KRT BRT.",
                               &g_page) != VISE_OK)
        return;
    g_menu = menu;
    if (vise_menu_ext_has_item_updates(menu))
        menu->register_info(kPage, "Status", g_status, &g_rows[0]);
    menu->register_toggle(kPage, "Run and sprint everywhere",
                          "Jason and Lucia can run and sprint where the game only lets them walk.",
                          g_everywhere, everywhere_changed, nullptr, &g_rows[1]);
    menu->register_toggle(kPage, "Also in scripted walking scenes in missions",
                          "Some missions make you walk beside someone. Turn this on to run there too.",
                          g_in_missions, in_missions_changed, nullptr, &g_rows[2]);
}

void remove_menu_page()
{
    if (!g_menu)
        return;
    for (vise_menu_ext_handle_t& row : g_rows) {
        if (row != 0)
            g_menu->unregister_item(row);
        row = 0;
    }
    g_menu->unregister_submenu(g_page);
    g_page = 0;
    g_menu = nullptr;
}

void set_status(const char* status)
{
    if (g_status == status)
        return;
    g_status = status;
    if (g_menu && g_rows[0] != 0)
        g_menu->set_info_text(g_rows[0], status);
}

// ---- the work -----------------------------------------------------------------------------------

// Characters this plugin put the flag on, so that it only ever takes back what it gave.
Ped g_given[8];
unsigned g_next_given = 0;

Ped* given_to(const Ped& ped)
{
    for (Ped& given : g_given)
        if (given == ped)
            return &given;
    return nullptr;
}

bool g_ready = false;
bool g_was_on = false;
bool g_told_refused = false;
uint32_t g_place = 0;
uint32_t g_seen[16] = {};  // places already logged
unsigned g_seen_count = 0;
double g_since = kEvery;

void log_new_place(uint32_t place)
{
    if (place == 0 || g_seen_count == ARRAYSIZE(g_seen))
        return;
    for (unsigned i = 0; i < g_seen_count; ++i)
        if (g_seen[i] == place)
            return;
    g_seen[g_seen_count++] = place;
    const char* name = "not named yet";
    for (const Place& known : kPlaces)
        if (known.tag == place)
            name = known.name;
    char text[96];
    snprintf(text, sizeof text, "place: %s (%08X)", name, place);
    say(VISE_LOG_INFO, text);
}

void look(const Ped& me, bool enabled)
{
    g_place = place_of(me);
    log_new_place(g_place);

    if (!enabled || g_place == kStandStill) {
        if (Ped* given = given_to(me)) {
            set_flag(me, false);
            *given = Ped{};
        }
        if (!enabled && g_was_on) {
            g_was_on = false;
            say(VISE_LOG_INFO, "off");
        }
        set_status(enabled ? kStill : kOff);
        return;
    }

    bool on = false;
    if (!read_flag(me, on)) {
        set_status(kNoFunctions);
        return;
    }
    if (!on) {
        if (!set_flag(me, true)) {
            set_status(kNoFunctions);
            if (!g_told_refused) {
                g_told_refused = true;
                say(VISE_LOG_WARN, "the game refused the flag");
            }
            return;
        }
        if (!given_to(me)) {
            Ped* free_slot = given_to(Ped{});
            *(free_slot ? free_slot : &g_given[g_next_given++ % ARRAYSIZE(g_given)]) = me;
        }
    }
    if (!g_was_on) {
        g_was_on = true;
        say(VISE_LOG_INFO, "on: running and sprinting allowed everywhere");
    }
    set_status(kOn);
}

void VISE_CALL on_tick(void*, double dt)
{
    add_menu_page(dt);
    g_since += dt;
    const bool time_to_look = g_since >= kEvery;
    if (time_to_look) {
        g_since = 0.0;
        int32_t natives = 0;
        const bool ready = g_host->query_capability(g_host->ctx, view("natives"), &natives) == VISE_OK && natives != 0;
        if (ready && !g_ready)
            look_up_functions();
        g_ready = ready;
        find_mission_flag();
    }
    Ped me;
    if (!g_ready || !player(me)) {
        set_status(kWaiting);
        return;
    }
    const bool enabled = g_everywhere;
    if (time_to_look)
        look(me, enabled);
    // A script may set its cap again every frame, so this is not left to the slower look above.
    if (enabled && g_place != kStandStill && (g_in_missions || free_roam()))
        lift_speed_cap(me);
}

HMODULE g_self = nullptr;

}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    // Everything used here has been in VISE's plugin interface since version 1.1 of it.
    constexpr size_t needed = offsetof(vise_host_api_v1, resolve_native_name) + sizeof(void*);
    if (!host || !info)
        return VISE_ERR_INVALID_ARG;
    if (host->abi_major != 1 || host->abi_minor < 1 || host->size < needed)
        return VISE_ERR_ABI_MISMATCH;
    if (g_host)
        return VISE_ERR_ALREADY_REGISTERED;

    load_switches(g_self);
    g_host = host;
    const vise_status_t status = host->register_tick(host->ctx, on_tick, nullptr, &g_tick);
    if (status != VISE_OK) {
        g_host = nullptr;
        return status;
    }
    *info = {sizeof *info, 1, 1, view(kName), view(kVersion), view(kAuthor)};
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!g_host || host != g_host)
        return;
    host->unregister_tick(host->ctx, g_tick);
    remove_menu_page();
    g_tick = {};
    g_host = nullptr;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
    }
    return TRUE;
}
