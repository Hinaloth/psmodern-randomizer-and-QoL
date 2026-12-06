// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rom/rom.h"
#include <filesystem>
#include <optional>
#include <functional>
#include <string>
#include <string_view>

namespace psmodern::app {
enum class Language { english, portuguese };
// The three cartridge choices, then one per imported SMS Power! script.
// What each one means is language_mapping.h's table, the only place to ask.
enum class LanguagePreference { native, english, portuguese, sms_english, sms_literal,
    sms_french, sms_french_extended, sms_portuguese, sms_spanish, sms_catalan, sms_german };
inline constexpr unsigned cartridge_language_count=3,language_choice_count=11;
constexpr Language native_language(RomVersion version) {
    return version==RomVersion::brazilian ? Language::portuguese : Language::english;
}
// The cartridge a cartridge choice selects. Script choices are answered by
// language_mapping.h (play_language, screen_language).
constexpr Language resolve_language(LanguagePreference preference,RomVersion profile) {
    return preference==LanguagePreference::native ? native_language(profile) :
        preference==LanguagePreference::portuguese ? Language::portuguese : Language::english;
}
constexpr RomVersion language_rom(Language language) {
    return language==Language::portuguese ? RomVersion::brazilian : RomVersion::us_rev_a;
}
inline constexpr const char* language_file_name="language.txt";
inline constexpr std::size_t language_file_limit=128;
// A global host preference, independent of the unchanged save companions.
// Cartridge choices use v1. Only sms-en and sms-literal use v2, and only the
// six milestone 23 scripts use v3, so older releases still read the rest.
LanguagePreference parse_language(std::string_view text);
std::string format_language(LanguagePreference preference);
struct LanguageLoad {
    LanguagePreference preference=LanguagePreference::native;
    std::optional<std::string> warning;
};
// Missing means native. An unusable file is reported and preserved until Save.
LanguageLoad load_language(const std::filesystem::path& folder);
// Atomic replacement; throws on failure. Only an explicit host Save calls it.
void save_language(const std::filesystem::path& folder,LanguagePreference preference);
// A rename can succeed before the parent directory is durable. Keep that
// visible choice and retry the directory sync without rewriting the file.
class LanguageFile {
public:
    using Writer=std::function<void(const std::filesystem::path&,LanguagePreference)>;
    using Sync=std::function<void(const std::filesystem::path&)>;
    explicit LanguageFile(std::filesystem::path folder,Writer writer=save_language,Sync sync={});
    ~LanguageFile();
    std::optional<std::string> save(LanguagePreference preference);
    std::optional<std::string> retry();
private:
    std::filesystem::path folder_;
    Writer writer_;
    Sync sync_;
    bool pending_=false;
};
}
