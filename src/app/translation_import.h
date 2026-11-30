// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_pack.h"
#include "app/save_store.h"

namespace psmodern::app {
struct InstalledTranslation {
    std::shared_ptr<const TranslationPack> pack;
    std::optional<std::string> warning;
};
InstalledTranslation load_translation(const std::filesystem::path& root);
class TranslationImport {
public:
    explicit TranslationImport(const std::filesystem::path& root);
    InstalledTranslation publish(const std::filesystem::path& source);
    InstalledTranslation publish(std::span<const unsigned char> archive);
private:
    InstalledTranslation install(const TranslationMembers& members);
    std::filesystem::path root_;
    SaveLock lock_;
};
}
