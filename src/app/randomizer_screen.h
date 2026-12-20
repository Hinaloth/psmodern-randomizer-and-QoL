// SPDX-License-Identifier: GPL-3.0-or-later
// The start screen's RANDOMIZER entry (the randomizer branch): choose a seed and the
// randomizer's settings before a seeded game starts. The seed can be typed
// (digits and Backspace on the keyboard), stepped with left and right, or
// drawn anew.
#pragma once
#include "app/localization.h"
#include "app/options_menu.h"
#include "rando/generator.h"
#include <cstdint>
#include <span>
#include <string>

namespace psmodern::app {
class RandomizerScreen {
public:
    enum Row : unsigned { seed, reroll, shops, money, companions, npc, cheap, empty, xp, start, folder, back, row_count };
    enum class Result { none, reroll, start, open_folder, back };
    // Shows the screen with these settings; show_folder adds the row that
    // opens the seeds' folder (desktop only).
    void open(const rando::Settings& initial, bool show_folder);
    bool visible() const { return visible_; }
    void close() { visible_=false; }
    unsigned selected() const { return selected_; }
    // One action per press: the screen waits for a neutral input between two.
    // Up and down move (wrapping, skipping rows that cannot be chosen); left
    // and right step the seed or switch a setting; accept acts on the row;
    // cancel goes back. START is refused while no seed is typed.
    Result update(const MenuInput& input);
    // Keyboard typing, accepted while the cursor is on the seed row.
    void digit(char d);
    void erase();
    void set_seed(std::uint64_t seed);
    // The settings the screen shows; the seed is 0 while none is typed.
    rando::Settings settings() const;
    bool has_seed() const { return !digits_.empty(); }
    const std::string& seed_text() const { return digits_; }
    // save_exists: the seed's folder already holds a save (START continues it).
    void render(std::span<std::uint32_t> pixels, Language language, bool save_exists) const;
    // A fresh seed from the system's random source: ten digits at most.
    static std::uint64_t random_seed();
private:
    void step_empty(bool forward);
    bool selectable(unsigned row) const { return row!=folder || show_folder_; }
    bool visible_=false, armed_=false, show_folder_=true, missing_seed_=false;
    unsigned selected_=start;
    std::string digits_;
    rando::ShopMode shops_=rando::ShopMode::stock;
    bool money_=false, companions_=false, npc_=false, cheap_=false;
    rando::EmptyChests empty_=rando::EmptyChests::vanilla;
    unsigned xp_=0;                         // XP as Item: off, on, max
};
}
