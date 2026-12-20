// SPDX-License-Identifier: GPL-3.0-or-later
// A seed while it is played (the randomizer branch): hands out what the image patch
// cannot, at the moments the host already proves safe (the free-exploration
// wait that Options uses).
//
// - Talking to a person with NPC checks on, and every companion's join event,
//   set a byte the catalog names. The first time it is set, the session gives
//   that location's content: an item into the bag (it waits while the bag is
//   full), money, or the next companion.
// - A hint person tells their hint every time their telling message plays
//   (the host reports it, heard()); it stays up until the player presses a
//   button.
// - A Progressive Companion found in a chest or fight arrives as the
//   placeholder item; the session takes it out of the bag and the next
//   companion joins.
// - Companions always join in order, Myau, Odin, Noah, through the game's own
//   join routine (00:16F1), which the host calls; the session writes the
//   companion's gear and the party size first, as the original joins do.
// - XP as Item: a chest holding experience gives the EXP placeholder; the
//   session takes it out of the bag and, for each such chest whose done flag
//   is set and that has not paid, gives its experience: to every member in
//   the party, and to each companion who has not joined yet (banked in the
//   record's experience bytes, its level left at 0, so the companion is not
//   taken as joined). A member whose experience reaches the next levels'
//   thresholds (the cartridge's table, bank 3) gets those levels at once, and
//   the host calls the game's refresh (00:17BA) for the new stats; a
//   companion's banked experience is counted once its join has set level 1.
// - A shop will not sell an item the party already carries when the game
//   never lets it go (the "cannot give up" mark, bit 2 of 01:7FAB): a second
//   copy would hold a bag slot for good. The host turns the purchase into
//   leaving the list and shows the session's notice. A second Laconian Pot is
//   still sold (Myau's trade takes one, the Laerma tree needs another).
// - An item an event gives goes into the bag with the chest's pickup sound,
//   and a note says what arrived ("Received <item>"). The game's text is
//   never changed and no window of the game is opened for it: what a person
//   says still names the original item, the note names the real one. A story
//   gift or a dungeon seller the game itself pays out (00:279F called from
//   anywhere but a chest, a buried item or a shop list) gets the same note
//   from the host (received()).
//
// What has been given is kept in the save's unused tail (save_tail), so it
// follows the slot through saving, loading and new games.
#pragma once
#include "rando/generator.h"
#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace psmodern::rando {
class Ram {
public:
    virtual ~Ram()=default;
    virtual std::uint8_t peek(std::uint16_t address) const=0;
    virtual void poke(std::uint16_t address, std::uint8_t value)=0;
};

namespace party {
inline constexpr std::uint16_t inventory=0xC4C0, inventory_count=0xC4E2, money=0xC4E0, size=0xC4F0;
inline constexpr unsigned inventory_slots=24;
// A member record's level (offset 5): never zero once the member has joined.
inline constexpr std::uint16_t level=5;
inline constexpr std::uint16_t leader=0xC400, experience=3;      // Alis's record; a record's experience (2 bytes)
inline constexpr std::uint16_t refresh=0x17BA;                   // every active record's stats for its level
inline constexpr std::uint16_t join_routine=0x16F1;
inline constexpr std::uint16_t current_item=0xC2C4, sound_request=0xC900;
// The chest's item steps at 00:293F: ld hl,message; call 31CF; call 279F;
// ld a,sound; ld (C900),a; then 00:3464 closes the window.
// 00:2BE6 handles the shop list's answer: C holds the pad (button 1 leaves
// the list), HL the chosen row (item, price).
inline constexpr std::uint16_t shop_choice=0x2BE6;
inline constexpr std::uint8_t leave_list=0x10;                       // button 1, bit 4 of C
inline constexpr std::uint16_t chest_found=0x293F;
inline constexpr std::uint16_t show_message=0x31CF, add_item=0x279F, close_dialogue=0x3464;
// 00:282E: Z when one of the bag's 24 bytes is A (the party carries it).
inline constexpr std::uint16_t carry_check=0x282E;
// The location number a search asks for (00:2870).
inline constexpr std::uint16_t area=0xC309;
// Whether one of the bag's bytes is `item`, as 00:282E asks.
bool carries(const Ram& ram, ItemId item);
}

// A routine of the game the host calls at the exploration wait, after
// writing pokes, with HL and IY set.
struct HostCall {
    std::uint16_t routine=0;
    std::uint16_t hl=0, iy=0;
    std::vector<std::pair<std::uint16_t,std::uint8_t>> pokes;
};

