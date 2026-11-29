// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "replay/checkpoint.h"
#include <string>

namespace psmodern::replay {
using Manifest = std::array<std::string,7>;
inline constexpr std::array<const char*,7> manifest_components{
    "picture","ram","vram","cram","cart-ram","cpu","psg"};
Manifest manifest(const Console&, const std::vector<std::uint8_t>& frame_writes);
class ManifestCache {
public:
    Manifest compute(const Console&, const std::vector<std::uint8_t>& frame_writes);
private:
    std::uint64_t pic_ver_=0;
    std::string pic_hash_;
    std::uint64_t vram_ver_=0;
    std::string vram_hash_;
    bool has_cram_=false;
    std::array<std::uint8_t,32> last_cram_{};
    std::string cram_hash_;
    std::uint64_t cart_ver_=0;
    std::string cart_hash_;
};
void compare_manifests(const std::string& recording, std::uint64_t frame,
                       const Manifest& original, const Manifest& replacement);
}
