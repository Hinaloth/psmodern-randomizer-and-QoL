// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/dungeon.h"
#include "hw/memory.h"
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace psmodern::app {
// Adapted from neohyuga's save times. Identity includes the slot because
// two slots can hold the same game block and have different save times.
struct SaveTime {
    std::string digest;
    std::int64_t seconds=0;
    bool operator==(const SaveTime&) const = default;
};
using SaveTimes=std::array<SaveTime,game::dungeon::save_slots>;
inline constexpr std::size_t save_times_max_bytes=1024;
SaveTimes parse_save_times(std::string_view text);
std::string write_save_times(const SaveTimes& times);
std::string saved_block_digest(const Memory::CartridgeRam& image,unsigned slot);
std::string format_save_time(std::int64_t seconds);
}
