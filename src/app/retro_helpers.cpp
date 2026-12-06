// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/retro_helpers.h"
#include <iterator>
#include <optional>

namespace psmodern::app::retro {
namespace {
using T=PlayText;
// The first slot in the spell lists is empty. The healing spells at
// 00:1E27 and 00:1E2B have different amounts from the food at 00:2333.
constexpr std::optional<PlayText> spells[]{
    {},
    T::spell_01,T::spell_02,T::spell_03,T::spell_04,T::spell_05,T::spell_06,T::spell_07,T::spell_08,
    T::escape,
    T::spell_0a,T::spell_0b,T::spell_0c,T::spell_0d,T::spell_0e,T::spell_0f,
    T::talk,T::talk,T::transfer
};

std::optional<PlayText> item(std::uint8_t id) {
    // Equipment usually helps by being worn. Some weapons and shields
    // have another effect, and can be highlighted in both shop and bag.
    switch (id) {
    case 0x04: return T::item_04;
    case 0x09: case 0x0b: case 0x0d: return T::item_09_0b_0d;
    case 0x1f: return T::item_1f;
    case 0x21: return T::item_21;
    case 0x22: return T::item_22;
    case 0x23: return T::item_23;
    case 0x24: return T::item_24;
    case 0x25: return T::item_25;
    case 0x26: return T::item_26;
    case 0x27: return T::item_27;
    case 0x28: return T::escape;
    case 0x29: return T::transfer;
    case 0x2a: return T::talk;
    case 0x2b: return T::item_2b;
    case 0x2c: return T::item_2c;
    case 0x2d: return T::item_2d;
    case 0x2e: return T::item_2e;
    case 0x2f: return T::item_2f;
    case 0x30: return T::item_30;
    case 0x31: return T::item_31;
    case 0x32: return T::item_32;
    case 0x33: return T::item_33;
    case 0x34: return T::item_34;
    case 0x35: return T::item_35;
    case 0x36: return T::item_36;
    case 0x37: return T::item_37;
    case 0x38: return T::item_38;
    case 0x39: return T::item_39;
    case 0x3a: return T::item_3a;
    case 0x3b: return T::item_3b;
    case 0x3c: return T::item_3c;
    case 0x3d: case 0x3f: return T::item_3d_3f;
    case 0x3e: return T::item_3e;
    case 0x40: return T::item_40;
    default:
        if (id >= 1 && id <= 0x0f) return T::item_weapon;
        if (id >= 0x10 && id <= 0x20) return T::item_armor;
        return {};
    }
}
std::string_view in(std::optional<PlayText> text, PlayLanguage language) {
    return text ? play_text(*text, language) : std::string_view{};
}
} // namespace

std::string_view spell_help(std::uint8_t id, PlayLanguage language, SpellScene scene) {
    if (id >= std::size(spells)) return {};
    if ((id == 0x10 || id == 0x11) && scene == SpellScene::field) return play_text(T::inspect, language);
    return in(spells[id], language);
}
std::string_view item_help(std::uint8_t id, PlayLanguage language) { return in(item(id), language); }
}
