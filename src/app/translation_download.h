// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_archive.h"
#include <atomic>
#include <chrono>
#include <vector>

namespace psmodern::app {
// GitHub's Source code (zip) endpoint for the version in the import manifest.
inline constexpr char translation_source_url[]="https://codeload.github.com/maxim-zhao/psrp/zip/refs/tags/v2.6.1";

struct TranslationDownload {
    explicit TranslationDownload(const std::atomic_bool& cancel) : cancelled(cancel) {}
    const std::atomic_bool& cancelled;
    const std::chrono::steady_clock::time_point deadline=std::chrono::steady_clock::now()+std::chrono::minutes(3);
    std::vector<unsigned char> bytes;

    bool stopped() const { return cancelled.load() || std::chrono::steady_clock::now()>=deadline; }
    void append(std::span<const unsigned char> chunk) {
        if (stopped()) throw std::runtime_error("Translation download stopped.");
        if (chunk.size()>translation_zip_limit-bytes.size()) throw std::runtime_error("Translation download exceeds 64 MiB.");
        bytes.insert(bytes.end(),chunk.begin(),chunk.end());
    }
};
// Synchronous transport, called only on the launcher's download worker.
void fetch_translation(TranslationDownload& download);
}
