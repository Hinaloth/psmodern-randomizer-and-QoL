// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "machine/console.h"
#include <memory>
#include <vector>

namespace psmodern::app {
// Captured at the first instruction boundary of the picture, alongside the
// widescreen snapshot. The image pointer keeps a live language switch from
// changing the tables used to interpret a previously completed frame.
struct RetroFrameSnapshot {
    std::uint64_t captured_cycle=0;
    std::shared_ptr<const Memory::Rom> rom;
    std::array<std::uint8_t,8192> ram{};
    std::array<std::uint8_t,0x4000> vram{};
    std::array<std::uint8_t,32> cram{};
    std::array<std::uint8_t,11> registers{};
};
struct CleanFrame {
    RetroFrameSnapshot state;
    Vdp::Picture native{}, background{};
    Vdp::WindowPalette palette{};
    // Rows of the native window name table during this picture's scanout.
    std::array<std::uint8_t,64*24> window_table{};
    std::uint64_t completed_cycle=0;
};

// Video ports reach this private scanout in cycle order. Only window data is
// withheld from its VRAM. Scene updates, sprites, scrolling and palette
// changes therefore reach exactly the pixels that had yet to be scanned.
class CleanBackground final : public Console::VideoObserver {
public:
    explicit CleanBackground(const Console& machine) { reset(machine); }
    void reset(const Console& machine);
    // Resynchronize at an in-game transition. A segment may have already
    // published this frame; keep that result valid until its next capture.
    void reseed(const Console& machine);
    void video_access(const Console& machine,PortAccess access,const RoutineEntry* writer,
                      std::uint16_t entry_sp) override;
    void capture(const Console& machine);
    const CleanFrame* shown() const;
private:
    struct PaletteRun {
        unsigned begin=0, end=0;
        std::uint16_t value=0;
    };
    Vdp scene_;
    Vdp::PaletteScan palette_;
    std::uint64_t last_palette_dot_=0;
    std::vector<PaletteRun> drawing_runs_, completed_runs_;
    RetroFrameSnapshot next_;
    mutable CleanFrame shown_;
    std::shared_ptr<const Vdp::Picture> shown_native_, shown_bg_;
    std::vector<PaletteRun> shown_palette_runs_;
    Vdp::WindowPalette shown_palette_scan_{};
    bool shown_palette_from_scan_=false;
    mutable bool shown_materialized_=false;
    std::array<std::uint8_t,64*24> next_window_table_{};
    std::uint64_t window_frame_start_=0;
    unsigned next_window_row_=0;
    bool has_next_=false,has_shown_=false;
    bool diverged_=false, had_window_write_=false, had_active_cram_write_=false;
    void sample_window_rows(const Console& machine);
    void advance_palette(const Vdp& vdp, std::uint64_t target_cycle);
    void diverge(const Console& machine, std::uint64_t cycle);
    static void materialize_runs(const std::vector<PaletteRun>& runs, Vdp::WindowPalette& out);
    static void compress_runs(const Vdp::WindowPalette& src, std::vector<PaletteRun>& out);
};
}
