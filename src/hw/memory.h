// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hw/initial_state.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace psmodern {

class Memory {
public:
    enum class Kind { rom, cartridge_ram, ram, unmapped };
    struct Mapping { Kind kind; unsigned bank; bool operator==(const Mapping&) const = default; };
    using Rom = std::vector<std::uint8_t>;
    using CartridgeRam = std::array<std::uint8_t, 8192>;

    explicit Memory(std::shared_ptr<const Rom> rom, CartridgeRam cartridge_ram = {});
    Memory(const Memory& o)
        : rom_(o.rom_), ram_(o.ram_), cartridge_ram_(o.cartridge_ram_),
          cart_ram_data_(o.cart_ram_data_), banks_(o.banks_), mapper_control_(o.mapper_control_),
          memory_control_(o.memory_control_), cartridge_ram_dirty_(o.cartridge_ram_dirty_),
          cart_ram_version_(o.cart_ram_version_), rom_page_offsets_(o.rom_page_offsets_) {
        update_ram_pages();
    }
    Memory& operator=(const Memory& o) {
        if (this != &o) {
            rom_ = o.rom_; ram_ = o.ram_;
            cartridge_ram_ = o.cartridge_ram_; cart_ram_data_ = o.cart_ram_data_;
            banks_ = o.banks_; mapper_control_ = o.mapper_control_;
            memory_control_ = o.memory_control_; cartridge_ram_dirty_ = o.cartridge_ram_dirty_;
            cart_ram_version_ = o.cart_ram_version_; rom_page_offsets_ = o.rom_page_offsets_;
            update_ram_pages();
        }
        return *this;
    }
    Memory(Memory&& o) noexcept
        : rom_(std::move(o.rom_)), ram_(o.ram_),
          cartridge_ram_(std::move(o.cartridge_ram_)), cart_ram_data_(o.cart_ram_data_),
          banks_(o.banks_), mapper_control_(o.mapper_control_),
          memory_control_(o.memory_control_), cartridge_ram_dirty_(o.cartridge_ram_dirty_),
          cart_ram_version_(o.cart_ram_version_), rom_page_offsets_(o.rom_page_offsets_) {
        update_ram_pages();
        o.reset_moved_from();
    }
    Memory& operator=(Memory&& o) noexcept {
        if (this != &o) {
            rom_ = std::move(o.rom_); ram_ = o.ram_;
            cartridge_ram_ = std::move(o.cartridge_ram_); cart_ram_data_ = o.cart_ram_data_;
            banks_ = o.banks_; mapper_control_ = o.mapper_control_;
            memory_control_ = o.memory_control_; cartridge_ram_dirty_ = o.cartridge_ram_dirty_;
            cart_ram_version_ = o.cart_ram_version_; rom_page_offsets_ = o.rom_page_offsets_;
            update_ram_pages();
            o.reset_moved_from();
        }
        return *this;
    }

