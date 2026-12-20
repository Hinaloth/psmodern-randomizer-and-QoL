// SPDX-License-Identifier: GPL-3.0-or-later
// Applying a seed (the randomizer branch): the session's own copy of the player's image
// receives the placed items in the bytes the catalog names. The C++ reads every
// operand and table through the bus, so the game simply plays the patched
// data; the oracle can run the same copy. The player's file is never written.
#pragma once
#include "hw/memory.h"
#include "rando/generator.h"
#include <memory>
#include <string>

namespace psmodern::rando {
// The patched bytes of `image` (a copy; `image` is left as it was).
// portuguese names the placeholder companion item in Portuguese.
Memory::Rom patch(const Memory::Rom& image, const Catalog& catalog, const Placement& placement, bool portuguese=false);
// A patched session image that keeps the identity of its source: image_digest
// returns the source's SHA-1 for it, so the routines and features that choose
// by cartridge still recognise it. The identity is forgotten when the last
// owner releases the image.
std::shared_ptr<const Memory::Rom> patched_session_image(const Memory::Rom& source, const Catalog& catalog,
                                                         const Placement& placement);
// The SHA-1 the program identifies `image` by.
std::string image_digest(const Memory::Rom& image);
// True for an image made by patched_session_image.
bool is_patched(const Memory::Rom& image);
}
