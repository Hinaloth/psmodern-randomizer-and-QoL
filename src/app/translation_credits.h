// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language.h"
#include "app/translation_script.h"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace psmodern::app {
// The translators of each imported script by their upstream roles
// (milestone 23, decision 9): the card after the SEGA ending and the
// launcher's translation information. Both are drawn in the configuration
// language of the script (language_mapping.h): English, or Portuguese for
// the Portuguese script.
enum class CreditSurface { card, launcher };
struct Credit {
    std::string_view names;
    std::string_view role;
};
// The script's credits in display order. The English scripts keep the
// milestone 21 lines: the launcher always lists both of their editors.
std::vector<Credit> script_credits(ScriptId script, CreditSurface surface, Language language);
// One line as the surface prints it: "Names  -  Role" on the card,
// "Names - role" in the launcher.
std::string credit_line(const Credit& credit, CreditSurface surface);
std::string_view credit_heading(CreditSurface surface, Language language);

// Layout of both surfaces, shared with the tests that check the fit.
namespace credits_layout {
// The card keeps the milestone 21 pitch of 17 rows for up to seven credit
// lines; an eighth tightens it to 15. A glyph's ink spans at most nine
// rows (accent to descender), so lines stay apart at either pitch.
inline constexpr int card_x=8,card_y=15,card_width=240,card_height=162,card_top=29;
constexpr int card_step(unsigned lines) { return lines<=7 ? 17 : 15; }
// The y of card row `row` (0 is the heading) for a card of `lines` credits.
constexpr int card_row(unsigned lines,unsigned row) { return card_top+card_step(lines)*int(row); }
// The launcher block keeps its six milestone 21 rows; more lines tighten
// the rows above the divider at y=102, down to the 10-row pitch of the
// in-play windows (one clear row between accents and descenders).
inline constexpr int launcher_left=14,launcher_right=242,launcher_divider=102;
inline constexpr unsigned launcher_lines=8,card_lines=8;
constexpr int launcher_top(unsigned lines) { return lines<=6 ? 27 : lines==7 ? 25 : 22; }
constexpr int launcher_step(unsigned lines) { return lines<=6 ? 12 : lines==7 ? 11 : 10; }
}

// The launcher's status line once a verified pack is installed.
std::string scripts_available(Language language,unsigned scripts);

void render_credits_card(std::span<std::uint32_t> pixels,ScriptId script,Language language);
// The launcher's translation screen: the credits of `script`, the four
// actions with `selected` highlighted, and the status line.
void render_translation_screen(std::span<std::uint32_t> pixels,Language language,ScriptId script,
                               unsigned selected,std::string_view status);
}
