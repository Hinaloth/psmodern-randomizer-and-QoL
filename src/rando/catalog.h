// SPDX-License-Identifier: GPL-3.0-or-later
// The places that give items, read from the player's identified image
// (the randomizer branch): dungeon chests and fixed-fight rewards from the object table,
// story gifts and the two buried items from the instructions that hand them
// out, and the shops' stock lists. Each location says what it gave in the
// original, which image bytes carry its item, and what the party needs before
// it can be reached (rando/logic.cpp). Nothing is stored in the repository:
// the image is read when the catalog is built, and every site is checked to
// still hold the expected instruction.
#pragma once
#include "rando/logic.h"
#include "rando/requirement.h"
#include <array>
#include <optional>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace psmodern::rando {
enum class LocationKind : std::uint8_t { item_chest, money_chest, fight_reward, gift, search, shop_slot,
                                        npc,      // a story byte set by talking to someone (delivered by the session)
                                        join };   // a companion's join event (delivered by the session)

struct Location {
    // Stable across builds and cartridges: 1000h + object record for chests and
    // fights, 2000h + n for gifts, 2100h + n for searches, 2200h + n for
    // people, 2300h + n for joins, 3000h + shop x 4 + slot for shop slots.
    // Anything outside the game (a tracker, a placement made elsewhere) can
    // name a location by its number.
    std::uint16_t id=0;
    LocationKind kind=LocationKind::item_chest;
    std::string name;
    ItemId original_item=0;          // zero for a money chest
    std::uint16_t original_money=0;  // a money chest's amount
    Requirement requirement;
    // Image offsets that receive the placed item (an `ld a,n` operand, a record
    // byte or a shop entry's item byte).
    std::vector<std::size_t> item_operands;
    std::size_t record=0;            // chests: image offset of the 7-byte object record
    std::size_t price=0;             // shop slots: image offset of the price word
    std::uint8_t floor=0, cell=0, shop=0, slot=0;
    bool fixed=false;                // a shop slot the shuffle never touches (FLASH, SECRETS)
    // A gift the story can skip for good (the Governor gives nothing once Noah
    // has joined, the Passport office sells nothing once Luveno's ship is the
    // party's): it only ever holds an item the ending does not need.
    bool missable=false;
    // Gifts and buried items: the return addresses of the `call 282E` that
    // asks, before the item is given, whether the party carries it already
    // (carried, the game gives nothing). Searches share one (00:28B7) and tell
    // themselves apart by `area`, the location number (C309) they ask for.
    std::vector<std::uint16_t> carry_checks;
    std::uint8_t area=0;
    // A gift or buried item that is done for good before that check: the
    // flute's search marks itself searched (its story byte, 00:288A), Laerma's
    // tree takes the torch used on it (00:2571; the Laconian Pot it asks for
    // stays). Carried, the item would be lost for good, so in a seed the game
    // gives it anyway (Session::give_anyway()).
    bool spent_first=false;
    // npc and join: the byte that records the event, and whether the event
    // has happened when it is zero (Eppi's elder clears his chest's flag)
    // rather than nonzero.
    std::uint16_t flag=0;
    bool flag_when_zero=false;
    // npc: the person also gives a hint.
    bool hint=false;
    // An item chest the original leaves empty (item 0; most are trapped).
    bool empty_chest=false;
    // In a dungeon: the entrances (DungeonReach indices) from which it can be
    // reached; small dungeons share floors, each in its own part.
    std::vector<std::size_t> entrances;
    // npc with a hint: the message number (01:575A) the person's telling
    // branch shows. That branch runs on every talk, so the host repeats the
    // hint whenever it plays.
    std::uint16_t hint_message=0;
    // npc whose event the original skips in a case the seed does not share
    // (Eppi's elder clears his chest's flag only when the bag has no Dungeon
    // Key, 01:4BAB): the message of the question that starts the talk
    // (01:4B9D), when the host decides the event itself.
    std::uint16_t question_message=0;
    // Where the location is, for hints and the spoiler log.
    std::string region_en, region_pt;
};

