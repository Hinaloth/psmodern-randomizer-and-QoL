// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer's logic (the randomizer branch), in two parts.
//
// Dungeon interiors are computed: a walk over the floor layouts from every
// entrance, once for each combination of the Dungeon Key and a way through
// magic doors. Stairs join a floor to the next, a pitfall drops to the floor
// below, plain doors and fake walls let the party through, locked doors need
// the key, magic doors need the Miracle Key or Noah's spell, and Myau's spell
// lets the party walk over a pitfall.
//
// Everything outside the dungeons is a short table of gates written from the
// game's own checks (see the plan, decision 6). Where a gate is not proven
// from the image it asks for more, never less: a stricter rule narrows the
// shuffle but cannot make a seed unwinnable.
#pragma once
#include "game/dungeon_tables.h"
#include "rando/requirement.h"
#include <bitset>
#include <vector>

namespace psmodern::rando {
// The gates follow the maintainer's logic sheet ("items - location - logic",
// 2026-12-02): what each town, dungeon and event needs from the start of a
// vanilla game. Where the sheet and the walkthroughs differ, the stricter
// rule is kept.
namespace gate {
using namespace item;
// The companions in the party, in order (a seed joins them in order whichever
// event or item brings them; see rando/session.h).
inline constexpr ItemSet myau{companion_1};
inline constexpr ItemSet odin{companion_2};
inline constexpr ItemSet noah{companion_3};
// Palma beyond the first towns: Gothic, Loar, Abion, Bortevo and their
// passages ("Roadpass, Lutz" in the sheet). The way there is the manhole in
// location 5, which opens only once $C506 is set (01:7938), and only Noah's
// recruitment in Maharu Cave sets it (01:5197), taking the Governor's Letter:
// the event, not Noah in the party (with Progressive Companions he can come
// from anywhere). The event needs the Road Pass, the Passport and the Letter.
// The Hovercraft reaches the same lands by water (maintainer's play-test,
// 2026-12-15), on its own: either way opens them (maintainer, 2026-12-21).
inline constexpr ItemSet manhole{road_pass,passport,letter};
inline constexpr ItemSet by_water{hovercraft};
// Palma's east, with `also` on either way.
inline Requirement palma_east(ItemSet also={}) {
    return Requirement::all(manhole|also)|Requirement::all(by_water|also);
}
// Dr. Luveno's ship: freed from his hideout (locked doors) on Palma's east,
// flown by Hapsby. It reaches the rest of Motavia (Uzo, Casba, Sopia) and
// Dezoris.
inline Requirement spaceship(ItemSet also={}) { return palma_east(ItemSet{dungeon_key,hapsby}|also); }
// Paseo and the near part of Motavia, by the commercial spaceport.
inline constexpr ItemSet motavia_near{road_pass,passport};
// Uzo, Casba, their caves (Casba Cave, Tajim's Cave) and Dezoris: by Luveno's
// ship, or by the spaceport to Paseo and the Hovercraft around Motavia's sea,
// Dezoris then being reached from Uzo (maintainer, 2026-12-21). Sopia also
// needs the Gas Shield, either way.
inline constexpr ItemSet by_sea{road_pass,passport,hovercraft};
inline Requirement motavia_far(ItemSet also={}) { return spaceship(also)|Requirement::all(by_sea|also); }
// A magic door: the Miracle Key, or Noah's spell.
inline Requirement magic() { return Requirement::all({miracle_key})|Requirement::all(noah); }
// Eppi, in the forest: found with the Compass, or reached by Land Rover
// (maintainer's play-test, 2026-12-04).
inline Requirement eppi() { return Requirement::all({compass})|Requirement::all({land_rover}); }
// What a dungeon entrance record (kind 0Ah) needs, by its area, the floor it
// leads to and the cell (one floor can hold two dungeons). Throws
// std::invalid_argument for an entrance the table does not know.
Requirement entrance(unsigned area, unsigned floor, unsigned cell);
// What a shop needs, by its stock list (the scene byte & 1Fh). Throws for an
// unknown shop.
Requirement shop(unsigned index);
}

// An entrance from an area's map (its record in the location table: the map
// position it is at, the floor and cell it leads to).
struct DungeonEntrance {
    std::uint8_t floor, cell; Requirement requirement;
    unsigned area=0; std::uint8_t from_x=0, from_y=0;
};

class DungeonReach {
public:
    DungeonReach(const game::DungeonTables& tables, std::vector<DungeonEntrance> entrances);
    // To stand next to this cell and face it (a chest, a fight, an event).
    Requirement object(std::uint8_t floor, std::uint8_t cell) const;
    // To use the exit (stairs or door with the exit bit) at this cell.
    Requirement exit(std::uint8_t floor, std::uint8_t cell) const;
    // The entrances (indices) from which this cell can be reached, with any
    // means: small dungeons share a floor, each in its own part.
    std::vector<std::size_t> reaching(std::uint8_t floor, std::uint8_t cell) const;
    const std::vector<DungeonEntrance>& entrances() const { return entrances_; }
private:
    static constexpr std::size_t nodes=61*256;
    // Bits: the Dungeon Key, a way through magic doors, Myau's spell against pitfalls.
    enum Ability : unsigned { none=0, key=1, magic_door=2, disarm=4 };
    static constexpr unsigned abilities=8;
    Requirement reached_next_to(std::uint8_t floor, std::uint8_t cell, unsigned needed) const;
    const game::DungeonTables& tables_;
    std::vector<DungeonEntrance> entrances_;
    std::vector<std::array<std::bitset<nodes>,abilities>> reached_;   // per entrance, per ability
};
}
