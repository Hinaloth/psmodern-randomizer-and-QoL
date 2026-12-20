// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace psmodern::app {
// Existing boolean callers always mean the original button action.
struct AutomapMode {
    enum Value { off, button, side };
    Value value;
    constexpr AutomapMode(bool enabled=false):value(enabled ? button : off) {}
    constexpr AutomapMode(Value mode):value(mode) {}
    constexpr explicit operator bool() const { return value!=off; }
    bool operator==(const AutomapMode&) const = default;
};
}
