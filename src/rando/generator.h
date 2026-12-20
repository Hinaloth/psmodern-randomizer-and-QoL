// SPDX-License-Identifier: GPL-3.0-or-later
// Seeds (the randomizer branch): from a number and the settings, where each item goes.
// The same seed and settings give the same placement on every platform: the
// generator uses its own 64-bit random numbers and no library distribution.
#pragma once
#include "rando/catalog.h"
#include <optional>
#include <string>

namespace psmodern::rando {
enum class ShopMode : std::uint8_t { off, stock };
// The chests the original leaves empty (most of them trapped): left as they
// are, shuffled with the other chests' contents, or filled with extra items.
enum class EmptyChests : std::uint8_t { vanilla, shuffled, filled };

struct Settings {
    std::uint64_t seed=0;
    ShopMode shops=ShopMode::stock;
    bool money_chests=false;
    // The three companions become Progressive Companion items in the pool and
    // their join events hold seed items.
    bool companions=false;
    // Talking to Suelo and the hint people (story bytes) are checks.
    bool npc_checks=false;
    // An item the logic needs (Catalog::progression), placed in a shop,
    // costs 1 meseta, so no key item waits on gathering money.
    bool cheap_key_items=false;
    EmptyChests empty_chests=EmptyChests::vanilla;
    // XP as Item: experience bundles (one of 10,000; two of 5,000; three of
    // 1,000; five of 500; eight of 50) take the place of everyday filler in
    // chests. The session gives each when its chest has been opened.
    bool xp_items=false;
    // XP as Item set to Max (with xp_items): four more bundles of 10,000, for
    // 65,900 in all, past the experience ceiling (65,535) and level 30.
    bool xp_max=false;
    bool operator==(const Settings&) const = default;
    // "<seed>-<shops>-<money>", e.g. "12345-stock-0", followed by
    // "-<companions>-<npc checks>" when either is on, "-<cheap key items>"
    // after those when it is on, and "-shuffled" or "-filled" for the empty
    // chests (with every field before it), then "-xp" for XP as Item, or
    // "-xpmax" set to Max (the
    // empty chests' field is written then, "vanilla" included): what a save
    // folder is named by.
    std::string text() const;
    static std::optional<Settings> parse(const std::string& text);
private:
    static std::optional<Settings> parse_fields(const std::vector<std::string>& parts);
public:
};

// One location's content in a seed.
struct Content {
    ItemId item=0;
    std::uint16_t money=0;
    bool companion=false;       // a Progressive Companion: the next companion joins
    std::uint16_t xp=0;         // XP as Item: experience for the party (chests only)
    bool operator==(const Content&) const = default;
};

// A hint person's message: where one important item went.
struct Hint {
    std::size_t person=0, target=0;   // indexes into Catalog::locations()
    bool operator==(const Hint&) const = default;
};

struct Placement {
    Settings settings;
    // Parallel to Catalog::locations(); a location left out of the shuffle
    // keeps its original content.
    std::vector<Content> contents;
    std::vector<bool> shuffled;
    std::vector<Hint> hints;
    // A seed retargets the companions' joins (see Catalog::joins); the
    // original placement leaves the image as it is.
    bool seeded=true;
    bool operator==(const Placement&) const = default;
};
// What a location gave in the original game.
Content original_content(const Location& location);
// Paseo's side of Motavia: Paseo, its shops and the passageway to its palace,
// and Maharu Cave, which the commercial spaceport reaches. Taking Luveno's
// ship before the Land Rover leaves them out of reach until the Land Rover,
// so the Land Rover is never placed there (maintainer, 2026-12-14).
bool paseo_side(const Location& location);
// The text of a hint, in English or Portuguese.
std::string hint_text(const Catalog& catalog, const Placement& placement, const Hint& hint, bool portuguese);

// Throws std::runtime_error if no beatable placement is found (it is not
// expected with the shipped logic).
Placement generate(const Catalog& catalog, const Settings& settings);
// The placement every location had in the original game.
Placement original_placement(const Catalog& catalog);
// True when the placement lets the party collect what the ending needs,
// starting with nothing and only using locations it can reach.
bool beatable(const Catalog& catalog, const Placement& placement);
// Plain text: the settings, then each shuffled location and what it gives, in
// the order the logic first reaches them (spheres).
std::string spoiler(const Catalog& catalog, const Placement& placement);

// A seed's placement as text, kept in its save folder from its first start,
// so later builds with different logic never move items under a save.
// Locations are named by their stable numbers (Location::id).
std::string write_placement(const Catalog& catalog, const Placement& placement);
// The placement back, or nothing when the text is not one, or does not name
// exactly this catalog's locations.
std::optional<Placement> read_placement(const Catalog& catalog, const std::string& text);
}
