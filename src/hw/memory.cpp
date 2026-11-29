// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw/memory.h"
#include <stdexcept>

namespace psmodern {
Memory::Memory(std::shared_ptr<const Rom> rom, CartridgeRam cartridge_ram)
    : rom_(std::move(rom)), cartridge_ram_(cartridge_ram), cart_ram_data_(cartridge_ram_.read().data()) {
    if (!rom_ || rom_->size() != 512 * 1024) throw std::invalid_argument("Expected a 512 KiB ROM image");
    cart_ram_version_ = (cart_ram_data_ == CowCartRam::blank()->data()) ? 1u : next_cart_ram_id();
    update_ram_pages();
}
}
