// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 glawks
// Bolt Multiplier for OpenRAC's native Ratchet & Clank 1 port.
// Challenge Mode only is the default; optional activation from the start.
// The game and earlier mods keep their original hooks. No renderer patching:
// Calibrated overlay presets with an optional original native HUD.
#include "openrac/mod.hpp"
#include "openrac/games/rac1.hpp"
#include "rules.hpp"
#include "overlay_layout.hpp"
#include "respawn_tracker.hpp"
#include <mutex>
#include <cmath>

#include <algorithm>

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {
namespace rac1 = openrac::rac1;
namespace rules = bolt_multiplier;

// Game globals, PAL SCES-50916 and NTSC-U SCUS-97199. All reads go through
// relocate_data, matching the shipped SDK's address relocation convention.
struct Disc {
    uint32_t hero;
    uint32_t challenge_cycle;
    uint32_t hud_slots;
    uint32_t screen_lines;
};
constexpr Disc kPal{0x0013F450u, 0x0015EF20u, 0x00199C60u, 0x0013E604u};
// NTSC's cycle pointer follows the -0x100 offset seen in related globals.
// Its exact position must still be checked against an NTSC Challenge Mode save.
constexpr Disc kNtsc{0x0013F350u, 0x0015EE20u, 0x00199B60u, 0x0013E504u};
constexpr uint32_t kHealthOffset = 0x22A8u;
constexpr uint32_t kMobyClassOffset = 0xA6u;
constexpr uint32_t kSafeMaxCycle = 999u;

openrac::Mod* s_mod = nullptr;
const Disc* s_disc = nullptr;
rules::Streak s_streak;
rules::RespawnTracker s_respawn;
std::string s_mode = "challenge";
bool s_show_hud = true;
std::string s_hud_placement = "edges";
bool s_log_changes = false;
struct OverlayConfig {
    bool enabled = true, centre = false;
};
OverlayConfig s_overlay;
bool s_overlay_registered = false;
struct OverlaySnapshot {
    OverlayConfig config;
    int alpha = 0, multiplier = 1;
    float icon_x = 470, icon_y = 34;
};
// Publish on the game tick; draw reads a copy, avoiding game memory on the render thread.
std::mutex s_overlay_mutex;
OverlaySnapshot s_snapshot;
void hide_overlay() {
    std::lock_guard<std::mutex> guard(s_overlay_mutex);
    s_snapshot.alpha = 0;
}
void overlay_draw(void*, const openrac_overlay* o) {
    OverlaySnapshot snap;
    { std::lock_guard<std::mutex> guard(s_overlay_mutex); snap = s_snapshot; }
    if (!snap.config.enabled || !snap.alpha || !o || !o->text || !o->text_width) return;
    const auto& c = snap.config;
    char label[16]; std::snprintf(label, sizeof label, "x%d", snap.multiplier);
    const float width = o->text_width(o->context, rules::kOverlayHeight, label);
    if (!std::isfinite(width) || width <= 0 || width > 500) return;
    const auto pos = rules::preset_layout(c.centre, snap.icon_x, snap.icon_y, width);
    const int alpha = rules::overlay_alpha(snap.alpha, 100);
    if (alpha == 0) return;
    o->text(o->context, pos.x + 1.f, pos.y + 1.f, pos.height,
            rules::overlay_rgba(0x000000, alpha), label);
    o->text(o->context, pos.x, pos.y, pos.height,
            rules::overlay_rgba(rules::kOverlayGold, alpha), label);
}

bool s_last_active = false;
bool s_have_cycle = false;
uint32_t s_last_cycle = 0;
int s_last_level = -2;
int s_hud_level = -2;
int s_hud_multiplier = -1;
bool s_hud_active = false;
bool s_hud_visible = false;
int s_hud_alpha = -1;
int32_t s_last_health = 0;
bool s_have_health = false;
std::unordered_set<uint32_t> s_deaths_this_tick;

uint32_t current_cycle() {
    if (!s_mod || !s_disc) return 0;
    const uint32_t cycle = s_mod->memory().read<uint32_t>(s_mod->relocate(s_disc->challenge_cycle));
    return cycle <= kSafeMaxCycle ? cycle : 0;
}

int32_t health() {
    if (!s_mod || !s_disc) return 0;
    return s_mod->memory().read<int32_t>(s_mod->relocate(s_disc->hero) + kHealthOffset);
}

bool active(uint32_t cycle) { return s_mode == "always" || cycle > 0; }

void log_change(const std::string& message) {
    if (s_log_changes) s_mod->info(message);
}

void invalidate_hud() {
    hide_overlay();
    s_hud_level = -2;
    s_hud_multiplier = -1;
    s_hud_active = false;
    s_hud_visible = false;
    s_hud_alpha = -1;
}

void handle_streak_event(rules::StreakEvent event, const char* reason) {
    const int previous_kills = s_streak.kills();
    if (!s_streak.on_event(event)) return; // Planet travel keeps the combo.

    if (previous_kills != 0) {
        log_change(std::string("x1 (streak reset: ") + reason + ")");
    }
    s_hud_multiplier = -1;
}

void reset_for_save(const char* reason) {
    handle_streak_event(rules::StreakEvent::NewGameOrSaveLoaded, reason);
    s_respawn.clear();
    s_have_cycle = false;
    s_have_health = false;
    s_deaths_this_tick.clear();
    invalidate_hud();
}

// SDK play_status().loads advances on a level rebuild, including a death
// and checkpoint respawn that completes between two frame callbacks.
void synchronize_respawn(int loaded_level) {
    const auto status = s_mod->play_status();
    if (status.phase == OPENRAC_PLAY_FRONT_END) {
        s_respawn.clear();
        return;
    }
    const bool settled = loaded_level >= 0 && status.level == loaded_level &&
        (status.phase == OPENRAC_PLAY_PLAYING || status.phase == OPENRAC_PLAY_MENU);
    const auto change = s_respawn.observe(status.level, status.loads, settled);
    if (change == rules::LoadChange::None) return;
    const char* reason = change == rules::LoadChange::Initial ? "initial" :
        change == rules::LoadChange::Travel ? "planet travel" : "same-level reload / respawn";
    log_change(std::string("load generation: ") + reason + ", level=" +
               std::to_string(status.level) + ", loads=" + std::to_string(status.loads) +
               ", multiplier=x" + std::to_string(s_streak.multiplier()));
    if (change == rules::LoadChange::SameLevelReload) {
        handle_streak_event(rules::StreakEvent::Death, "same-level reload / respawn");
        s_have_health = false;
        s_deaths_this_tick.clear();
        invalidate_hud();
    }
}

void synchronize_cycle() {
    const uint32_t cycle = current_cycle();
    const bool now_active = active(cycle);
    if (!s_have_cycle) {
        s_last_cycle = cycle;
        s_last_active = now_active;
        s_have_cycle = true;
        log_change("activation=" + s_mode + ", NG+ cycle=" + std::to_string(cycle)
                   + (now_active ? ", active" : ", inactive"));
    } else if (s_last_cycle != cycle || s_last_active != now_active) {
        handle_streak_event(rules::StreakEvent::PlaythroughChanged, "playthrough changed");
        log_change("NG+ cycle=" + std::to_string(cycle)
                   + (now_active ? ", active" : ", inactive"));
        s_last_cycle = cycle;
        s_last_active = now_active;
    }
}

// OpenRAC's HUD text does not inherit the bolt counter's animation.
// RAC1's counter is HUD slot 2 (definition 0x754E at +0x20); the original
// game updates its panel and digit fade at +0x70/+0x71. Field +0x64 is a
// generated serial/handle, NOT the definition id. These offsets are common
// to PAL/NTSC, as confirmed by the game's queue_animation_update().
int bolt_counter_alpha() {
    constexpr uint32_t kSlotBytes = 0x90u;
    const auto slot = s_mod->relocate(s_disc->hud_slots) + 2u * kSlotBytes;
    const auto memory = s_mod->memory();
    if (memory.read<int32_t>(slot + 0x20u) != 0x754E) return 0;
    const uint8_t panel = memory.read<uint8_t>(slot + 0x70u);
    const uint8_t fade = memory.read<uint8_t>(slot + 0x71u);
    if (panel == 0 || fade == 0) return 0;
    const unsigned alpha = static_cast<unsigned>(fade) * 32u;
    return static_cast<int>(alpha > 255u ? 255u : alpha);
}

// The HUD text API is deliberately restricted to x=0..1 of the game's
// ORIGINAL 4:3 canvas (mod_play.cpp validates this). In widescreen HUD:
// Edges the bolt icon is drawn OUTSIDE that area, and we cannot reach it
// with hud_text_set. Edges mode therefore draws at the closest safe spot.
// With HUD: Centre / 4:3, reading the bolt HUD record lets us put the
// indicator directly over the icon without hard-coded screen coordinates.
void update_hud(int level) {
    if (level < 0) {
        hide_overlay();
        if (s_hud_visible) s_mod->hud_text_set({});
        invalidate_hud();
        return;
    }
    const bool on = active(current_cycle());
    const int native_alpha = on && s_show_hud ? bolt_counter_alpha() : 0;
    const bool overlay = s_overlay_registered && s_overlay.enabled;
    if (overlay) {
        OverlaySnapshot snap;
        snap.config = s_overlay;
        snap.multiplier = s_streak.multiplier();
        snap.alpha = native_alpha;
        const auto slot = s_mod->relocate(s_disc->hud_slots) + 2u * 0x90u;
        const int32_t x = s_mod->memory().read<int32_t>(slot + 0x50u);
        const int32_t height = s_mod->memory().read<int32_t>(s_mod->relocate(s_disc->screen_lines));
        if (x > 0 && x <= 512) snap.icon_x = float(x) - 16.f;
        snap.icon_y = (s_disc == &kPal ? 26.f : 34.f) * 448.f / float(height > 0 ? height : 448);
        std::lock_guard<std::mutex> guard(s_overlay_mutex);
        s_snapshot = snap;
    } else hide_overlay();
    const int alpha = overlay ? 0 : native_alpha;
    const bool visible = alpha != 0;
    const int multiplier = s_streak.multiplier();
    if (s_hud_level == level && s_hud_multiplier == multiplier
        && s_hud_active == on && s_hud_visible == visible && s_hud_alpha == alpha) {
        return;
    }
    std::vector<openrac_hud_text> lines;
    if (visible) {
        openrac_hud_text text{};
        std::snprintf(text.text, sizeof text.text, "x%d", multiplier);
        if (s_hud_placement == "icon") {
            // draw_bolt_counter_hud_panel uses icon_x = slot.x - 32,
            // a 32x32 sprite, and y=10 PAL / 18 NTSC.
            const auto memory = s_mod->memory();
            const auto slot = s_mod->relocate(s_disc->hud_slots) + 2u * 0x90u;
            const int32_t slot_x = memory.read<int32_t>(slot + 0x50u);
            const int32_t lines = memory.read<int32_t>(s_mod->relocate(s_disc->screen_lines));
            const float icon_x = static_cast<float>(slot_x - 16) / 512.0f;
            const float icon_y = static_cast<float>((s_disc == &kPal ? 10 : 18) + 16)
                / static_cast<float>(lines > 0 ? lines : 448);
            text.x = std::clamp(icon_x, 0.0f, 1.0f);
            text.y = std::clamp(icon_y, 0.0f, 1.0f);
            text.scale = 0.68f;
            // Dark print remains legible on the silver bolt icon.
            text.rgba[0] = 22;
            text.rgba[1] = 22;
            text.rgba[2] = 22;
        } else {
            // The entire text (up to "x20") plus its shadow must fit.
            // Positioning its centre at 0.999 clipped the final glyph in
            // HUD: Centre despite passing the API's x=0..1 validation.
            // Reserve enough room at the right of the original 4:3 canvas.
            text.x = 0.960f;
            text.y = 0.112f;
            text.scale = 0.80f;
            text.rgba[0] = 128;
            text.rgba[1] = 128;
            text.rgba[2] = 128;
        }
        text.rgba[3] = static_cast<uint8_t>(alpha);
        text.flags = OPENRAC_HUD_SMALL | OPENRAC_HUD_SHADOW;
        lines.push_back(text);
    }
    // The port refuses text during level load, so retry next tick.
    if (!s_mod->hud_text_set(lines)) return;
    s_hud_level = level;
    s_hud_multiplier = multiplier;
    s_hud_active = on;
    s_hud_visible = visible;
    s_hud_alpha = alpha;
}

void frame() {
    // At the frame boundary we may accept the same moby address again after
    // the pool has spawned a new enemy. Multiple death callbacks in one tick
    // only count once per moby address.
    s_deaths_this_tick.clear();
    const int level = s_mod->loaded_level();
    synchronize_respawn(level);
    if (level < 0) {
        s_last_level = -2;
        s_have_health = false;
        update_hud(-1);
        return;
    }
    if (s_last_level != level) {
        // Planet travel is not the end of a kill streak. Only level-local
        // state (the hero HP baseline and HUD cache) needs refreshing.
        handle_streak_event(rules::StreakEvent::PlanetLoaded, "level changed");
        s_last_level = level;
        s_have_health = false;
        invalidate_hud();
    }
    synchronize_cycle();
    const int32_t hp = health();
    // Ordinary hits are handled by the hook. This also covers falls,
    // crushers, and scripted health loss that bypass Hero_TakeDamage.
    if (active(current_cycle()) && s_have_health && hp < s_last_health) {
        handle_streak_event(rules::StreakEvent::Damage, "health decreased");
    }
    if (active(current_cycle()) && hp <= 0 && s_streak.kills() > 0) {
        handle_streak_event(rules::StreakEvent::Death, "Ratchet died");
    }
    s_have_health = true;
    s_last_health = hp;
    update_hud(level);
}

void read_settings() {
    auto& mod = *s_mod;
    s_mode = mod.setting<std::string>("activation_mode");
    if (s_mode != "challenge" && s_mode != "always") s_mode = "challenge";
    s_show_hud = mod.setting<bool>("show_multiplier");
    s_hud_placement = mod.setting<std::string>("hud_placement");
    if (s_hud_placement != "icon" && s_hud_placement != "edges") s_hud_placement = "edges";
    s_log_changes = mod.setting<bool>("debug_log");
    s_overlay.enabled = mod.setting<std::string>("hud_renderer") != "native";
    s_overlay.centre = mod.setting<std::string>("overlay_layout") == "centre";
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac1") {
        throw openrac::Error("Bolt Multiplier supports Ratchet & Clank 1 only");
    }
    if (mod.version() == "pal") s_disc = &kPal;
    else if (mod.version() == "ntsc") s_disc = &kNtsc;
    else throw openrac::Error("Bolt Multiplier supports RAC1 PAL and NTSC-U only");

    s_mod = &mod;
    s_overlay_registered = mod.on_overlay(overlay_draw);
    if (!s_overlay_registered) mod.info("Bolt Multiplier: overlay unavailable; using native HUD");
    read_settings();
    if (mod.has_settings_set()) mod.on_settings([] {
        const auto previous_mode = s_mode;
        read_settings();
        if (previous_mode != s_mode) reset_for_save("activation changed");
        s_mod->hud_text_set({});
        invalidate_hud();
        update_hud(s_mod->loaded_level());
    });
    reset_for_save("mod loaded");
    s_last_level = -2;

    // The game calls NewGameInit both for a normal new game and *inside* the
    // transition to Challenge Mode. The later NewGamePlus call re-reads the
    // persistent cycle, which is incremented by the game itself.
    mod.hook<rac1::Save_NewGame>([](auto original) {
        original();
        reset_for_save("new game");
    });
    mod.hook<rac1::Save_NewGamePlus>([](auto original, int32_t slot) {
        original(slot);
        reset_for_save("Challenge Mode started");
    });
    mod.hook<rac1::Save_Restore>([](auto original, uint32_t save) {
        original(save);
        reset_for_save("save restored");
    });
    mod.hook<rac1::Save_RestoreData>([](auto original, uint32_t source, int32_t slot,
                                       uint32_t table) -> int32_t {
        const int32_t result = original(source, slot, table);
        if (result != 0) reset_for_save("save packet loaded");
        return result;
    });
    mod.hook<rac1::Level_LoadGameplay>([](auto original, int32_t full) -> uint32_t {
        const uint32_t result = original(full);
        // Do not reset the streak when flying to a new planet (or revisiting
        // one). New-game and save-restore hooks handle genuine run changes.
        handle_streak_event(rules::StreakEvent::PlanetLoaded, "level loaded");
        s_have_health = false;
        s_deaths_this_tick.clear();
        invalidate_hud();
        return result;
    });
    mod.hook<rac1::Hero_TakeDamage>([](auto original, int32_t amount) {
        const int32_t before = health();
        original(amount);
        if (amount > 0 && health() < before)
            handle_streak_event(rules::StreakEvent::Damage, "Ratchet took damage");
    });
    mod.hook<rac1::Moby_RecordDeath>([](auto original, uint32_t moby,
                                        int32_t flags, int32_t index) {
        // Capture before the game's original code may delete or reuse it.
        const int16_t moby_class = s_mod->memory().read<int16_t>(moby + kMobyClassOffset);
        original(moby, flags, index);
        if (!active(current_cycle()) || !rules::is_hostile_class(moby_class)) return;
        synchronize_respawn(s_mod->loaded_level());
        if (!s_deaths_this_tick.insert(moby).second) return;
        const int old_multiplier = s_streak.multiplier();
        s_streak.kill();
        const int new_multiplier = s_streak.multiplier();
        if (new_multiplier != old_multiplier) {
            log_change("x" + std::to_string(new_multiplier) + " ("
                       + std::to_string(s_streak.kills()) + " consecutive kills)");
        }
    });
    mod.hook<rac1::Moby_CollectBolt>([](auto original, uint32_t bolt) {
        const int32_t before = s_mod->bolts(0);
        original(bolt);
        if (!active(current_cycle())) return;
        synchronize_respawn(s_mod->loaded_level());
        const int32_t after = s_mod->bolts(0);
        const int32_t extra = rules::extra_bolts(after - before,
                                                 s_streak.multiplier(), after);
        if (extra > 0) s_mod->bolts(extra);
    });
    mod.on_frame(frame);
    mod.info("Bolt Multiplier v0.3.7 (native C++), mode=" + s_mode);
}

} // namespace

OPENRAC_MOD_CPP("bolt-multiplier", "0.3.7", load)
