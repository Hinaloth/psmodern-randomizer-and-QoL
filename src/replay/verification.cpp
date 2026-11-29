// SPDX-License-Identifier: GPL-3.0-or-later
#include "replay/verification.h"
#include "game/observed.h"
#include "rom/sha1.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace psmodern::replay {
Manifest manifest(const Console& m, const std::vector<std::uint8_t>& writes) {
    return {sha1(m.picture()),sha1(m.memory().ram()),sha1(m.settled_vdp().vram()),
        sha1(m.settled_vdp().cram()),sha1(m.memory().cartridge_ram()),
        sha1(cpu_bytes(m.cpu())),sha1(writes)};
}
Manifest ManifestCache::compute(const Console& m, const std::vector<std::uint8_t>& writes) {
    const auto& pic=m.picture();
    const auto& vdp=m.vdp_unsettled();
    const auto pv=vdp.picture_version();
    if (pic_ver_!=pv) {
        pic_hash_=sha1(pic); pic_ver_=pv;
    }
    const auto& vram=vdp.vram();
    const auto vv=vdp.vram_version();
    if (vram_ver_!=vv) {
        vram_hash_=sha1(vram); vram_ver_=vv;
    }
    const auto& cram=vdp.cram();
    if (!has_cram_ || cram!=last_cram_) {
        cram_hash_=sha1(cram); last_cram_=cram; has_cram_=true;
    }
    const auto& cart=m.memory().cartridge_ram();
    const auto cv=m.memory().cart_ram_version();
    if (cart_ver_!=cv) {
        cart_hash_=sha1(cart); cart_ver_=cv;
    }
    return {pic_hash_,sha1(m.memory().ram()),vram_hash_,cram_hash_,cart_hash_,
        sha1(cpu_bytes(m.cpu())),sha1(writes)};
}
void compare_manifests(const std::string& recording, std::uint64_t frame,
                       const Manifest& original, const Manifest& replacement) {
    for (std::size_t i=0;i<original.size();++i)
        if (original[i]!=replacement[i]) throw std::runtime_error(
            "Recording divergence: recording "+recording+", frame "+std::to_string(frame)+
            ", component "+manifest_components[i]);
}
}