class Session {
public:
    // image: the player's image the catalog was read from (for the joins'
    // gear). names: the item names of the English and Portuguese cartridges
    // when present (empty entries fall back to the catalog's).
    Session(Catalog catalog, const Placement& placement, std::span<const std::uint8_t> image,
            const std::array<std::string,65>* portuguese_names=nullptr);
    struct Result {
        // Routines to call one after another (a join, or a chest's steps).
        std::vector<HostCall> calls;
        std::vector<std::string> notices;
        std::vector<std::string> hints;        // shown until a button press
    };
    // The host saw message `message` start through 01:575A. True when it is a
    // hint person's telling (the hint then comes at the next service).
    bool heard(std::uint16_t message);
    // The same report, with the RAM: for a person whose event the host decides
    // (question_message), the question keeps the event's byte, and the
    // telling that follows a yes sets it the first time (the content is then
    // given at the next service) and puts the kept value back on any later
    // talk, so the event never happens twice (Eppi's elder: his chest would
    // appear again once opened).
    bool heard(std::uint16_t message, Ram& ram);
    // How many messages the host has reported (for tests).
    std::uint64_t messages_heard() const { return messages_heard_; }
    // The note for an item the game itself is adding (a story gift, a
    // dungeon seller): none for the companion placeholder (its join has its
    // own note) or when the bag is full (the game adds nothing then).
    std::optional<std::string> received(const Ram& ram, ItemId item, bool portuguese) const;
    // At a free-exploration boundary. frame: a running frame count, used only
    // to space out the full-bag notice.
    Result service(Ram& ram, bool portuguese, std::uint64_t frame);
    // A shop sale about to happen: the notice to show instead, when the party
    // already carries `item` and the game never lets it go.
    std::optional<std::string> refused_purchase(const Ram& ram, ItemId item, bool portuguese) const;
    // The carry check (00:282E) a gift or buried item asks before it gives,
    // returning to `back`, with `item` the placed item: true when the game
    // should hear "not carried" and give the item anyway. In a seed, at a spot
    // already done for good (Location::spent_first: the flute's spot searched,
    // the tree's torch taken) and when the party carries the item; nothing
    // repeats, the spot being done.
    bool give_anyway(const Ram& ram, std::uint16_t back, ItemId item) const;
    const Settings& settings() const { return placement_.settings; }
    std::string companion_name(unsigned index, bool portuguese) const;
    // The companions' names as the game shows them now (the cartridge's, or
    // the retranslation's); the host sets them before each service.
    void set_companion_names(std::array<std::string,3> names) { companion_names_=std::move(names); }
    void set_leader_name(std::string name) { leader_name_=std::move(name); }
private:
    std::string name(ItemId id, bool portuguese) const;
    bool join_next(Ram& ram, bool portuguese, Result& result);
    // The chest's pickup sound, read from the chest's code in the running
    // cartridge (00:293F: ld hl,msg; call 31CF; call 279F; ld a,sound), when
    // that code is the chest's.
    std::optional<std::uint8_t> found_sound(const Ram& ram) const;
    Catalog catalog_;
    Placement placement_;
    std::vector<std::vector<std::pair<std::uint8_t,std::uint8_t>>> gear_;   // per join: field, value
    std::array<std::string,65> names_pt_{};
    ItemSet kept_;                             // items the game never lets go (01:7FAB bit 2)
    std::vector<std::size_t> delivered_;       // npc and join locations, bit n of save_tail::paid
    std::vector<std::size_t> told_;            // hint people heard, hints not yet handed out
    std::uint64_t messages_heard_=0;
    std::optional<std::pair<std::size_t,std::uint8_t>> asked_;   // the person asked and the event's byte then
    unsigned owed_joins_=0;
    std::string leader_name_="Alis";
    // XP as Item: the chests (location, done flag, experience) in placement
    // order, and each record's level table in bank 3 (from 00:17BF).
    struct XpChest { std::size_t location; std::uint16_t flag; std::uint16_t xp; };
    std::vector<XpChest> xp_chests_;
    // thresholds_[k][l]: the experience record k needs for level l (0: none read).
    std::array<std::array<std::uint16_t,31>,4> thresholds_{};
    bool give_experience(Ram& ram, bool portuguese, Result& result) const;
    std::array<std::string,3> companion_names_{"Myau","Odin","Noah"};                    // companions to join again after mending a gap
    std::uint64_t full_notice_frame_=0;
    bool full_notice_shown_=false;
};
}
