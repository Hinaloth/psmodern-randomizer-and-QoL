// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "hw/initial_state.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <tuple>

namespace psmodern {
class Vdp {
public:
    void sync(std::uint64_t cycle);
    // Only the presentation VDP records the two window ink colours as each
    // pixel is scanned. Its palette can change partway through a picture.
    using WindowPalette = std::array<std::uint16_t,256*192>;
    struct PaletteScan { WindowPalette drawing{}, completed{}; };
    void sync(std::uint64_t cycle,PaletteScan& scan);
    std::uint8_t read_data();
    std::uint8_t read_status(std::uint8_t open_bus);
    void write_data(std::uint8_t value);
    void write_control(std::uint8_t value);
    // A display-only copy can keep a scene tile while its bus still accepts
    // the window write at the same slot and advances its address normally.
    void retain_vram_data(std::uint8_t value);
    bool irq() const { return (frame_flag_ && (regs_[1] & 0x20)) || (line_flag_ && (regs_[0] & 0x10)); }
    std::uint8_t v_counter() const;
    std::uint8_t h_counter() const { return h_latch_; }
    void latch_h_counter();
    std::optional<std::uint64_t> next_irq() const;
    std::optional<std::uint64_t> next_irq_conservative() const;
    // Decode only a completed register command, without changing the latch.
    std::optional<unsigned> control_write_register(std::uint8_t value) const {
        return control_latch_ ? command_register(value) : std::nullopt;
    }
    // Exactly one of two consecutive control writes completes a command.
    std::optional<unsigned> control_pair_register(std::uint8_t first,std::uint8_t second) const {
        return command_register(control_latch_ ? first : second);
    }
    std::uint64_t cycle() const { return cycle_; }
    std::uint8_t line_counter() const { return line_counter_; }
    std::uint16_t dot() const { return static_cast<std::uint16_t>(((2*initial_state::vdp_dot + cycle_*3)/2)%342); }
    const auto& vram() const { return vram_.read(); }
    const auto& cram() const { return cram_; }
    const auto& registers() const { return regs_; }
    using Picture = std::array<std::uint8_t,256*192>;
    const Picture& picture() const { return completed_picture_.read(); }
    std::shared_ptr<const Picture> picture_shared() const { return completed_picture_.data; }
    std::uint64_t vram_version() const noexcept { return vram_.version; }
    std::uint64_t drawing_version() const noexcept { return drawing_picture_.version; }
    std::uint64_t picture_version() const noexcept { return completed_picture_.version; }
    std::uint64_t processed_dot() const { return processed_dot_; }
    std::uint8_t write_code() const { return code_; }
    bool control_latch() const { return control_latch_; }
    bool operator==(const Vdp&) const = default;
    bool equals_skip_proven(const Vdp& o, bool same_vram, bool same_drawing, bool same_completed) const {
        const auto scalars=[](const Vdp& v) {
            return std::tie(v.cram_,v.regs_,v.cycle_,v.address_,v.code_,v.buffer_,v.line_counter_,v.h_latch_,
                            v.control_latch_,v.frame_flag_,v.line_flag_,v.frame_visible_,
                            v.overflow_,v.collision_,v.horizontal_scroll_,v.vertical_scroll_,
                            v.collisions_,v.preparing_sprites_,v.prepared_sprites_,
                            v.evaluation_index_,v.evaluation_count_,v.prepared_count_,
                            v.evaluation_done_,v.overflow_pending_,v.write_pending_,v.read_pending_,
                            v.processed_dot_,v.tile_name_,v.tile_pattern_,v.tile_planes_,
                            v.background_,v.sprites_,v.fine_scroll_);
        };
        if (scalars(*this)!=scalars(o)) return false;
        if (!same_vram && !(vram_==o.vram_)) return false;
        if (!same_drawing && !(drawing_picture_==o.drawing_picture_)) return false;
        if (!same_completed && !(completed_picture_==o.completed_picture_)) return false;
        return true;
    }
private:
    std::optional<unsigned> command_register(std::uint8_t command) const {
        if ((command>>6)==2 && (command&15)<regs_.size()) return command&15;
        return {};
    }
    friend class Machine;
    friend class Console;
    friend struct VdpFixture;
    static std::uint64_t next_version() noexcept {
        static std::atomic<std::uint64_t> id{2};
        return id.fetch_add(1,std::memory_order_relaxed);
    }
    struct CowVram {
        using Storage = std::array<std::uint8_t, 0x4000>;
        std::shared_ptr<Storage> data;
        std::uint64_t version=1;
        CowVram() : data(blank()) {}
        CowVram& operator=(const Storage& rhs) {
            if (rhs == *blank()) { data = blank(); version = 1; }
            else {
                if (data.use_count() > 1) data = std::make_shared<Storage>(rhs);
                else *data = rhs;
                version = next_version();
            }
            return *this;
        }
        static const std::shared_ptr<Storage>& blank() {
            static const auto empty = std::make_shared<Storage>();
            return empty;
        }
        const Storage& read() const { return *data; }
        Storage& write() {
            if (data.use_count() > 1) data = std::make_shared<Storage>(*data);
            version = next_version();
            return *data;
        }
        std::uint8_t operator[](std::size_t i) const { return (*data)[i]; }
        const std::uint8_t* ptr() const { return data->data(); }
        bool operator==(const CowVram& o) const { return data == o.data || *data == *o.data; }
    };
    CowVram vram_{};
    std::array<std::uint8_t, 32> cram_ = initial_state::cram;
    std::array<std::uint8_t, 11> regs_ = initial_state::vdp_registers;
    std::uint64_t cycle_ = initial_state::cpu_cycle;
    std::uint16_t address_ = initial_state::vdp_address;
    std::uint8_t code_ = initial_state::vdp_code, buffer_ = initial_state::vdp_buffer,
        line_counter_ = initial_state::vdp_line_counter, h_latch_ = initial_state::h_latch;
    bool control_latch_ = false, frame_flag_ = initial_state::vdp_frame_flag, line_flag_ = false;
    bool frame_visible_ = initial_state::vdp_frame_flag;
    // Derived host cache, never part of hardware equivalence. The forecast
    // remains valid between events; source changes invalidate it explicitly.
    struct IrqCache {
        bool valid=false;
        std::optional<std::uint64_t> event;
        bool operator==(const IrqCache&) const { return true; }
    };
    mutable IrqCache irq_cache_;
    // Host sync-deadline hook: owned by Console, never copied into standalone
    // snapshots, and preserved on assignment into a Console-owned Vdp.
    struct DeadlineHook {
        std::uint64_t* target=nullptr;
        const std::uint64_t* console_cycle=nullptr;
        Vdp* chip=nullptr;
        DeadlineHook()=default;
        DeadlineHook(const DeadlineHook&) noexcept {}
        DeadlineHook& operator=(const DeadlineHook&) {
            if (target) {
                *target=0;
                if (chip->cycle()<*console_cycle) chip->sync(*console_cycle);
            }
            return *this;
        }
        DeadlineHook(DeadlineHook&&) noexcept {}
        DeadlineHook& operator=(DeadlineHook&& source) { return *this=source; }
        bool operator==(const DeadlineHook&) const noexcept { return true; }
    };
    void bind_console(std::uint64_t* deadline, const std::uint64_t* cycle) noexcept {
        deadline_hook_.target=deadline;
        deadline_hook_.console_cycle=cycle;
        deadline_hook_.chip=this;
    }
    void invalidate_deadline() noexcept { if (deadline_hook_.target) *deadline_hook_.target=0; }
    struct Sprite {
        unsigned index=0, row=0, pattern=0;
        int x=0;
        std::array<std::uint8_t,4> planes{};
        bool operator==(const Sprite&) const = default;
    };
    struct CleanFrame {
        std::uint8_t in_hscroll=0, in_vscroll=0;
        unsigned in_prepared_count=0, in_eval_index=0, in_eval_count=0;
        bool in_eval_done=false, in_overflow_pending=false;
        std::array<Sprite,8> in_prepared_sprites{}, in_preparing_sprites{};
        std::uint16_t end_tile_name=0, end_tile_pattern=0;
        std::array<std::uint8_t,4> end_tile_planes{};
        std::array<Sprite,8> end_prepared_sprites{}, end_preparing_sprites{};
        unsigned end_prepared_count=0, end_eval_index=0, end_eval_count=0, end_fine_scroll=0;
        bool end_eval_done=false, end_overflow=false, end_collision=false, end_overflow_pending=false;
        bool end_line_has_collision=false;
        std::array<std::uint8_t,256> end_sprites{};
        std::array<bool,256> end_collisions{};
    };
    struct RenderCache {
        bool sprites_dirty=true;
        bool bg_all_64=false;
        bool line_has_collision=false;
        bool visual_dirty=true;
        bool clean_frame_valid=false;
        bool line0_clean_dot0=false;
        std::shared_ptr<CleanFrame> clean_frame;
        bool operator==(const RenderCache&) const { return true; }
    };
    RenderCache render_cache_;
    bool overflow_ = initial_state::vdp_overflow, collision_ = false;
    struct CowPicture {
        std::shared_ptr<Picture> data;
        std::uint64_t version=1;
        CowPicture() : data(blank()) {}
        static const std::shared_ptr<Picture>& blank() {
            static const auto empty=std::make_shared<Picture>();
            return empty;
        }
        const Picture& read() const { return *data; }
        Picture& write() {
            if (data.use_count()>1) data=std::make_shared<Picture>(*data);
            version=next_version();
            return *data;
        }
        bool operator==(const CowPicture& o) const { return data==o.data || *data==*o.data; }
    };
    CowPicture drawing_picture_{}, completed_picture_{};
    std::uint8_t horizontal_scroll_ = initial_state::vdp_registers[8];
    std::uint8_t vertical_scroll_ = initial_state::vdp_registers[9];
    std::array<bool,256> collisions_{};
    std::array<Sprite,8> preparing_sprites_{}, prepared_sprites_{};
    unsigned evaluation_index_=0, evaluation_count_=0, prepared_count_=0;
    bool evaluation_done_=false, overflow_pending_=false;
    enum class Write { none, vram, cram, retain };
    Write write_pending_ = Write::none;
    bool read_pending_ = false;
    // Pipeline state belongs to the snapshot, including partially fetched tiles.
    std::uint64_t processed_dot_ = 0;
    std::uint16_t tile_name_ = 0, tile_pattern_ = 0;
    std::array<std::uint8_t, 4> tile_planes_{};
    std::array<std::uint8_t, 256> background_{}, sprites_{};
    unsigned fine_scroll_ = 0;
    DeadlineHook deadline_hook_;
    template<bool sample> void sync_to(std::uint64_t cycle,PaletteScan* scan);
    template<bool sample> void sync_full_line(unsigned line,bool keep_bg,PaletteScan* scan);
    void cpu_slot();
    bool cpu_slot_available(unsigned line, unsigned dot) const;
    void fetch_background(unsigned line, unsigned dot);
    std::uint8_t pixel_color(unsigned x) const;
    template<bool sample> void sync_display_span(unsigned line,unsigned dot,unsigned end,PaletteScan* scan);
    void sync_hblank_span(unsigned line,unsigned dot,unsigned last);
    void evaluate_sprite(unsigned target_line);
    void evaluate_sprites(unsigned target_line, unsigned count);
    void fetch_sprites(unsigned dot);
    void fetch_all_sprites();
    void prepare_sprite_pixels();
};
}
