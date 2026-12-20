// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/sdl_host.h"
#include "app/session_roms.h"
#include "rando/generator.h"
#include <filesystem>
#include <optional>

namespace psmodern::app {
// psmodern.exe without arguments: forgets remembered ROMs that are missing or
// changed, asks for a ROM while none is remembered, then runs the start screen
// in a new window left in display. Returns verified session ROMs, or nothing when
// the player cancels or quits. A game started from RANDOMIZER carries its
// settings (the randomizer branch).
struct LauncherChoice {
    SessionRoms session;
    std::optional<rando::Settings> randomizer;
};
std::optional<LauncherChoice> run_launcher(std::optional<Display>& display,Language* current_language=nullptr);
// The folder that holds a seed's saves and spoiler, and the file that
// remembers the settings last started from the launcher.
std::filesystem::path randomizer_folder(const rando::Settings& settings);
std::filesystem::path randomizer_last_settings_file();
}
