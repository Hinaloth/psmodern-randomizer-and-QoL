// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw/psg.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace psmodern {
void Psg::check_write(std::uint64_t cycle) const {
    check_sync(cycle);
    if (writes_.size()==max_writes ||
        (cycle/frame_cycles==write_frame_ && frame_write_count_==max_writes))
        throw std::overflow_error("PSG write log full: drain output and respect the per-frame limit");
}
void Psg::check_sync(std::uint64_t target) const {
    if (target<cycle_) throw std::invalid_argument("PSG cannot run backwards");
    const auto ticks=target/sample_cycles-cycle_/sample_cycles;
    if (ticks>max_samples-samples_.values.size())
        throw std::overflow_error("PSG sample queue full: drain writes and samples every frame");
}
void Psg::write(std::uint8_t byte,std::uint64_t cycle) {
    check_write(cycle);
    sync(cycle);
    // The same event path is used for live writes and log replay.
    writes_.push_back({cycle,byte});
    if (cycle/frame_cycles!=write_frame_) {
        write_frame_=cycle/frame_cycles; frame_write_count_=0;
    }
    ++frame_write_count_;
    apply(writes_.back().byte);
}
void Psg::apply(std::uint8_t byte) {
    if (byte&0x80) latch_=(byte>>4)&7;
    const auto channel=latch_>>1;
    if (latch_&1) attenuations_[channel]=byte&15;
    else if (channel<3) {
        auto& period=periods_[channel];
        if (byte&0x80) period=(period&0x3f0)|(byte&15);
        else period=(period&15)|((byte&0x3f)<<4);
    } else {
        noise_control_=byte&7;
        lfsr_=initial_state::psg_lfsr;
    }
}
void Psg::tick() {
    for (unsigned i=0;i<3;++i) {
        if (timers_[i]!=0) --timers_[i];
        if (timers_[i]==0) { timers_[i]=periods_[i]; outputs_[i]=!outputs_[i]; }
    }
    if (noise_timer_!=0) --noise_timer_;
    if (noise_timer_==0) {
        const auto rate=noise_control_&3;
        noise_timer_=rate==3 ? periods_[2] : (0x10<<rate);
        noise_clock_=!noise_clock_;
        if (noise_clock_) {
            const auto feedback=(lfsr_&1)^((noise_control_&4) ? ((lfsr_>>3)&1) : 0);
            lfsr_=static_cast<std::uint16_t>((lfsr_>>1)|(feedback<<15));
            // Maxim's implementation samples bit 0 after shifting.
            noise_output_=(lfsr_&1)!=0;
        }
    }
}
std::int16_t Psg::sample() const {
    int mixed=noise_output_ ? volume_table[attenuations_[3]] : 0;
    for (unsigned i=0;i<3;++i)
        if (periods_[i]<=1 || outputs_[i]) mixed+=volume_table[attenuations_[i]];
    return static_cast<std::int16_t>(mixed); // four channels <= 4*8191 = 32764
}
void Psg::sync(std::uint64_t target) {
    check_sync(target);
    const std::uint64_t ticks=target/sample_cycles-cycle_/sample_cycles;
    if (ticks) {
        const auto old_size=samples_.values.size();
        samples_.values.resize(old_size+ticks);
        auto* out=samples_.values.data()+old_size;
        auto advance_tone=[&](unsigned i, std::uint64_t n) {
            const std::uint64_t first=timers_[i]==0 ? 1u : timers_[i];
            if (n<first) {
                timers_[i]=static_cast<std::uint16_t>(timers_[i]-n);
                return;
            }
            const std::uint64_t rem=n-first;
            const std::uint64_t period=periods_[i];
            if (period==0) {
                timers_[i]=0;
                if ((1u+rem)&1u) outputs_[i]=!outputs_[i];
            } else {
                const std::uint64_t flips=1u+rem/period;
                timers_[i]=static_cast<std::uint16_t>(period-(rem%period));
                if (flips&1u) outputs_[i]=!outputs_[i];
            }
        };
        auto advance_noise=[&](std::uint64_t n) {
            const auto rate=noise_control_&3;
            const std::uint64_t nperiod=rate==3 ? periods_[2] : static_cast<std::uint64_t>(0x10u<<rate);
            const std::uint64_t nfirst=noise_timer_==0 ? 1u : noise_timer_;
            if (n<nfirst) {
                noise_timer_=static_cast<std::uint16_t>(noise_timer_-n);
                return;
            }
            const std::uint64_t rem=n-nfirst;
            std::uint64_t toggles;
            if (nperiod==0) {
                toggles=1u+rem;
                noise_timer_=0;
            } else {
                toggles=1u+rem/nperiod;
                noise_timer_=static_cast<std::uint16_t>(nperiod-(rem%nperiod));
            }
            const std::uint64_t shifts=(toggles+(noise_clock_ ? 0u : 1u))>>1;
            if (toggles&1u) noise_clock_=!noise_clock_;
            if (shifts) {
                std::uint16_t lfsr=lfsr_;
                if (noise_control_&4) {
                    for (std::uint64_t s=0;s<shifts;++s) {
                        const auto fb=(lfsr^(lfsr>>3))&1u;
                        lfsr=static_cast<std::uint16_t>((lfsr>>1)|(fb<<15));
                    }
                } else {
                    const unsigned rot=static_cast<unsigned>(shifts&15u);
                    if (rot) lfsr=static_cast<std::uint16_t>((lfsr>>rot)|(lfsr<<(16u-rot)));
                }
                lfsr_=lfsr;
                noise_output_=(lfsr&1u)!=0;
            }
        };
        const bool active0=attenuations_[0]!=15 && periods_[0]>1;
        const bool active1=attenuations_[1]!=15 && periods_[1]>1;
        const bool active2=attenuations_[2]!=15 && periods_[2]>1;
        const bool active3=attenuations_[3]!=15;
        if (!active0) advance_tone(0,ticks);
        if (!active1) advance_tone(1,ticks);
        if (!active2) advance_tone(2,ticks);
        if (!active3) advance_noise(ticks);
        const int v0=volume_table[attenuations_[0]];
        const int v1=volume_table[attenuations_[1]];
        const int v2=volume_table[attenuations_[2]];
        const int v3=volume_table[attenuations_[3]];
        const int base=(periods_[0]<=1 ? v0 : 0)+(periods_[1]<=1 ? v1 : 0)+(periods_[2]<=1 ? v2 : 0);
        if (!active0 && !active1 && !active2 && !active3) {
            if (base==0) std::memset(out,0,ticks*sizeof(std::int16_t));
            else std::fill_n(out,ticks,static_cast<std::int16_t>(base));
        } else {
            const auto rate=noise_control_&3;
            const std::uint16_t nperiod=static_cast<std::uint16_t>(rate==3 ? periods_[2] : (0x10u<<rate));
            const bool white=(noise_control_&4)!=0;
            auto cur_sample=[&]() -> std::int16_t {
                int m=base;
                if (active0 && outputs_[0]) m+=v0;
                if (active1 && outputs_[1]) m+=v1;
                if (active2 && outputs_[2]) m+=v2;
                if (active3 && noise_output_) m+=v3;
                return static_cast<std::int16_t>(m);
            };
            std::int16_t samp=cur_sample();
            std::uint64_t rem=ticks;
            while (rem) {
                std::uint64_t skip=rem;
                if (active0) skip=std::min<std::uint64_t>(skip,timers_[0]>1 ? timers_[0]-1u : 0u);
                if (active1) skip=std::min<std::uint64_t>(skip,timers_[1]>1 ? timers_[1]-1u : 0u);
                if (active2) skip=std::min<std::uint64_t>(skip,timers_[2]>1 ? timers_[2]-1u : 0u);
                if (active3) skip=std::min<std::uint64_t>(skip,noise_timer_>1 ? noise_timer_-1u : 0u);
                if (skip) {
                    std::fill_n(out,skip,samp);
                    out+=skip;
                    rem-=skip;
                    const auto s16=static_cast<std::uint16_t>(skip);
                    if (active0) timers_[0]-=s16;
                    if (active1) timers_[1]-=s16;
                    if (active2) timers_[2]-=s16;
                    if (active3) noise_timer_-=s16;
                    if (!rem) break;
                }
                if (active0) { if (timers_[0]) --timers_[0]; if (!timers_[0]) { timers_[0]=periods_[0]; outputs_[0]=!outputs_[0]; } }
                if (active1) { if (timers_[1]) --timers_[1]; if (!timers_[1]) { timers_[1]=periods_[1]; outputs_[1]=!outputs_[1]; } }
                if (active2) { if (timers_[2]) --timers_[2]; if (!timers_[2]) { timers_[2]=periods_[2]; outputs_[2]=!outputs_[2]; } }
                if (active3) {
                    if (noise_timer_) --noise_timer_;
                    if (!noise_timer_) {
                        noise_timer_=nperiod;
                        noise_clock_=!noise_clock_;
                        if (noise_clock_) {
                            const auto fb=(lfsr_&1u)^(white ? ((lfsr_>>3)&1u) : 0u);
                            lfsr_=static_cast<std::uint16_t>((lfsr_>>1)|(fb<<15));
                            noise_output_=(lfsr_&1u)!=0;
                        }
                    }
                }
                samp=cur_sample();
                *out++=samp;
                --rem;
            }
        }
    }
    cycle_=target;
}
void Psg::discard_samples(std::uint64_t target) {
    check_sync(target);
    const std::uint64_t ticks=target/sample_cycles-cycle_/sample_cycles;
    if (ticks) {
        for (unsigned i=0;i<3;++i) {
            const std::uint64_t first=timers_[i]==0 ? 1u : timers_[i];
            if (ticks<first) timers_[i]=static_cast<std::uint16_t>(timers_[i]-ticks);
            else {
                const std::uint64_t rem=ticks-first;
                const std::uint64_t period=periods_[i];
                if (period==0) { timers_[i]=0; if ((1u+rem)&1u) outputs_[i]=!outputs_[i]; }
                else { const std::uint64_t flips=1u+rem/period; timers_[i]=static_cast<std::uint16_t>(period-(rem%period)); if (flips&1u) outputs_[i]=!outputs_[i]; }
            }
        }
        const auto rate=noise_control_&3;
        const std::uint64_t nperiod=rate==3 ? periods_[2] : static_cast<std::uint64_t>(0x10u<<rate);
        const std::uint64_t nfirst=noise_timer_==0 ? 1u : noise_timer_;
        if (ticks<nfirst) noise_timer_=static_cast<std::uint16_t>(noise_timer_-ticks);
        else {
            const std::uint64_t rem=ticks-nfirst;
            std::uint64_t toggles;
            if (nperiod==0) { toggles=1u+rem; noise_timer_=0; }
            else { toggles=1u+rem/nperiod; noise_timer_=static_cast<std::uint16_t>(nperiod-(rem%nperiod)); }
            const std::uint64_t shifts=(toggles+(noise_clock_ ? 0u : 1u))>>1;
            if (toggles&1u) noise_clock_=!noise_clock_;
            if (shifts) {
                std::uint16_t lfsr=lfsr_;
                if (noise_control_&4) {
                    for (std::uint64_t s=0;s<shifts;++s) {
                        const auto fb=(lfsr^(lfsr>>3))&1u;
                        lfsr=static_cast<std::uint16_t>((lfsr>>1)|(fb<<15));
                    }
                } else {
                    const unsigned rot=static_cast<unsigned>(shifts&15u);
                    if (rot) lfsr=static_cast<std::uint16_t>((lfsr>>rot)|(lfsr<<(16u-rot)));
                }
                lfsr_=lfsr;
                noise_output_=(lfsr&1u)!=0;
            }
        }
    }
    cycle_=target;
    samples_.values.clear();
    samples_.first_cycle=(cycle_/sample_cycles+1)*sample_cycles;
}
void Psg::discard_output(std::uint64_t target) {
    discard_samples(target);
    writes_.clear();
}
std::vector<PsgWrite> Psg::take_writes() {
    return std::exchange(writes_,{});
}
PsgSamples Psg::take_samples() {
    return std::exchange(samples_,PsgSamples{(cycle_/sample_cycles+1)*sample_cycles,{}});
}
}
