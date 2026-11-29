// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/clean_background.h"
#include "game/menu.h"
#include "hw/initial_state.h"
#include <algorithm>

namespace psmodern::app {
namespace {
constexpr unsigned dots_per_line=342;
constexpr unsigned frame_dots=262*dots_per_line;
constexpr unsigned pixel_dot=9;

void snapshot(const Console& machine,RetroFrameSnapshot& result) {
    result.captured_cycle=machine.cycles();
    result.rom=machine.memory().image();
    result.ram=machine.memory().ram();
    result.vram=machine.settled_vdp().vram();
    result.cram=machine.settled_vdp().cram();
    result.registers=machine.settled_vdp().registers();
}
bool window_write(const Console& machine,const RoutineEntry& unit,std::uint16_t entry_sp) {
    if (unit.bank!=0) return false;
    const auto stack_word=[&](unsigned offset) {
        return machine.peek(static_cast<std::uint16_t>(entry_sp+offset)) |
               (machine.peek(static_cast<std::uint16_t>(entry_sp+offset+1))<<8);
    };
    // The opening caption (01:436C) uses the same row copier as windows.
    // During the data writes its return address follows the saved row count.
    if (unit==game::menu::row_drawer_unit && stack_word(2)==0x437D) return false;
    // The alternate dialogue's page clear calls the general VRAM fill.
    // All other users of the fill, including clearing a scene, draw normally.
    if (unit.address==0x0363) return stack_word(0)==0x33C6;
    // Direct port writers in the menu engine, including the cursor, glyph,
    // number, name, money and shop printers and the two rectangle drawers.
    return unit.address>=game::menu::cursor_blink_unit.address &&
           unit.address<=game::menu::save_under_unit.address;
}
std::uint16_t current_ink(const Vdp& vdp) {
    const auto& regs=vdp.registers();
    const auto& cram=vdp.cram();
    if (regs[1]&0x40) return static_cast<std::uint16_t>(cram[1] | (cram[2]<<6));
    const auto backdrop=cram[16+(regs[7]&15)];
    return static_cast<std::uint16_t>(backdrop | (backdrop<<6));
}
unsigned first_pixel_at_or_after(unsigned frame_dot) {
    if (frame_dot>=192*dots_per_line) return 256*192;
    const unsigned line=frame_dot/dots_per_line;
    const unsigned dot=frame_dot%dots_per_line;
    if (dot<pixel_dot) return line*256;
    if (dot<pixel_dot+256) return line*256+(dot-pixel_dot);
    return (line+1)*256;
}
}
void CleanBackground::materialize_runs(const std::vector<PaletteRun>& runs, Vdp::WindowPalette& out) {
    out.fill(0);
    for (const auto& r:runs) std::fill(out.begin()+r.begin,out.begin()+r.end,r.value);
}
void CleanBackground::compress_runs(const Vdp::WindowPalette& src, std::vector<PaletteRun>& out) {
    out.clear();
    unsigned i=0;
    const unsigned n=static_cast<unsigned>(src.size());
    while (i<n) {
        const auto v=src[i];
        unsigned j=i+1;
        while (j<n && src[j]==v) ++j;
        if (v!=0) out.push_back({i,j,v});
        i=j;
    }
}
void CleanBackground::advance_palette(const Vdp& vdp, std::uint64_t target_cycle) {
    const auto target_dot=(2*initial_state::vdp_dot+3*target_cycle)/2;
    auto pos=last_palette_dot_+1;
    if (pos>target_dot) return;
    const auto ink=current_ink(vdp);
    while (pos<=target_dot) {
        const auto frame_base=(pos/frame_dots)*frame_dots;
        const auto seg_end=std::min(target_dot,frame_base+frame_dots-1);
        if (pos==frame_base) {
            completed_runs_.swap(drawing_runs_);
            drawing_runs_.clear();
        }
        const unsigned px_begin=first_pixel_at_or_after(static_cast<unsigned>(pos-frame_base));
        const unsigned px_end=first_pixel_at_or_after(static_cast<unsigned>(seg_end-frame_base+1));
        if (px_begin<px_end) {
            if (!drawing_runs_.empty() && drawing_runs_.back().end==px_begin && drawing_runs_.back().value==ink)
                drawing_runs_.back().end=px_end;
            else
                drawing_runs_.push_back({px_begin,px_end,ink});
        }
        pos=seg_end+1;
    }
    last_palette_dot_=target_dot;
}
void CleanBackground::diverge(const Console& machine, std::uint64_t cycle) {
    const auto& vdp=machine.settled_vdp();
    advance_palette(vdp,cycle);
    materialize_runs(completed_runs_,palette_.completed);
    materialize_runs(drawing_runs_,palette_.drawing);
    scene_=vdp;
    diverged_=true;
}
void CleanBackground::reset(const Console& machine) {
    has_shown_=false;
    shown_materialized_=false;
    diverged_=false;
    had_window_write_=false;
    had_active_cram_write_=false;
    drawing_runs_.clear();
    completed_runs_.clear();
    palette_={};
    reseed(machine);
}
void CleanBackground::reseed(const Console& machine) {
    const auto& vdp=machine.settled_vdp();
    if (diverged_) {
        compress_runs(palette_.completed,completed_runs_);
        compress_runs(palette_.drawing,drawing_runs_);
        diverged_=false;
    }
    had_window_write_=false;
    had_active_cram_write_=false;
    last_palette_dot_=vdp.processed_dot();
    // A live opt-in can start halfway through an already drawn picture.
    // Publish the first full pair after that fragment. Power-on, however,
    // supplies the start of the first picture and can show that very frame.
    has_next_=machine.cycles()%Console::frame_cycles==0;
    snapshot(machine,next_);
    window_frame_start_=machine.cycles()/Console::frame_cycles*Console::frame_cycles;
    next_window_row_=0;
}
void CleanBackground::sample_window_rows(const Console& machine) {
    // Native window writers target the table at 0x3800. Take the state at
    // the first scanline of each tile row, before the next port write
    // commits. The picture can show a partial tile when a write reaches the
    // VDP mid-row. Enhanced reveals its replacement with the complete row.
    constexpr unsigned line_cycles=Console::frame_cycles/262, stride=64;
    const auto& vdp=machine.settled_vdp();
    if (vdp.cycle()<window_frame_start_) return;
    const auto elapsed=vdp.cycle()-window_frame_start_;
    while (next_window_row_<next_window_table_.size()/stride && elapsed>=8*next_window_row_*line_cycles) {
        const auto offset=stride*next_window_row_++;
        std::copy_n(vdp.vram().begin()+0x3800+offset,stride,next_window_table_.begin()+offset);
    }
}
void CleanBackground::video_access(const Console& machine,PortAccess access,const RoutineEntry* writer,
                                   std::uint16_t entry_sp) {
    const bool control=(access.port&1)!=0;
    if (!diverged_) {
        constexpr unsigned line_cycles=Console::frame_cycles/262;
        if (next_window_row_<24 && access.cycle>=window_frame_start_+8*next_window_row_*line_cycles)
            sample_window_rows(machine);
        if (!access.write) return;
        const auto& vdp=machine.vdp_unsettled();
        if (control) {
            if (vdp.control_latch() && (access.value&0xc0)==0x80) {
                const unsigned reg=access.value&15;
                if (reg==1 || reg==7) advance_palette(vdp,access.cycle);
            }
            return;
        }
        if (writer && window_write(machine,*writer,entry_sp)) {
            diverge(machine,access.cycle);
            scene_.retain_vram_data(access.value);
            had_window_write_=true;
            return;
        }
        if (vdp.write_code()==3) {
            advance_palette(vdp,access.cycle);
            const auto target_dot=(2*initial_state::vdp_dot+3*access.cycle)/2;
            const unsigned line=static_cast<unsigned>((target_dot/dots_per_line)%262);
            const unsigned dot=static_cast<unsigned>(target_dot%dots_per_line);
            if (line<192 || (line==261 && dot>=320)) {
                diverge(machine,access.cycle);
                scene_.write_data(access.value);
                had_active_cram_write_=true;
                return;
            }
        }
        return;
    }
    constexpr unsigned line_cycles=Console::frame_cycles/262;
    if (next_window_row_<24 && access.cycle>=window_frame_start_+8*next_window_row_*line_cycles)
        sample_window_rows(machine);
    scene_.sync(access.cycle,palette_);
    if (!access.write) {
        if (control) (void)scene_.read_status(access.value);
        else (void)scene_.read_data();
    } else if (control) scene_.write_control(access.value);
    else if (writer && window_write(machine,*writer,entry_sp)) {
        scene_.retain_vram_data(access.value);
        had_window_write_=true;
    } else {
        if (scene_.write_code()==3) {
            const auto target_dot=(2*initial_state::vdp_dot+3*access.cycle)/2;
            const unsigned line=static_cast<unsigned>((target_dot/dots_per_line)%262);
            const unsigned dot=static_cast<unsigned>(target_dot%dots_per_line);
            if (line<192 || (line==261 && dot>=320)) had_active_cram_write_=true;
        }
        scene_.write_data(access.value);
    }
}
void CleanBackground::capture(const Console& machine) {
    const auto& vdp=machine.settled_vdp();
    if (diverged_) scene_.sync(vdp.cycle(),palette_);
    else advance_palette(vdp,vdp.cycle());
    sample_window_rows(machine);
    has_shown_=has_next_;
    if (has_shown_) {
        shown_.state=std::move(next_);
        shown_.completed_cycle=machine.cycles();
        shown_.window_table=next_window_table_;
        shown_native_=vdp.picture_shared();
        shown_bg_=diverged_ ? scene_.picture_shared() : shown_native_;
        if (diverged_) {
            shown_palette_scan_=palette_.completed;
            shown_palette_from_scan_=true;
        } else {
            shown_palette_runs_=completed_runs_;
            shown_palette_from_scan_=false;
        }
        shown_materialized_=false;
    }
    if (diverged_ && !had_window_write_ && !had_active_cram_write_ && scene_==vdp) {
        compress_runs(palette_.completed,completed_runs_);
        compress_runs(palette_.drawing,drawing_runs_);
        last_palette_dot_=vdp.processed_dot();
        diverged_=false;
    }
    had_window_write_=false;
    had_active_cram_write_=false;
    snapshot(machine,next_);
    window_frame_start_=machine.cycles()/Console::frame_cycles*Console::frame_cycles;
    next_window_row_=0;
    has_next_=true;
}
const CleanFrame* CleanBackground::shown() const {
    if (!has_shown_) return nullptr;
    if (!shown_materialized_) {
        shown_.native=*shown_native_;
        shown_.background=*shown_bg_;
        if (shown_palette_from_scan_) shown_.palette=shown_palette_scan_;
        else materialize_runs(shown_palette_runs_,shown_.palette);
        shown_materialized_=true;
    }
    return &shown_;
}
}
