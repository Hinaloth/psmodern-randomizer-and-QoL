// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/language_mapping.h"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace psmodern::app::retro {
// PSModern's own in-play text (milestone 23, decision 8): the spell and item
// helps, the equipment and party prompts and the short labels the Enhanced
// interface shows during play, in each in-play language. Names, costs and
// dialogue come from the cartridge or the imported script instead.
enum class PlayText : std::uint8_t {
    transfer,escape,talk,inspect,spell_01,spell_02,spell_03,spell_04,
    spell_05,spell_06,spell_07,spell_08,spell_0a,spell_0b,spell_0c,spell_0d,
    spell_0e,spell_0f,item_04,item_09_0b_0d,item_1f,item_21,item_22,item_23,
    item_24,item_25,item_26,item_27,item_2b,item_2c,item_2d,item_2e,
    item_2f,item_30,item_31,item_32,item_33,item_34,item_35,item_36,
    item_37,item_38,item_39,item_3a,item_3b,item_3c,item_3d_3f,item_3e,
    item_40,item_weapon,item_armor,money_bag,meseta,hp,mp,attack,
    def,exp,next,level,slot_weapon,slot_armor,slot_shield,page_hint,
    equip_who,equip_cannot,equip_already,equipped_mark,who,choose_ally,
};
inline constexpr std::size_t play_text_count=70;
struct PlayTextEntry {
    PlayText id;
    // The key of the reviewed drafts (host-text.json in the milestone 23
    // evidence): the source file's area, then the string.
    std::string_view key;
    // One text per PlayLanguage, in its enumeration order.
    std::array<std::string_view,play_language_count> text;
};
// Every entry, in PlayText order.
std::span<const PlayTextEntry,play_text_count> play_text_entries();
std::string_view play_text(PlayText id,PlayLanguage language);
}
