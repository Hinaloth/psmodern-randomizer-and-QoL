// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language.h"
#include "app/translation_script.h"
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace psmodern::app {
// The language of the text the Enhanced interface shows during play: helps,
// prompts and short labels (milestone 23, decision 8).
enum class PlayLanguage : std::uint8_t { english, portuguese, french, spanish, catalan, german, japanese };
inline constexpr std::size_t play_language_count=7;

// One row per LanguagePreference (milestone 23, decision 7): the only place
// that says what a choice means. Start-up, Options, the launcher, rendering,
// touch labels and credits ask it instead of testing choices themselves.
struct LanguageChoice {
    LanguagePreference preference;
    // The imported SMS Power! script it plays, if any.
    std::optional<ScriptId> script;
    // Replacement texts specify the in-play language and the English or
    // Portuguese host language. Native text follows the running cartridge.
    std::optional<PlayLanguage> play;
    std::optional<Language> screens;
    // language.txt: the file version that stores it and its token.
    unsigned file_version;
    std::string_view file_token;
    // The Language screen's and the Options values window's labels for a
    // script. Cartridge choices are named by localized UiText entries.
    std::string_view screen_label,options_label;
};
inline constexpr std::array<LanguageChoice,language_choice_count> language_choices{{
    {LanguagePreference::native,{},{},{},1,"native","",""},
    {LanguagePreference::english,{},{},{},1,"en","",""},
    {LanguagePreference::portuguese,{},{},{},1,"pt-br","",""},
    {LanguagePreference::sms_english,ScriptId::en,PlayLanguage::english,Language::english,2,"sms-en","SMS POWER!","SMS EN"},
    {LanguagePreference::sms_literal,ScriptId::literal,PlayLanguage::english,Language::english,2,"sms-literal","SMS LITERAL","SMS LIT"},
    {LanguagePreference::sms_french,ScriptId::fr,PlayLanguage::french,Language::english,3,"sms-fr","SMS FRANCAIS","SMS FR"},
    {LanguagePreference::sms_french_extended,ScriptId::fr_extended,PlayLanguage::french,Language::english,3,"sms-fr-extended","SMS FR. ETENDU","SMS FR EX"},
    {LanguagePreference::sms_portuguese,ScriptId::pt_br,PlayLanguage::portuguese,Language::portuguese,3,"sms-pt-br","SMS PORTUGUES","SMS PT"},
    {LanguagePreference::sms_spanish,ScriptId::es,PlayLanguage::spanish,Language::english,3,"sms-es","SMS ESPANOL","SMS ES"},
    {LanguagePreference::sms_catalan,ScriptId::ca,PlayLanguage::catalan,Language::english,3,"sms-ca","SMS CATALA","SMS CA"},
    {LanguagePreference::sms_german,ScriptId::de,PlayLanguage::german,Language::english,3,"sms-de","SMS DEUTSCH","SMS DE"},
    {LanguagePreference::japanese,{},PlayLanguage::japanese,Language::english,4,"ja","JAPANESE (ROM)","JP ROM"},
}};
// Throws std::invalid_argument for a value outside the enumeration.
constexpr const LanguageChoice& language_choice(LanguagePreference preference) {
    const auto index=static_cast<std::size_t>(preference);
    if(index>=language_choices.size() || language_choices[index].preference!=preference)
        throw std::invalid_argument("Unknown language preference.");
    return language_choices[index];
}
constexpr std::optional<ScriptId> choice_script(LanguagePreference preference) { return language_choice(preference).script; }
constexpr bool uses_enhanced_text(LanguagePreference preference) { return language_choice(preference).play.has_value(); }
constexpr LanguagePreference script_choice(ScriptId script) {
    for(const auto& choice:language_choices)if(choice.script==script)return choice.preference;
    throw std::invalid_argument("Unknown script.");
}
constexpr PlayLanguage play_language(Language cartridge) {
    return cartridge==Language::portuguese ? PlayLanguage::portuguese : PlayLanguage::english;
}
// What a choice shows once it runs. `cartridge` is the language of the
// cartridge that runs (the active ROM); cartridge choices follow it.
constexpr PlayLanguage play_language(LanguagePreference preference,Language cartridge) {
    const auto& choice=language_choice(preference);
    return choice.play ? *choice.play : play_language(cartridge);
}
constexpr Language screen_language(LanguagePreference preference,Language cartridge) {
    const auto& choice=language_choice(preference);
    return choice.screens ? *choice.screens : cartridge;
}
// Before a session runs (launcher, failure dialogs): a cartridge choice
// resolves against the profile as resolve_language does.
constexpr Language screen_language(LanguagePreference preference,RomVersion profile) {
    return screen_language(preference,resolve_language(preference,profile));
}

// Which scripts can be played now (part A's per-script availability).
struct ScriptSet {
    std::array<bool,script_count> has{};
    constexpr bool contains(ScriptId script) const { return has[static_cast<std::size_t>(script)]; }
    constexpr ScriptSet& add(ScriptId script) { has[static_cast<std::size_t>(script)]=true; return *this; }
    constexpr bool empty() const { for(const bool value:has)if(value)return false; return true; }
    static constexpr ScriptSet all() { ScriptSet set; for(const auto script:all_scripts)set.add(script); return set; }
    // What a verified milestone 21 pack serves.
    static constexpr ScriptSet english_pair() { return ScriptSet{}.add(ScriptId::en).add(ScriptId::literal); }
    bool operator==(const ScriptSet&) const=default;
};
// The choices a list offers: the cartridge tab, then installed SMS scripts.
struct OfferedChoices {
    std::array<LanguagePreference,language_choice_count> values{};
    unsigned count=0;
    constexpr explicit OfferedChoices(ScriptSet scripts) {
        for(const auto& choice:language_choices)
            if(!choice.script)values[count++]=choice.preference;
        for(const auto& choice:language_choices)
            if(choice.script && scripts.contains(*choice.script))values[count++]=choice.preference;
    }
    constexpr std::optional<unsigned> index(LanguagePreference preference) const {
        for(unsigned i=0;i<count;++i)if(values[i]==preference)return i;
        return std::nullopt;
    }
};
}
