// SPDX-License-Identifier: GPL-3.0-or-later
#include "oracle/native_machine.h"
#include <Z80.h>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <tuple>

namespace psmodern::oracle {
// The pinned core's bus for one step of a NativeMachine. Port accesses take
// effect at the start of T3 of the I/O M-cycle, three T-states after the
// M-cycle starts (Zilog Z80 CPU User Manual UM008011-0816, Figure 7); INT is
// sampled at the same point.
struct CoreBus {
    Console& machine;
    std::uint64_t start;
    bool batch_mode=false;
    bool had_io=false;
    bool special_fetch=false;
    bool observing=false;
    std::uint16_t insn_pc=0;
    const std::uint8_t* watch_table=nullptr;
    NativeMachine::WatchCallback watch_fn=nullptr;
    void* watch_ctx=nullptr;
    ::Z80 core;
    static zuint8 fetch_opcode_fast(void* p, zuint16 a) {
        auto& m=static_cast<CoreBus*>(p)->machine;
        ++m.opcode_fetches_;
        if (const auto* page=m.memory_.read_page(a)) [[likely]]
            return m.open_bus_=page[a&0x3ffu];
        return m.open_bus_;
    }
    static zuint8 read_fast_cb(void* p, zuint16 a) {
        auto& m=static_cast<CoreBus*>(p)->machine;
        if (const auto* page=m.memory_.read_page(a)) [[likely]]
            return m.open_bus_=page[a&0x3ffu];
        return m.open_bus_;
    }
    void bind_callbacks() noexcept {
        const bool has_guard=(machine.read_guard_!=nullptr);
        core.read=has_guard ? read : read_fast_cb;
        core.fetch=core.read;
        core.fetch_opcode=(!has_guard && !special_fetch) ? fetch_opcode_fast : fetch_opcode;
    }
    static zuint8 fetch_opcode(void* p, zuint16 a) {
        auto& bus=*static_cast<CoreBus*>(p);
        auto& m=bus.machine;
        ++m.opcode_fetches_;
        const auto op=read_fast(m,a);
        if (bus.special_fetch) [[unlikely]] {
            if (a==bus.core.pc.uint16_value) {
                bus.insn_pc=a;
                if (bus.watch_table && bus.watch_table[a]) [[unlikely]] {
                    Observation scope(bus);
                    bus.watch_fn(bus.watch_ctx,a,bus.core.sp.uint16_value,m.cycle_);
                }
            }
        }
        return op;
    }
    static zuint8 read(void* p, zuint16 a) {
        return read_fast(static_cast<CoreBus*>(p)->machine,a);
    }
    static zuint8 read_fast(Console& m, zuint16 a) {
        if (!m.read_guard_) [[likely]] {
            if (const auto* page=m.memory_.read_page(a)) [[likely]]
                return m.open_bus_=page[a&0x3ffu];
            return m.open_bus_;
        }
        return m.read(a);
    }
    struct Observation {
        CoreBus& bus;
        std::uint64_t saved_cycle;
        explicit Observation(CoreBus& bus) : bus(bus), saved_cycle(bus.machine.cycle_) {
            bus.observing=true;
            bus.machine.cycle_=bus.start+bus.core.cycles;
        }
        ~Observation() { bus.machine.cycle_=saved_cycle; bus.observing=false; }
    };
    static void write(void* p, zuint16 a, zuint8 v) {
        auto& bus=*static_cast<CoreBus*>(p);
        if (bus.machine.write_observer_) [[unlikely]] {
            Observation scope(bus);
            bus.machine.write(a,v);
            return;
        }
        bus.machine.write(a,v);
    }
    // A port access brings the hardware to its cycle, which can raise an NMI
    // (a Pause sample or a scheduled one) on the register file while the
    // core runs on its copy: the new request is handed to the core at once,
    // as the core saw it when it kept the register file itself.
    static zuint8 in(void* p, zuint16 port) {
        auto& bus=*static_cast<CoreBus*>(p);
        const auto before=bus.machine.cpu_.request;
        const auto value=bus.machine.read_port(port,bus.start+bus.core.cycles+z80_in_cycle(&bus.core)+3);
        bus.core.request|=static_cast<zuint8>(bus.machine.cpu_.request&~before);
        if (bus.batch_mode) { bus.had_io=true; z80_break(&bus.core); }
        return value;
    }
    static void out(void* p, zuint16 port, zuint8 value) {
        auto& bus=*static_cast<CoreBus*>(p);
        const auto before=bus.machine.cpu_.request;
        bus.machine.write_port(port,value,bus.start+bus.core.cycles+z80_out_cycle(&bus.core)+3);
        bus.core.request|=static_cast<zuint8>(bus.machine.cpu_.request&~before);
        if (bus.batch_mode) { bus.had_io=true; z80_break(&bus.core); }
    }
    static const ::Z80& base_core() {
        static const ::Z80 prototype=[] {
            ::Z80 c{};
            c.fetch_opcode=fetch_opcode; c.fetch=read; c.read=read; c.write=write;
            c.in=in; c.out=out; c.options=Z80_MODEL_ZILOG_NMOS;
            return c;
        }();
        return prototype;
    }
    CoreBus(Console& m, std::uint64_t s=0, bool batch=false)
        : machine(m), start(s), batch_mode(batch),
          core(base_core()) {
        core.context=this;
        bind_callbacks();
    }
    void load(const Z80& r) {
        core.data.uint32_value=r.data.uint32_value;
        core.ix_iy[0].uint16_value=r.ix_iy[0].uint16_value; core.ix_iy[1].uint16_value=r.ix_iy[1].uint16_value;
        core.pc.uint16_value=r.pc.uint16_value; core.sp.uint16_value=r.sp.uint16_value;
        core.xy.uint16_value=r.xy.uint16_value; core.memptr.uint16_value=r.memptr.uint16_value;
        core.af.uint16_value=r.af.uint16_value; core.af_.uint16_value=r.af_.uint16_value;
        core.bc.uint16_value=r.bc.uint16_value; core.bc_.uint16_value=r.bc_.uint16_value;
        core.de.uint16_value=r.de.uint16_value; core.de_.uint16_value=r.de_.uint16_value;
        core.hl.uint16_value=r.hl.uint16_value; core.hl_.uint16_value=r.hl_.uint16_value;
        core.r=r.r; core.i=r.i; core.im=r.im; core.request=r.request; core.resume=r.resume;
        core.iff1=r.iff1; core.iff2=r.iff2; core.q=r.q; core.int_line=r.int_line; core.halt_line=r.halt_line;
    }
    void store(Z80& r) const {
        r.data.uint32_value=core.data.uint32_value;
        r.ix_iy[0].uint16_value=core.ix_iy[0].uint16_value; r.ix_iy[1].uint16_value=core.ix_iy[1].uint16_value;
        r.pc.uint16_value=core.pc.uint16_value; r.sp.uint16_value=core.sp.uint16_value;
        r.xy.uint16_value=core.xy.uint16_value; r.memptr.uint16_value=core.memptr.uint16_value;
        r.af.uint16_value=core.af.uint16_value; r.af_.uint16_value=core.af_.uint16_value;
        r.bc.uint16_value=core.bc.uint16_value; r.bc_.uint16_value=core.bc_.uint16_value;
        r.de.uint16_value=core.de.uint16_value; r.de_.uint16_value=core.de_.uint16_value;
        r.hl.uint16_value=core.hl.uint16_value; r.hl_.uint16_value=core.hl_.uint16_value;
        r.r=core.r; r.i=core.i; r.im=core.im; r.request=core.request; r.resume=core.resume;
        r.iff1=core.iff1; r.iff2=core.iff2; r.q=core.q; r.int_line=core.int_line; r.halt_line=core.halt_line;
    }
    // One z80_run(budget) on the register file: every field the core keeps
    // between steps is a field of the register file, copied in and back.
    std::uint64_t run(Z80& r, std::size_t budget=1) {
        load(r);
        const auto cycles=z80_run(&core,budget);
        store(r);
        return cycles;
    }
};
NativeMachine::NativeMachine(std::shared_ptr<const Memory::Rom> rom, Memory::CartridgeRam ram)
    : Console(std::move(rom),ram) { bind_session_hooks(); }
NativeMachine::NativeMachine(const Console& state) : Console(state) { bind_session_hooks(); }
NativeMachine::NativeMachine(const NativeMachine& other)
    : Console(other) { bind_session_hooks(); }
NativeMachine& NativeMachine::operator=(const NativeMachine& other) {
    if (this!=&other) {
        if (in_session_) end_session();
        Console::operator=(other);
        if (core_bus_) { core_bus_->~CoreBus(); core_bus_=nullptr; }
        in_session_=false;
    }
    return *this;
}
NativeMachine::NativeMachine(NativeMachine&& other)
    : Console(std::move(static_cast<Console&>(other))) {
    bind_session_hooks();
    if (other.core_bus_) { other.core_bus_->~CoreBus(); other.core_bus_=nullptr; }
    other.in_session_=false;
}
NativeMachine& NativeMachine::operator=(NativeMachine&& other) {
    if (this!=&other) {
        if (in_session_) end_session();
        Console::operator=(std::move(static_cast<Console&>(other)));
        if (other.core_bus_) { other.core_bus_->~CoreBus(); other.core_bus_=nullptr; }
        other.in_session_=false;
        if (core_bus_) { core_bus_->~CoreBus(); core_bus_=nullptr; }
        in_session_=false;
    }
    return *this;
}
void NativeMachine::bind_session_hooks() {
    snapshot_cpu_=[](const Console& console) -> const Z80& {
        const auto& native=static_cast<const NativeMachine&>(console);
        native.sync_from_core_const();
        return native.cpu_;
    };
    read_guard_changed_=[](Console& console) {
        auto& native=static_cast<NativeMachine&>(console);
        if (native.core_bus_) native.core_bus_->bind_callbacks();
    };
    mutable_cpu_=[](Console& console) -> Z80& {
        auto& native=static_cast<NativeMachine&>(console);
        if (native.in_session_) {
            if (native.core_bus_->observing) native.sync_from_core_const();
            else native.end_session();
        }
        return native.cpu_;
    };
}
NativeMachine::~NativeMachine() {
    if (core_bus_) core_bus_->~CoreBus();
}
CoreBus& NativeMachine::ensure_core() {
    static_assert(sizeof(CoreBus)<=sizeof(core_storage_) && alignof(CoreBus)<=16);
    if (!core_bus_) [[unlikely]] core_bus_=::new(static_cast<void*>(core_storage_.data())) CoreBus(*this);
    return *core_bus_;
}
namespace {
// A late NMI edge must not be visible to the core until after this
// instruction (it missed the previous instruction's E-1 sample).
struct HideLateNmi {
    Z80& cpu;
    bool late;
    HideLateNmi(Z80& cpu,bool late) : cpu(cpu),late(late) { if (late) cpu.request &= static_cast<std::uint8_t>(~Z80::request_nmi); }
    ~HideLateNmi() { if (late) cpu.request |= Z80::request_nmi; }
};
}
std::uint64_t NativeMachine::step() {
    if (in_session_) end_session();
    if (cycle_>=sync_deadline_) sync(cycle_);
    auto& cpu=cpu_;
    const bool unsampled_nmi=(cpu.request & Z80::request_nmi) && !sampled_nmi_;
    cpu.set_int_line(sampled_int_);
    auto& bus=ensure_core();
    bus.start=cycle_; bus.batch_mode=false; bus.had_io=false; bus.bind_callbacks();
    std::uint64_t elapsed;
    {
        HideLateNmi mask(cpu,unsampled_nmi);
        bus.load(cpu);
        bus.insn_pc=cpu.pc.uint16_value;
        elapsed=z80_run(&bus.core,1);
        bus.store(cpu);
    }
    finish_interval(elapsed);
    return elapsed;
}
void NativeMachine::begin_session() {
    auto& bus=ensure_core();
    if (!in_session_) {
        bus.load(cpu_);
        in_session_=true;
    }
    bus.batch_mode=false;
    bus.had_io=false;
    bus.bind_callbacks();
}
void NativeMachine::settle_events_slow() {
    if (in_session_ && core_bus_) {
        cpu_.request=core_bus_->core.request;
        sync(cycle_);
        core_bus_->core.request=cpu_.request;
    } else {
        sync(cycle_);
    }
}
void NativeMachine::sync_from_core() {
    if (in_session_ && core_bus_) core_bus_->store(cpu_);
}
void NativeMachine::sync_from_core_const() const {
    if (!in_session_) return;
    core_bus_->store(cpu_);
    if (core_bus_->observing) cpu_.pc.uint16_value=core_bus_->insn_pc;
}
void NativeMachine::end_session() {
    if (in_session_ && core_bus_) { core_bus_->store(cpu_); in_session_=false; }
}
bool NativeMachine::session_resumed() const {
    return in_session_ ? (core_bus_->core.resume!=0) : (cpu_.resume!=0);
}
std::uint16_t NativeMachine::session_pc() const {
    return in_session_ ? core_bus_->core.pc.uint16_value : cpu_.pc.uint16_value;
}
std::uint16_t NativeMachine::session_sp() const {
    return in_session_ ? core_bus_->core.sp.uint16_value : cpu_.sp.uint16_value;
}
Console::Acceptance NativeMachine::session_pending_acceptance() const {
    if (!in_session_) return pending_acceptance();
    const auto& c=core_bus_->core;
    if (c.resume && c.resume!=Z80::resume_halt) return Acceptance::none;
    const bool unsampled_nmi=(c.request & Z80::request_nmi) && !sampled_nmi_;
    auto request=static_cast<std::uint8_t>(c.request & ~(unsampled_nmi ? Z80::request_nmi : 0));
    if (!sampled_int_) request &= static_cast<std::uint8_t>(~Z80::request_int);
    else if (c.iff1) request |= Z80::request_int;
    if (request & Z80::request_reject_nmi) return Acceptance::none;
    if (request & Z80::request_nmi) return Acceptance::nmi;
    if (!(request & Z80::request_int)) return Acceptance::none;
    const auto* d=c.data.uint8_array;
    if (d[0]==0xfb) return Acceptance::none;
    if (d[0]==0xed && (d[1]&0xc7)==0x45 && !(d[2]&1)) return Acceptance::none;
    return Acceptance::irq;
}
std::uint64_t NativeMachine::step_in_session() {
    if (!in_session_) [[unlikely]] begin_session();
    auto& bus=*core_bus_;
    if (cycle_>=sync_deadline_) [[unlikely]] {
        cpu_.request=bus.core.request;
        sync(cycle_);
        bus.core.request=cpu_.request;
    }
    const bool unsampled_nmi=(bus.core.request & Z80::request_nmi) && !sampled_nmi_;
    bus.core.int_line=sampled_int_ ? 1 : 0;
    if (sampled_int_) { if (bus.core.iff1) bus.core.request |= Z80::request_int; }
    else bus.core.request &= static_cast<zuint8>(~Z80::request_int);
    bus.start=cycle_; bus.batch_mode=false; bus.had_io=false;
    if (unsampled_nmi) [[unlikely]] bus.core.request &= static_cast<zuint8>(~Z80::request_nmi);
    if (write_observer_) [[unlikely]] bus.insn_pc=bus.core.pc.uint16_value;
    cpu_.request=bus.core.request;
    const auto elapsed=z80_run(&bus.core,1);
    if (unsampled_nmi) [[unlikely]] bus.core.request |= Z80::request_nmi;
    cpu_.request=bus.core.request;
    finish_interval(elapsed);
    if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
    return elapsed;
}
bool NativeMachine::equal_boundary_core(const Console& engine) const {
    const auto& ca=engine.cpu();
    const auto& cb=core_bus_->core;
    // Both register files lay out IX/IY, PC and SP in one block, and
    // MEMPTR through I in another. XY and the core's saved R7 are scratch.
    // Check for padding at compile time before comparing object bytes.
    static_assert(offsetof(Z80,xy)-offsetof(Z80,ix_iy)==8 &&
                  offsetof(::Z80,xy)-offsetof(::Z80,ix_iy)==8);
    static_assert(offsetof(Z80,im)-offsetof(Z80,memptr)==20 &&
                  offsetof(::Z80,r7)-offsetof(::Z80,memptr)==20);
    const auto* a=reinterpret_cast<const unsigned char*>(&ca);
    const auto* b=reinterpret_cast<const unsigned char*>(&cb);
    if (std::memcmp(a+offsetof(Z80,ix_iy),b+offsetof(::Z80,ix_iy),8) ||
        std::memcmp(a+offsetof(Z80,memptr),b+offsetof(::Z80,memptr),20)) return false;
    const std::uint32_t diff2=
        (ca.q ^ cb.q) |
        (ca.iff1 ^ cb.iff1) | (ca.iff2 ^ cb.iff2) | (ca.im ^ cb.im) |
        (ca.halt_line ^ cb.halt_line) | (ca.resume ^ cb.resume) |
        (engine.open_bus() ^ open_bus_) | (engine.io_control() ^ io_control_) |
        (engine.pause_nmi_level() ^ pause_nmi_level_) |
        (engine.sampled_int() ^ sampled_int_) | (engine.sampled_nmi() ^ sampled_nmi_);
    if (diff2 || engine.opcode_fetches()!=opcode_fetches_ || engine.cycles()!=cycle_) [[unlikely]]
        return false;
    if (ca.request | cb.request | static_cast<unsigned>(engine.sampled_int()) | static_cast<unsigned>(sampled_int_)) [[unlikely]] {
        auto ra=ca.request;
        if (!engine.sampled_int()) ra&=static_cast<std::uint8_t>(~Z80::request_int);
        else if (ca.iff1) ra|=Z80::request_int;
        auto rb=static_cast<std::uint8_t>(cb.request);
        if (!sampled_int_) rb&=static_cast<std::uint8_t>(~Z80::request_int);
        else if (cb.iff1) rb|=Z80::request_int;
        if (ra!=rb) return false;
    }
    const auto* da=ca.data.uint8_array; const auto* db=cb.data.uint8_array;
    if (da[0]==db[0] && da[0]!=0xed) [[likely]] return true;
    if ((da[0]==0xfb)!=(db[0]==0xfb)) [[unlikely]] return false;
    if (da[0]==0xed || db[0]==0xed) [[unlikely]] {
        const bool rta=da[0]==0xed && (da[1]&0xc7)==0x45 && !(da[2]&1);
        const bool rtb=db[0]==0xed && (db[1]&0xc7)==0x45 && !(db[2]&1);
        if (rta!=rtb) return false;
        const bool lta=da[0]==0xed && (da[1]&0xf7)==0x57;
        const bool ltb=db[0]==0xed && (db[1]&0xf7)==0x57;
        return lta==ltb;
    }
    return true;
}
bool NativeMachine::step_and_match_boundary(const Console& engine, std::uint64_t target_cycle, bool allow_batch) {
    return advance_to_boundary(target_cycle,allow_batch) && equal_boundary_core(engine);
}
bool NativeMachine::advance_to_boundary(std::uint64_t target_cycle, bool allow_batch) {
    if (!in_session_) [[unlikely]] begin_session();
    auto& bus=*core_bus_;
    if (!allow_batch && cycle_<target_cycle && cycle_<sync_deadline_ &&
        !(bus.core.request | static_cast<unsigned>(sampled_int_))) [[likely]] {
        bus.core.int_line=0;
        bus.start=cycle_;
        cpu_.request=0;
        if (write_observer_) [[unlikely]] bus.insn_pc=bus.core.pc.uint16_value;
        const auto elapsed=z80_run(&bus.core,1);
        const auto end=cycle_+elapsed;
        if (end<sync_deadline_) [[likely]] {
            sampled_int_=vdp_.irq();
            sampled_nmi_=(bus.core.request & Z80::request_nmi)!=0;
            cycle_=end;
            if (end==target_cycle && !bus.core.resume) [[likely]] return true;
        } else {
            cpu_.request=bus.core.request;
            finish_interval_slow(end);
            if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
        }
        if (!bus.core.resume && cycle_<target_cycle) return false;
    }
    while (cycle_<target_cycle) {
        if (allow_batch && cycle_<sync_deadline_ && !sampled_int_ && !sampled_nmi_ && !vdp_.irq() &&
            !(bus.core.request & (Z80::request_nmi|Z80::request_int|Z80::request_reject_nmi)) &&
            !bus.core.resume && !bus.core.halt_line && !write_observer_) {
            const auto limit=std::min(target_cycle,sync_deadline_);
            if (limit>cycle_+Z80_MAXIMUM_CYCLES_PER_STEP+1) {
                const auto budget=static_cast<std::size_t>(limit-cycle_-Z80_MAXIMUM_CYCLES_PER_STEP-1);
                bus.core.int_line=0;
                bus.core.request&=static_cast<zuint8>(~Z80::request_int);
                bus.start=cycle_; bus.batch_mode=true; bus.had_io=false;
                cpu_.request=bus.core.request;
                const auto elapsed=z80_run(&bus.core,budget);
                bus.batch_mode=false;
                if (!bus.had_io) {
                    sampled_int_=false;
                    sampled_nmi_=false;
                    cycle_+=elapsed;
                } else {
                    cpu_.request=bus.core.request;
                    finish_interval(elapsed);
                    if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
                }
                continue;
            }
        }
        if (cycle_<sync_deadline_ && !(bus.core.request | static_cast<unsigned>(sampled_int_))) [[likely]] {
            bus.core.int_line=0;
            bus.start=cycle_;
            cpu_.request=0;
            if (write_observer_) [[unlikely]] bus.insn_pc=bus.core.pc.uint16_value;
            const auto elapsed=z80_run(&bus.core,1);
            const auto end=cycle_+elapsed;
            if (end<sync_deadline_) [[likely]] {
                sampled_int_=vdp_.irq();
                sampled_nmi_=(bus.core.request & Z80::request_nmi)!=0;
                cycle_=end;
            } else {
                cpu_.request=bus.core.request;
                finish_interval_slow(end);
                if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
            }
            if (!allow_batch && !bus.core.resume && cycle_<target_cycle) return false;
            continue;
        }
        if (cycle_>=sync_deadline_) [[unlikely]] {
            cpu_.request=bus.core.request;
            sync(cycle_);
            bus.core.request=cpu_.request;
        }
        const bool unsampled_nmi=(bus.core.request & Z80::request_nmi) && !sampled_nmi_;
        bus.core.int_line=sampled_int_ ? 1 : 0;
        if (sampled_int_) { if (bus.core.iff1) bus.core.request |= Z80::request_int; }
        else bus.core.request &= static_cast<zuint8>(~Z80::request_int);
        bus.start=cycle_;
        if (unsampled_nmi) [[unlikely]] bus.core.request &= static_cast<zuint8>(~Z80::request_nmi);
        cpu_.request=bus.core.request;
        if (write_observer_) [[unlikely]] bus.insn_pc=bus.core.pc.uint16_value;
        const auto elapsed=z80_run(&bus.core,1);
        if (unsampled_nmi) [[unlikely]] bus.core.request |= Z80::request_nmi;
        cpu_.request=bus.core.request;
        finish_interval(elapsed);
        if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
        if (!allow_batch && !bus.core.resume && cycle_<target_cycle) return false;
    }
    if (cycle_>=sync_deadline_) [[unlikely]] settle_events_slow();
    return cycle_==target_cycle && !bus.core.resume;
}
std::uint64_t NativeMachine::run_frame_watched(const FrameInput& next_input, const std::uint8_t* watched_pc,
                                               WatchCallback watch_fn, void* watch_ctx) {
    const bool was_in_session=in_session_;
    if (!was_in_session) begin_session();
    auto& bus=*core_bus_;
    struct Guard {
        NativeMachine& self;
        CoreBus& bus;
        bool was_in_session;
        ~Guard() {
            bus.batch_mode=false; bus.special_fetch=false;
            bus.watch_table=nullptr; bus.watch_fn=nullptr; bus.watch_ctx=nullptr;
            bus.bind_callbacks();
            if (!was_in_session) self.end_session();
        }
    } guard{*this,bus,was_in_session};
    bus.watch_table=watched_pc;
    bus.watch_fn=watch_fn;
    bus.watch_ctx=watch_ctx;
    bus.special_fetch=(watched_pc!=nullptr || write_observer_!=nullptr);
    bus.bind_callbacks();
    set_input(next_input);
    const auto target=(cycle_/frame_cycles+1)*frame_cycles;
    while (cycle_<target || bus.core.resume==Z80::resume_xy) {
        if (cycle_<target && cycle_<sync_deadline_ && !sampled_int_ && !sampled_nmi_ && !vdp_.irq() &&
            !(bus.core.request & (Z80::request_nmi|Z80::request_int|Z80::request_reject_nmi)) &&
            !bus.core.resume && !bus.core.halt_line) {
            const auto limit=std::min(target,sync_deadline_);
            if (limit>cycle_+Z80_MAXIMUM_CYCLES_PER_STEP+1) {
                const auto budget=static_cast<std::size_t>(limit-cycle_-Z80_MAXIMUM_CYCLES_PER_STEP-1);
                bus.core.int_line=0;
                bus.core.request&=static_cast<zuint8>(~Z80::request_int);
                bus.start=cycle_; bus.batch_mode=true; bus.had_io=false;
                bus.insn_pc=bus.core.pc.uint16_value;
                cpu_.request=bus.core.request;
                const auto elapsed=z80_run(&bus.core,budget);
                bus.batch_mode=false;
                if (!bus.had_io) {
                    sampled_int_=false;
                    sampled_nmi_=false;
                    cycle_+=elapsed;
                } else {
                    cpu_.request=bus.core.request;
                    finish_interval(elapsed);
                    if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
                }
                continue;
            }
        }
        if (cycle_>=sync_deadline_) [[unlikely]] {
            cpu_.request=bus.core.request;
            sync(cycle_);
            bus.core.request=cpu_.request;
        }
        const bool unsampled_nmi=(bus.core.request & Z80::request_nmi) && !sampled_nmi_;
        bus.core.int_line=sampled_int_ ? 1 : 0;
        if (sampled_int_) { if (bus.core.iff1) bus.core.request |= Z80::request_int; }
        else bus.core.request &= static_cast<zuint8>(~Z80::request_int);
        bus.start=cycle_; bus.batch_mode=false; bus.had_io=false;
        bus.insn_pc=bus.core.pc.uint16_value;
        if (unsampled_nmi) [[unlikely]] bus.core.request &= static_cast<zuint8>(~Z80::request_nmi);
        cpu_.request=bus.core.request;
        const auto elapsed=z80_run(&bus.core,1);
        if (unsampled_nmi) [[unlikely]] bus.core.request |= Z80::request_nmi;
        cpu_.request=bus.core.request;
        finish_interval(elapsed);
        if (cpu_.request!=bus.core.request) [[unlikely]] bus.core.request=cpu_.request;
    }
    return cycle_-target;
}
void NativeMachine::run_until_cycle(std::uint64_t target) {
    if (in_session_) end_session();
    while (cycle_<target || cpu_.resume==Z80::resume_xy) {
        if (cycle_<target && cycle_<sync_deadline_ && !sampled_int_ && !sampled_nmi_ && !vdp_.irq() &&
            !(cpu_.request & (Z80::request_nmi|Z80::request_int|Z80::request_reject_nmi)) &&
            !cpu_.resume && !cpu_.halt_line && !write_observer_) {
            const auto limit=std::min(target,sync_deadline_);
            if (limit>cycle_+Z80_MAXIMUM_CYCLES_PER_STEP+1) {
                const auto budget=static_cast<std::size_t>(limit-cycle_-Z80_MAXIMUM_CYCLES_PER_STEP-1);
                cpu_.set_int_line(false);
                auto& bus=ensure_core();
                bus.start=cycle_; bus.batch_mode=true; bus.had_io=false;
                bus.bind_callbacks();
                bus.load(cpu_);
                const auto elapsed=z80_run(&bus.core,budget);
                bus.store(cpu_);
                if (!bus.had_io) {
                    sampled_int_=false;
                    sampled_nmi_=false;
                    cycle_+=elapsed;
                } else {
                    finish_interval(elapsed);
                }
                continue;
            }
        }
        step();
    }
}
bool NativeMachine::run_until_return(std::uint16_t sentinel_pc, std::uint16_t return_sp, unsigned max_steps) {
    begin_session();
    struct Guard {
        NativeMachine& self;
        ~Guard() { self.end_session(); }
    } guard{*this};
    for (unsigned step_count=0; step_count<max_steps; ++step_count) {
        step_in_session();
        if ((step_count&255u)==255u) discard_psg_output();
        if (session_pc()==sentinel_pc && session_sp()==return_sp && !session_resumed()) return true;
    }
    return false;
}
std::uint64_t native_step(Machine& engine) {
    CoreBus bus{engine,engine.cycles()};
    return bus.run(engine.cpu());
}
std::uint64_t NativeMachine::run_frame(const FrameInput& next_input) {
    if (in_session_) end_session();
    pending_pads_=next_input.pads; pending_reset_=next_input.reset; pending_pause_=next_input.pause;
    const auto target=(cycle_/frame_cycles+1)*frame_cycles;
    while (cycle_<target || cpu_.resume==Z80::resume_xy) {
        if (cycle_<target && cycle_<sync_deadline_ && !sampled_int_ && !sampled_nmi_ && !vdp_.irq() &&
            !(cpu_.request & (Z80::request_nmi|Z80::request_int|Z80::request_reject_nmi)) &&
            !cpu_.resume && !cpu_.halt_line && !write_observer_) {
            const auto limit=std::min(target,sync_deadline_);
            if (limit>cycle_+Z80_MAXIMUM_CYCLES_PER_STEP+1) {
                const auto budget=static_cast<std::size_t>(limit-cycle_-Z80_MAXIMUM_CYCLES_PER_STEP-1);
                cpu_.set_int_line(false);
                auto& bus=ensure_core();
                bus.start=cycle_; bus.batch_mode=true; bus.had_io=false;
                bus.bind_callbacks();
                bus.load(cpu_);
                const auto elapsed=z80_run(&bus.core,budget);
                bus.store(cpu_);
                if (!bus.had_io) {
                    sampled_int_=false;
                    sampled_nmi_=false;
                    cycle_+=elapsed;
                } else {
                    finish_interval(elapsed);
                }
                continue;
            }
        }
        step();
    }
    return cycle_-target;
}

namespace {
// The arbitration state of a boundary as the pinned core sees it once the
// boundary's INT sample is applied (z80_int at Z80.c 2380-2383).
struct Arbitration {
    std::uint8_t request;
    bool sampled_int, sampled_nmi, ei, retn, ld_a_ir;
    bool operator==(const Arbitration&) const = default;
};
Arbitration arbitration(const Console& m) {
    const auto& c=m.cpu();
    auto request=c.request;
    if (!m.sampled_int()) request&=static_cast<std::uint8_t>(~Z80::request_int);
    else if (c.iff1) request|=Z80::request_int;
    const auto* d=c.data.uint8_array;
    return {request,m.sampled_int(),m.sampled_nmi(),d[0]==0xfb,
        d[0]==0xed && (d[1]&0xc7)==0x45 && !(d[2]&1), d[0]==0xed && (d[1]&0xf7)==0x57};
}
auto registers(const Z80& c) {
    return std::tuple{c.pc.uint16_value,c.sp.uint16_value,c.af.uint16_value,c.bc.uint16_value,c.de.uint16_value,
        c.hl.uint16_value,c.af_.uint16_value,c.bc_.uint16_value,c.de_.uint16_value,c.hl_.uint16_value,
        c.ix_iy[0].uint16_value,c.ix_iy[1].uint16_value,c.memptr.uint16_value,c.i,c.r,c.iff1,c.iff2,c.im,
        c.q,c.halt_line,c.resume};
}
auto console(const Console& m) {
    return std::tuple{m.cycles(),m.opcode_fetches(),m.open_bus(),m.io_control(),m.pause_nmi_level()};
}

bool excluded(const std::string& field, Scope scope) {
    if (scope==Scope::boundary && !field.starts_with("cpu.") && !field.starts_with("machine.")) return true;
    for (const char* prefix:{"cpu.data","cpu.int_line","cpu.request","machine.sampled_int","machine.sampled_nmi",
                             "psg.writes","psg.samples","memory.cartridge_ram_dirty"})
        if (field.starts_with(prefix)) return true;
    return false;
}
}
bool equal(const Console& engine, const Console& oracle, Scope scope) {
    if (registers(engine.cpu())!=registers(oracle.cpu()) ||
        arbitration(engine)!=arbitration(oracle) || console(engine)!=console(oracle)) return false;
    if (scope==Scope::boundary) return true;
    // Fast path: if both consoles are unsettled at the exact same chip cycles
    // with no pending events before `cycles()`, identical unsettled state
    // mathematically guarantees identical settled state because sync() is deterministic.
    if (engine.can_compare_unsettled(oracle)) {
        if (Console::same_memory(engine.memory(),oracle.memory()) &&
            engine.vdp_unsettled()==oracle.vdp_unsettled() &&
            Console::same_sound_state(engine.psg_unsettled(),oracle.psg_unsettled()) &&
            engine.same_inputs(oracle)) return true;
    }
    // The remaining console fields (input latches, scheduled NMI) and the
    // chips: the per-field list is slow, so it runs on a mismatch only.
    if (!(Console::same_memory(engine.memory(),oracle.memory()) && engine.settled_vdp()==oracle.settled_vdp() &&
          Console::same_sound_state(engine.settled_psg(),oracle.settled_psg()))) return false;
    return engine.same_inputs(oracle);
}
bool equal_whole_proven(const Console& engine, const Console& oracle, ProvenBuffers& proven) {
    if (registers(engine.cpu())!=registers(oracle.cpu()) ||
        arbitration(engine)!=arbitration(oracle) || console(engine)!=console(oracle)) return false;
    auto check_pair=[&](const Vdp& evdp, const Vdp& ovdp, const Psg& epsg, const Psg& opsg) -> bool {
        const auto ev=evdp.vram_version(), ov=ovdp.vram_version();
        const auto ed=evdp.drawing_version(), od=ovdp.drawing_version();
        const auto ec=evdp.picture_version(), oc=ovdp.picture_version();
        const auto er=engine.memory().cart_ram_version(), or_=oracle.memory().cart_ram_version();
        const bool sv=(proven.ev!=0 && proven.ev==ev && proven.ov==ov);
        const bool sd=(proven.ed!=0 && proven.ed==ed && proven.od==od);
        const bool sc=(proven.ec!=0 && proven.ec==ec && proven.oc==oc);
        const bool sr=(proven.er!=0 && proven.er==er && proven.or_==or_);
        if (!(Console::same_memory_skip_cart(engine.memory(),oracle.memory(),sr) &&
              evdp.equals_skip_proven(ovdp,sv,sd,sc) &&
              Console::same_sound_state(epsg,opsg) &&
              engine.same_inputs(oracle))) return false;
        proven={ev,ov,ed,od,ec,oc,er,or_};
        return true;
    };
    if (engine.can_compare_unsettled(oracle)) {
        if (check_pair(engine.vdp_unsettled(),oracle.vdp_unsettled(),
                       engine.psg_unsettled(),oracle.psg_unsettled())) return true;
    }
    return check_pair(engine.settled_vdp(),oracle.settled_vdp(),engine.settled_psg(),oracle.settled_psg());
}
std::vector<std::string> differences(const Console& engine, const Console& oracle, Scope scope) {
    std::vector<std::string> out;
    for (const auto& d:oracle.differences(engine)) {
        if (excluded(d.field,scope)) continue;
        out.push_back(d.field+": "+(d.can_carry_rom ? std::string("different (values redacted)") :
            "oracle="+d.original+", engine="+d.replacement));
    }
    const auto a=arbitration(oracle), b=arbitration(engine);
    auto add=[&](const char* name, unsigned x, unsigned y) {
        if (x!=y) out.push_back(std::string("arbitration.")+name+": oracle="+std::to_string(x)+", engine="+std::to_string(y));
    };
    add("request",a.request,b.request); add("sampled_int",a.sampled_int,b.sampled_int);
    add("sampled_nmi",a.sampled_nmi,b.sampled_nmi); add("after_ei",a.ei,b.ei);
    add("after_retn",a.retn,b.retn); add("after_ld_a_ir",a.ld_a_ir,b.ld_a_ir);
    return out;
}
std::vector<std::string> queue_differences(const Console& engine, const Console& oracle) {
    std::vector<std::string> out;
    if (engine.memory().cartridge_ram_dirty()!=oracle.memory().cartridge_ram_dirty())
        out.push_back("memory.cartridge_ram_dirty: oracle="+std::to_string(oracle.memory().cartridge_ram_dirty())+
                      ", engine="+std::to_string(engine.memory().cartridge_ram_dirty()));
    const auto& a=oracle.settled_psg().writes(); const auto& b=engine.settled_psg().writes();
    if (a!=b) out.push_back("psg.writes: oracle "+std::to_string(a.size())+" waiting, engine "+std::to_string(b.size())+
                            " waiting, different");
    return out;
}
bool same_machine(const Console& engine, const Console& oracle) {
    const bool state=equal(engine,oracle,Scope::whole);
    auto lines=queue_differences(engine,oracle);
    if (state && lines.empty()) return true;
    if (!state) for (auto& line:differences(engine,oracle,Scope::whole)) lines.push_back(std::move(line));
    for (const auto& line:lines) std::cerr<<line<<'\n';
    return false;
}
}
