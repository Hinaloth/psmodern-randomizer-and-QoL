// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/language_mapping.h"
#include "app/retro_field_motion.h"
#include <cstdint>
#include <span>

namespace psmodern::app { struct TranslationVariant; }
namespace psmodern::app::retro {
class Cartridge;
struct WindowState;
struct TextPage;

// Draw over the clean 256x192 picture paired with these captured game values.
void render(std::span<std::uint32_t> pixels, const Cartridge& cartridge,
            const WindowState& windows, const TextPage& page, PlayLanguage language,const FieldMotion& field={});
// The opening cinema's caption box of an imported script: its OpeningCinema
// heading and the location lines below it.
void render_opening_caption(std::span<std::uint32_t> pixels, const TranslationVariant& script);
}
