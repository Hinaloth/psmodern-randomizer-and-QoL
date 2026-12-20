// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer's view of items (the randomizer branch). An item is the cartridge's
// one-byte number, 01h to 40h, the same numbers the inventory holds. The
// constants name the items the logic reasons about; tests check each one
// against the instruction that hands it out in the original, on both
// cartridges, so no name or text is taken from the ROM.
#pragma once
#include <array>
#include <bit>
#include <initializer_list>
#include <cstdint>

namespace psmodern::rando {
using ItemId=std::uint8_t;

namespace item {
inline constexpr ItemId first=0x01, last=0x40;
inline constexpr ItemId mirror_shield=0x1F;
inline constexpr ItemId land_rover=0x21, hovercraft=0x22, ice_digger=0x23;
inline constexpr ItemId cola=0x24, burger=0x25, flute=0x26, flash=0x27;
inline constexpr ItemId alsulin=0x2B, polymaterial=0x2C, dungeon_key=0x2D;
inline constexpr ItemId torch=0x2F, prism=0x30, nuts=0x31, hapsby=0x32;
inline constexpr ItemId road_pass=0x33, passport=0x34, compass=0x35, cake=0x36, letter=0x37;
inline constexpr ItemId laconian_pot=0x38, magic_lamp=0x39, amber_eye=0x3A, gas_shield=0x3B;
inline constexpr ItemId crystal=0x3C, miracle_key=0x3E, secrets=0x40;
inline constexpr ItemId laconian_sword=0x0E, laconian_axe=0x0F, frad_mantle=0x18, laconian_shield=0x20;
}

// Logic-only marks, never placed or written to the image.
namespace item {
// The party has had two Laconian Pots: Myau's trade takes the first, the
// Laerma tree needs another (the maintainer's logic sheet, 2026-12-02).
inline constexpr ItemId second_laconian_pot=0x41;
// One mark per companion in the party, in the order the game requires:
// Myau, Odin, Noah (the party size counts the records in order).
inline constexpr ItemId companion_1=0x42, companion_2=0x43, companion_3=0x44;
// An item number no location, shop or routine uses, renamed in a seed's image;
// it stands for a Progressive Companion found in a chest or fight.
inline constexpr ItemId companion_token=0x3F;
// XP as Item: the chest's placeholder (the unused M SYSTEM, renamed EXP); the
// session takes it out of the bag and gives the chest's experience.
inline constexpr ItemId xp_token=0x3D;
}

// A set of items, one bit each (item 01h is bit 0); logic marks follow 40h.
struct ItemSet {
    std::array<std::uint64_t,2> bits{};
    static constexpr bool valid(ItemId id) { return id>=item::first && id<=item::last; }
    static constexpr bool known(ItemId id) { return id>=item::first && id<=item::companion_3; }
    constexpr ItemSet()=default;
    constexpr ItemSet(std::initializer_list<ItemId> ids) { for(const auto id:ids) add(id); }
    constexpr bool has(ItemId id) const { return known(id) && (bits[(id-1)/64]>>((id-1)%64)&1)!=0; }
    constexpr void add(ItemId id) { if(known(id)) bits[(id-1)/64]|=std::uint64_t{1}<<((id-1)%64); }
    // Adds a collected item; a second Laconian Pot also sets its mark.
    constexpr void collect(ItemId id) { if(id==item::laconian_pot && has(id)) add(item::second_laconian_pot); add(id); }
    // Adds the next companion in order.
    constexpr void collect_companion() {
        add(has(item::companion_2) ? item::companion_3 : has(item::companion_1) ? item::companion_2 : item::companion_1);
    }
    constexpr int companions() const { return has(item::companion_3) ? 3 : has(item::companion_2) ? 2 : has(item::companion_1) ? 1 : 0; }
    constexpr bool contains(ItemSet o) const { return (bits[0]&o.bits[0])==o.bits[0] && (bits[1]&o.bits[1])==o.bits[1]; }
    constexpr ItemSet operator|(ItemSet o) const { ItemSet s; s.bits={bits[0]|o.bits[0],bits[1]|o.bits[1]}; return s; }
    constexpr bool empty() const { return bits[0]==0 && bits[1]==0; }
    constexpr int count() const { return std::popcount(bits[0])+std::popcount(bits[1]); }
    constexpr bool operator==(const ItemSet&) const = default;
    constexpr bool operator<(const ItemSet& o) const { return bits<o.bits; }
};
}
