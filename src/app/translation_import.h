// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_pack.h"
#include "app/save_store.h"

namespace psmodern::app {
struct InstalledTranslation {
    std::shared_ptr<const TranslationPack> pack;
    std::optional<std::string> warning;
    // The one question callers ask: can this script be played now?
    bool available(ScriptId script) const;
};
// Prefers the verified eight-script pack, otherwise the verified milestone 21
// pack (English scripts only). A damaged newer pack is reported as a warning.
InstalledTranslation load_translation(const std::filesystem::path& root);
// File name of the eight-script pack inside `<root>/translations/`.
std::string_view translation_pack_filename();
class TranslationImport {
public:
    explicit TranslationImport(const std::filesystem::path& root);
    // Writes the eight-script pack; never removes the milestone 21 file.
    InstalledTranslation publish(const std::filesystem::path& source);
    InstalledTranslation publish(std::span<const unsigned char> archive);
private:
    InstalledTranslation install(const TranslationMembers& members);
    std::filesystem::path root_;
    SaveLock lock_;
};
}
