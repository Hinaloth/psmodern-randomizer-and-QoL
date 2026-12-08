// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/launcher_language.h"
#include "app/session_roms.h"
#include "app/translation_credits.h"

namespace psmodern::app {
LauncherLanguage::LauncherLanguage(LanguagePreference preference,InstalledTranslation installed,RomVersion initial_profile,
                                   Loader reload)
    :preference_(preference),installed_(std::move(installed)),profile_(initial_profile),reload_(std::move(reload)) {
    refresh();
}
void LauncherLanguage::roms(const RomList& list) {
    list_=list;
    profile_=list.us ? RomVersion::us_rev_a : RomVersion::brazilian;
    refresh();
}
void LauncherLanguage::japanese_available(bool available) {
    japanese_available_=available;
    refresh();
}
ScriptSet LauncherLanguage::scripts() const { return installed_scripts(installed_); }
ScriptId LauncherLanguage::credits_script() const {
    const auto chosen=choice_script(preference_);
    return chosen && installed_.available(*chosen) ? *chosen : ScriptId::en;
}
LanguagePreference LauncherLanguage::draft() const {
    if(preference_==LanguagePreference::japanese && !japanese_available_)return LanguagePreference::native;
    const auto script=choice_script(preference_);
    return script && !installed_.available(*script) ? LanguagePreference::native : preference_;
}
void LauncherLanguage::published(InstalledTranslation installed) {
    installed_=std::move(installed);
    refresh();
}
LauncherLanguage::SaveOutcome LauncherLanguage::save(LanguagePreference draft,LanguageFile& file) {
    // Play reads the installation from disk again; so does Save, before
    // anything is written. A script that is gone keeps the previous bytes.
    if (reload_) installed_=reload_();
    if(draft==LanguagePreference::japanese && !japanese_available_) {
        refresh();
        return {SaveResult::unavailable,{}};
    }
    if (const auto script=choice_script(draft); script && !installed_.available(*script)) {
        refresh();
        return {SaveResult::unavailable,{}};
    }
    std::optional<std::string> warning;
    try { warning=file.save(draft); }
    catch (...) {
        // The file keeps the previous choice and its bytes, but the
        // installation was read again: the language follows what is left.
        refresh();
        throw;
    }
    preference_=draft;
    refresh();
    return {SaveResult::saved,std::move(warning)};
}
LauncherSaveReport save_from_screen(LauncherLanguage& state,LanguageScreen& screen,LanguageFile& file) {
    LauncherSaveReport report;
    const auto draft=screen.draft();
    try {
        const auto outcome=state.save(draft,file);
        if (outcome.result==LauncherLanguage::SaveResult::unavailable) {
            // Play would not find it: the file keeps its bytes and the list
            // offers what is installed now.
            report.missing=draft;
            screen.missing(draft,state.draft(),state.scripts());
        } else {
            report.warning=outcome.warning;
            screen.saved();
        }
    } catch (const std::exception& e) {
        // The write failed after the installation was read again: the list
        // offers what is installed now and shows SAVE FAILED.
        report.error=e.what();
        screen.failed(state.scripts());
    }
    return report;
}
void LauncherLanguage::refresh() {
    const auto wanted=resolve_language(preference_,profile_);
    if (preference_==LanguagePreference::japanese)
        language_=japanese_available_ ? Language::english : native_language(profile_);
    else if (const auto script=choice_script(preference_))
        language_=installed_.available(*script) ? screen_language(preference_,profile_) : native_language(profile_);
    else language_=!list_ || list_->get(language_rom(wanted)) ? wanted : native_language(profile_);
}

std::string translation_status(Language language,const InstalledTranslation& installed,TranslationError error,
                               bool downloading,bool cancelling) {
    const bool br=language==Language::portuguese;
    if (downloading) {
        if (cancelling) return br ? "Cancelando..." : "Cancelling...";
        return br ? "Baixando... Voltar cancela." : "Downloading... Back cancels.";
    }
    switch (error) {
    case TranslationError::network: return br ? "Falha no download. Tente novamente." : "Download failed. Try again.";
    case TranslationError::browser: return br ? "Falha ao abrir a página oficial." : "Could not open the release page.";
    case TranslationError::source: return br ? "Escolha Source code (zip) da v2.6.1." : "Choose Source code (zip) for v2.6.1.";
    case TranslationError::storage: return br ? "Falha ao instalar. Verifique ZIP e pasta." : "Install failed. Check ZIP and folder.";
    case TranslationError::none: break;
    }
    if (installed.warning) return br ? "Verifique ou reimporte o pacote." : "Check or reimport the pack.";
    if (installed.pack) {
        unsigned scripts=0;
        const auto available=installed_scripts(installed);
        for (const auto id:all_scripts) scripts+=available.contains(id);
        return scripts_available(language,scripts);
    }
    return br ? "Baixe ou importe psrp-2.6.1.zip." : "Download or import psrp-2.6.1.zip.";
}
void render_translation_frame(std::span<std::uint32_t> pixels,const LauncherLanguage& state,unsigned selected,
                              TranslationError error,bool downloading,bool cancelling) {
    render_translation_screen(pixels,state.language(),state.credits_script(),selected,
                              translation_status(state.language(),state.installed(),error,downloading,cancelling));
}
}
