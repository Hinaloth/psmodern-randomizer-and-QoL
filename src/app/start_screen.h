// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/options_menu.h"
#include "app/localization.h"
#include "app/rom_list.h"
#include "app/rom_import.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace psmodern::app {
enum class StartAction { none,play,choose,controls,language,open_saves,quit,translation,randomizer };
// The version line's window, under the list (which ends by tile row 18 with six entries).
inline constexpr menu_style::TileWindow version_window{2,20,28,3};
// The start screen shown when psmodern.exe runs without arguments: one entry
// when at least one ROM is available, then Add ROM, Controls, Language,
// Open saves folder and Quit. Language names the global presentation choice.
// Input follows OptionsMenu: nothing is accepted until a neutral focused
// snapshot, losing focus disarms, held directions repeat, the cursor wraps.
class StartScreen {
public:
    // The cursor starts on selected when it is an entry, else on the first.
    // show_randomizer adds RANDOMIZER under PLAY (milestone 24) when a ROM is available.
    explicit StartScreen(const RomList& list,StartAction selected=StartAction::none,bool show_open_saves=true,bool show_translation=false,
                         bool show_randomizer=false);
    const std::vector<StartAction>& entries() const { return entries_; }
    unsigned selected() const { return selected_; }
    // accept chooses the selected entry; cancel (Esc) quits.
    StartAction update(const MenuInput& input,double now);
    // Black picture with the original window style, centred on 256x192.
    void render(std::span<std::uint32_t> pixels,const RomFont& font,Language language=Language::english,
                LanguagePreference preference=LanguagePreference::native) const;
    static const char* label(StartAction action,Language language=Language::english);
    static std::string footer();
private:
    std::vector<StartAction> entries_;
    MenuInput previous_;
    unsigned selected_=0;
    bool armed_=false;
    double next_repeat_=0;
};

// What the launcher needs from the system, so that its decisions are tested
// without dialogs or files.
class LauncherPlatform {
public:
    virtual ~LauncherPlatform()=default;
    // The file the player picked, or nothing when cancelled.
    virtual std::optional<std::filesystem::path> pick_rom()=0;
    virtual void show_message(const std::string& text)=0;
    // The host logs the canonical detail and presents a localized summary.
    // Non-UI platforms may keep reporting the full detail unchanged.
    virtual void show_notice(UiText,const std::string& english_detail) { show_message(english_detail); }
    // true: choose again; false: the give_up button (Quit or Back).
    virtual bool ask_retry(const std::string& text,const char* give_up)=0;
    virtual RomListLoad load_list()=0;
    virtual void save_list(const RomList& list)=0;
    virtual void save_sound_rom(const std::filesystem::path& path)=0;
    // Throws std::runtime_error with the reason for an unsupported file.
    virtual CartridgeKind identify(const std::filesystem::path& path)=0;
    // Desktop remembers the picked file. Android publishes the validated staging
    // file here and returns its permanent path before the list is updated.
    virtual ImportedRom import_picked(const std::filesystem::path& path) {
        return {identify(path),std::filesystem::absolute(path)};
    }
};
// Loads the remembered ROMs, forgets those that are missing or changed and asks
// for a ROM while none is left. Empty when the player cancels; nothing is
// written then. A ROM that identify reports as RomUnreadable is neither
// forgotten nor offered this session: it stays out of the returned list, goes
// into *unreadable if given, and is written back with every later save. One
// message names the forgotten and the unreadable ROMs.
std::optional<RomList> prepare_launcher(LauncherPlatform& platform,RomList* unreadable=nullptr);
// Asks for a ROM until a supported one is picked or the player gives up. A
// Japanese pick is stored separately and the picker continues if neither
// playable slot is filled. first_run names the give-up button Quit; otherwise
// Back (to the start screen). Returns the last cartridge picked, or nothing
// on cancellation. Unreadable playable slots stay in the saved list.
std::optional<CartridgeKind> choose_rom(LauncherPlatform& platform,RomList& list,bool first_run,const RomList& unreadable={});
// The primary ROM for the launcher and session: US preferred.
const std::filesystem::path& primary_rom(const RomList& list);
}
