// SPDX-License-Identifier: GPL-3.0-or-later
// Menu cursor (an Options switch) in the real frame driver. The first-dungeon
// recording plays until the party walks the dungeon; then the test opens the
// field menu with button 1, moves the cursor down twice, closes the menu with
// button 1 and opens it again. With the switch on, the menu reopens where the
// cursor was left, from its first frame (the recording's own visit to SAVE
// already counts: with the switch on the menu first opens there); with it
// off, on the first command, as in the original. Each case runs in Original and Enhanced.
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

void run(const std::shared_ptr<const Memory::Rom>& rom, const replay::Recording& rec, const std::filesystem::path& work,
         bool enhanced, bool option) {
    const auto name=std::string(enhanced ? "enhanced" : "original")+(option ? "-on" : "-off");
    const auto folder=work/("menu-cursor-"+name);
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    app::FrameDriver d(rom,app::SaveStore(folder,identify_digest(sha1(*rom))));
    d.request_remember_cursor(option);
    check(!d.choose_options({},false,app::WidescreenMode::off,enhanced ? app::InterfaceMode::enhanced : app::InterfaceMode::original),"options chosen");
    if(enhanced) check(!d.power_cycle() && d.effective_interface()==app::InterfaceMode::enhanced,"the run is in Enhanced");
    check(d.remember_cursor_option()==option,"the option is as chosen");
    auto& m=d.machine();
    namespace dg=game::dungeon;
    auto waits_in_dungeon=[&] {
        if(m.cpu().pc.uint16_value!=0x0055 || m.depth()) return false;
        const auto sp=m.cpu().sp.uint16_value;
        return static_cast<std::uint16_t>(m.peek(sp)|(m.peek(static_cast<std::uint16_t>(sp+1))<<8))==0x0F48;
    };
    // Steps: 0 walk, 1 open, 2 move down twice, 3 close, 4 open again, 5 done.
    int step=0;
    std::uint64_t at=0, still=0;
    unsigned downs=0;
    int reopened_on=-1, opened_on=-1, left_on=-1;
    for(std::uint64_t n=0;n<rec.frames && step<5;++n) {
        auto input=rec.input_at(n);
        const bool selecting=m.peek(0xC268)==0xFF;
        if(!still && (m.peek(0xC202)&31)==dg::dungeon_mode && m.peek(0xC2D3)==0 && waits_in_dungeon()) still=n;
        if(still) {
            input={};
            switch(step) {
            case 0: if(n>=still+30 && waits_in_dungeon()) { step=1; at=n; } break;
            case 1: if(n<at+2) input.pads[0].one=true; if(selecting && n>at+20) { step=2; at=n; opened_on=m.peek(0xC26B); } break;
            case 2: {
                // Two downs from the first command; one from SAVE, where the
                // switch reopens it, so the cursor is left on the last one.
                const unsigned presses=option ? 1 : 2;
                if(downs<presses && n>=at+8 && (n-at)%10<2) input.pads[0].down=true;
                if(downs<presses && n>=at+8 && (n-at)%10==2) ++downs;
                if(downs==presses && n>=at+30) {
                    left_on=m.peek(0xC26B);
                    check(left_on==int((opened_on+presses)%(m.peek(0xC26E)+1u)),name+": each down moves the cursor one command");
                    check(left_on!=0,name+": the cursor is left off the first command");
                    step=3; at=n;
                }
                break;
            }
            case 3: if(n<at+2) input.pads[0].one=true; if(!selecting && waits_in_dungeon() && n>at+30) { step=4; at=n; } break;
            case 4:
                if(n<at+2) input.pads[0].one=true;
                if(selecting && reopened_on<0) { reopened_on=m.peek(0xC26B); step=5; }
                if(n>at+120) step=5;
                break;
            }
        }
        d.run(input,true);
    }
    check(reopened_on>=0,name+": the menu opened again");
    check(option || opened_on==0,name+": without the switch the menu opens on the first command");
    check(reopened_on==(option ? left_on : 0),name+": the menu reopened on command "+std::to_string(reopened_on+1));
    std::cout<<(enhanced ? "Enhanced" : "Original")<<", option "<<(option ? "on" : "off")<<": opened on command "<<opened_on+1
             <<", left on "<<left_on+1<<", reopened on "<<reopened_on+1<<"\n";
}
}

int main(int argc, char** argv) {
    try {
        if(argc<4) { std::cerr<<"usage: menu_cursor_session ROM RECORDINGS WORK\n"; return 2; }
        std::ifstream f(argv[1],std::ios::binary);
        if(!f) return 77;
        auto rom=std::make_shared<Memory::Rom>(Memory::Rom((std::istreambuf_iterator<char>(f)),{}));
        const auto rec=replay::read(std::filesystem::path(argv[2])/"first-dungeon.psrec");
        for(const bool enhanced:{false,true}) for(const bool option:{false,true}) run(rom,rec,argv[3],enhanced,option);
        std::cout<<"menu cursor session tests passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
