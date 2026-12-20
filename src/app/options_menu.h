// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/automap_mode.h"
#include "app/host.h"
#include "game/options.h"
#include "app/language_mapping.h"
#include "app/sound_preference.h"
#include "app/widescreen_mode.h"
#include "app/interface_mode.h"
#include <array>
#include <optional>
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
// The same focused edge and repeat rules drive both Settings windows.
class SettingsNavigation {
public:
    MenuInput poll(const MenuInput& input,double now);
    void reset();
private:
    MenuInput previous_;
    double repeat_=0;
    bool armed_=false;
};

// Stepped violet windows and proportional bitmap lettering on the host canvas.
namespace settings_style {
inline constexpr std::uint32_t edge=0xffad9dc0, panel=0xff181321, inset=0xff21192d,
    selected=0xff41334a, muted=0xffd0c4dd, gold=0xffffe19a, rule=0xff61546f;
void fill(std::span<std::uint32_t> pixels,int x,int y,int w,int h,std::uint32_t ink);
void frame(std::span<std::uint32_t> pixels);
void highlight(std::span<std::uint32_t> pixels,int y,int x=16,int w=224);
void heading(std::span<std::uint32_t> pixels,std::string_view title);
void paragraph(std::span<std::uint32_t> pixels,int y,std::string_view message,
               unsigned max_lines=2,std::uint32_t ink=muted);
}

enum class OptionsPage { home, picture_sound, gameplay, quality };
enum class MenuAction { none,apply,close,controls,language };
enum class SoundAvailability { available,no_rom,failed };
struct OptionsValues {
    game::Options rates{};
    AutomapMode automap={};
    bool revealed_map=false;     // the automap's third value: each floor shown whole (with automap on)
    // Quality of life (the randomizer branch): a button opens a locked or
    // magic door when the bag holds its key; menus reopen where their cursor
    // was left; on the world map a button boards or leaves the Hovercraft.
    bool door_keys=false,remember_cursor=false,hover_button=false;
    bool fake_walls=false;       // the automap hatches fake walls not yet walked through
    bool pitfalls=false;         // the automap shows pitfalls not yet fallen through
    WidescreenMode widescreen=WidescreenMode::off;
    InterfaceMode interface_mode=InterfaceMode::original;
    bool crt=false;
    SoundPreference sound=SoundPreference::psg;
};

class OptionsMenu {
public:
    void open(OptionsValues values,bool pending,LanguagePreference language);
    bool visible() const { return visible_; }
    void close() { visible_=false; }
    void resume() { navigation_.reset(); }
    OptionsPage page() const { return page_; }
    unsigned selected() const { return selected_; }
    const OptionsValues& draft() const { return draft_; }
    void set_language(LanguagePreference preference) { language_=preference; }
    void sound_available(SoundAvailability availability);
    bool shared_changed() const;
    bool sound_changed() const { return draft_.sound!=saved_.sound; }
    bool crt_changed() const { return draft_.crt!=saved_.crt; }
    void shared_saved();
    void sound_saved() { saved_.sound=draft_.sound; applied_=true; }
    void crt_saved() { saved_.crt=draft_.crt; applied_=true; }
    void saved(bool pending);
    void failed();
    MenuAction update(const MenuInput& input,double now);
    void render(std::span<std::uint32_t> pixels,Language language) const;
private:
    void go_home();
    OptionsValues saved_,draft_;
    SettingsNavigation navigation_;
    OptionsPage page_=OptionsPage::home;
    unsigned category_=0,selected_=0;
    LanguagePreference language_=LanguagePreference::native;
    SoundAvailability sound_availability_=SoundAvailability::no_rom;
    bool visible_=false,pending_=false,failed_=false,partial_=false,applied_=false;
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
