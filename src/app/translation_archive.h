// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace psmodern::app {
inline constexpr std::size_t translation_zip_limit=64*1024*1024;
class TranslationSourceRequired : public std::runtime_error {
public:
    TranslationSourceRequired() : std::runtime_error("Required SMS Power! v2.6.1 members are missing. Choose Source code (zip).") {}
};
using TranslationMembers=std::map<std::string,std::string,std::less<>>;
TranslationMembers read_translation_archive(const std::filesystem::path& path);
TranslationMembers read_translation_archive(std::span<const unsigned char> bytes);
}