    const std::uint8_t* read_page(std::uint16_t address) const noexcept {
        const auto offset = rom_page_offsets_[address >> 10];
        if (offset >= 0) {
            // A mutable alias may replace or resize the vector between reads.
            const auto* base = rom_data();
            return base ? base + offset : nullptr;
        }
        if (address >= 0xc000) return ram_pages_[(address >> 10) & 15u];
        if (address >= 0x8000 && !(memory_control_ & 0x40) && (mapper_control_ & 0x08))
            return cart_ram_data_ + (address & 0x1c00u);
        return nullptr;
    }
    std::uint8_t read(std::uint16_t address) const {
        if (const auto* page = read_page(address)) [[likely]]
            return page[address & 0x3ffu];
        return 0xff;
    }
    Mapping mapping(std::uint16_t address) const {
        if (address >= 0xc000) return {(memory_control_ & 0x10) ? Kind::unmapped : Kind::ram, 0};
        if (memory_control_ & 0x40) return {Kind::unmapped, 0};
        if (address >= 0x8000 && (mapper_control_ & 0x08)) return {Kind::cartridge_ram, 0};
        if (!rom_data()) return {Kind::unmapped, 0};
        const unsigned bank = address < 0x0400 ? 0u : banks_[address >> 14];
        return {Kind::rom, bank};
    }
    void write(std::uint16_t address, std::uint8_t value) {
        if (address >= 0xc000) {
            if (!(memory_control_ & 0x10)) ram_[address & 0x1fff] = value;
            if (address >= 0xfffc && !(memory_control_ & 0x40)) [[unlikely]] {
                // Only bit 3 maps slot 2 to RAM. Bit 2 selects a 16 KiB bank,
                // absent on the 8 KiB chip; the remaining features are outside
                // this cartridge's observed use. All bits still write through.
                if (address == 0xfffc) {
                    const auto changed = mapper_control_ ^ value;
                    mapper_control_ = value;
                    if (changed & 8) update_rom_slot(2);
                } else {
                    const unsigned slot = address - 0xfffd;
                    const auto bank = static_cast<std::uint8_t>(value & 31);
                    if (banks_[slot] != bank) {
                        banks_[slot] = bank;
                        update_rom_slot(slot);
                    }
                }
            }
        } else if (address >= 0x8000 && !(memory_control_ & 0x40) && (mapper_control_ & 0x08)) {
            const auto idx = address & 0x1fff;
            if (cart_ram_data_[idx] != value) {
                auto& dst = cartridge_ram_.write();
                cart_ram_data_ = dst.data();
                dst[idx] = value;
                cartridge_ram_dirty_ = true;
                cart_ram_version_ = next_cart_ram_id();
            }
        }
    }
    const std::uint8_t* rom_data() const noexcept {
        return rom_ && rom_->size() == 512 * 1024 ? rom_->data() : nullptr;
    }
    const std::uint8_t* cart_ram_data() const { return cart_ram_data_; }
    std::uint64_t cart_ram_version() const noexcept { return cart_ram_version_; }
    const std::array<std::uint8_t, 3>& banks() const { return banks_; }
    std::uint8_t mapper_control() const { return mapper_control_; }
    void set_memory_control(std::uint8_t value) {
        const auto changed = static_cast<std::uint8_t>(memory_control_ ^ value);
        memory_control_ = value;
        if (changed & 0x10) update_ram_pages();
        if (changed & 0x40)
            for (unsigned slot = 0; slot < 3; ++slot) update_rom_slot(slot);
    }
    std::uint8_t memory_control() const { return memory_control_; }
    bool io_enabled() const { return !(memory_control_ & 0x04); }
    const auto& ram() const { return ram_; }
    const CartridgeRam& cartridge_ram() const { return cartridge_ram_.read(); }
    bool cartridge_ram_dirty() const { return cartridge_ram_dirty_; }
    void clear_cartridge_ram_dirty() { cartridge_ram_dirty_ = false; }
    // The cartridge image (tests: the opcode check compares game images).
    const std::shared_ptr<const Rom>& image() const { return rom_; }
    bool operator==(const Memory& o) const {
        return rom_ == o.rom_ && ram_ == o.ram_ && cartridge_ram_ == o.cartridge_ram_ &&
               banks_ == o.banks_ && mapper_control_ == o.mapper_control_ &&
               memory_control_ == o.memory_control_ && cartridge_ram_dirty_ == o.cartridge_ram_dirty_;
    }

private:
    friend class Machine;
    friend class Console;
    struct CowCartRam {
        std::shared_ptr<CartridgeRam> data;
        CowCartRam() : data(blank()) {}
        explicit CowCartRam(const CartridgeRam& init) {
            if (init == *blank()) data = blank();
            else data = std::make_shared<CartridgeRam>(init);
        }
        static const std::shared_ptr<CartridgeRam>& blank() {
            static const auto empty = std::make_shared<CartridgeRam>();
            return empty;
        }
        const CartridgeRam& read() const { return *data; }
        CartridgeRam& write() {
            if (data.use_count() > 1) data = std::make_shared<CartridgeRam>(*data);
            return *data;
        }
        bool operator==(const CowCartRam& o) const { return data == o.data || *data == *o.data; }
    };
    static std::uint64_t next_cart_ram_id() noexcept {
        static std::atomic<std::uint64_t> id{2};
        return id.fetch_add(1, std::memory_order_relaxed);
    }
    void reset_moved_from() noexcept {
        rom_.reset();
        cartridge_ram_ = CowCartRam{};
        cart_ram_data_ = cartridge_ram_.read().data();
        cart_ram_version_ = 1;
        cartridge_ram_dirty_ = false;
        update_ram_pages();
    }
    void replace_rom_image(std::shared_ptr<const Rom> image) noexcept {
        rom_ = std::move(image);
    }
    void update_rom_slot(unsigned slot) noexcept;
    void update_ram_pages() noexcept {
        if (memory_control_ & 0x10) {
            for (unsigned p = 48; p < 64; ++p) ram_pages_[p-48] = nullptr;
            return;
        }
        for (unsigned p = 0; p < 16; ++p) ram_pages_[p] = ram_.data() + (p & 7u) * 0x400u;
    }
    std::shared_ptr<const Rom> rom_;
    std::array<std::uint8_t, 8192> ram_=initial_state::work_ram();
    CowCartRam cartridge_ram_{};
    const std::uint8_t* cart_ram_data_ = cartridge_ram_.read().data();
    std::array<std::uint8_t, 3> banks_=initial_state::mapper_banks;
    std::uint8_t mapper_control_ = initial_state::mapper_control;
    std::uint8_t memory_control_ = initial_state::memory_control;
    bool cartridge_ram_dirty_ = false;
    std::uint64_t cart_ram_version_ = 1;
    std::array<std::int32_t, 64> rom_page_offsets_{};
    std::array<const std::uint8_t*, 16> ram_pages_{};
};
}
