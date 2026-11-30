// SPDX-License-Identifier: GPL-3.0-or-later
#include "overlay_layout.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << '\n'; return 1; } } while (false)
int main() {
    using namespace bolt_multiplier;
    auto p = overlay_layout(256, 100, 10, -5, 20, 30, 5);
    CHECK(p.x == 251 && p.y == 85 && p.height == 20);
    p = overlay_layout(488, 34, 250, -250, 15, 40, 5);
    CHECK(p.x == 467 && p.y == 5);
    p = overlay_layout(0, 448, -250, 250, 40, 100, 5);
    CHECK(p.x == 5 && p.y == 403);
    p = preset_layout(false, 470, 34, 20);
    CHECK(p.x == 480 && p.y == 39 && p.height == 10);
    p = preset_layout(true, 470, 34, 20);
    CHECK(p.x == 410 && p.y == 37 && p.height == 10);
    p = preset_layout(false, 470, 34, 40);
    CHECK(p.x == 467 && p.y == 39);
    CHECK(kOverlayGold == 0xffdf70u);
    CHECK(overlay_alpha(128, 50) == 64);
    CHECK(overlay_alpha(255, 100) == 255);
    CHECK(overlay_alpha(0, 100) == 0);
    CHECK(overlay_alpha(255, 0) == 0);
    CHECK(overlay_alpha(999, 999) == 255);
    CHECK(overlay_rgba(0xffdf70, 128) == 0xffdf7080u);
    CHECK(overlay_rgba(0x000000, 0) == 0);
    std::cout << "overlay: all checks passed\n";
}
