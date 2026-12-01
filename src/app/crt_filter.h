// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace psmodern::app {
// Reconstructs the final game canvas at the display's physical pixel spacing.
// Input and output are opaque ARGB8888. The caller owns both buffers.
class CrtFilter {
public:
    CrtFilter();
    ~CrtFilter();
    CrtFilter(const CrtFilter&)=delete;
    CrtFilter& operator=(const CrtFilter&)=delete;
    void render(std::span<const std::uint32_t> canvas,int source_width,int source_height,
                int width,int height,std::uint32_t* out,int stride);
    // Three phase images, stacked with one guard row above and below each.
    // The GPU samples the matching phase at each physical display column.
    void render_grille(std::span<const std::uint32_t> canvas,int source_width,int source_height,
                       int output_width,int output_height,int plane_width,int plane_height,
                       std::uint32_t* out,int stride);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
