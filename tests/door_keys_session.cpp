// SPDX-License-Identifier: GPL-3.0-or-later
// Door keys (an Options switch) in the real frame driver. The first-dungeon
// recording plays until the party stands in the dungeon; from there the party
// stands still and the test makes the cell ahead a closed door in the floor's
// RAM copy ($CB00), puts a key in the bag and presses button 1 once:
//  - option on, locked door, Dungeon Key: the door opens (bit 7 set) with no
//    window, the key stays in the bag;
//  - option on, magic door, Miracle Key: the same;
//  - option on, magic door, only the Dungeon Key: the field menu opens, as in
//    the original;
//  - option off, locked door, Dungeon Key: the field menu opens.
// Each case runs in Original and Enhanced; in Enhanced no text box or window
// is left behind by an opened door.
#include "app/frame_driver.h"
#include "game/dungeon.h"
#include "replay/recording.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace psmodern;
namespace {
void check(bool condition, const std::string& message) { if(!condition) throw std::runtime_error(message); }

struct Case { const char* name; bool option; std::uint8_t door; std::uint8_t key; bool opens; };

void run(const std::shared_ptr<const Memory::Rom>& rom, const replay::Recording& rec, const std::filesystem::path& work,
         bool enhanced, const Case& c) {
    const auto folder=work/(std::string("door-keys-")+(enhanced ? "enhanced-" : "original-")+c.name);
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    app::FrameDriver d(rom,app::SaveStore(folder,identify_digest(sha1(*rom))));
    d.request_door_keys(c.option);
    check(!d.choose_options({},false,app::WidescreenMode::off,enhanced ? app::InterfaceMode::enhanced : app::InterfaceMode::original),"options chosen");
    if(enhanced) check(!d.power_cycle() && d.effective_interface()==app::InterfaceMode::enhanced,"the run is in Enhanced");
    check(d.door_keys_option()==c.option,"the option is as chosen");
    auto& m=d.machine();
    auto poke=[&](std::uint16_t a,std::uint8_t v) { m.memory().write(a,v); };
    namespace dg=game::dungeon;
    std::uint64_t still=0, staged=0;
    std::uint8_t cell=0;
    bool window=false;
    for(std::uint64_t n=0;n<rec.frames;++n) {
        auto input=rec.input_at(n);
        // In the dungeon, walking, nothing open: from here the party stands still.
        auto waits_in_dungeon=[&] {
            if(m.cpu().pc.uint16_value!=0x0055 || m.depth()) return false;
            const auto sp=m.cpu().sp.uint16_value;
            return static_cast<std::uint16_t>(m.peek(sp)|(m.peek(static_cast<std::uint16_t>(sp+1))<<8))==0x0F48;
        };
        if(!still && (m.peek(0xC202)&31)==dg::dungeon_mode && m.peek(0xC2D3)==0 && waits_in_dungeon()) still=n;
        if(still) {
            input={};
            if(!staged && n>=still+30 && waits_in_dungeon()) {
                staged=n;
                const auto facing=static_cast<unsigned>(m.peek(dg::facing)&3);
                const auto step=static_cast<std::int8_t>(rom->at(0x4000+(0x6C06-0x4000)+facing*16+dg::ahead));
                cell=static_cast<std::uint8_t>(m.peek(dg::position)+step);
                poke(static_cast<std::uint16_t>(dg::layout+cell),c.door);
                const auto count=m.peek(0xC4E2);
                poke(static_cast<std::uint16_t>(0xC4C0+count),c.key);
                poke(0xC4E2,static_cast<std::uint8_t>(count+1));
            }
            if(staged && n>=staged+2 && n<staged+4) input.pads[0].one=true;      // one press
            // A window or menu: the frame waits anywhere but in the dungeon loop (00:0F48).
            if(staged && n>staged+4 && m.cpu().pc.uint16_value==0x0055) {
                const auto sp=m.cpu().sp.uint16_value;
                const auto back=static_cast<std::uint16_t>(m.peek(sp)|(m.peek(static_cast<std::uint16_t>(sp+1))<<8));
                window|=back!=0x0F48 || m.peek(0xC2D3)!=0;
            }
            if(staged && n==staged+120) break;
        }
        d.run(input,true);
    }
    check(staged>0,std::string(c.name)+": the party reached the dungeon");
    const auto value=m.peek(static_cast<std::uint16_t>(dg::layout+cell));
    if(c.opens) {
        check((value&0x80) && (value&0x7F)==c.door,std::string(c.name)+": the door opened ("+std::to_string(value)+", staged at "+
              std::to_string(staged)+", still from "+std::to_string(still)+", cell "+std::to_string(cell)+", facing "+std::to_string(m.peek(game::dungeon::facing))+
              ", position "+std::to_string(m.peek(game::dungeon::position))+", floor "+std::to_string(m.peek(game::dungeon::floor))+
              (window ? ", a window opened" : "")+")");
        check(!window,std::string(c.name)+": no window opened");
        check((m.peek(0xC202)&31)==dg::dungeon_mode,std::string(c.name)+": still walking the dungeon");
        bool kept=false;
        for(unsigned k=0;k<m.peek(0xC4E2);++k) kept|=m.peek(static_cast<std::uint16_t>(0xC4C0+k))==c.key;
        check(kept,std::string(c.name)+": the key stays in the bag");
        if(enhanced) check(d.retro_text().lines.empty() && d.retro_windows().open.none(),std::string(c.name)+": Enhanced shows nothing");
    } else {
        check(!(value&0x80),std::string(c.name)+": the door stays closed");
        check(window,std::string(c.name)+": the field menu opened, as in the original");
    }
    std::cout<<(enhanced ? "Enhanced" : "Original")<<", "<<c.name<<": staged at "<<staged<<", cell "<<std::hex<<unsigned(cell)
             <<" now "<<unsigned(value)<<std::dec<<(window ? ", a window opened" : ", no window")<<"\n";
}
}

int main(int argc, char** argv) {
    try {
        if(argc<4) { std::cerr<<"usage: door_keys_session ROM RECORDINGS WORK\n"; return 2; }
        std::ifstream f(argv[1],std::ios::binary);
        if(!f) return 77;
        auto rom=std::make_shared<Memory::Rom>(Memory::Rom((std::istreambuf_iterator<char>(f)),{}));
        const auto rec=replay::read(std::filesystem::path(argv[2])/"first-dungeon.psrec");
        const Case cases[]{
            {"locked-dungeon-key",true,5,0x2D,true},
            {"magic-miracle-key",true,6,0x3E,true},
            {"magic-dungeon-key",true,6,0x2D,false},
            {"off-locked-dungeon-key",false,5,0x2D,false},
        };
        for(const bool enhanced:{false,true}) for(const auto& c:cases) run(rom,rec,argv[3],enhanced,c);
        std::cout<<"door keys session tests passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
