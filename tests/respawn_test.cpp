// SPDX-License-Identifier: GPL-3.0-or-later
#include "respawn_tracker.hpp"
#include "rules.hpp"
#include <iostream>
#include <cstdlib>
#define CHECK(e) do { if (!(e)) { std::cerr << "Failed at line " << __LINE__ << '\n'; std::abort(); } } while (false)
int main() {
    using namespace bolt_multiplier;
    RespawnTracker t;
    Streak streak;
    auto sample = [&](int level, uint32_t loads, bool settled = true) {
        auto change = t.observe(level, loads, settled);
        if (change == LoadChange::SameLevelReload) streak.reset();
        return change;
    };
    CHECK(sample(1, 7) == LoadChange::Initial);
    streak.kill(); streak.kill();
    CHECK(sample(1, 7) == LoadChange::None && streak.multiplier() == 3);
    CHECK(sample(1, 8, false) == LoadChange::None); // loading, not yet settled
    CHECK(sample(-1, 8, false) == LoadChange::None);
    CHECK(sample(2, 8) == LoadChange::Travel && streak.multiplier() == 3);
    CHECK(sample(2, 9) == LoadChange::SameLevelReload && streak.multiplier() == 1);
    streak.kill();
    CHECK(sample(2, 9) == LoadChange::None && streak.multiplier() == 2);
    CHECK(sample(-1, 10, false) == LoadChange::None);
    CHECK(sample(2, 10) == LoadChange::SameLevelReload && streak.multiplier() == 1);
    streak.kill();
    CHECK(sample(1, 11) == LoadChange::Travel && streak.multiplier() == 2); // revisit
    t.clear(); streak.reset(); // save load
    CHECK(sample(1, 12) == LoadChange::Initial);
    streak.kill();
    CHECK(sample(1, 12) == LoadChange::None && streak.multiplier() == 2);
    CHECK(sample(1, 0) == LoadChange::SameLevelReload); // counter wrap/reset
    std::cout << "respawn: all checks passed\n";
}
