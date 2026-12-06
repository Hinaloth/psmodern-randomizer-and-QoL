// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/session_roms.h"
#include "app/frame_driver.h"
#include "rom/sha1.h"
#include <stdexcept>

namespace psmodern::app {
void settle_language(SessionRoms& session,InstalledTranslation translation) {
    session.pack=std::move(translation.pack);
    if (translation.warning) session.warnings.push_back(*translation.warning);
    // A saved script that is not installed (old pack only, damaged pack,
    // none) runs the native cartridge; language.txt is left as it is.
    if (choice_script(session.preference)) session.language_unavailable=!session.script_active();
    else {
        const auto wanted=resolve_language(session.preference,session.source_version);
        if(session.available(wanted))session.active=wanted;
        else session.language_unavailable=true;
    }
}
std::optional<UiText> startup_notice(const SessionRoms& session) {
    if (!session.language_unavailable) return std::nullopt;
    return choice_script(session.preference) ? UiText::translation_missing : UiText::language_fallback;
}
SessionRoms load_session_roms(const std::filesystem::path& primary,const RomList& remembered,
                             LanguagePreference preference,bool restricted,
                             const std::optional<std::filesystem::path>& sound_path,InstalledTranslation translation) {
    auto loaded=load_rom(primary);
    SessionRoms result;
    result.source_version=loaded.version;result.preference=preference;result.restricted=restricted;
    result.active=native_language(loaded.version);
    result.images[loaded.version==RomVersion::us_rev_a ? 0 : 1]=std::move(loaded.rom);
    if(restricted)return result;
    const auto other=loaded.version==RomVersion::us_rev_a ? RomVersion::brazilian : RomVersion::us_rev_a;
    if(const auto& path=remembered.get(other);path) {
        try {
            auto companion=load_rom(*path);
            if(companion.version!=other)throw std::runtime_error("The remembered companion has the wrong ROM version.");
            result.images[other==RomVersion::us_rev_a ? 0 : 1]=std::move(companion.rom);
        } catch(const std::exception& e) {
            result.warnings.push_back(std::string("Companion ROM unavailable: ")+e.what());
        }
    }
    settle_language(result,std::move(translation));
    if (sound_path) {
        try {
            auto rom=read_rom_image(*sound_path);
            if (identify_cartridge_digest(sha1(rom))!=CartridgeKind::japanese_sound)
                throw std::runtime_error("Expected the Japanese sound ROM.");
            result.sound_rom=std::make_shared<Memory::Rom>(std::move(rom));
        } catch (const std::exception& e) {
            result.warnings.push_back(std::string("Sound ROM unavailable: ")+e.what());
        }
    }
    return result;
}
}
