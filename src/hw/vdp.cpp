// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw/vdp.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#include <immintrin.h>
#define PSMODERN_VDP_X86_SIMD 1
#endif

namespace psmodern {
std::uint8_t Vdp::read_data() {
    control_latch_=false;
    auto value=buffer_; read_pending_=true;
    return value;
}
std::uint8_t Vdp::read_status(std::uint8_t open_bus) {
    // Inference from community source: MesenCE ReadPort supplies open-bus low
    // bits in mode 4. This is not a hardware measurement or a ROM observation.
    auto value=static_cast<std::uint8_t>((frame_visible_ ? 0x80 : 0) | (overflow_ ? 0x40 : 0) |
        (collision_ ? 0x20 : 0) | (open_bus & 0x1f));
    frame_flag_=frame_visible_=line_flag_=overflow_=collision_=control_latch_=false;
    irq_cache_.valid=false;
    invalidate_deadline();
    return value;
}
void Vdp::write_data(std::uint8_t value) {
    control_latch_=false; buffer_=value;
    write_pending_=code_==3 ? Write::cram : Write::vram;
    render_cache_.line0_clean_dot0=false;
}
void Vdp::retain_vram_data(std::uint8_t value) {
    write_data(value);
    if (write_pending_==Write::vram) write_pending_=Write::retain;
}
void Vdp::write_control(std::uint8_t value) {
    if (!control_latch_) { address_=(address_&0x3f00)|value; control_latch_=true; return; }
    control_latch_=false; code_=value>>6; address_=(address_&0xff)|((value&0x3f)<<8);
    if (code_==0) read_pending_=true;
    else if (code_==2 && (value&15)<regs_.size()) {
        const unsigned reg=value&15;
        const auto val=static_cast<std::uint8_t>(address_&0xff);
        if (regs_[reg]!=val) {
            regs_[reg]=val;
            if (reg<=9) { render_cache_.visual_dirty=true; render_cache_.line0_clean_dot0=false; }
            if (reg==0 || reg==1 || reg==10) { irq_cache_.valid=false; invalidate_deadline(); }
        }
    }
}
}

