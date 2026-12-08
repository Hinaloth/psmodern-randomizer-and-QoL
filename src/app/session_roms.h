// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language.h"
#include "app/language_mapping.h"
#include "app/localization.h"
#include "app/retro_font.h"
#include "app/translation_import.h"
#include "app/translation_text.h"
#include "app/rom_list.h"
#include "hw/memory.h"
#include <array>
#include <memory>
#include <vector>

namespace psmodern::app {
struct JapaneseLanguage {
    JapaneseLanguage(std::span<const std::uint8_t> japanese,std::span<const std::uint8_t> us);
    JapaneseLanguage(const JapaneseLanguage&)=delete;
    JapaneseLanguage& operator=(const JapaneseLanguage&)=delete;
    const TranslationVariant text;
    const retro::JapaneseFont font;
    const TranslationText source;
};
// The scripts an installation can play, asked script by script (part A).
inline ScriptSet installed_scripts(const InstalledTranslation& installed) {
    ScriptSet set;
    for(const auto script:all_scripts)if(installed.available(script))set.add(script);
    return set;
}
// The source version is fixed even when a different cartridge supplies the text.
// Images are completely loaded and identified before the session starts.
struct SessionRoms {
    RomVersion source_version=RomVersion::us_rev_a;
    std::array<std::shared_ptr<const Memory::Rom>,2> images;
    std::shared_ptr<const Memory::Rom> sound_rom;
    LanguagePreference preference=LanguagePreference::native;
    std::shared_ptr<const TranslationPack> pack;
    std::shared_ptr<const JapaneseLanguage> japanese;
    // The installed scripts this session can play (none when restricted).
    ScriptSet scripts() const {
        return restricted ? ScriptSet{} : installed_scripts(InstalledTranslation{pack,{}});
    }
    // The choice as it runs: an unavailable script runs the cartridge.
    bool script_active() const { const auto script=choice_script(preference); return script && scripts().contains(*script); }
    bool japanese_available() const { return !restricted && images[0] && japanese; }
    bool japanese_active() const { return preference==LanguagePreference::japanese && japanese_available(); }
    // The language of configuration screens, dialogs and touch labels.
    Language host_language() const { return script_active() || japanese_active() ? screen_language(preference,active) : active; }
    // The language of the Enhanced interface's own text during play.
    PlayLanguage play_language() const {
        return script_active() || japanese_active() ? app::play_language(preference,active) : app::play_language(active);
    }
    Language active=Language::english;
    bool restricted=false,language_unavailable=false;
    std::vector<std::string> warnings;
    const std::shared_ptr<const Memory::Rom>& image(Language language) const {
        return images[language==Language::english ? 0 : 1];
    }
    bool available(Language language) const { return bool(image(language)); }
    bool available(LanguagePreference value) const {
        if(value==LanguagePreference::japanese)return japanese_available();
        if(const auto script=choice_script(value))return scripts().contains(*script);
        return available(resolve_language(value,source_version));
    }
};
// The language part of load_session_roms, after the images are loaded: the
// installed pack, its warning, and the fallback of an unavailable choice to
// the native cartridge (the preference file is never touched).
void settle_language(SessionRoms& session,InstalledTranslation translation);
// The notice start-up presents for an unavailable saved choice, if any.
std::optional<UiText> startup_notice(const SessionRoms& session);
// The primary path is mandatory; a failed optional companion is a warning.
// Restricted sessions load neither extra image and ignore the language preference.
SessionRoms load_session_roms(const std::filesystem::path& primary,const RomList& remembered,
                             LanguagePreference preference,bool restricted=false,
                             const std::optional<std::filesystem::path>& sound_path={},
                             InstalledTranslation translation={});
}
