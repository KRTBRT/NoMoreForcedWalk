--!strict
-- NoMoreForcedWalk 1.0.0
-- by KRT BRT
--
-- Jason and Lucia can run and sprint everywhere, also in the places where the game only lets
-- them walk: hotels, shops, apartments, clubs, restricted areas.
-- Switches: VISE's menu (F4), window "NoMoreForcedWalk".
--
-- How the game holds them back (build 1.0.2.1):
--   * A place puts a tag on the player: "shop", "apartment", "busyinterior", "restrictedarea",
--     "dance" and others. The tag picks a movement profile, and most of those stop at a walk.
--     PCF_CanSprintInInterior (config flag 535) makes the game use the "default" profile, the
--     one for the street, whatever the tag says, and lets them sprint indoors.
--   * A script can also cap the speed itself (SET_PED_MAX_MOVE_BLEND_RATIO). The game's own
--     "clear" only turns the cap's switch off and leaves the old limit in place, so the limit is
--     set back to a full sprint (3.0) first.
-- This script keeps the flag on for whoever is being played, and takes script caps off outside
-- missions. A mission's own caps stay unless the menu says otherwise: some scenes need the
-- player to keep to a pace.
--
-- To remove it: delete this file from the scripts folder. The game then walks as before.

local TAG = "NoMoreForcedWalk: "
local CAN_SPRINT_IN_INTERIOR = 535 -- PCF_CanSprintInInterior
local FULL_SPRINT = 3.0 -- walk 1.0, run 2.0, sprint 3.0
local PLACE_KEY = 0xEACEA4DE -- the note on the player that holds the place's tag
local STAND_STILL = 0xF9F0402D -- the one profile with no movement at all: left to the game
local EVERY = 0.1 -- seconds between looks: nothing at all runs in between

local PLACES: { [number]: string } = {
    [0xE4DF46D5] = "default",
    [0xDBE4BF79] = "shop",
    [0xE2906FC5] = "apartment",
    [0x823AAD82] = "busyinterior",
    [0x7748019A] = "restrictedarea",
    [0x44AAC91A] = "dance",
    [0xC44A908A] = "robbery",
    [0x2E74C622] = "actionmode",
    [STAND_STILL] = "stand still",
}

local function log(s: string)
    vise.log(TAG .. s)
end

local function call(name: string, sig: string, ...: any): any
    return vise.native.call(name, sig, ...)
end

local function saved(key: string, default: boolean): boolean
    local v = vise.storage.get(key)
    if type(v) == "boolean" then
        return v
    end
    return default
end

local enabled = saved("enabled", true)
local caps_off_in_missions = saved("caps_off_in_missions", false)

local function set_flag(ped: string, on: boolean): boolean
    return (pcall(call, "PED::SET_PED_CONFIG_FLAG", "h,i32,b->", ped, CAN_SPRINT_IN_INTERIOR, on))
end

-- true / false, or nil when the game's mission flag can't be read.
local function mission(): boolean?
    local f = vise.gameui and (vise.gameui :: any).mission_flag
    if type(f) ~= "function" then
        return nil
    end
    local ok, v = pcall(f)
    if not ok or v == nil then
        return nil
    end
    return v == true or v == 1
end

local owner: string? = nil -- the character the flag was put on
local since = EVERY
local seen: { [number]: boolean } = {} -- places already logged
local failed = false

-- Takes the flag off the character it was put on.
local function give_back()
    local ped = owner
    owner = nil
    if ped ~= nil and vise.native.handle_valid(ped) then
        local ok, there = pcall(call, "ENTITY::DOES_ENTITY_EXIST", "h->b", ped)
        if ok and there == true then
            set_flag(ped, false)
        end
    end
end

vise.on_unload(function(reason: string)
    if reason ~= "shutdown" then
        pcall(give_back)
    end
end)

vise.ui.on_menu(function()
    vise.ui.window("NoMoreForcedWalk", function()
        local on, on_changed = vise.ui.checkbox("Run and sprint everywhere", enabled)
        if on_changed then
            enabled = on
            vise.storage.set("enabled", enabled)
        end
        local all, all_changed = vise.ui.checkbox("Also in scripted walking scenes in missions", caps_off_in_missions)
        if all_changed then
            caps_off_in_missions = all
            vise.storage.set("caps_off_in_missions", caps_off_in_missions)
        end
    end)
end)

vise.on_tick(function(dt: number)
    since += dt
    if since < EVERY then
        return
    end
    since = 0
    if not vise.native.available() then
        return
    end
    if not enabled then
        if owner ~= nil then
            give_back()
            log("off")
        end
        return
    end
    local okp, me = pcall(call, "PLAYER::PLAYER_PED_ID", "->h")
    if not okp or not vise.native.handle_valid(me) then
        return
    end
    if owner ~= nil and owner ~= me then
        give_back() -- the player switched to the other character
    end

    local okt, tag = pcall(call, "PED::_GET_PED_BLACKBOARD_HASH", "h,u32->u32", me, PLACE_KEY)
    local place = if okt and type(tag) == "number" then tag else 0
    if place ~= 0 and not seen[place] then
        seen[place] = true
        log(string.format("place: %s (%08X)", PLACES[place] or "not named yet", place))
    end

    local okf, on = pcall(call, "PED::GET_PED_CONFIG_FLAG", "h,i32->b", me, CAN_SPRINT_IN_INTERIOR)
    if place == STAND_STILL then
        if owner == me then
            give_back()
        end
    elseif okf and on ~= true then
        if set_flag(me, true) then
            if owner == nil then
                log("on: running and sprinting allowed everywhere")
            end
            owner = me
        elseif not failed then
            failed = true
            log("the game refused the flag")
        end
    end

    if caps_off_in_missions or mission() == false then
        pcall(call, "PED::SET_PED_MAX_MOVE_BLEND_RATIO", "h,f32->", me, FULL_SPRINT)
        pcall(call, "PED::_CLEAR_PED_MAX_MOVE_BLEND_RATIO", "h->", me)
    end
end)
