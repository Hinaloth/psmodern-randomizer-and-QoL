// SPDX-License-Identifier: GPL-3.0-or-later
// Milestone 26: what a seed changes in the installed retranslation. The
// retranslation names items from its own table, not the cartridge's, so the
// item names a seed rewrites in the cartridge are rewritten here too: the
// placeholder companion item (3Fh) is "Ally", and Scion's secret (item 40h)
// takes the name of what it gives. Dialogue is never rewritten.
#pragma once
#include "app/translation_pack.h"
#include "rando/generator.h"
#include <memory>

namespace psmodern::app {
std::shared_ptr<const TranslationPack> seed_translation(const TranslationPack& pack, const rando::Catalog& catalog,
                                                        const rando::Placement& placement);
}
