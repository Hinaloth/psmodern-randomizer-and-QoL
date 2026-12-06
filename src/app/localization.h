// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace psmodern::app {
enum class Action : std::uint8_t;
enum class PadInput : std::uint8_t;
enum class UiText {
    none, options, encounters, experience_meseta, automap, widescreen, controls, language,
    on, off, fill, save_failed, saved_waiting, saves_on_exit, more_above, more_below, play,
    choose_rom, open_saves, quit, keyboard, gamepad, restore_defaults, save, cancel,
    no_binding, controller_connected, no_controller, press_key_for, press_button_for,
    key_unavailable, swapped_with, key_used_by, button_used_by, needs_key,
    fullscreen_fixed, defaults_unsaved, cleared, map, floor, you, chest, empty,
    up, down, exit, door, locked, magic, pit, automatic, english, portuguese,
    needs_us_rom, needs_br_rom, applies_to_app, selected, choose_language,
    choose_again, back, rom_dialog_title, rom_dialog_filter, warning_title,
    language_fallback, language_file_warning, language_write_failed, save_write_failed,
    cannot_open_saves, cannot_remember_roms, rom_missing_or_changed, rom_unreadable,
    rom_choose_help, rom_refused, power_cycle_disabled, recording, speed, changes_waiting,
    presentation_language, startup_failed, preferences_warning, automap_warning, audio_unavailable,
    legacy_title, legacy_choice, legacy_unavailable, legacy_us, legacy_br, legacy_failed,
    experience_meseta_short, automatic_short, explain_encounters, explain_experience, explain_automap,
    explain_widescreen, explain_controls, explain_language, english_needs_rom, portuguese_needs_rom, game_stopped,
    sound_rom_needs_game, sound, explain_sound, fm_needs_rom, fm_unavailable, saves_when_changed, interface_label, original, enhanced, explain_interface, settings_durability, translation_missing, language_durability, crt, explain_crt, script_missing, revealed, door_keys, explain_door_keys, remember_cursor, explain_remember_cursor, hover_button, explain_hover_button, quality_of_life, explain_quality_of_life, graphics, explain_graphics, count
};
// The explanation texts hold three lines separated by '\n'; every other
// ROM-rendered entry is a single line.
// Host-authored labels only. ROM text remains in the player's ROM.
// ROM-rendered labels use uppercase unaccented ASCII supported by RomFont.
std::string_view ui_text(UiText id,Language language=Language::english);
// The message box the player reads when the engine stops the game (milestone
// 14): the summary in the session language, a blank line, then the engine's
// details (English, as every diagnostic).
std::string game_stopped_message(Language language,std::string_view details);
std::string_view language_label(LanguagePreference preference,Language language=Language::english);
std::string_view language_label(Language value,Language language=Language::english);
std::string_view ui_action_label(Action action,Language language=Language::english);
std::string_view ui_key_label(std::uint16_t key,Language language=Language::english);
std::string_view ui_pad_label(PadInput input,Language language=Language::english);
}
