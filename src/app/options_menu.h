// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/host.h"
#include "game/options.h"
#include "app/language_mapping.h"
#include "app/sound_preference.h"
#include "app/widescreen_mode.h"
#include "app/interface_mode.h"
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace psmodern::app {
struct MenuInput {
    bool up=false,down=false,left=false,right=false,accept=false,cancel=false,toggle=false;
    bool map=false;   // M on the keyboard, X on a controller (the automap)
    bool focused=true;
    bool any() const { return up||down||left||right||accept||cancel||toggle||map; }
};
class RomFont {
public:
    explicit RomFont(std::span<const std::uint8_t> rom);
    bool supports(char character) const;
    void text(std::span<std::uint32_t> pixels,int x,int y,std::string_view text,std::uint32_t color) const;
    void window(std::span<std::uint32_t> pixels,int x,int y,int width,int height,int cursor_y) const;
    // Arbitrary tightly packed rows for host surfaces such as touch textures.
    void text(std::span<std::uint32_t> pixels,int stride,int x,int y,std::string_view text,std::uint32_t color) const;
    void window(std::span<std::uint32_t> pixels,int stride,int x,int y,int width,int height,int cursor_y,std::uint32_t border,int visible_rows=24) const;
    const auto& window_tiles() const { return window_tiles_; }
    const auto& glyphs() const { return glyphs_; }
private:
    std::array<std::array<std::uint8_t,8>,96> glyphs_{};
    std::array<std::array<std::uint8_t,8>,12> window_tiles_{};
};
// The PSModern window set (milestone 12): the cartridge's own border, cursor
// and font placed on the Master System's 32x24 grid of 8x8 tiles, as the
// game's windows are. Options, Controls and the start screen share it.
namespace menu_style {
inline constexpr std::uint32_t black=0xff000000, white=0xffffffff, grey=0xffaaaaaa, dim=0xff555555, yellow=0xffffff00;
inline constexpr int tile=8, columns=32, rows=24;
// A window in tiles; the border takes its outer ring of tiles.
struct TileWindow {
    int column=0,row=0,width=0,height=0;
    bool contains(int x,int y) const {
        return x>=column*tile && x<(column+width)*tile && y>=row*tile && y<(row+height)*tile;
    }
    bool operator==(const TileWindow&) const=default;
};
// Black window with the cartridge border; the cursor tile replaces the left
// border on cursor_row (a tile row) when it is inside the window.
void window(std::span<std::uint32_t> pixels,const RomFont& font,const TileWindow& window,int cursor_row=-1,int visible_rows=24);
void text(std::span<std::uint32_t> pixels,const RomFont& font,int column,int row,std::string_view text,std::uint32_t color);
}
// Options layout, in tiles (milestone 12): the list at the left, the values
// of the selected row in a window beside it that overlaps the list's right
// border, and the explanation window at the bottom; the scene shows at the
// right and between them. The cartridge's letters fill their whole tile, so
// lines are two tile rows apart, as in the game's own windows. Milestone 17's
// seventh row moved the list up to the screen's top tile row (approved
// mockups, 2026-11-22), as the explanation already reached its bottom one.
//
// Pages (maintainer decision, 2026-12-06): the first page holds QUALITY OF
// LIFE and GRAPHICS, which open pages of their own, then CONTROLS, LANGUAGE
// and SOUND. Every row keeps its number below whichever page shows it; a page
// fits the seven lines, so nothing scrolls.
namespace options_layout {
inline constexpr unsigned rows=14, visible_rows=7, door_keys_row=4, cursor_row=5, hover_row=6, interface_row=7, controls_row=8, language_row=9, sound_row=10, crt_row=11,
    quality_row=12, graphics_row=13, explanation_lines=3;
enum class Page { main, quality, graphics };
inline constexpr std::array<unsigned,5> main_rows{quality_row,graphics_row,controls_row,language_row,sound_row};
inline constexpr std::array<unsigned,7> quality_rows{0,1,2,door_keys_row,cursor_row,hover_row,interface_row};
inline constexpr std::array<unsigned,2> graphics_rows{3,crt_row};
constexpr std::span<const unsigned> page_rows(Page page) {
    return page==Page::quality ? std::span<const unsigned>(quality_rows) : page==Page::graphics ? std::span<const unsigned>(graphics_rows) : std::span<const unsigned>(main_rows);
}
inline constexpr int line_step=2;
inline constexpr menu_style::TileWindow list{1,0,20,15};
inline constexpr menu_style::TileWindow explanation{1,15,30,9};
inline constexpr int values_column=20, values_width=11, state_row=22;
// The values window shows at most this many choices; a longer list (the
// Language row's eleven) scrolls to keep the current one in view (milestone
// 23, mockup P1).
inline constexpr unsigned values_visible=7;
// The tile row of a list row's line.
constexpr int line_row(unsigned row) { return list.row+1+line_step*int(row); }
// The longest line an explanation may have: the explanation window's inner width minus a blank column.
inline constexpr std::size_t line_limit=28;
}
// none: nothing to do. apply: save the draft and close. close: close without
// saving (the automap screen). controls: open the Controls screen over Options.
// language: the Language row changed language_draft(); the owner saves it at
// once and calls language_saved() or language_failed(). sound: the same for
// the Sound row's sound_draft(), with sound_saved() or sound_failed().
enum class MenuAction { none,apply,close,controls,language,sound,crt };
// Whether FM can be chosen: the Japanese ROM registered and its engine
// running, no Japanese ROM, or an engine stopped until power cycle.
enum class SoundAvailability { available,no_rom,failed };
class OptionsMenu {
public:
    // Opens on the first page. Up/down moves within the page; left/right
    // changes the selection; button 1 on QUALITY OF LIFE or GRAPHICS opens
    // that page, and button 1 or 2 there comes back to the first one.
    void open(game::Options options,bool pending,bool automap=false,WidescreenMode widescreen=WidescreenMode::off,
              InterfaceMode interface_preference=InterfaceMode::original,bool revealed_map=false,bool door_keys=false,
              bool remember_cursor=false,bool hover_button=false);
    // The global language preference, which cartridge choices have a ROM
    // (native, English, Portuguese) and which scripts are installed; the row
    // offers the cartridge choices and those scripts. Defaults: native, all
    // cartridge choices available, no scripts.
    void set_language(LanguagePreference preference,std::array<bool,3> available,ScriptSet scripts={});
    // The installation's sound preference and whether FM can be chosen.
    // Without FM the row shows PSG and keeps the saved preference untouched.
    // Default: PSG, no Japanese ROM.
    void set_sound(SoundPreference preference,SoundAvailability availability);
    // The game keeps running under Options, so FM can stop while it is open:
    // the owner refreshes availability before each input and render. The
    // saved preference and any save failure shown stay as they are.
    void sound_available(SoundAvailability availability);
    bool visible() const { return visible_; }
    void close() { visible_=false; }
    // Back from Controls: draft and row kept; waits for a neutral snapshot as on opening.
    void resume() { armed_=false; previous_={}; }
    const game::Options& draft() const { return draft_; }
    bool automap_draft() const { return automap_; }
    // The automap's third value, REVEALED (automap on, each floor whole).
    bool revealed_draft() const { return automap_ && revealed_; }
    // Door keys: a button opens a locked or magic door when the bag holds its key.
    bool door_keys_draft() const { return door_keys_; }
    // Remember cursor: menus reopen where their cursor was left. Hover button:
    // on the world map a button boards or leaves the Hovercraft.
    bool remember_cursor_draft() const { return remember_cursor_; }
    bool hover_button_draft() const { return hover_button_; }
    WidescreenMode widescreen_draft() const { return widescreen_; }
    LanguagePreference language_draft() const { return language_; }
    InterfaceMode interface_draft() const { return interface_; }
    // The selected row's number (options_layout), on whichever page.
    unsigned selected() const { return options_layout::page_rows(page_)[position_]; }
    options_layout::Page page() const { return page_; }
    // The selected row's line on its page.
    unsigned position() const { return position_; }
    unsigned first_visible() const { return 0; }        // every page fits
    std::string inline_value(unsigned row,Language language) const;
    MenuAction update(const MenuInput& input,double now);
    void render(std::span<std::uint32_t> pixels,const RomFont& font,Language language=Language::english,
                int opening_rows=48) const;
    void failed() { failed_=true; }
    // The owner saved language_draft(), or could not: the previous
    // preference comes back and the state line shows the failure.
    void language_saved() { language_failed_=false; }
    void language_failed(LanguagePreference previous) { language_=previous; language_failed_=true; }
    bool crt_draft() const { return crt_; }
    void set_crt(bool on) { crt_=on; crt_failed_=false; }
    void crt_failed(bool previous) { crt_=previous; crt_failed_=true; }
    SoundPreference sound_draft() const { return sound_; }
    void sound_saved() { sound_failed_=false; }
    void sound_failed(SoundPreference previous) { sound_=previous; sound_failed_=true; }
    // What render draws, for tests and the session checks.
    static std::string_view label(unsigned row,Language language);
    // A row's choices in order, and the index of the current one; empty for Controls.
    std::vector<std::string> choices(unsigned row,Language language) const;
    std::size_t current(unsigned row) const;
    // The first choice the values window shows (it shows values_visible).
    std::size_t first_choice(unsigned row,Language language=Language::english) const;
    bool available(unsigned row,std::size_t choice) const;
    std::optional<menu_style::TileWindow> values_window(Language language) const;
    static std::array<std::string_view,options_layout::explanation_lines> explanation(unsigned row,Language language);
    // The third explanation line of Language and Sound, which names what a
    // choice lacks when one cannot be chosen.
    std::array<std::string,options_layout::explanation_lines> explanation_text(Language language) const;
    // The state line: a failure, else how the selected row saves.
    std::string_view state(Language language) const;
    // Grey when it only says how saving works; white for a failure or a pending change.
    bool state_quiet() const;
    // Inside one of the windows drawn now: render leaves every other pixel alone.
    bool drawn(int x,int y,Language language=Language::english) const;
private:
    game::Options draft_;
    MenuInput previous_;
    options_layout::Page page_=options_layout::Page::main;
    unsigned position_=0;
    LanguagePreference language_=LanguagePreference::native;
    OfferedChoices language_offered_{ScriptSet{}};
    // Indexed by the row's choice, as language_offered_.
    std::array<bool,language_choice_count> language_available_{true,true,true};
    std::size_t language_index() const { return *language_offered_.index(language_); }
    SoundPreference sound_=SoundPreference::psg;
    SoundAvailability sound_availability_=SoundAvailability::no_rom;
    bool visible_=false,armed_=false,pending_=false,failed_=false,language_failed_=false,sound_failed_=false,automap_=false,revealed_=false,door_keys_=false,remember_cursor_=false,hover_button_=false;
    bool crt_=false,crt_failed_=false;
    InterfaceMode interface_=InterfaceMode::original;
    WidescreenMode widescreen_=WidescreenMode::off;
    // The row saves when changed rather than when Options closes.
    bool saves_at_once() const { const auto s=selected(); return s==options_layout::language_row || s==options_layout::sound_row || s==options_layout::crt_row; }
    double next_repeat_=0;
};
// Menu buttons are consumed until every gameplay button is released.
class InputRelease {
public:
    void consume() { waiting_=true; }
    FrameInput filter(FrameInput input,bool host_button_held=false,bool keyboard_focused=true);
private:
    bool waiting_=false;
};
}
