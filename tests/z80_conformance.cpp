// SPDX-License-Identifier: GPL-3.0-or-later
// The conformance of the pinned Z80 core, which since milestone 14 exists only
// in the test oracle (psmodern_oracle).
#include <Z80.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
struct Bus {
    std::array<std::uint8_t,65536> mem{};
    enum class Mode { cpm, woodmass, rak };
    bool trapped = false;
    bool bypass_trap = false;
    zuint16 trap_pc = 0;
    zuint8 saved_r = 0;
    zuint8 saved_q = 0;
    ZInt32 saved_data{};
    Z80* cpu = nullptr;
    static Bus& of(void* p) { return *static_cast<Bus*>(p); }
    template<Mode mode> static zuint8 opcode(void* p, zuint16 a) {
        auto& b = of(p);
        const bool is_trap = mode == Mode::cpm ? (a == 0 || a == 5)
            : (mode == Mode::woodmass ? (a == 0x80e6 || a == 0x70f2) : (a == 0 || a == 0x10));
        if (is_trap && !b.bypass_trap && a == b.cpu->pc.uint16_value && !b.cpu->resume) [[unlikely]] {
            b.trapped = true;
            b.trap_pc = a;
            // The core increments R before invoking the M1 callback.
            b.saved_r = static_cast<zuint8>(((b.cpu->r - 1u)&0x7fu) | (b.cpu->r7&0x80u));
            b.saved_q = b.cpu->q;
            b.saved_data = b.cpu->data;
            return Z80_HALT;
        }
        return mode == Mode::woodmass && a==0x1601 ? 0xc9 : b.mem[a];
    }
    static void on_halt(void* p, zuint8 signal) {
        auto& b = of(p);
        if (signal == 1 && b.trapped) z80_break(b.cpu);
    }
    static zuint8 read(void* p, zuint16 a) { return of(p).mem[a]; }
    static void write(void* p, zuint16 a, zuint8 v) { of(p).mem[a]=v; }
    static void write_protected(void* p, zuint16 a, zuint8 v) { if (a >= 0x4000) write(p,a,v); }
    static zuint8 input(void*, zuint16 port) { return port&1 ? 0xff : 0xbf; }
    static void output(void*, zuint16, zuint8) {}
};
std::vector<std::uint8_t> load(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read suite file");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void load_tap(Bus& bus,const std::vector<std::uint8_t>& data) {
    std::size_t pos=0; unsigned addr=0, count=0; bool header=false;
    while (pos+2<=data.size()) {
        unsigned len=data[pos] | (data[pos+1]<<8); pos+=2;
        if (pos+len>data.size() || len<2) throw std::runtime_error("Invalid TAP block");
        if (len==19 && data[pos]==0 && data[pos+1]==3) {
            count=data[pos+12] | (data[pos+13]<<8); addr=data[pos+14] | (data[pos+15]<<8); header=true;
        } else if (header && data[pos]==0xff) {
            if (count+2!=len || addr+count>65536) throw std::runtime_error("Invalid TAP code length");
            std::copy_n(data.begin()+pos+1,count,bus.mem.begin()+addr); return;
        }
        pos+=len;
    }
    throw std::runtime_error("No TAP code block");
}
void ret(Bus& bus,Z80& cpu) {
    auto sp=cpu.sp.uint16_value; cpu.pc.uint16_value=bus.mem[sp] | (bus.mem[(sp+1)&65535]<<8);
    cpu.sp.uint16_value+=2;
}
int run(const std::filesystem::path& path, const std::string& kind, const std::filesystem::path& firmware) {
    const bool cpm=kind=="cpm";
    const bool woody=kind=="wood-flags" || kind=="wood-memptr";
    Bus bus; Z80 cpu{}; auto data=load(path);
    bus.cpu = &cpu;
    cpu.context=&bus;
    cpu.fetch_opcode=cpm ? Bus::opcode<Bus::Mode::cpm> : woody ? Bus::opcode<Bus::Mode::woodmass> : Bus::opcode<Bus::Mode::rak>;
    cpu.fetch=Bus::read; cpu.read=Bus::read; cpu.write=cpm ? Bus::write : Bus::write_protected;
    cpu.in=Bus::input; cpu.out=Bus::output; cpu.halt=Bus::on_halt; cpu.options=Z80_MODEL_ZILOG_NMOS; z80_power(&cpu,0);
    // The console's post-BIOS register values (hw/initial_state.h), as before.
    cpu.af.uint16_value=0xab42; cpu.bc.uint16_value=0x0002; cpu.de.uint16_value=0xa51b;
    cpu.bc_.uint16_value=0x0200; cpu.de_.uint16_value=0xc700; cpu.hl_.uint16_value=0xc75f;
    cpu.sp.uint16_value=0xdff0; cpu.r=0x1d; cpu.im=1;
    if (woody) {
        auto rom=load(firmware);
        if (rom.size()!=16384 || data.size()!=5573) throw std::runtime_error("Wrong Woodmass test or firmware size");
        std::copy(rom.begin(),rom.end(),bus.mem.begin());
        std::copy_n(data.begin()+120,5452,bus.mem.begin()+0x8000);
        cpu.pc.uint16_value=kind=="wood-flags" ? 0x8057 : 0x8049;
        cpu.sp.uint16_value=0x7fe8; cpu.af.uint16_value=0x3222; cpu.i=0x3f;
        bus.mem[0x10]=0xc3; bus.mem[0x11]=0xf2; bus.mem[0x12]=0x70;
        bus.mem[0x70f2]=0xc9; bus.mem[0x0d6b]=0xc9;
    } else if (cpm) {
        if (data.size()>0xff00) throw std::runtime_error("COM too large");
        std::copy(data.begin(),data.end(),bus.mem.begin()+0x100); cpu.pc.uint16_value=0x100;
        cpu.sp.uint16_value=0xfffe; bus.mem[0xfffe]=bus.mem[0xffff]=0;
    } else {
        load_tap(bus,data); cpu.pc.uint16_value=0x8000; cpu.sp.uint16_value=0xffee;
        cpu.i=0x3f; bus.mem[0xffee]=bus.mem[0xffef]=0; bus.mem[0x10]=0xc9; bus.mem[0x1601]=0xc9;
    }
    std::string text; std::uint64_t cycles=0;
    while (cycles < 100000000000ULL) {
        cycles+=z80_run(&cpu,1000000);
        if (!bus.trapped) continue;
        bus.trapped=false;
        cycles-=4;
        cpu.halt_line=0;
        cpu.resume=0;
        cpu.pc.uint16_value=bus.trap_pc;
        cpu.r=bus.saved_r;
        cpu.q=bus.saved_q;
        cpu.data=bus.saved_data;
        if (woody ? bus.trap_pc==0x80e6 : bus.trap_pc==0) break;
        if (cpm && bus.trap_pc==5) {
            auto fn=cpu.bc.uint16_value&255;
            if (fn==2) text.push_back(cpu.de.uint16_value&255);
            if (fn==9) { auto p=cpu.de.uint16_value; for (unsigned i=0;i<65536 && bus.mem[p]!='$';++i,++p) text.push_back(bus.mem[p]); }
            ret(bus,cpu);
            continue;
        }
        if (!cpm && bus.trap_pc==(woody ? 0x70f2 : 0x10)) {
            text.push_back(cpu.af.uint16_value>>8);
            bus.bypass_trap=true;
            cycles+=z80_run(&cpu,1);
            bus.bypass_trap=false;
        }
    }
    std::cout << text << "\ncycles: " << cycles << '\n';
    if (woody) {
        std::size_t count=0, pos=0;
        while ((pos=text.find("passed",pos))!=std::string::npos) { ++count; pos+=6; }
        return cpu.pc.uint16_value==0x80e6 && text.find("All tests finished")!=std::string::npos &&
            text.find("failed")==std::string::npos && count==(kind=="wood-flags" ? 47u : 58u) ? 0 : 1;
    }
    if (cpm) {
        std::size_t count=0, pos=0;
        while ((pos=text.find("OK",pos))!=std::string::npos) { ++count; pos+=2; }
        return text.find("ERROR")==std::string::npos && text.find("Tests complete")!=std::string::npos && count==67 ? 0 : 1;
    }
    return text.find("all tests passed")!=std::string::npos && text.find("FAILED")==std::string::npos ? 0 : 1;
}
}
int main(int argc,char** argv) {
    if (argc!=3 && argc!=4) return 1;
    if (!*argv[1] || !std::filesystem::exists(argv[1])) { std::cout << "External Z80 test missing; skipping.\n"; return 77; }
    if (argc==4 && (!*argv[3] || !std::filesystem::exists(argv[3]))) { std::cout << "External ZX Spectrum firmware missing; skipping.\n"; return 77; }
    try { return run(argv[1],argv[2],argc==4 ? argv[3] : ""); }
    catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
