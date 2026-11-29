// SPDX-License-Identifier: GPL-3.0-or-later
#include "machine/machine.h"
#include "oracle/native_machine.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace psmodern;
// The authored programs run on the oracle's native machine: since milestone 14 it is
// the only machine that steps the pinned core with no registered routine (the engine
// does so only during the transition). Tests of host hooks stay on the engine.
using Native = oracle::NativeMachine;
namespace {
void check(bool v, const char* message) { if (!v) throw std::runtime_error(message); }
std::shared_ptr<const Memory::Rom> program(std::initializer_list<std::uint8_t> code) {
    auto rom=std::make_shared<Memory::Rom>(512*1024,0);
    std::copy(code.begin(),code.end(),rom->begin());
    return rom;
}
void startup_state() {
    Native m(program({0})); const auto& c=m.cpu();
    check(c.pc.uint16_value==0 && c.sp.uint16_value==0xdff0 && c.af.uint16_value==0xab42 &&
          c.bc.uint16_value==2 && c.de.uint16_value==0xa51b && c.hl.uint16_value==0,"initial CPU primary registers");
    check(c.af_.uint16_value==0 && c.bc_.uint16_value==0x0200 && c.de_.uint16_value==0xc700 &&
          c.hl_.uint16_value==0xc75f && c.ix_iy[0].uint16_value==0 && c.ix_iy[1].uint16_value==0,
          "initial CPU alternate and index registers");
    check(c.i==0 && c.r==0x1d && c.iff1==0 && c.iff2==0 && c.im==1 && c.memptr.uint16_value==0,
          "initial interrupt and refresh state");
    check(m.cycles()==0 && m.vdp().dot()==1 && m.vdp().irq() && c.int_line,
          "initial VDP phase and IRQ");
    check(m.memory().memory_control()==0xab && m.memory().read(0xc000)==0xab &&
          m.memory().read(0xc001)==0 && m.vdp().cram()==initial_state::cram,"initial memory and palette");
}
void timing() {
    Native m(program({0x3e,0x42,0xd3,0x7f,0xdb,0xbe,0xdd,0xd3,0x7f}));
    check(m.step()==7,"LD duration");
    check(m.step()==11,"OUT duration");
    // Port accesses happen at T3 of the I/O M-cycle: M-cycle start plus three.
    check(m.last_access()==PortAccess{17,0x7f,0x42,true},"OUT at T3");
    check(m.psg().writes()==std::vector<PsgWrite>{{17,0x42}},"PSG receives the T3 timestamp");
    check(m.step()==11,"IN duration");
    check(m.last_access()==PortAccess{28,0xbe,0,false},"IN at T3");
    check(m.step()==4 && m.cpu().resume==Z80::resume_xy,"prefix resume");
    check(m.step()==11 && m.cpu().resume==0,"prefixed OUT");
    check(m.last_access()==PortAccess{43,0x7f,0,true},"prefixed OUT at T3");
    Native block(program({0xed,0x41,0xed,0xa3,0xed,0xa2}));
    block.cpu().bc.uint16_value=0x017f; block.cpu().hl.uint16_value=0xc100;
    block.memory().write(0xc100,0x5a);
    check(block.step()==12 && block.last_access()==PortAccess{11,0x7f,1,true},"OUT (C) at T3");
    check(block.step()==16 && block.last_access()==PortAccess{27,0x7f,0x5a,true},"OUTI at T3");
    check(block.step()==16 && block.last_access()==PortAccess{40,0x7f,0,false},"INI at T3");
}
void ports() {
    Native m(program({0}));
    m.set_pad(0,{true,false,true,false,true,true});
    m.set_pad(1,{false,true,false,true,false,true}); m.set_reset(true);
    check(m.read_port(0xdc,0)==0x4a,"pad A and B");
    check(m.read_port(0xdd,0)==0xe5,"pad B and reset");
    m.write_port(0x3f,0,0);
    check((m.read_port(0xdc,0)&0x20)==0 && (m.read_port(0xdd,0)&0xc8)==0,"outputs low");
    m.write_port(0x01,0xf0,0);
    check((m.read_port(0xc0,0)&0x20)!=0 && (m.read_port(0xff,0)&0xc8)==0xc8,"output mirrors");
    m.write_port(0x3e,0x04,0);
    check(m.read_port(0xdc,0)==0 && m.read_port(0xdd,0)==0,"I/O disabled returns open bus");
    m.write_port(0x3f,0,0);
    m.write_port(0x00,0,0);
    check(m.read_port(0xc0,0)!=0xff,"I/O enabled by mirror");
    check((m.read_port(0xdd,0)&0xc8)==0,"I/O control remains writable while inputs disabled");
    for (int p=0x40;p<0x80;++p) {
        m.write_port(p,0x55,0);
        check(m.read_port(p,0)==m.read_port(0x7e + (p&1),0),"counter mirrors");
    }
    for (int p=0xc0;p<=0xff;++p) check(m.read_port(p,0)==m.read_port(0xdc+(p&1),0),"controller mirrors");
    // Each mirror must change the register itself: a distinct value per port,
    // and the outputs driven low again before each I/O control mirror.
    for (int p=0;p<0x40;p+=2) { m.write_port(p,p,0); check(m.memory().memory_control()==p,"memory-control mirrors"); }
    m.write_port(0x00,0,0);
    for (int p=1;p<0x40;p+=2) {
        m.write_port(0x3f,0,0); check((m.read_port(0xdd,0)&0xc8)==0,"I/O control outputs low before mirror");
        m.write_port(p,0xf0,0); check((m.read_port(0xdd,0)&0xc8)==0xc8,"I/O control mirrors");
    }
    Native open(program({0xdb,0x3e}));
    open.step(); check((open.cpu().af.uint16_value>>8)==0x3e,"SMS1 I/O open bus follows memory access");
}
void vdp_control() {
    Vdp v;
    check(v.irq(),"initial VBlank IRQ");
    check(v.read_status(0x1b)==0xdb && !v.irq(),"initial status and clear");
    check(v.read_status(0x05)==0x05,"status flags cleared");
    auto command=[&](unsigned address,unsigned code) {
        v.write_control(address&255); v.write_control((code<<6)|(address>>8));
    };
    auto settle=[&] { v.sync(v.cycle()+64); };
    command(0x3fff,1); v.write_data(0x6a); settle(); v.write_data(0xb1); settle();
    command(0x3fff,0); settle();
    check(v.read_data()==0x6a,"prefetch reads the last VRAM address"); settle();
    check(v.read_data()==0xb1,"prefetch wraps the address"); settle();
    command(0x20,1); v.write_data(0x92);
    check(v.read_data()==0x92,"data write updates buffer before slot service"); settle();
    command(0x3fff,3); v.write_data(0xff); settle(); v.write_data(0xc3); settle();
    check(v.cram()[31]==0x3f && v.cram()[0]==3,"CRAM masking and wrap");
    v.write_control(0x99); v.read_data(); settle(); v.write_control(0x55); v.write_control(0x80);
    check(v.registers()[0]==0x55,"data read resets control latch");
    v.write_control(0x99); v.write_data(0); settle(); v.write_control(0x66); v.write_control(0x81);
    check(v.registers()[1]==0x66,"data write resets control latch");
    v.write_control(0x99); v.read_status(0); v.write_control(0x77); v.write_control(0x82);
    check(v.registers()[2]==0x77,"status read resets control latch");
    auto regs=v.registers();
    for (unsigned reg=11;reg<16;++reg) {
        v.write_control(0x33); v.write_control(0x80|reg);
        check(v.registers()==regs,"unknown register ignored");
    }
    command(0x0100,0); settle(); v.write_data(0x4b); settle();
    check(v.vram()[0x0101]==0x4b,"code zero writes VRAM after prefetch");
    command(0x0200,2); v.write_data(0x2c); settle();
    check(v.vram()[0x0200]==0x2c,"code two data write targets VRAM");
}
void vdp_timing() {
    Vdp v; v.read_status(0);
    v.write_control(0); v.write_control(0x80); // line IRQ off
    auto next=v.next_irq(); check(next==43986,"frame IRQ query");
    v.sync(*next-1); check(!v.irq(),"frame IRQ not early");
    auto early=v;
    check(!(early.read_status(0)&0x80) && early.v_counter()==0xc0,
          "frame bit and V counter unchanged one cycle before the frame event");
    v.sync(*next); check(v.irq() && v.v_counter()==0xc1,"frame IRQ and V counter change together");
    auto both=v;
    check((both.read_status(0)&0x80) && !both.irq(),"frame bit readable with the pending IRQ");
    early.sync(*next); check(early.irq(),"status read before the event does not cancel it");
    check(v.read_status(0)&0x80,"frame status bit");
    check(!v.irq(),"status drops IRQ");
    // The 64 zero sprite entries all cover line 1; overflow uses the same point.
    Vdp overflow; overflow.read_status(0);
    overflow.sync(209); auto before_overflow=overflow;
    check(!(before_overflow.read_status(0)&0x40) && before_overflow.v_counter()==0,
          "overflow and V counter unchanged one cycle before the event");
    overflow.sync(210);
    check((overflow.read_status(0)&0x40) && overflow.v_counter()==1,
          "overflow and V counter change at the frame-event point");
    v.write_control(0); v.write_control(0x81); v.sync(2*Machine::frame_cycles+43986);
    check(!v.irq(),"disabled pending frame");
    v.write_control(0x20); v.write_control(0x81); check(v.irq(),"enable pending frame");
    Vdp disabled; disabled.read_status(0);
    disabled.write_control(0); disabled.write_control(0x80);
    disabled.write_control(0); disabled.write_control(0x81);
    check(!disabled.next_irq(),"no future IRQ with both enables off");
    disabled.sync(43986); check(!disabled.irq(),"disabled frame IRQ remains pending");
    disabled.write_control(0x20); disabled.write_control(0x81);
    check(disabled.irq() && disabled.next_irq()==43986,"enable asserts an already pending IRQ");
    check((disabled.read_status(0)&0x80) && !disabled.irq(),"status read returns and clears a pending frame bit");
    Vdp counters; counters.sync(218*228-16); check(counters.v_counter()==0xda,"V counter DA");
    counters.sync(219*228-16); check(counters.v_counter()==0xd5,"V counter jump");
    Vdp line; line.read_status(0); line.write_control(0); line.write_control(0x81);
    line.write_control(0); line.write_control(0x8a); // R10 updates on next reload
    line.sync(261*228+211); line.read_status(0);
    line.sync(Machine::frame_cycles+211); check(line.irq(),"line counter underflow");
    line.read_status(0); check(!line.irq(),"line status clear");
    Vdp reload; reload.read_status(0);
    reload.write_control(1); reload.write_control(0x8a);
    reload.sync(193*228+210); auto old=reload.line_counter();
    reload.write_control(5); reload.write_control(0x8a);
    check(reload.line_counter()==old,"R10 does not immediately alter counter");
    reload.sync(193*228+211); check(reload.line_counter()==5,"R10 written before reload event");
    reload.write_control(7); reload.write_control(0x8a);
    check(reload.line_counter()==5,"R10 written after reload waits");
    reload.sync(194*228+210); check(reload.line_counter()==5,"counter unchanged before next reload");
    reload.sync(194*228+211); check(reload.line_counter()==7,"counter reload uses new R10");
    // The line event follows the frame event by one CPU cycle within a line.
    Vdp order; order.read_status(0);
    order.write_control(0x10); order.write_control(0x80);
    order.write_control(0); order.write_control(0x81);
    order.write_control(0); order.write_control(0x8a);
    order.sync(200*228); check(order.next_irq()==261*228+211,"line IRQ query one cycle after frame point");
    order.sync(261*228+210); check(!order.irq(),"line IRQ not at the frame-event cycle");
    order.sync(261*228+211); check(order.irq(),"line IRQ one cycle after the frame-event cycle");
    // A latch at CPU cycle c reads dot floor(1+1.5c)+3 within the line.
    Vdp hc; check(hc.h_counter()==0,"H latch power-on"); hc.sync(209); check(hc.h_counter()==0,"H read remains latched");
    hc.latch_h_counter(); check(hc.h_counter()==0xf3,"H count F3 one cycle before the frame event");
    hc.sync(210); hc.latch_h_counter(); check(hc.h_counter()==0xf4,"H count F4 at the frame event");
    hc.sync(211); hc.latch_h_counter(); check(hc.h_counter()==0xf5,"H count F5 at the line event");

    Vdp sequence;
    auto map_v=[](unsigned line) { return static_cast<std::uint8_t>(line<=0xda ? line : line-6); };
    for (unsigned physical=0;physical<262;++physical) {
        sequence.sync(physical*228+209);
        check(sequence.v_counter()==map_v(physical),"V counter before transition");
        sequence.sync(physical*228+210);
        check(sequence.v_counter()==map_v((physical+1)%262),"V counter at transition");
    }
    Vdp all_lines; all_lines.read_status(0);
    all_lines.write_control(0x10); all_lines.write_control(0x80);
    all_lines.write_control(0); all_lines.write_control(0x81);
    all_lines.write_control(3); all_lines.write_control(0x8a);
    unsigned counter=0xfc;
    for (unsigned physical=0;physical<262;++physical) {
        all_lines.sync(physical*228+210);
        check(all_lines.line_counter()==counter,"line counter before event");
        bool pending=false;
        if (physical<192 || physical==261) {
            if (counter==0) { counter=3; pending=true; } else --counter;
        } else counter=3;
        all_lines.sync(physical*228+211);
        check(all_lines.line_counter()==counter && all_lines.irq()==pending,"line counter at event");
        all_lines.read_status(0);
    }
}
void irq_boundaries() {
    auto prepare=[](auto& m) {
        m.read_port(0xbf,0); m.write_port(0xbf,0,0); m.write_port(0xbf,0x80,0);
        m.cpu().iff1=m.cpu().iff2=1; m.cpu().sp.uint16_value=0xdff0;
    };
    Machine before(program({0})); prepare(before); auto when=before.next_irq(); check(when==43986,"query assertion time");
    before.advance(*when-3); int hooks=0;
    auto hook=[&](std::uint16_t,Memory::Mapping)->std::optional<std::uint16_t>{ ++hooks; return {}; };
    before.step(hook); check(hooks==1,"hook before pending IRQ");
    check(before.cycles()==*when+1,"next-IRQ query predicts the sampled assertion");
    before.step(hook); check(hooks==1 && before.cpu().pc.uint16_value==0x38,"IRQ at E-1 suppresses hook");
    Native at(program({0})); prepare(at); at.advance(*when-4);
    at.step(); check(at.cycles()==*when,"IRQ at E boundary");
    at.step(); check(at.cpu().pc.uint16_value==2,"IRQ at E waits for next sample");
    at.step(); check(at.cpu().pc.uint16_value==0x38,"IRQ accepted after E sample");
    Native clear(program({0xdb,0xbf,0})); prepare(clear); clear.advance(*when-8);
    clear.step(); check(!clear.vdp().irq(),"status read clears new IRQ");
    clear.step(); check(clear.cpu().pc.uint16_value==3,"status read suppresses acceptance");
    Native loop(program({0})), advanced(program({0}));
    for (int i=0;i<30000;++i) loop.step();
    advanced.advance(120000);
    check(loop.vdp()==advanced.vdp(),"NOP loop and advance VDP state");
    check(loop.psg()==advanced.psg(),"NOP loop and advance PSG state and samples");
    Native no_cpu(program({0})); no_cpu.read_port(0xbf,0);const auto before_zero=no_cpu;no_cpu.advance(0);
    check(no_cpu.equivalent(before_zero),"advance(0) preserves the complete machine state");
    no_cpu.advance(43986); check(no_cpu.vdp().irq() && !no_cpu.cpu().int_line,"advance excludes INT first visible at E");
    no_cpu.advance(1); check(no_cpu.cpu().int_line,"advance samples INT at E-1");
}
void input_frames() {
    Native m(program({0})); m.set_pad(0,{true});
    check(!(m.read_port(0xdc,0)&1),"frame zero input");
    m.advance(1000); m.set_pad(0,{}); m.set_reset(true); m.set_pause(true);
    check(m.next_nmi()==Machine::frame_cycles+Machine::pause_sample_offset,
          "query predicts a mid-frame Pause after the next latch");
    check(!(m.read_port(0xdc,m.cycles())&1) && (m.read_port(0xdd,m.cycles())&0x10),
          "mid-frame input is not yet latched");
    m.advance(Machine::frame_cycles-m.cycles());
    check((m.read_port(0xdc,m.cycles())&1) && !(m.read_port(0xdd,m.cycles())&0x10),
          "pad and reset latch at frame start");
    check(m.next_nmi()==Machine::frame_cycles+Machine::pause_sample_offset,
          "Pause latches at the boundary and schedules its hardware sample");
    Native f(program({0})); auto overshoot=f.run_frame({});
    check(overshoot<4 && f.cycles()==Machine::frame_cycles+overshoot,"frame run and overshoot");
    Native framed(program({0}));
    FrameInput pressed; pressed.pads[0].one=true; pressed.reset=true;
    check(framed.read_port(0xdc,0)&0x10,"frame zero starts released");
    framed.run_frame(pressed);
    check(!(framed.read_port(0xdc,framed.cycles())&0x10) &&
          !(framed.read_port(0xdd,framed.cycles())&0x10),
          "run_frame supplies input for its ending boundary");
    framed.run_frame({});
    check((framed.read_port(0xdc,framed.cycles())&0x10) &&
          (framed.read_port(0xdd,framed.cycles())&0x10),
          "following frame input replaces previous state");
    Native prefix(program({0xdd,0})); prefix.advance(Machine::frame_cycles-2);
    check(prefix.run_frame({})==6 && prefix.cpu().resume==0 && prefix.cpu().pc.uint16_value==2,
          "frame run completes an instruction spanning its boundary");
    Native h(program({0}));
    h.write_port(0x3f,0,0); h.advance(210);
    check(h.read_port(0x7f,h.cycles())==0,"H latch retains old value");
    h.write_port(0x3f,0x20,h.cycles());
    check(h.read_port(0x41,h.cycles())==0xf4,"TH rising edge latches H counter");
    h.advance(2); check(h.read_port(0x7f,h.cycles())==0xf4,"H latch remains stable");
    h.write_port(0x3f,0,h.cycles()); h.write_port(0x3f,0x20,h.cycles());
    check(h.read_port(0x7f,h.cycles())==0xf6,"next TH rising edge updates H counter");
    // The latch reads three dots after the TH write: cycle 34 is dot 52 and
    // cycle 35 is dot 53, so a delay of two or four dots would fail one check.
    Native edge(program({0}));
    edge.write_port(0x3f,0,0); edge.write_port(0x3f,0x20,34);
    check(edge.read_port(0x7f,34)==0x1b,"TH at dot 52 latches dot 55");
    edge.write_port(0x3f,0,35); edge.write_port(0x3f,0x20,35);
    check(edge.read_port(0x7f,35)==0x1c,"TH at dot 53 latches dot 56");
    // LD A,0; OUT (3F),A; LD A,20; OUT (3F),A; IN A,(7F): the second OUT's
    // T3 is cycle 35 (dot 53), so the latch holds dot 56.
    Native out(program({0x3e,0x00,0xd3,0x3f,0x3e,0x20,0xd3,0x3f,0xdb,0x7f}));
    out.step(); out.step(); out.step(); out.step();
    check(out.last_access()==PortAccess{35,0x3f,0x20,true},"TH OUT at T3");
    out.step(); check((out.cpu().af.uint16_value>>8)==0x1c,"H latch three dots after a T3 OUT");
}
void cpu() {
    Machine m(program({0xdd,0x21,0x34,0x12,0x76}));
    m.cpu().r=0xfe;
    int hooks=0;
    auto hook=[&](std::uint16_t pc, Memory::Mapping loc)->std::optional<std::uint16_t> {
        ++hooks; check(loc.kind==Memory::Kind::rom && loc.bank==0,"hook mapping");
        return pc==4 ? std::optional<std::uint16_t>(0x20) : std::nullopt;
    };
    check(m.step(hook)==4 && hooks==1,"prefix first half");
    Machine snap=m;
    check(m.step(hook)==10 && hooks==1,"prefix resume excludes hook");
    check(snap.step()==10 && snap.cpu().ix_iy[0].uint16_value==m.cpu().ix_iy[0].uint16_value,"prefix snapshot");
    check(m.cpu().r==0x80,"prefix R bit seven");
    auto before=m.cycles();
    auto fetches=m.opcode_fetches();
    check(m.step(hook)==4 && m.cpu().pc.uint16_value==0x21 && m.cpu().r==0x81 && m.cycles()==before+4,"redirect");
    check(m.opcode_fetches()==fetches+1,"redirect does not fetch twice");
    Native indexed(program({0xdd,0xcb,0x00,0x46})); indexed.cpu().ix_iy[0].uint16_value=0xc000;
    check(indexed.step()==4 && indexed.step()==16 && indexed.cpu().r==0x1f,"indexed CB counts only M1 fetches");
    Native halt(program({0x76}));
    check(halt.step()==4 && halt.cpu().resume==Z80::resume_halt,"HALT");
    check(halt.step()==4 && halt.cpu().r==0x1f,"HALT increments R");
    halt.cpu().sp.uint16_value=0xdff0; halt.set_pause(true);
    halt.advance(Machine::frame_cycles-halt.cycles()+Machine::pause_sample_offset+1);
    check(halt.step()==11 && halt.cpu().pc.uint16_value==0x66 && halt.cpu().r==0x20,"NMI exits HALT");
    Native halt_irq(program({0x76}));
    halt_irq.read_port(0xbf,0);
    halt_irq.advance(1); // Sample the cleared line before enabling interrupts.
    halt_irq.cpu().iff1=halt_irq.cpu().iff2=1;
    check(halt_irq.step()==4 && halt_irq.cpu().resume==Z80::resume_halt,"IRQ HALT setup");
    halt_irq.advance(43987-halt_irq.cycles());
    check(halt_irq.step()==13 && halt_irq.cpu().pc.uint16_value==0x38,
          "IRQ exits HALT without an extra idle M1");
}
void interrupts() {
    Machine m(program({0xfb,0x00,0x00}));
    m.cpu().im=1; m.cpu().sp.uint16_value=0xdff0;
    check(m.step()==4 && m.cpu().iff1,"EI");
    check(m.step()==4 && m.cpu().pc.uint16_value==2,"EI delay");
    check(m.step()==13 && m.cpu().pc.uint16_value==0x38 && m.cpu().r==0x20,"IM1 acceptance");
    int calls=0;
    auto redirect=[&](std::uint16_t pc, Memory::Mapping) -> std::optional<std::uint16_t> {
        ++calls; check(pc==0x38,"hook targets ISR after IRQ"); return 0x42;
    };
    auto fetches=m.opcode_fetches(); auto old_r=m.cpu().r; auto old_cycle=m.cycles();
    check(m.step(redirect)==4 && calls==1 && m.cpu().pc.uint16_value==0x43,"interrupt redirect");
    check(m.opcode_fetches()==fetches+1 && m.cpu().r==old_r+1 && m.cycles()==old_cycle+4,"interrupt redirect costs only instruction");
    Machine q(program({0})); q.cpu().sp.uint16_value=0xdff0; q.cpu().im=1; q.cpu().iff1=1;
    int rejected_hook=0;
    auto pending=[&](std::uint16_t, Memory::Mapping)->std::optional<std::uint16_t>{ ++rejected_hook; return {}; };
    check(q.step(pending)==13 && rejected_hook==0 && q.cpu().pc.uint16_value==0x38,"no hook for interrupted fetch");
    check(q.step(redirect)==4 && calls==2 && q.cpu().pc.uint16_value==0x43,"redirect after pending interrupt");
    Machine pref(program({0xdd,0x21,0,0,0})); pref.cpu().im=1; pref.cpu().iff1=0; pref.cpu().sp.uint16_value=0xdff0;
    check(pref.step()==4 && pref.cpu().resume==Z80::resume_xy,"prefix before interrupt");
    pref.cpu().iff1=1; rejected_hook=0;
    check(pref.step(pending)==10 && rejected_hook==0,"interrupt deferred until prefix completes");
    check(pref.step(pending)==13 && rejected_hook==0 && pref.cpu().pc.uint16_value==0x38,"IRQ after prefix");
    Native n(program({0})); n.cpu().sp.uint16_value=0xdff0;
    n.set_pause(true);
    check(n.next_nmi()==Machine::pause_sample_offset,"query includes pending frame-zero Pause");
    n.advance(0);
    check(n.next_nmi()==Machine::pause_sample_offset,"future Pause NMI query");
    n.advance(Machine::pause_sample_offset+1);
    check(n.next_nmi()==Machine::pause_sample_offset+1,"pending NMI query");
    check(n.step()==11 && n.cpu().pc.uint16_value==0x66,"NMI acceptance");
    n.set_pause(true); check(!n.next_nmi(),"pause is edge triggered");
    n.set_pause(false); n.advance(Machine::frame_cycles-n.cycles()+Machine::pause_sample_offset);
    n.set_pause(true); n.advance(Machine::frame_cycles); check(n.next_nmi().has_value(),"new pause edge");
    // Z80.c:1142 saves IFF1 before RETN/RETI restores it from IFF2; 2611-2615
    // then accept no INT at the next boundary when that saved bit is zero, as
    // after EI. The hook therefore still runs once before the IRQ is taken.
    Machine ret(program({0xed,0x45,0})); ret.cpu().iff1=0; ret.cpu().iff2=1;
    ret.cpu().sp.uint16_value=0xc100; ret.memory().write(0xc100,2); ret.memory().write(0xc101,0);
    ret.step(); int ret_hooks=0;
    auto ret_hook=[&](std::uint16_t,Memory::Mapping)->std::optional<std::uint16_t>{ ++ret_hooks; return {}; };
    ret.step(ret_hook); check(ret_hooks==1 && ret.cpu().pc.uint16_value==3,"RETN delay permits hook");
    ret.step(ret_hook); check(ret_hooks==1 && ret.cpu().pc.uint16_value==0x38,"RETN delay ends before IRQ");
    Native future(program({0})); future.schedule_nmi(5); future.advance(5);
    check(future.next_nmi()==5 && future.cycles()==5,"advance delivers NMI");
    Native nmi_before(program({0}));
    nmi_before.schedule_nmi(3);
    check(nmi_before.step()==4 && nmi_before.cpu().pc.uint16_value==1,
          "NMI at E-1 finishes current instruction");
    check(nmi_before.step()==11 && nmi_before.cpu().pc.uint16_value==0x66,
          "NMI at E-1 enters at next boundary");
    Native nmi_at(program({0}));
    nmi_at.schedule_nmi(4);
    check(nmi_at.step()==4 && nmi_at.cpu().pc.uint16_value==1,
          "NMI at E finishes current instruction");
    check(nmi_at.step()==4 && nmi_at.cpu().pc.uint16_value==2,
          "NMI at E misses the previous sample");
    check(nmi_at.step()==11 && nmi_at.cpu().pc.uint16_value==0x66,
          "NMI at E enters after the next instruction");
    // Reference CE checks the edge from dot 315 after each instruction. For
    // NOPs ending one T before, exactly on, and one T after that boundary,
    // assert both the selected return PC and NMI priority over a pending IRQ.
    constexpr std::uint64_t ce_pause_edge=260*228+210;
    check(Machine::pause_sample_offset+1==ce_pause_edge,"Pause phase conversion");
    for (int delta : {-1,0,1}) for (bool irq_pending : {false,true}) {
        Native phase(program({0,0,0})); phase.set_pause(true);
        phase.cpu().sp.uint16_value=0xdff0;
        if (irq_pending) {
            phase.read_port(0xbf,0);
            phase.write_port(0xbf,0,0);
            phase.write_port(0xbf,0x80,0);
        }
        phase.advance(ce_pause_edge+delta-4);
        check(phase.step()==4 && phase.cpu().pc.uint16_value==1,"Pause phase initial NOP");
        phase.cpu().iff1=phase.cpu().iff2=irq_pending;
        if (delta<0 && !irq_pending)
            check(phase.step()==4 && phase.cpu().pc.uint16_value==2,"earlier boundary executes another instruction");
        const auto duration=phase.step();
        if (delta<0 && irq_pending)
            check(duration==13 && phase.cpu().pc.uint16_value==0x38,"earlier boundary accepts pending IRQ");
        else
            check(duration==11 && phase.cpu().pc.uint16_value==0x66,"Pause edge selects NMI before IRQ");
        const auto expected_pc=static_cast<std::uint8_t>(delta<0 && !irq_pending ? 2 : 1);
        check(phase.cpu().sp.uint16_value==0xdfee && phase.memory().read(0xdfee)==expected_pc &&
              phase.memory().read(0xdfef)==0,"interrupt preserves the correct boundary PC");
    }
    Native pause_before(program({0})); pause_before.set_pause(true);
    pause_before.advance(Machine::pause_sample_offset-3);
    check(pause_before.step()==4 && pause_before.step()==11,
          "Pause at E-1 enters after current instruction");
    Native pause_at(program({0})); pause_at.set_pause(true);
    pause_at.advance(Machine::pause_sample_offset-4);
    check(pause_at.step()==4 && pause_at.step()==4 && pause_at.step()==11,
          "Pause at E enters after the next instruction");
}
void copy_run() {
    Native a(program({0xdd,0x21,0x34,0x12,0x3e,0x66,0xd3,0x7f,0x00}));
    check(a.step()==4 && a.cpu().resume==Z80::resume_xy,"copy resume point");
    Native b=a; Native c(program({0})); c=a;
    for (int i=0;i<4;++i) { check(a.step()==b.step(),"copy timing"); c.step(); }
    check(a.equivalent(b) && a.equivalent(c),"complete copy state");
    check(!a.psg().writes().empty(),"copy-run includes a PSG write");
    b.take_psg_writes(); check(!a.equivalent(b),"pending PSG log is part of machine equality");
    a.take_psg_writes(); c.take_psg_writes();
    b.take_samples(); check(!a.equivalent(b),"pending samples are part of machine equality");
    a.take_samples(); c.take_samples();
    check(a.equivalent(b) && a.equivalent(c),"matching drains restore copied machine value");
    b.memory().write(0xc050,0x33); check(a.memory().read(0xc050)!=0x33,"copy RAM independent");
}
void advance_sampling() {
    // Same NOP interval, with INT/NMI appearing at E-1, E or E+1.
    // A replacement need only account for its own PC/R effects separately.
    for (bool nmi:{false,true}) for (unsigned offset=3;offset<=5;++offset) {
        Native instruction(program({0,0,0}));
        instruction.read_port(0xbf,0); instruction.cpu().im=1;
        instruction.cpu().iff1=instruction.cpu().iff2=1;
        const auto start=nmi?1:43986-offset;
        instruction.advance(start);
        if (nmi) instruction.schedule_nmi(start+offset);
        Native replacement=instruction;
        check(instruction.step()==4,"sampling fixture executes NOP");
        replacement.advance(4);
        replacement.cpu().pc=instruction.cpu().pc; replacement.cpu().r=instruction.cpu().r;
        for (unsigned step=0;step<3;++step) {
            const auto elapsed=instruction.step();
            check(replacement.step()==elapsed && replacement.cycles()==instruction.cycles() &&
                  replacement.cpu().pc.uint16_value==instruction.cpu().pc.uint16_value,
                  "advance and equal-cycle instruction accept interrupt at same cycle");
        }
    }
}
void advance_zero() {
    Native normal(program({0,0,0}));
    normal.read_port(0xbf,0);normal.cpu().im=1;normal.cpu().iff1=normal.cpu().iff2=1;
    normal.advance(43982);
    check(normal.step()==4 && normal.cycles()==43986,"NOP ends on IRQ rising edge");
    Native zero=normal;zero.advance(0);
    check(normal.step()==4 && zero.step()==4 && zero.cycles()==normal.cycles() &&
          zero.cpu().pc.uint16_value==normal.cpu().pc.uint16_value,
          "advance(0) cannot resample IRQ at the instruction end");
    check(normal.step()==13 && zero.step()==13 && normal.equivalent(zero),"IRQ is accepted at the same following boundary");
    Native nmi(program({0}));nmi.set_pause(true);nmi.schedule_nmi(0);
    const auto unchanged=nmi;nmi.advance(0);
    check(nmi.equivalent(unchanged),"advance(0) cannot deliver NMI or latch input");
}
void hook_mappings() {
    Machine m(program({0}));
    auto expect=[&](std::uint16_t address, Memory::Kind kind, unsigned bank) {
        m.cpu().pc.uint16_value=address;
        int called=0;
        auto hook=[&](std::uint16_t pc,Memory::Mapping map)->std::optional<std::uint16_t> {
            ++called; check(pc==address && map==Memory::Mapping{kind,bank},"hook mapped location"); return {};
        };
        m.step(hook); check(called==1,"hook called once");
    };
    m.memory().write(0xfffd,9);
    expect(0x03ff,Memory::Kind::rom,0);
    expect(0x0400,Memory::Kind::rom,9);
    m.memory().write(0xfffe,0xff); expect(0x4000,Memory::Kind::rom,31);
    m.memory().write(0xfffc,8); expect(0x8000,Memory::Kind::cartridge_ram,0);
    expect(0xc000,Memory::Kind::ram,0);
}
void frame_hooks() {
    // Prefix resumes, frame edges, accepted IRQ/NMI and reset must be exactly
    // the same with an absent hook and a nonredirecting observer.
    for(bool nmi:{false,true})for(unsigned offset:{0u,3u,4u,5u}) {
        Machine a(program({0xdd,0x21,0x34,0x12,0,0xc3,0,0}));
        a.read_port(0xbf,0);a.cpu().im=1;a.cpu().iff1=a.cpu().iff2=1;
        a.advance(nmi ? 1 : 43986-offset);if(nmi)a.schedule_nmi(a.cycles()+offset);
        Machine b=a;unsigned calls=0;
        Machine::Hook hook=[&](std::uint16_t pc,Memory::Mapping mapping)->std::optional<std::uint16_t> {
            ++calls;check(mapping==b.memory().mapping(pc),"frame hook original mapping");return {};
        };
        for(unsigned i=0;i<3;++i){FrameInput input;input.pause=i==1;input.reset=i==2;
            check(a.run_frame(input)==b.run_frame(input,nullptr,hook) && a.equivalent(b),"frame hook preserves complete state and timing");}
        check(calls>0,"frame hook actually called");
    }
}
void borrowed_chips() {
    Console c(program({0}));
    auto& vdp=c.vdp();
    const Console& view=c;
    const auto& video=view.vdp();
    const auto& audio=view.psg();
    vdp.read_status(0);
    c.advance(4);
    c.advance(43987-c.cycles());
    check(video.cycle()==c.cycles() && audio.cycle()==c.cycles(),"retained chip references are current");
    check((vdp.read_status(0)&0x80)!=0,"retained status read sees the newly raised frame flag");

    Console lazy(program({0}));
    lazy.advance(4);
    lazy.advance(64);
    c=lazy;
    check(video.cycle()==c.cycles() && audio.cycle()==c.cycles(),"assignment updates retained chip references");
    Vdp replacement;
    replacement.read_status(0);
    replacement.write_control(0x20); replacement.write_control(0x81);
    vdp=replacement;
    check(video.cycle()==c.cycles(),"assigning a retained VDP catches it up to console time");
    c.advance(43987-c.cycles());
    check(c.sampled_int(),"an assigned VDP supplies the next interrupt");
}
void native_sessions() {
    Native n(program({0,0,0}));
    n.begin_session(); n.step_in_session();
    const Console& base=n;
    Console snapshot(base);
    Native restarted(base);
    check(base.cpu().pc.uint16_value==1 && snapshot.cpu().pc.uint16_value==1 &&
          restarted.cpu().pc.uint16_value==1,"base view and snapshots see the active register file");
    n.schedule_nmi(n.cycles()); n.settle();
    check(n.step_in_session()==4 && n.session_pc()==2,"NMI at an already sampled boundary waits one instruction");
    check(n.step_in_session()==11 && n.session_pc()==0x66,"settle preserves the active session's NMI");
    n.cpu().pc.uint16_value=1;
    n.step_in_session();
    check(n.session_pc()==2,"session stepping reloads registers after mutation");
    bool guarded=false;
    n.set_read_guard([](std::uint16_t) { throw std::runtime_error("active guard"); });
    try { n.step_in_session(); } catch (const std::runtime_error& e) { guarded=std::string_view(e.what())=="active guard"; }
    check(guarded,"changing the read guard inside a session takes effect");

    Native watched(program({0,0x32,0x04,0xc0,0x3c,0x76}));
    Native plain(watched), stepped(watched);
    unsigned writes=0;
    Console::WriteObserver observe=[&](auto address, auto value) {
        check(address==0xc004 && value==0xab,"watched write data");
        const Console& view=watched;
        check(view.cpu().pc.uint16_value==1 && watched.cpu().pc.uint16_value==1 &&
              watched.cycles()==4,"watched callback sees the executing instruction");
        ++writes;
    };
    unsigned stepped_writes=0;
    Console::WriteObserver observe_step=[&](auto, auto) {
        check(stepped.cpu().pc.uint16_value==1 && stepped.cycles()==4,
              "stepped callback sees the executing instruction");
        ++stepped_writes;
    };
    stepped.set_write_observer(&observe_step);
    stepped.begin_session();
    for (unsigned i=0;i<3;++i) stepped.step_in_session();
    stepped.end_session();
    check(stepped_writes==1 && stepped.cpu().pc.uint16_value==5 &&
          stepped.cpu().af.uint8_values.at_1==0xac,"observer keeps ordinary session stepping active");
    watched.set_write_observer(&observe);
    watched.run_frame_watched({},nullptr,nullptr,nullptr);
    plain.run_frame({});
    check(writes==1 && watched.equivalent(plain),"watching a write preserves execution");

    auto prefixed=std::make_shared<Memory::Rom>(512*1024,0);
    for (unsigned i=0;i<100;++i) { (*prefixed)[2*i]=0xed; (*prefixed)[2*i+1]=0x44; }
    (*prefixed)[200]=0x31; (*prefixed)[201]=0x40; (*prefixed)[202]=0xc1; // LD SP,C140
    Native runner(prefixed);
    check(runner.run_until_return(203,0xc140,101) && runner.session_pc()==203,
          "return search counts prefixed instructions once and stops at LD SP fallthrough");
    Native bounded(prefixed);
    check(!bounded.run_until_return(203,0xc140,100) && bounded.session_pc()==200,
          "return search respects an exact instruction step budget");
}
void write_observers() {
    // Repeated equal stores, including the RAM mirror, must all be visible.
    auto rom=program({0x3e,0,0x32,4,0xc0,0x32,4,0xe0,0xc3,2,0});
    Machine observed(rom),plain(rom);unsigned calls=0,mirrors=0;bool copied=false;
    Machine::WriteObserver observer=[&](std::uint16_t address,std::uint8_t value) {
        ++calls;check(value==0 && observed.peek(address)==0,"observer sees completed write");
        mirrors+=address==0xe004;
        check(observed.memory().mapping(observed.cpu().pc.uint16_value)==Memory::Mapping{Memory::Kind::rom,0},"writer remains in executing ROM bank");
        if(!copied) {
            copied=true;Machine clone(observed),assigned(rom);assigned=observed;
            const auto before=calls;clone.run_frame({});assigned.run_frame({});
            check(calls==before,"machine copies must not inherit observer");
        }
    };
    observed.run_frame({},nullptr,{},observer);plain.run_frame({});
    check(calls>100 && mirrors>50,"identical stores and RAM mirror observed");
    check(observed.equivalent(plain),"write observation preserves all emulated state");
    const auto before=calls;observed.run_frame({});
    check(calls==before,"observer detached at normal frame exit");
    Machine throwing(rom);unsigned exceptions=0;
    try {throwing.run_frame({},nullptr,{},[&](auto,auto){++exceptions;throw std::runtime_error("observer probe");});}
    catch(const std::runtime_error&) {}
    check(exceptions==1,"throwing observer invoked");
    throwing.run_frame({});check(exceptions==1,"observer detached after exception");
}
}
int main() {
    // The authored programs' code that no test renders runs on the oracle's core.
    oracle::Scaffold scaffold;
    try { startup_state(); timing(); ports(); vdp_control(); vdp_timing(); irq_boundaries(); input_frames(); cpu(); interrupts(); copy_run(); hook_mappings(); frame_hooks(); write_observers(); borrowed_chips(); native_sessions(); advance_sampling(); advance_zero(); std::cout << "Machine tests passed.\n"; return 0; }
catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
