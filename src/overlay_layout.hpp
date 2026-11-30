// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
namespace bolt_multiplier {
struct OverlayLayout { float x, y, height; };
// Overlay coordinates are the SDK's 512 x 448 picture, not physical pixels.
inline OverlayLayout overlay_layout(float anchor_x, float anchor_y, float offset_x,
                                    float offset_y, float height, float width, float padding) {
    return {std::clamp(anchor_x + offset_x - width * .5f, padding,
                       std::max(padding, 512.f - width - padding)),
            std::clamp(anchor_y + offset_y - height * .5f, padding,
                       std::max(padding, 448.f - height - padding)), height};
}
// Calibrated on the user's widescreen Edges and Centre HUD screenshots.
constexpr float kOverlayHeight = 10.f;
constexpr uint32_t kOverlayGold = 0xffdf70u;
inline OverlayLayout preset_layout(bool centre, float icon_x, float icon_y, float width) {
    return overlay_layout(centre ? icon_x : 488.f, icon_y,
                          centre ? -50.f : 2.f, centre ? 8.f : 10.f,
                          kOverlayHeight, width, 5.f);
}
inline int overlay_alpha(int fade, int opacity) {
    return (std::clamp(fade, 0, 255) * std::clamp(opacity, 0, 100) + 50) / 100;
}
inline uint32_t overlay_rgba(uint32_t rgb, int alpha) {
    return ((rgb & 0xffffffu) << 8) | static_cast<uint32_t>(std::clamp(alpha, 0, 255));
}
}
