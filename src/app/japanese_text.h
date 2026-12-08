// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_pack.h"

namespace psmodern::app {
// Direct calls retain the existing translation record IDs, including the
// five Continue prompts at 459–463. Each indexed call uses base + its slot.
inline constexpr unsigned japanese_indexed_record_base=464;
TranslationVariant load_japanese_text(std::span<const std::uint8_t> rom);
}