namespace psmodern {
namespace {
constexpr std::uint64_t dots_per_line=342;
// One event at dot 315 sets the frame flag (pending and readable), advances the
// V counter and records sprite overflow; the line counter follows one CPU cycle
// later. Port accesses are at T3 and the H latch sees TH three dots later, so a
// latched H count h was taken at dot 2h-3 (or 2h-2) of the T3 access.
constexpr std::uint64_t irq_dot=315, scroll_dot=313, line_dot=317, vcounter_dot=315, visible_dot=315;
constexpr unsigned h_latch_delay=3;
constexpr std::uint64_t pixel_dot=9;
// CPU cycle 0 is VDP dot 1. One T-state advances three half-dots.
constexpr std::uint64_t cpu_at_dot(std::uint64_t dot) {
    return (2*dot-2*initial_state::vdp_dot+2)/3;
}
struct PlaneLut {
    std::array<std::uint64_t,256> normal{};
    std::array<std::uint64_t,256> flipped{};
    constexpr PlaneLut() {
        for (unsigned byte=0;byte<256;++byte) {
            std::uint64_t n=0, f=0;
            for (unsigned px=0;px<8;++px) {
                n|=static_cast<std::uint64_t>((byte>>(7-px))&1)<<(px*8);
                f|=static_cast<std::uint64_t>((byte>>px)&1)<<(px*8);
            }
            normal[byte]=n;
            flipped[byte]=f;
        }
    }
};
constexpr PlaneLut plane_lut{};
#if defined(PSMODERN_VDP_X86_SIMD)
bool has_sse41() {
    static const bool supported=[] {
        unsigned a=0,b=0,c=0,d=0;
        if (!__get_cpuid(1,&a,&b,&c,&d)) return false;
        return ((c & (1u<<9))!=0) && ((c & (1u<<19))!=0);
    }();
    return supported;
}
__attribute__((target("ssse3,sse4.1")))
void render_line_bg_sse41(const std::uint8_t* vram, const std::uint8_t* cram, std::uint8_t* row_out,
                          unsigned line, unsigned scroll_col, unsigned fine_scroll, unsigned name_base,
                          unsigned mask01, unsigned mask23, bool v_lock,
                          unsigned y_scroll, unsigned y_row_scroll, unsigned y_row_lock,
                          std::uint8_t backdrop, bool left_mask,
                          std::uint16_t& tile_name, std::uint16_t& tile_pattern, std::array<std::uint8_t,4>& tile_planes) {
    if (fine_scroll) std::memset(row_out,backdrop,fine_scroll);
    const __m128i c0=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram));
    const __m128i c1=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram+16));
    std::uint16_t tn=0, tp=0;
    std::uint8_t p0=0, p1=0, p2=0, p3=0;
    for (unsigned column=0;column<32;++column) {
        const unsigned x=(column-scroll_col)&31u;
        const bool locked=v_lock && column>=24;
        const unsigned y=locked ? line : y_scroll;
        const unsigned table=name_base | (locked ? y_row_lock : y_row_scroll) | (x<<1);
        tn=static_cast<std::uint16_t>(vram[table] | (vram[table+1]<<8));
        const unsigned row=(tn&0x400) ? 7u-(y&7u) : (y&7u);
        tp=static_cast<std::uint16_t>((tn&0x1ffu)*32u+row*4u);
        const unsigned a01=tp&mask01;
        p0=vram[a01]; p1=vram[a01+1];
        const unsigned a23=tp&mask23;
        p2=vram[a23+2]; p3=vram[a23+3];
        const unsigned base_x=column*8u+fine_scroll;
        if (base_x<256u) {
            std::uint64_t out8;
            if ((p0 | p1 | p2 | p3)==0) {
                const auto c=cram[(tn&0x800) ? 16 : 0];
                out8=static_cast<std::uint64_t>(c)*0x0101010101010101ull;
            } else {
                const auto& lut=(tn&0x200) ? plane_lut.flipped : plane_lut.normal;
                const std::uint64_t colors=lut[p0] | (lut[p1]<<1) | (lut[p2]<<2) | (lut[p3]<<3);
                const __m128i idx=_mm_cvtsi64_si128(static_cast<long long>(colors));
                const __m128i px=_mm_shuffle_epi8((tn&0x800) ? c1 : c0, idx);
                out8=static_cast<std::uint64_t>(_mm_cvtsi128_si64(px));
            }
            if (base_x+8u<=256u) std::memcpy(row_out+base_x,&out8,8);
            else std::memcpy(row_out+base_x,&out8,256u-base_x);
        }
    }
    if (left_mask) std::memset(row_out,backdrop,8);
    tile_name=tn; tile_pattern=tp;
    tile_planes[0]=p0; tile_planes[1]=p1; tile_planes[2]=p2; tile_planes[3]=p3;
}
__attribute__((target("ssse3,sse4.1")))
void render_line_bg_sprites_sse41(const std::uint8_t* vram, const std::uint8_t* cram,
                                  const std::uint8_t* sprites, std::uint8_t* row_out,
                                  unsigned line, unsigned scroll_col, unsigned fine_scroll, unsigned name_base,
                                  unsigned mask01, unsigned mask23, bool v_lock,
                                  unsigned y_scroll, unsigned y_row_scroll, unsigned y_row_lock,
                                  std::uint8_t backdrop, bool left_mask,
                                  std::uint16_t& tile_name, std::uint16_t& tile_pattern, std::array<std::uint8_t,4>& tile_planes) {
    for (unsigned x=0;x<fine_scroll;++x)
        row_out[x]=sprites[x] ? cram[16+sprites[x]] : backdrop;
    const __m128i c0=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram));
    const __m128i c1=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram+16));
    const __m128i v_zero=_mm_setzero_si128();
    std::uint16_t tn=0, tp=0;
    std::uint8_t p0=0, p1=0, p2=0, p3=0;
    for (unsigned column=0;column<32;++column) {
        const unsigned x=(column-scroll_col)&31u;
        const bool locked=v_lock && column>=24;
        const unsigned y=locked ? line : y_scroll;
        const unsigned table=name_base | (locked ? y_row_lock : y_row_scroll) | (x<<1);
        tn=static_cast<std::uint16_t>(vram[table] | (vram[table+1]<<8));
        const unsigned row=(tn&0x400) ? 7u-(y&7u) : (y&7u);
        tp=static_cast<std::uint16_t>((tn&0x1ffu)*32u+row*4u);
        const unsigned a01=tp&mask01;
        p0=vram[a01]; p1=vram[a01+1];
        const unsigned a23=tp&mask23;
        p2=vram[a23+2]; p3=vram[a23+3];
        const unsigned base_x=column*8u+fine_scroll;
        if (base_x<256u) {
            std::uint64_t sp8=0;
            const bool full=(base_x+8u<=256u);
            if (full) std::memcpy(&sp8,sprites+base_x,8);
            else std::memcpy(&sp8,sprites+base_x,256u-base_x);
            std::uint64_t out8;
            if (!sp8 && (p0 | p1 | p2 | p3)==0) {
                const auto c=cram[(tn&0x800) ? 16 : 0];
                out8=static_cast<std::uint64_t>(c)*0x0101010101010101ull;
            } else {
                const auto& lut=(tn&0x200) ? plane_lut.flipped : plane_lut.normal;
                const std::uint64_t colors=lut[p0] | (lut[p1]<<1) | (lut[p2]<<2) | (lut[p3]<<3);
                const __m128i idx=_mm_cvtsi64_si128(static_cast<long long>(colors));
                __m128i px=_mm_shuffle_epi8((tn&0x800) ? c1 : c0, idx);
                if (sp8) {
                    const __m128i sp_v=_mm_cvtsi64_si128(static_cast<long long>(sp8));
                    const __m128i sp_col=_mm_shuffle_epi8(c1,sp_v);
                    const __m128i sp_zero=_mm_cmpeq_epi8(sp_v,v_zero);
                    if (tn&0x1000) {
                        const __m128i bg_zero=_mm_cmpeq_epi8(idx,v_zero);
                        const __m128i use_sp=_mm_andnot_si128(sp_zero,bg_zero);
                        px=_mm_blendv_epi8(px,sp_col,use_sp);
                    } else {
                        px=_mm_blendv_epi8(sp_col,px,sp_zero);
                    }
                }
                out8=static_cast<std::uint64_t>(_mm_cvtsi128_si64(px));
            }
            if (full) std::memcpy(row_out+base_x,&out8,8);
            else std::memcpy(row_out+base_x,&out8,256u-base_x);
        }
    }
    if (left_mask) std::memset(row_out,backdrop,8);
    tile_name=tn; tile_pattern=tp;
    tile_planes[0]=p0; tile_planes[1]=p1; tile_planes[2]=p2; tile_planes[3]=p3;
}
__attribute__((target("ssse3,sse4.1")))
void composite_sprites_sse41(const std::uint8_t* background, const std::uint8_t* sprites,
                             const std::uint8_t* cram, std::uint8_t* row_out,
                             std::uint8_t backdrop, unsigned masked, unsigned count) {
    const __m128i c0=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram));
    const __m128i c1=_mm_loadu_si128(reinterpret_cast<const __m128i*>(cram+16));
    const __m128i v_zero=_mm_setzero_si128();
    const __m128i v_mask15=_mm_set1_epi8(0x0f);
    const __m128i v_bit4=_mm_set1_epi8(0x10);
    const __m128i v_bit5=_mm_set1_epi8(0x20);
    const __m128i v_64=_mm_set1_epi8(64);
    const __m128i v_backdrop=_mm_set1_epi8(static_cast<char>(backdrop));
    for (unsigned x=0;x<count;x+=16) {
        const __m128i bg=_mm_loadu_si128(reinterpret_cast<const __m128i*>(background+x));
        const __m128i sp=_mm_loadu_si128(reinterpret_cast<const __m128i*>(sprites+x));
        const __m128i bg_lo=_mm_and_si128(bg,v_mask15);
        const __m128i col0=_mm_shuffle_epi8(c0,bg_lo);
        const __m128i col1=_mm_shuffle_epi8(c1,bg_lo);
        const __m128i pal_mask=_mm_cmpeq_epi8(_mm_and_si128(bg,v_bit4),v_bit4);
        __m128i bg_col=_mm_blendv_epi8(col0,col1,pal_mask);
        const __m128i is_64=_mm_cmpeq_epi8(bg,v_64);
        bg_col=_mm_blendv_epi8(bg_col,v_backdrop,is_64);
        const __m128i sp_col=_mm_shuffle_epi8(c1,sp);
        const __m128i sp_nz=_mm_cmpeq_epi8(sp,v_zero);
        const __m128i bg_nprio=_mm_cmpeq_epi8(_mm_and_si128(bg,v_bit5),v_zero);
        const __m128i use_sp=_mm_andnot_si128(sp_nz,bg_nprio);
        const __m128i out=_mm_blendv_epi8(bg_col,sp_col,use_sp);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(row_out+x),out);
    }
    if (masked) std::memset(row_out,backdrop,masked);
}
#endif
}
// Inference from community source: CE's shared write latch and command-prefetch request
// use the live address, with writes taking priority. Data-port read-ahead
// uses the same arbitration here (Inference from the buffered VRAM bus);
// CE instead refills immediately on data reads. Fast mixed/overrun access
// behavior has not been measured on SMS1 hardware.
void Vdp::cpu_slot() {
    if (write_pending_!=Write::none) {
        if (write_pending_==Write::cram) {
            const auto val=static_cast<std::uint8_t>(buffer_&0x3f);
            if (cram_[address_&31]!=val) {
                cram_[address_&31]=val;
                render_cache_.visual_dirty=true;
                render_cache_.line0_clean_dot0=false;
            }
        } else if (write_pending_==Write::vram) {
            if (vram_.ptr()[address_]!=buffer_) {
                vram_.write()[address_]=buffer_;
                render_cache_.visual_dirty=true;
                render_cache_.line0_clean_dot0=false;
            }
        }
        write_pending_=Write::none;
    } else if (read_pending_) {
        buffer_=vram_[address_];
        read_pending_=false;
    } else return;
    address_=(address_+1)&0x3fff;
}
bool Vdp::cpu_slot_available(unsigned line, unsigned dot) const {
    // Event dot is one past the bus slot: a slot at 2 completes at 3.
    if (!(dot&1)) return false;
    const unsigned bus=dot-1;
    if (!(regs_[1]&0x40)) return bus>=256 || bus%4==2;
    if (line>=192 && line!=261) {
        // The last blank line starts evaluating sprites for line zero.
        return !(line==260 && bus>=326) && (bus>=256 || bus%4==2);
    }
    if (bus<256) return line<192 ? bus%32==2 : (bus%8!=2 || !(bus&24));
    if (bus<264) return true;
    return (bus>=288 && bus<=296) || bus==322 || bus==324;
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((always_inline))
#endif
inline void Vdp::fetch_background(unsigned line, unsigned dot) {
    const unsigned bus=dot-1, column=bus/8;
    switch (bus&7) {
    case 0: {
        const unsigned scroll=(line<16 && (regs_[0]&0x40)) ? 0 : horizontal_scroll_;
        const unsigned x=(column-(scroll>>3))&31;
        const unsigned sy=(bus>=192 && (regs_[0]&0x80)) ? 0 : vertical_scroll_;
        // Hardware documentation: the 192-line name table always wraps at 224.
        const unsigned y=(line+sy)%224;
        const unsigned table=((regs_[2]&0x0e)<<10) |
            (((y/8)&((regs_[2]&1)?31:15))<<6) | (x<<1);
        tile_name_=vram_[table] | (vram_[table+1]<<8);
        const unsigned row=(tile_name_&0x400) ? 7-(y&7) : y&7;
        tile_pattern_=(tile_name_&0x1ff)*32+row*4;
        break;
    }
    case 4: {
        const unsigned address=tile_pattern_&((regs_[3]<<6)|0x3f);
        tile_planes_[0]=vram_[address]; tile_planes_[1]=vram_[address+1];
        break;
    }
    case 6: {
        const unsigned address=tile_pattern_&(((regs_[4]&7)<<11)|0x7ff);
        const auto p0=tile_planes_[0], p1=tile_planes_[1];
        const auto p2=vram_[address+2], p3=vram_[address+3];
        tile_planes_[2]=p2; tile_planes_[3]=p3;
        const unsigned base_x=column*8+fine_scroll_;
        if (base_x>=256) break;
        render_cache_.bg_all_64=false;
        const auto& lut=(tile_name_&0x200) ? plane_lut.flipped : plane_lut.normal;
        std::uint64_t colors=lut[p0] | (lut[p1]<<1) | (lut[p2]<<2) | (lut[p3]<<3);
        const std::uint64_t pal=(tile_name_&0x800) ? 0x1010101010101010ull : 0ull;
        if (tile_name_&0x1000) {
            const std::uint64_t nz=(colors | (colors>>1) | (colors>>2) | (colors>>3)) & 0x0101010101010101ull;
            colors|=(nz<<5);
        }
        colors|=pal;
        if constexpr (std::endian::native==std::endian::little) {
            if (base_x+8<=256) {
                std::memcpy(background_.data()+base_x,&colors,8);
            } else {
                const unsigned n=256-base_x;
                std::memcpy(background_.data()+base_x,&colors,n);
            }
        } else {
            for (unsigned px=0;px<8 && base_x+px<256;++px)
                background_[base_x+px]=static_cast<std::uint8_t>((colors>>(px*8))&0xff);
        }
        break;
    }
    }
}
std::uint8_t Vdp::pixel_color(unsigned x) const {
    unsigned color=16+(regs_[7]&15);
    if ((regs_[1]&0x40) && !((regs_[0]&0x20) && x<8)) {
        const auto bg=background_[x];
        if (bg!=64) color=bg&31;
        if (sprites_[x] && !(bg&32)) color=16+sprites_[x];
    }
    return cram_[color];
}
// Process dots [dot,end) inside the first 264 dots, before the next CPU
// transfer. Each tile is fetched before its first output pixel, and sprite
// Y evaluation feeds the following line, so the walks are independent.
template<bool sample>
void Vdp::sync_display_span(unsigned line,unsigned dot,unsigned end,PaletteScan* scan) {
    const bool display=(regs_[1]&0x40)!=0;
    const unsigned fetch_end=std::min(end,256u);
    if (dot<fetch_end) {
        const auto count_phase=[&](unsigned period,unsigned phase) {
            return (fetch_end+period-1-phase)/period-(dot+period-1-phase)/period;
        };
        if ((line<192 || line==261) && display) {
            evaluate_sprites((line+1)%262,2*(count_phase(8,3)-count_phase(32,3)));
            if (line<192) {
                for (unsigned tile=dot&~7u;tile<fetch_end;tile+=8) {
                    if (tile+1>=dot && tile+1<fetch_end) fetch_background(line,tile+1);
                    if (tile+5>=dot && tile+5<fetch_end) fetch_background(line,tile+5);
                    if (tile+7>=dot && tile+7<fetch_end) fetch_background(line,tile+7);
                }
            }
        } else {
            if (dot==1) { evaluation_index_=evaluation_count_=0; evaluation_done_=false; }
            evaluate_sprites((line+1)%262,2*count_phase(4,1));
        }
    }
    if (end<=pixel_dot) return;
    const unsigned first=std::max<unsigned>(dot,pixel_dot)-pixel_dot;
    const unsigned count=end-pixel_dot-first;
    if (render_cache_.line_has_collision &&
        std::find(collisions_.begin()+first,collisions_.begin()+first+count,true)!=collisions_.begin()+first+count)
        collision_=true;
    if (line>=192) return;
    if (line==0 && dot<=pixel_dot) {
        render_cache_.clean_frame_valid=false;
        render_cache_.line0_clean_dot0=false;
    }
    std::array<std::uint8_t,256> colors;
    const auto backdrop=cram_[16+(regs_[7]&15)];
    if (display) {
        unsigned i=0;
#if defined(PSMODERN_VDP_X86_SIMD)
        if (count>=16 && has_sse41()) {
            i=count&~15u;
            const unsigned masked=(regs_[0]&0x20) && first<8 ? 8-first : 0;
            composite_sprites_sse41(background_.data()+first,sprites_.data()+first,cram_.data(),
                                    colors.data(),backdrop,masked,i);
        }
#endif
        for (;i<count;++i) colors[i]=pixel_color(first+i);
    } else std::fill_n(colors.begin(),count,backdrop);
    const unsigned offset=line*256+first;
    if (std::memcmp(drawing_picture_.read().data()+offset,colors.data(),count))
        std::memcpy(drawing_picture_.write().data()+offset,colors.data(),count);
    if constexpr (sample) {
        const std::uint16_t ink=display ? cram_[1] | (cram_[2]<<6) : backdrop | (backdrop<<6);
        std::fill_n(scan->drawing.data()+offset,count,ink);
    }
}
void Vdp::sync_hblank_span(unsigned line,unsigned dot,unsigned last) {
    const bool active=line<192 || line==261;
    const bool display=(regs_[1]&0x40)!=0;
    if (display && evaluation_count_) {
        for (unsigned d=dot|1u;d<=std::min(last,321u);d+=2) fetch_sprites(d);
    }
    if (dot<=scroll_dot && last>=scroll_dot) horizontal_scroll_=regs_[8];
    if (dot<=visible_dot && last>=visible_dot) {
        if (overflow_pending_ && active) overflow_=true;
        overflow_pending_=false;
        if (line==192) { frame_flag_=frame_visible_=true; irq_cache_.valid=false; }
    }
    if (dot<=line_dot && last>=line_dot) {
        irq_cache_.valid=false;
        if (active && line_counter_) --line_counter_;
        else { line_counter_=regs_[10]; if (active) line_flag_=true; }
    }
    if (dot<=321 && last>=321) {
        prepared_sprites_=preparing_sprites_;
        prepared_count_=display ? evaluation_count_ : 0;
    }
    if ((active || line==260) && display && last>=327) {
        if (dot<=327) { evaluation_index_=evaluation_count_=0; evaluation_done_=false; }
        const auto first=std::max(dot,327u)|1u;
        if (first<=last) evaluate_sprites((line+2)%262,2*((last-first)/2+1));
    }
}
void Vdp::evaluate_sprite(unsigned target_line) {
    if (evaluation_done_ || evaluation_index_==64) return;
    const unsigned sat=(regs_[5]&0x7e)<<7;
    const unsigned i=evaluation_index_++;
    const unsigned y=vram_[sat+i];
    if (y==0xd0) { evaluation_done_=true; return; }
    const unsigned zoom=(regs_[1]&1)?2:1;
    const unsigned height=((regs_[1]&2)?16:8)*zoom;
    const unsigned row=(target_line-((y+1)&255))&255;
    if (row>=height) return;
    if (evaluation_count_==8) { overflow_pending_=true; return; }
    auto& sprite=preparing_sprites_[evaluation_count_++];
    sprite.index=i; sprite.row=row/zoom;
}
void Vdp::evaluate_sprites(unsigned target_line, unsigned count) {
    if (evaluation_done_ || evaluation_index_>=64) return;
    const unsigned sat=(regs_[5]&0x7e)<<7;
    const unsigned zoom=(regs_[1]&1)?2:1;
    const unsigned height=((regs_[1]&2)?16:8)*zoom;
    const unsigned end=std::min(64u,evaluation_index_+count);
    const auto* sat_ptr=vram_.ptr()+sat;
    for (unsigned i=evaluation_index_;i<end;++i) {
        const unsigned y=sat_ptr[i];
        if (y==0xd0) { evaluation_index_=i+1; evaluation_done_=true; return; }
        const unsigned row=(target_line-((y+1)&255))&255;
        if (row<height) {
            if (evaluation_count_==8) overflow_pending_=true;
            else {
                auto& sprite=preparing_sprites_[evaluation_count_++];
                sprite.index=i; sprite.row=zoom==2 ? (row>>1) : row;
            }
        }
    }
    evaluation_index_=end;
}
void Vdp::fetch_sprites(unsigned dot) {
    // Inference from community source (MesenCE LoadSpriteTilesSms): exact bus
    // dots are reference scheduling, not measured SMS1 timings. Our events are
    // one dot after its bus indices. Selection spans the previous hblank and
    // this line; X/index and both pattern words finish before next-line output.
    const unsigned bus=dot-1;
    unsigned pair, phase;
    if (bus<288) { pair=(bus-264)/12; phase=(bus-264)%12; }
    else if (bus>=298 && bus<322) { pair=2+(bus-298)/12; phase=(bus-298)%12; }
    else return;
    if (phase&1) return;
    unsigned entry=pair*2+((phase==2 || phase>=8)?1:0);
    if (entry>=evaluation_count_) return;
    auto& sprite=preparing_sprites_[entry];
    if (phase==0 || phase==2) {
        const unsigned sat=(regs_[5]&0x7e)<<7;
        const unsigned attributes=(sat+((regs_[5]&1)?0x80:0)+sprite.index*2)&0x3fff;
        sprite.x=vram_[attributes];
        unsigned tile=vram_[(attributes+1)&0x3fff];
        if (regs_[1]&2) tile&=~1u;
        // Hardware documentation: R6.1/.0 mask tile bits 7/6; R6.2 is
        // independent address bit 13. MesenCE does not implement these masks.
        if (!(regs_[6]&1)) tile&=~0x40u;
        if (!(regs_[6]&2)) tile&=~0x80u;
        // Address fields are wired OR. A height change after Y evaluation can
        // overlap row/tile bits; addition would carry into the independent bank.
        sprite.pattern=((regs_[6]&4)<<11) | (tile<<5) | (sprite.row<<2);
    } else {
        const unsigned plane=(phase==6 || phase==10)?2:0;
        sprite.planes[plane]=vram_[(sprite.pattern+plane)&0x3fff];
        sprite.planes[plane+1]=vram_[(sprite.pattern+plane+1)&0x3fff];
        if (plane==2 && (regs_[0]&8)) sprite.x-=8;
    }
}
void Vdp::fetch_all_sprites() {
    if (evaluation_count_==0) return;
    const auto* vram=vram_.ptr();
    const unsigned sat=(regs_[5]&0x7e)<<7;
    const unsigned attr_base=sat+((regs_[5]&1)?0x80u:0u);
    const unsigned tile_mask=(regs_[1]&2 ? ~1u : ~0u) & (regs_[6]&1 ? ~0u : ~0x40u) & (regs_[6]&2 ? ~0u : ~0x80u);
    const unsigned bank_bit=(regs_[6]&4)<<11;
    const bool shift_left=(regs_[0]&8)!=0;
    for (unsigned entry=0;entry<evaluation_count_;++entry) {
        auto& sprite=preparing_sprites_[entry];
        const unsigned attributes=(attr_base+sprite.index*2)&0x3fff;
        sprite.x=vram[attributes];
        const unsigned tile=vram[(attributes+1)&0x3fff]&tile_mask;
        const unsigned pat=bank_bit | (tile<<5) | (sprite.row<<2);
        sprite.pattern=pat;
        sprite.planes[0]=vram[pat&0x3fff];
        sprite.planes[1]=vram[(pat+1)&0x3fff];
        sprite.planes[2]=vram[(pat+2)&0x3fff];
        sprite.planes[3]=vram[(pat+3)&0x3fff];
        if (shift_left) sprite.x-=8;
    }
}
void Vdp::prepare_sprite_pixels() {
    if (render_cache_.sprites_dirty) {
        sprites_.fill(0);
        collisions_.fill(false);
        render_cache_.sprites_dirty=false;
        render_cache_.line_has_collision=false;
    }
    if (!(regs_[1]&0x40) || prepared_count_==0) return;
    render_cache_.sprites_dirty=true;
    std::array<bool,256> occupied{};
    const unsigned zoom=(regs_[1]&1)?2:1;
    for (unsigned entry=0;entry<prepared_count_;++entry) {
        const auto& sprite=prepared_sprites_[entry];
        // Hardware documentation: the final four selected sprites have no
        // horizontal zoom on SMS1, including when fewer than eight are found.
        const unsigned xzoom=(zoom==2 && entry+4<prepared_count_)?2:1;
        const auto& lut=plane_lut.normal;
        const std::uint64_t colors=lut[sprite.planes[0]] | (lut[sprite.planes[1]]<<1) |
            (lut[sprite.planes[2]]<<2) | (lut[sprite.planes[3]]<<3);
        if (!colors) continue;
        if (xzoom==1) {
            for (unsigned dx=0;dx<8;++dx) {
                const int x=sprite.x+static_cast<int>(dx);
                if (static_cast<unsigned>(x)>=256) continue;
                const auto color=static_cast<std::uint8_t>((colors>>(dx*8))&0xf);
                if (!color) continue;
                if (occupied[x]) { collisions_[x]=true; render_cache_.line_has_collision=true; }
                else { occupied[x]=true; sprites_[x]=color; }
            }
        } else {
            for (unsigned dx=0;dx<16;++dx) {
                const int x=sprite.x+static_cast<int>(dx);
                if (static_cast<unsigned>(x)>=256) continue;
                const auto color=static_cast<std::uint8_t>((colors>>((dx>>1)*8))&0xf);
                if (!color) continue;
                if (occupied[x]) { collisions_[x]=true; render_cache_.line_has_collision=true; }
                else { occupied[x]=true; sprites_[x]=color; }
            }
        }
    }
}
template<bool sample> void Vdp::sync_full_line(unsigned line,bool keep_bg,PaletteScan* scan) {
    // Dot 0.
    prepare_sprite_pixels();
    if (line==0) {
        completed_picture_=drawing_picture_;
        if constexpr (sample) scan->completed=scan->drawing;
        vertical_scroll_=regs_[9];
    }
    const bool display=(regs_[1]&0x40)!=0;
    const bool active=line<192 || line==261;
    fine_scroll_=(line<16 && (regs_[0]&0x40)) ? 0 : horizontal_scroll_&7;
    if (!(line<192 && display)) {
        if (!render_cache_.bg_all_64) {
            background_.fill(64);
            render_cache_.bg_all_64=true;
        }
    }

    // Sprite Y evaluation during dots 1..255.
    const unsigned next_line=(line+1)%262;
    if (active && display) {
        evaluate_sprites(next_line,48);
    } else {
        evaluation_index_=evaluation_count_=0; evaluation_done_=false;
        evaluate_sprites(next_line,64);
    }

    // Active scanline background fetch + pixel draw (dots 1..264).
    if (line<192) {
        std::array<std::uint8_t,256> row;
        auto* row_out=row.data();
        const unsigned backdrop_idx=16+(regs_[7]&15);
        const auto backdrop=cram_[backdrop_idx];
        if (display) {
            const unsigned scroll=(line<16 && (regs_[0]&0x40)) ? 0 : horizontal_scroll_;
            const unsigned scroll_col=scroll>>3;
            const unsigned name_base=(regs_[2]&0x0e)<<10;
            const unsigned row_mask=(regs_[2]&1)?31u:15u;
            const unsigned mask01=(regs_[3]<<6)|0x3fu;
            const unsigned mask23=((regs_[4]&7)<<11)|0x7ffu;
            const bool v_lock=(regs_[0]&0x80)!=0;
            const unsigned y_scroll=(line+vertical_scroll_)>=224 ? (line+vertical_scroll_-224) : (line+vertical_scroll_);
            const unsigned y_row_scroll=((y_scroll>>3)&row_mask)<<6;
            const unsigned y_row_lock=((line>>3)&row_mask)<<6;
            const auto* vram=vram_.ptr();
            const bool left_mask_on=(regs_[0]&0x20)!=0;
#if defined(PSMODERN_VDP_X86_SIMD)
            if (!keep_bg && has_sse41()) {
                if (prepared_count_==0) {
                    render_line_bg_sse41(vram,cram_.data(),row_out,line,scroll_col,fine_scroll_,name_base,
                                         mask01,mask23,v_lock,y_scroll,y_row_scroll,y_row_lock,
                                         backdrop,left_mask_on,tile_name_,tile_pattern_,tile_planes_);
                } else {
                    render_line_bg_sprites_sse41(vram,cram_.data(),sprites_.data(),row_out,line,scroll_col,fine_scroll_,name_base,
                                                 mask01,mask23,v_lock,y_scroll,y_row_scroll,y_row_lock,
                                                 backdrop,left_mask_on,tile_name_,tile_pattern_,tile_planes_);
                }
            } else
#endif
            {
                render_cache_.bg_all_64=false;
                if (fine_scroll_) std::memset(background_.data(),64,fine_scroll_);
                std::uint16_t tn=0, tp=0;
                std::uint8_t p0=0, p1=0, p2=0, p3=0;
                for (unsigned column=0;column<32;++column) {
                    const unsigned x=(column-scroll_col)&31;
                    const bool locked=v_lock && column>=24;
                    const unsigned y=locked ? line : y_scroll;
                    const unsigned table=name_base | (locked ? y_row_lock : y_row_scroll) | (x<<1);
                    tn=static_cast<std::uint16_t>(vram[table] | (vram[table+1]<<8));
                    const unsigned row=(tn&0x400) ? 7-(y&7) : (y&7);
                    tp=static_cast<std::uint16_t>((tn&0x1ff)*32+row*4);
                    const unsigned a01=tp&mask01;
                    p0=vram[a01]; p1=vram[a01+1];
                    const unsigned a23=tp&mask23;
                    p2=vram[a23+2]; p3=vram[a23+3];
                    const unsigned base_x=column*8+fine_scroll_;
                    if (base_x<256) {
                        const auto& lut=(tn&0x200) ? plane_lut.flipped : plane_lut.normal;
                        std::uint64_t colors=lut[p0] | (lut[p1]<<1) | (lut[p2]<<2) | (lut[p3]<<3);
                        const std::uint64_t pal=(tn&0x800) ? 0x1010101010101010ull : 0ull;
                        if (tn&0x1000) {
                            const std::uint64_t nz=(colors | (colors>>1) | (colors>>2) | (colors>>3)) & 0x0101010101010101ull;
                            colors|=(nz<<5);
                        }
                        colors|=pal;
                        if constexpr (std::endian::native==std::endian::little) {
                            if (base_x+8<=256) std::memcpy(background_.data()+base_x,&colors,8);
                            else std::memcpy(background_.data()+base_x,&colors,256-base_x);
                        } else {
                            for (unsigned px=0;px<8 && base_x+px<256;++px)
                                background_[base_x+px]=static_cast<std::uint8_t>((colors>>(px*8))&0xff);
                        }
                    }
                }
                tile_name_=tn; tile_pattern_=tp;
                tile_planes_[0]=p0; tile_planes_[1]=p1; tile_planes_[2]=p2; tile_planes_[3]=p3;

#if defined(PSMODERN_VDP_X86_SIMD)
                if (prepared_count_>0 && has_sse41()) {
                    composite_sprites_sse41(background_.data(),sprites_.data(),cram_.data(),row_out,backdrop,left_mask_on ? 8u : 0u,256);
                } else
#endif
                {
                    const unsigned left_mask=left_mask_on ? 8u : 0u;
                    for (unsigned x=0;x<left_mask;++x) row_out[x]=backdrop;
                    if (prepared_count_==0) {
                        const unsigned bg_start=std::max(left_mask,fine_scroll_);
                        for (unsigned x=left_mask;x<bg_start;++x) row_out[x]=backdrop;
                        for (unsigned x=bg_start;x<256;++x) row_out[x]=cram_[background_[x]&31];
                    } else {
                        for (unsigned x=left_mask;x<256;++x) {
                            const auto bg=background_[x];
                            unsigned color=(bg!=64) ? (bg&31) : backdrop_idx;
                            if (sprites_[x] && !(bg&32)) color=16+sprites_[x];
                            row_out[x]=cram_[color];
                        }
                    }
                }
            }
            if constexpr (sample) {
                const std::uint16_t ink=static_cast<std::uint16_t>(cram_[1] | (cram_[2]<<6));
                std::fill_n(scan->drawing.data()+line*256,256,ink);
            }
        } else {
            std::memset(row_out,backdrop,256);
            if constexpr (sample) {
                const std::uint16_t ink=static_cast<std::uint16_t>(backdrop | (backdrop<<6));
                std::fill_n(scan->drawing.data()+line*256,256,ink);
            }
        }
        const auto offset=line*256;
        if (std::memcmp(drawing_picture_.read().data()+offset,row_out,row.size()))
            std::memcpy(drawing_picture_.write().data()+offset,row_out,row.size());
    }

    // Sprite collision reassertion during dots 9..264 (all lines).
    if (render_cache_.line_has_collision) collision_=true;

    // Dot 313: horizontal scroll latch.
    horizontal_scroll_=regs_[8];

    // Dot 315: overflow, frame flag, visible frame flag.
    if (overflow_pending_ && active) overflow_=true;
    overflow_pending_=false;
    if (line==192) { frame_flag_=true; frame_visible_=true; irq_cache_.valid=false; }

    // Dot 317: line counter.
    irq_cache_.valid=false;
    if (active) {
        if (line_counter_==0) { line_counter_=regs_[10]; line_flag_=true; }
        else --line_counter_;
    } else line_counter_=regs_[10];

    // Dots 265..321: sprite pattern fetch and hand-off.
    if (display) fetch_all_sprites();
    prepared_sprites_=preparing_sprites_;
    prepared_count_=display ? evaluation_count_ : 0;

    // Dots 327..341: tail sprite Y evaluation for line+2.
    if ((active || line==260) && display) {
        evaluation_index_=evaluation_count_=0; evaluation_done_=false;
        evaluate_sprites((line+2)%262,16);
    }
}
void Vdp::sync(std::uint64_t target) { sync_to<false>(target,nullptr); }
void Vdp::sync(std::uint64_t target,PaletteScan& scan) { sync_to<true>(target,&scan); }
template<bool sample> void Vdp::sync_to(std::uint64_t target,PaletteScan* scan) {
    if (target < cycle_) throw std::invalid_argument("VDP cannot run backwards");
    const auto target_dot=(2*initial_state::vdp_dot+3*target)/2;
    auto absolute=processed_dot_+1;
    if (absolute<=target_dot) {
        unsigned line=static_cast<unsigned>((absolute/dots_per_line)%262);
        unsigned dot=static_cast<unsigned>(absolute%dots_per_line);
        while (absolute<=target_dot) {
            if constexpr (!sample) {
                if (line==0 && (dot==0 || (dot==2 && render_cache_.line0_clean_dot0)) &&
                    absolute+(192*dots_per_line-dot)<=target_dot &&
                    write_pending_==Write::none && !read_pending_) {
                    render_cache_.line0_clean_dot0=false;
                    const std::uint8_t vscroll=(dot==0) ? regs_[9] : vertical_scroll_;
                    if (render_cache_.clean_frame_valid && !render_cache_.visual_dirty &&
                        render_cache_.clean_frame && horizontal_scroll_==regs_[8] &&
                        render_cache_.clean_frame->in_hscroll==horizontal_scroll_ &&
                        render_cache_.clean_frame->in_vscroll==vscroll &&
                        render_cache_.clean_frame->in_prepared_count==prepared_count_ &&
                        render_cache_.clean_frame->in_eval_index==evaluation_index_ &&
                        render_cache_.clean_frame->in_eval_count==evaluation_count_ &&
                        render_cache_.clean_frame->in_eval_done==evaluation_done_ &&
                        render_cache_.clean_frame->in_overflow_pending==overflow_pending_ &&
                        render_cache_.clean_frame->in_prepared_sprites==prepared_sprites_ &&
                        render_cache_.clean_frame->in_preparing_sprites==preparing_sprites_) {
                        const auto& cf=*render_cache_.clean_frame;
                        if (dot==0) {
                            completed_picture_=drawing_picture_;
                            vertical_scroll_=regs_[9];
                        }
                        fine_scroll_=cf.end_fine_scroll;
                        if (cf.end_overflow) overflow_=true;
                        if (cf.end_collision) collision_=true;
                        overflow_pending_=cf.end_overflow_pending;
                        tile_name_=cf.end_tile_name;
                        tile_pattern_=cf.end_tile_pattern;
                        tile_planes_=cf.end_tile_planes;
                        prepared_sprites_=cf.end_prepared_sprites;
                        preparing_sprites_=cf.end_preparing_sprites;
                        prepared_count_=cf.end_prepared_count;
                        evaluation_index_=cf.end_eval_index;
                        evaluation_count_=cf.end_eval_count;
                        evaluation_done_=cf.end_eval_done;
                        sprites_=cf.end_sprites;
                        collisions_=cf.end_collisions;
                        render_cache_.sprites_dirty=true;
                        render_cache_.line_has_collision=cf.end_line_has_collision;
                        if (line_counter_<192) {
                            line_flag_=true;
                            const unsigned rem=191u-line_counter_;
                            line_counter_=static_cast<std::uint8_t>(regs_[10]-(rem%(static_cast<unsigned>(regs_[10])+1u)));
                        } else {
                            line_counter_=static_cast<std::uint8_t>(line_counter_-192u);
                        }
                        irq_cache_.valid=false;
                        absolute+=192*dots_per_line-dot;
                        line=192; dot=0;
                        continue;
                    }
                    if (!render_cache_.visual_dirty && horizontal_scroll_==regs_[8]) {
                        CleanFrame recorded{};
                        recorded.in_hscroll=horizontal_scroll_;
                        recorded.in_vscroll=vscroll;
                        recorded.in_prepared_count=prepared_count_;
                        recorded.in_eval_index=evaluation_index_;
                        recorded.in_eval_count=evaluation_count_;
                        recorded.in_eval_done=evaluation_done_;
                        recorded.in_overflow_pending=overflow_pending_;
                        recorded.in_prepared_sprites=prepared_sprites_;
                        recorded.in_preparing_sprites=preparing_sprites_;
                        const bool had_ovf=overflow_, had_col=collision_;
                        overflow_=false; collision_=false;
                        for (unsigned l=0;l<192;++l) sync_full_line<false>(l,false,nullptr);
                        recorded.end_overflow=overflow_;
                        recorded.end_collision=collision_;
                        overflow_=overflow_ || had_ovf;
                        collision_=collision_ || had_col;
                        recorded.end_overflow_pending=overflow_pending_;
                        recorded.end_tile_name=tile_name_;
                        recorded.end_tile_pattern=tile_pattern_;
                        recorded.end_tile_planes=tile_planes_;
                        recorded.end_prepared_sprites=prepared_sprites_;
                        recorded.end_preparing_sprites=preparing_sprites_;
                        recorded.end_prepared_count=prepared_count_;
                        recorded.end_eval_index=evaluation_index_;
                        recorded.end_eval_count=evaluation_count_;
                        recorded.end_eval_done=evaluation_done_;
                        recorded.end_fine_scroll=fine_scroll_;
                        recorded.end_line_has_collision=render_cache_.line_has_collision;
                        recorded.end_sprites=sprites_;
                        recorded.end_collisions=collisions_;
                        if (!render_cache_.clean_frame || render_cache_.clean_frame.use_count()>1)
                            render_cache_.clean_frame=std::make_shared<CleanFrame>(recorded);
                        else
                            *render_cache_.clean_frame=recorded;
                        render_cache_.clean_frame_valid=true;
                    } else {
                        for (unsigned l=0;l<192;++l) sync_full_line<false>(l,false,nullptr);
                        render_cache_.visual_dirty=false;
                        render_cache_.clean_frame_valid=false;
                    }
                    absolute+=192*dots_per_line-dot;
                    line=192; dot=0;
                    continue;
                }
            }
            if (dot==0 && absolute+dots_per_line-1<=target_dot &&
                write_pending_==Write::none && !read_pending_) {
                if (line<192) { render_cache_.clean_frame_valid=false; render_cache_.line0_clean_dot0=false; }
                // The next dot zero clears or replaces the background scratch.
                // Only an observable end-of-line state needs it materialized.
                const bool keep_bg=line<192 && target_dot-absolute==dots_per_line-1;
                sync_full_line<sample>(line,keep_bg,scan);
                absolute+=dots_per_line;
                if (++line==262) line=0;
                continue;
            }
            if (dot>=1 && dot<=264 && absolute!=1 && target_dot-absolute>=7) {
                const unsigned last=dot+static_cast<unsigned>(std::min<std::uint64_t>(
                    264-dot,target_dot-absolute));
                unsigned end=last+1;
                bool transfer=false;
                if (write_pending_!=Write::none || read_pending_) {
                    for (unsigned d=dot|1u;d<=last;d+=2) {
                        if (cpu_slot_available(line,d)) { end=d+1; transfer=true; break; }
                    }
                }
                sync_display_span<sample>(line,dot,end,scan);
                // Fetch, evaluation and output at the slot precede the transfer.
                if (transfer) cpu_slot();
                absolute+=end-dot;
                dot=end;
                continue;
            }
            // With the CPU bus idle, the remaining hblank events can be
            // delivered directly up to the requested dot, in hardware order.
            if (dot>=265 && target_dot-absolute>=7 &&
                write_pending_==Write::none && !read_pending_) {
                const auto last=dot+static_cast<unsigned>(std::min<std::uint64_t>(
                    dots_per_line-1-dot,target_dot-absolute));
                sync_hblank_span(line,dot,last);
                absolute+=last-dot+1;
                dot=last+1;
                if (dot==dots_per_line) { dot=0; if (++line==262) line=0; }
                continue;
            }
            if (dot==0) {
                prepare_sprite_pixels();
                if (line==0) {
                    completed_picture_=drawing_picture_;
                    if constexpr (sample) scan->completed=scan->drawing;
                    vertical_scroll_=regs_[9];
                    render_cache_.line0_clean_dot0=(!sample && (regs_[1]&0x40)!=0);
                } else if (line<192) {
                    render_cache_.clean_frame_valid=false;
                }
                if (!render_cache_.bg_all_64) {
                    background_.fill(64);
                    render_cache_.bg_all_64=true;
                }
                fine_scroll_=(line<16 && (regs_[0]&0x40)) ? 0 : horizontal_scroll_&7;
            }
            if (line==0 && dot==pixel_dot) {
                render_cache_.clean_frame_valid=false;
                render_cache_.line0_clean_dot0=false;
            }
            // At reset dot zero has already passed; initialize its border once.
            if (absolute==1) {
                background_.fill(64);
                render_cache_.bg_all_64=true;
                fine_scroll_=(regs_[0]&0x40) ? 0 : horizontal_scroll_&7;
            }
            // Prior-line sprite pipeline. The Y scan begins at the preceding
            // hblank's tail, continues in this line, then loads X/index/planes.
            const bool active=line<192 || line==261;
            if (dot<256 && (dot&1)) {
                const unsigned bus=dot-1;
                if (active && (regs_[1]&0x40)) {
                    if ((bus&7)==2 && (bus&24)) {evaluate_sprite((line+1)%262);evaluate_sprite((line+1)%262);}
                } else if ((bus&3)==0) {
                    if (bus==0) {evaluation_index_=evaluation_count_=0;evaluation_done_=false;}
                    evaluate_sprite((line+1)%262);evaluate_sprite((line+1)%262);
                }
            }
            if (dot>=265 && dot<=321 && (dot&1) && (regs_[1]&0x40)) fetch_sprites(dot);
            if (dot==321) {prepared_sprites_=preparing_sprites_;prepared_count_=(regs_[1]&0x40)?evaluation_count_:0;}
            if ((active || line==260) && dot>=327 && dot<=341 && (dot&1) && (regs_[1]&0x40)) {
                if (dot==327) {evaluation_index_=evaluation_count_=0;evaluation_done_=false;}
                evaluate_sprite((line+2)%262);evaluate_sprite((line+2)%262);
            }
            if (line<192) {
                if (dot<256 && (dot&1) && (regs_[1]&0x40)) fetch_background(line,dot);
                if (dot>=pixel_dot && dot<pixel_dot+256) {
                    const auto x=dot-pixel_dot;
                    const auto color=pixel_color(x);
                    const auto offset=line*256+x;
                    if (drawing_picture_.read()[offset]!=color) drawing_picture_.write()[offset]=color;
                    if constexpr (sample) {
                        const auto backdrop=cram_[16+(regs_[7]&15)];
                        scan->drawing[line*256+x]=(regs_[1]&0x40) ?
                            cram_[1] | (cram_[2]<<6) : backdrop | (backdrop<<6);
                    }
                }
            }
            // Hardware documentation: every overlapping opaque pixel reasserts
            // collision, even after an earlier status read in this line.
            if (dot>=pixel_dot && dot<pixel_dot+256 && collisions_[dot-pixel_dot]) collision_=true;
            if (dot==visible_dot) {
                if (overflow_pending_ && (line<192 || line==261)) overflow_=true;
                overflow_pending_=false;
            }
            if (dot==scroll_dot) horizontal_scroll_=regs_[8];
            if (line==192 && dot==irq_dot) { frame_flag_=true; irq_cache_.valid=false; }
            if (dot==line_dot) {
                irq_cache_.valid=false;
                if (line<192 || line==261) {
                    if (line_counter_==0) { line_counter_=regs_[10]; line_flag_=true; }
                    else --line_counter_;
                } else line_counter_=regs_[10];
            }
            if (line==192 && dot==visible_dot && frame_flag_) frame_visible_=true;
            if ((write_pending_!=Write::none || read_pending_) && cpu_slot_available(line,dot)) cpu_slot();
            ++absolute;
            if (++dot==dots_per_line) { dot=0; if (++line==262) line=0; }
        }
    }
    processed_dot_=target_dot;
    cycle_=target;
}
std::uint8_t Vdp::v_counter() const {
    auto position=(2*initial_state::vdp_dot+3*cycle_)/2;
    auto line=static_cast<unsigned>((position/dots_per_line)%262);
    if (position%dots_per_line>=vcounter_dot) line=(line+1)%262;
    return static_cast<std::uint8_t>(line<=0xda ? line : line-6);
}
void Vdp::latch_h_counter() {
    // TH reaches the latch three dots after the T3 port write. The late-phase
    // conversion keeps the VDPTest F3/F4/F5 sequence of B2a.
    auto p=static_cast<int>((dot()+h_latch_delay)%dots_per_line);
    h_latch_=static_cast<std::uint8_t>(p<296 ? p/2 : (p-343)/2);
}
std::optional<std::uint64_t> Vdp::next_irq() const {
    if (irq()) return cycle_;
    if (!(regs_[0]&0x10) && !(regs_[1]&0x20)) return {};
    auto copy=*this;
    auto first=((2*initial_state::vdp_dot+3*cycle_)/2)/dots_per_line;
    for (auto line=first; line<=first+524; ++line) {
        for (auto dot:{irq_dot,line_dot}) {
            auto event=cpu_at_dot(line*dots_per_line+dot);
            if (event<=cycle_) continue;
            copy.sync(event);
            if (copy.irq()) return event;
        }
    }
    return {};
}
std::optional<std::uint64_t> Vdp::next_irq_conservative() const {
    if (irq()) return cycle_;
    if (irq_cache_.valid) return irq_cache_.event;
    std::optional<std::uint64_t> next;
    constexpr std::uint64_t frame=262*228;
    if (regs_[1]&0x20) {
        auto event=(cycle_/frame)*frame+192*228+210;
        if (event<=cycle_) event+=frame;
        next=event;
    }
    if (regs_[0]&0x10) {
        // Next counter clock. Active stretches are physical 261,0..191
        // (193 clocks); the intervening blank lines reload R10 each clock.
        auto line=cycle_/228;
        if (line*228+211<=cycle_) ++line;
        const auto physical=line%262;
        const auto available=physical<192 ? 192-physical : (physical==261 ? 193 : 0);
        std::optional<std::uint64_t> underflow;
        if (available && line_counter_<available) underflow=line+line_counter_;
        else {
            auto start=line+(261-physical);
            if (physical==261) start+=262;
            // Blank lines replace any remaining count before this stretch.
            if (regs_[10]<193) underflow=start+regs_[10];
        }
        if (underflow) {
            const auto event=*underflow*228+211;
            if (!next || event<*next) next=event;
        }
    }
    irq_cache_={true,next};
    return next;
}
}
