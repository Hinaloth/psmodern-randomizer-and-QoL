// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw/memory.h"
#include <stdexcept>
#include <iostream>
#include <memory>

void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void run() {
    auto rom = std::make_shared<psmodern::Memory::Rom>(512 * 1024);
    for (unsigned bank = 0; bank < 32; ++bank)
        for (unsigned offset = 0; offset < 0x4000; ++offset)
            (*rom)[bank * 0x4000 + offset] = static_cast<std::uint8_t>(bank);
    psmodern::Memory memory(rom);
    check(memory.read(0xc000) == 0xab && memory.read(0xe000) == 0xab, "memory mapping");
    check(memory.read(0x0400) == 0 && memory.read(0x4000) == 1 && memory.read(0x8000) == 2, "memory mapping");
    memory.write(0xfffd, 0xff);
    check(memory.read(0xfffd) == 0xff && memory.read(0x03ff) == 0 && memory.read(0x0400) == 31, "memory mapping");
    memory.write(0xfffe, 0x22);
    memory.write(0xffff, 0x23);
    check(memory.read(0x4000) == 2 && memory.read(0x8000) == 3, "memory mapping");
    memory.write(0xc123, 0x42);
    check(memory.read(0xe123) == 0x42, "memory mapping");
    memory.write(0xfffc, 8);
    memory.write(0x8001, 0x5a);
    check(memory.cartridge_ram_dirty() && memory.read(0xa001) == 0x5a, "memory mapping");
    memory.clear_cartridge_ram_dirty();
    memory.write(0xfffc, 12);
    check(memory.read(0x8001) == 0x5a && !memory.cartridge_ram_dirty(), "memory mapping");
    memory.write(0x8001, 0x5a);
    check(!memory.cartridge_ram_dirty(), "memory mapping");
    memory.write(0xfffc, 0);
    check(memory.read(0x8000) == 3, "memory mapping");
    for (unsigned reg=0xfffc; reg<=0xffff; ++reg) {
        memory.write(static_cast<std::uint16_t>(reg),0x9b);
        check(memory.read(static_cast<std::uint16_t>(reg))==0x9b, "mapper write-through");
        check(memory.read(static_cast<std::uint16_t>(reg-0x2000))==0x9b, "mapper RAM mirror");
    }
    psmodern::Memory::CartridgeRam saved{}; saved[0x1fff]=0x72;
    psmodern::Memory saved_memory(rom,saved);
    saved_memory.write(0xfffc,8);
    check(saved_memory.read(0x9fff)==0x72 && saved_memory.read(0xbfff)==0x72,"cartridge image and mirrors");
    check(!saved_memory.cartridge_ram_dirty(),"loaded cartridge RAM is clean");
    saved_memory.write(0xbfff,0x71);
    check(saved_memory.cartridge_ram()[0x1fff]==0x71 && saved_memory.cartridge_ram_dirty(),"cartridge image output");
    saved_memory.set_memory_control(0x50);
    check(saved_memory.read(0xc000)==0xff && saved_memory.read(0x8000)==0xff,"disabled RAM and cartridge");
    saved_memory.set_memory_control(0);
    check(saved_memory.read(0xc000)==0xab && saved_memory.read(0x9fff)==0x71,"re-enable memory");

    // Check the actual 1 KiB page offsets, including bank changes hidden
    // behind cartridge RAM. The first page always belongs to bank zero.
    psmodern::Memory paged(rom);
    for (unsigned bank=0;bank<32;++bank) {
        const std::array<unsigned,3> banks{bank,31-bank,bank^15};
        paged.write(0xfffc,8);
        for (unsigned slot=0;slot<3;++slot)
            paged.write(static_cast<std::uint16_t>(0xfffd+slot),static_cast<std::uint8_t>(banks[slot]));
        paged.set_memory_control(0x40);
        check(!paged.read_page(0) && !paged.read_page(0xbfff),"disabled cartridge exposes no pages");
        paged.set_memory_control(0);
        check(paged.read_page(0xa000)==paged.cartridge_ram().data(),"slot two still mirrors cartridge RAM");
        paged.write(0xfffc,0);
        const auto copy=paged;
        for (unsigned page=0;page<48;++page) {
            const unsigned mapped_bank=page==0 ? 0 : banks[page/16];
            const auto* expected=rom->data()+mapped_bank*0x4000+(page%16)*0x400;
            const auto address=static_cast<std::uint16_t>(page*0x400+0x3ff);
            check(paged.read_page(address)==expected && copy.read_page(address)==expected,
                  "all ROM pages retain the selected bank and in-bank offset");
        }
    }

    psmodern::Memory moved(std::move(saved_memory));
    using Kind=psmodern::Memory::Kind;
    check(saved_memory.mapping(0).kind==Kind::unmapped && saved_memory.read(0)==0xff,
          "moving leaves the source without a ROM");
    const auto source_slot=saved_memory.mapping(0x8000).kind;
    check((source_slot==Kind::cartridge_ram && saved_memory.read(0x8000)==0) ||
          (source_slot==Kind::unmapped && saved_memory.read(0x8000)==0xff),
          "moving leaves the source cartridge RAM mapping consistent");
    check(moved.read(0x9fff)==0x71,"moving preserves cartridge RAM in the destination");
    psmodern::Memory::Rom(512*1024,0x51).swap(*rom);
    check(memory.read(0)==0x51 && memory.read(0x4000)==0x51,"ROM reads follow a replaced vector buffer");
    rom->clear();
    memory.write(0xfffd,5);
    check(memory.read(0x0400)==0xff && memory.mapping(0x0400).kind==Kind::unmapped,
          "a resized ROM cannot yield a cached address");
    rom->assign(512*1024,0x62);
    check(memory.read(0x0400)==0x62,"restoring the ROM size restores the mapped bytes");
}

int main() { try { run(); std::cout << "Memory tests passed.\n"; return 0; } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
