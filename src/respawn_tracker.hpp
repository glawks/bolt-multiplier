// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace bolt_multiplier {
// Compare only settled gameplay snapshots. A transient loading screen does not
// erase the last known planet; a save restore/new game explicitly does.
enum class LoadChange { None, Initial, Travel, SameLevelReload };
class RespawnTracker {
public:
    void clear() { known_ = false; }
    LoadChange observe(int level, uint32_t loads, bool settled) {
        if (!settled || level < 0) return LoadChange::None;
        const auto result = !known_ ? LoadChange::Initial
            : level != level_ ? LoadChange::Travel
            : loads != loads_ ? LoadChange::SameLevelReload : LoadChange::None;
        known_ = true;
        level_ = level;
        loads_ = loads;
        return result;
    }
private:
    bool known_ = false;
    int level_ = -1;
    uint32_t loads_ = 0;
};
} // namespace bolt_multiplier
