// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_script.h"
#include <optional>

namespace psmodern::app {
enum class InterfaceMode { original, enhanced };

// Only the player's interface preference belongs in the save companion. An
// imported script is shown only by the Enhanced interface.
constexpr InterfaceMode resolve_interface(InterfaceMode preference,std::optional<ScriptId> script,bool recording,
                                         bool japanese=false) {
    if(recording)return InterfaceMode::original;
    return script || japanese ? InterfaceMode::enhanced : preference;
}
}
