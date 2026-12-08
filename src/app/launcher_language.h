// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language.h"
#include "app/language_mapping.h"
#include "app/language_screen.h"
#include "app/rom_list.h"
#include "app/translation_import.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace psmodern::app {
// The launcher's language state (milestone 23): the saved choice, the
// installed scripts and the language its screens use. Every change of the
// installation or of the choice goes through here, so the effective language
// never lags behind the script whose credits the launcher shows.
class LauncherLanguage {
public:
    // Reads the installation again, as Play will: load_translation(folder).
    using Loader=std::function<InstalledTranslation()>;
    LauncherLanguage(LanguagePreference preference,InstalledTranslation installed,RomVersion initial_profile,Loader reload);
    // The ROMs the launcher has; a cartridge choice needs its ROM.
    void roms(const RomList& list);
    void japanese_available(bool available);
    bool japanese_available() const { return japanese_available_; }
    LanguagePreference preference() const { return preference_; }
    const InstalledTranslation& installed() const { return installed_; }
    ScriptSet scripts() const;
    // The language of the launcher's screens and dialogs.
    Language language() const { return language_; }
    // The script whose credits the translation screen shows: the chosen one
    // while it is installed, otherwise the English scripts'.
    ScriptId credits_script() const;
    // The choice a Language screen opens on: an unavailable script shows
    // as the cartridge choice, without touching the saved file.
    LanguagePreference draft() const;
    // An import, by file or by download, published a pack: the language
    // follows it at once.
    void published(InstalledTranslation installed);
    enum class SaveResult { saved, unavailable };
    struct SaveOutcome { SaveResult result=SaveResult::saved; std::optional<std::string> warning; };
    // Reads the installation again and saves `draft` only if Play can use
    // it; otherwise the file keeps its bytes and the choices are refreshed.
    // Throws when the file cannot be written: the choice and the file are
    // then unchanged, and the language follows the installation read again.
    SaveOutcome save(LanguagePreference draft,LanguageFile& file);
private:
    void refresh();
    LanguagePreference preference_;
    InstalledTranslation installed_;
    RomVersion profile_;
    std::optional<RomList> list_;
    Loader reload_;
    Language language_=Language::english;
    bool japanese_available_=false;
};
// The Language screen's Save as the launcher runs it: saved (the screen
// closes), refused because the script is gone (`missing`), or not written
// (`error`; the screen stays open on the installed choices with SAVE
// FAILED). The caller applies state.language() afterwards in every case.
struct LauncherSaveReport {
    std::optional<LanguagePreference> missing;
    std::optional<std::string> warning, error;
};
LauncherSaveReport save_from_screen(LauncherLanguage& state,LanguageScreen& screen,LanguageFile& file);
// The translation screen's status line and frame, from the launcher state.
enum class TranslationError { none, network, source, storage, browser };
std::string translation_status(Language language,const InstalledTranslation& installed,TranslationError error,
                               bool downloading,bool cancelling);
void render_translation_frame(std::span<std::uint32_t> pixels,const LauncherLanguage& state,unsigned selected,
                              TranslationError error,bool downloading=false,bool cancelling=false);
}
