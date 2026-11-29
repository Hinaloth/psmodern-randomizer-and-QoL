// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw/memory.h"
#include <stdexcept>

namespace psmodern {
Memory::Memory(std::shared_ptr<const Rom> rom, CartridgeRam cartridge_ram)
    : rom_(std::move(rom)), cartridge_ram_(cartridge_ram), cart_ram_data_(cartridge_ram_.read().data()) {
    if (!rom_ || rom_->size() != 512 * 1024) throw std::invalid_argument("Expected a 512 KiB ROM image");
    cart_ram_version_ = (cart_ram_data_ == CowCartRam::blank()->data()) ? 1u : next_cart_ram_id();
    rom_page_offsets_.fill(-1);
    for (unsigned slot = 0; slot < 3; ++slot) update_rom_slot(slot);
    update_ram_pages();
}
void Memory::update_rom_slot(unsigned slot) noexcept {
    const bool mapped = !(memory_control_ & 0x40) && !(slot == 2 && (mapper_control_ & 8));
    auto* pages = rom_page_offsets_.data() + slot * 16;
    for (int page = 0; page < 16; ++page)
        pages[page] = mapped ? banks_[slot] * 0x4000 + page * 0x400 : -1;
    if (slot == 0 && mapped) pages[0] = 0;
}
}
