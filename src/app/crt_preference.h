// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>

namespace psmodern::app {
// Per installation, shared by the launcher and both playable cartridges.
bool load_crt_preference(const std::filesystem::path& folder);
void save_crt_preference(const std::filesystem::path& folder,bool enabled);
}