// What a seed's session keeps in the save, in the 39 bytes after the last
// done flag (00:C6D9-C6FF are never read or written by the game; a new game
// leaves them zero and the save copies them with the slot).
namespace save_tail {
inline constexpr std::uint16_t scratch_record=0xC6E0;   // 16 bytes the patched joins write instead of a record
inline constexpr std::uint16_t join_marker=0xC6F0;      // +0 Myau, +1 Odin, +2 Noah: the event has happened
inline constexpr std::uint16_t companions=0xC6F3;       // companions joined through the session (0-3)
inline constexpr std::uint16_t paid=0xC6F4;             // bit n: npc/join location n has delivered its content
inline constexpr std::uint16_t xp_paid=0xC6F8;          // 4 bytes, bit n: XP chest n has given its experience
}

// One companion's join in the original code: the instruction that points IY
// at the record and the store of the party size (both retargeted in a seed),
// and the gear the join gives.
struct JoinSite {
    std::size_t record_operand=0, party_operand=0;
    std::uint16_t record=0;
    std::uint8_t party_size=0;
    std::vector<std::pair<std::uint8_t,std::size_t>> gear;   // record field, image offset of the value
};

class Catalog {
public:
    // A 512 KiB identified image (US Rev-A or Brazilian). Throws
    // std::invalid_argument when a site does not hold the instruction or table
    // shape the randomizer expects.
    explicit Catalog(std::span<const std::uint8_t> image);
    const std::vector<Location>& locations() const { return locations_; }
    // What finishing the game needs (the ending).
    const Requirement& goal() const { return goal_; }
    // The price a shop asks for an item: its price in an original shop, or
    // twice its selling price, or a fixed price for an item that cannot be sold.
    std::uint16_t shop_price(ItemId id) const;
    // The 8-character name the image gives an item, for the spoiler log only.
    std::string item_name(ItemId id) const;
    // Every item named by a location requirement or by the goal.
    ItemSet progression() const { return progression_; }
    // Myau's, Odin's and Noah's joins, in that order.
    const std::vector<JoinSite>& joins() const { return joins_; }
    // Reads of the party size by join events, with the marker each should read
    // instead: image offset of the operand, marker address.
    const std::vector<std::pair<std::size_t,std::uint16_t>>& party_reads() const { return party_reads_; }
    // Image offset of the placeholder item's name, and the byte that ends a name.
    std::size_t token_name() const { return token_name_; }
    std::uint8_t name_end() const { return name_end_; }
    // Image offset of an item's 8-byte name entry.
    std::size_t item_name_entry(ItemId id) const { return item_names_+id*8u; }
    // The item's sale price word (bank 3, by item & 3Fh; zero cannot be
    // sold, 00:2CCF) and its property byte (01:7FAB; bit 2: cannot be dropped).
    static std::size_t sale_price_entry(ItemId id);
    static std::size_t property_entry(ItemId id);
    // In a seed, every item the logic counts is kept: unsellable and
    // undroppable, since its one copy may lie anywhere (maintainer, 2026-12-15).
    bool kept_in_seeds(ItemId id) const { return id>=item::first && id<=item::last && progression_.has(id); }
    // Scion's secret: the shop lists item 40h (SECRETS), whose name no one
    // else shows; the third purchase gives this gift location's item.
    std::optional<std::size_t> secret_gift() const { return secret_gift_; }
    const std::vector<DungeonEntrance>& entrances() const { return entrances_; }
    // An entrance's place (English), empty if it has none.
    std::string entrance_name(std::size_t entrance) const;
private:
    std::size_t item_names_=0;
    std::vector<DungeonEntrance> entrances_;
    std::optional<std::size_t> secret_gift_;
    std::vector<JoinSite> joins_;
    std::vector<std::pair<std::size_t,std::uint16_t>> party_reads_;
    std::size_t token_name_=0;
    std::uint8_t name_end_=0;
    std::vector<Location> locations_;
    Requirement goal_;
    ItemSet progression_;
    std::array<std::uint16_t,65> prices_{};
    std::array<std::string,65> names_;
};
}
