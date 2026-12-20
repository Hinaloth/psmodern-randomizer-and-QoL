// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/options_menu.h"
#include "game/automap.h"
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace psmodern::app {
std::string floor_label_text(int level,Language language=Language::english);
void render_automap(std::span<std::uint32_t> pixels,const RomFont&,const game::MapView& view,
                    Language language=Language::english,std::string_view key="M");
// Compose into the visible crop of the wide texture, shared by SDL and CRT.
void render_side_map(std::span<std::uint32_t> canvas,std::span<const std::uint32_t> picture,
                     const game::MapView& view,int columns,Language language,std::string_view key);

// The map screen's own input: arms once every button is released (as the
// Options window does), then a fresh map, toggle (Esc or the controller's Y)
// or cancel press closes it; nothing else does anything.
class MapScreen {
public:
    void open() { visible_=true; armed_=false; previous_={}; }
    void close() { visible_=false; }
    bool visible() const { return visible_; }
    MenuAction update(const MenuInput& input);
private:
    MenuInput previous_;
    bool visible_=false, armed_=false;
};
}
