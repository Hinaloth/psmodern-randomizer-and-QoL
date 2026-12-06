// SPDX-License-Identifier: GPL-3.0-or-later
// Hover button (an Options switch) in the real frame driver. No recording
// reaches a world map from power-on, so the first-dungeon recording plays until
// the party walks in Camineet; then the test moves the party to a shore of
// Palma the way an entrance record does (01:7877: mode 8, location 0, camera,
// on foot, step block and objects cleared), where the party arrives facing
// down with the sea below and to the right, and puts the Hovercraft in the bag.
// From there the party only stands and presses button 1:
//  - option on, facing the sea: the party boards (transport 8, the camera moves
//    as the game's own boarding moves it) and no menu opens;
//  - aboard, facing up (the way the game leaves the Hovercraft after
//    boarding), land: the party gets out where it stood, no menu;
//  - one step up the coast, facing land: the field menu opens as in the
//    original; it closes with button 1 and the party walks again, on foot;
//  - option off, facing the sea: the field menu opens.
// Each case runs in Original and Enhanced.
#include "app/frame_driver.h"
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

constexpr std::uint8_t shore_y=0x32, shore_x=0x21;   // Palma, metatiles: a beach with the sea below and to the right

void run(const std::shared_ptr<const Memory::Rom>& rom, const replay::Recording& rec, const std::filesystem::path& work,
         bool enhanced, bool option) {
    const auto name=std::string(enhanced ? "enhanced" : "original")+(option ? "-on" : "-off");
    const auto folder=work/("hover-button-"+name);
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    app::FrameDriver d(rom,app::SaveStore(folder,identify_digest(sha1(*rom))));
    d.request_hover_button(option);
    check(!d.choose_options({},false,app::WidescreenMode::off,enhanced ? app::InterfaceMode::enhanced : app::InterfaceMode::original),"options chosen");
    if(enhanced) check(!d.power_cycle() && d.effective_interface()==app::InterfaceMode::enhanced,"the run is in Enhanced");
    check(d.hover_button_option()==option,"the option is as chosen");
    auto& m=d.machine();
    auto& memory=m.memory();
    auto word=[&](std::uint16_t a) { return static_cast<unsigned>(m.peek(a)|(m.peek(static_cast<std::uint16_t>(a+1))<<8)); };
    auto walking=[&] {
        if(m.cpu().pc.uint16_value!=0x0055 || m.depth()) return false;
        return word(m.cpu().sp.uint16_value)==0x0B14 && m.peek(0xC202)==9;
    };
    auto camera=[&] { return std::pair{word(0xC305),word(0xC301)}; };
    // 01:7877 with the record's target: location 0, row shore_y, column shore_x.
    auto move_to_shore=[&] {
        memory.write(0xC202,8); memory.write(0xC308,0); memory.write(0xC309,0);
        const unsigned rows=shore_y*16u;
        unsigned low=rows&0xFF, high=rows>>8;
        if(low<0x60) { low=(low-0x60-0x40)&0xFF; --high; }
        else { low-=0x60; if(low>=0xC0) { low-=0x40; --high; } }
        high&=7;
        for(const std::uint16_t a:{0xC305,0xC311}) { memory.write(a,static_cast<std::uint8_t>(low)); memory.write(static_cast<std::uint16_t>(a+1),static_cast<std::uint8_t>(high)); }
        const unsigned across=((shore_x-8u)&0x7F)*16u;
        for(const std::uint16_t a:{0xC301,0xC313}) { memory.write(a,static_cast<std::uint8_t>(across)); memory.write(static_cast<std::uint16_t>(a+1),static_cast<std::uint8_t>(across>>8)); }
        memory.write(0xC30E,0);
        for(unsigned i=0;i<24;++i) memory.write(static_cast<std::uint16_t>(0xC26F+i),0);
        for(unsigned i=0;i<256;++i) memory.write(static_cast<std::uint16_t>(0xC800+i),0);
        const auto count=m.peek(0xC4E2);
        memory.write(static_cast<std::uint16_t>(0xC4C0+count),0x22);          // HOVRCRFT
        memory.write(0xC4E2,static_cast<std::uint8_t>(count+1));
    };
    // Steps: 0 to town, 1 arrive, 2 press (boards / menu), 3 aboard press (out),
    // 4 step up, 5 press (menu), 6 close, 7 done.
    int step=0;
    std::uint64_t at=0;
    bool menu_seen=false;
    std::pair<unsigned,unsigned> shore{}, aboard{};
    unsigned walking_sp=0;
    const auto limit=rec.frames+6000;
    for(std::uint64_t n=0;n<limit && step<7;++n) {
        auto input=rec.input_at(n<rec.frames ? n : 0);
        if(step>0 || n>=rec.frames) input={};
        menu_seen|=m.peek(0xC268)==0xFF;
        switch(step) {
        case 0: if(walking() && m.peek(0xC308)>=4 && n>2000) { move_to_shore(); step=1; at=n; } break;
        case 1:
            if(walking() && m.peek(0xC308)==0 && n>at+30) {
                check(m.peek(0xC30E)==0,name+": the party arrives on foot");
                shore=camera(); walking_sp=m.cpu().sp.uint16_value; menu_seen=false; step=2; at=n;
            }
            break;
        case 2:
            if(n<at+2) input.pads[0].one=true;
            if(!option) {
                if(menu_seen) { check(m.peek(0xC30E)==0,name+": without the switch the party stays on foot"); step=6; at=n; }
            } else if(walking() && n>at+30) {
                check(m.peek(0xC30E)==8,name+": facing the sea, the party boards the Hovercraft");
                check(!menu_seen,name+": boarding opens no menu");
                aboard=camera();
                check(aboard!=shore,name+": boarding moves the party onto the sea");
                step=3; at=n;
            }
            check(n<at+600,name+": the button was answered");
            break;
        case 3:
            if(n<at+2) input.pads[0].one=true;
            if(walking() && n>at+30) {
                check(m.peek(0xC30E)==0,name+": aboard, facing land, the party gets out");
                check(!menu_seen,name+": getting out opens no menu");
                check(camera()==shore,name+": the party gets out where it boarded");
                step=4; at=n;
            }
            check(n<at+600,name+": the button was answered aboard");
            break;
        case 4:
            if(n<at+2) input.pads[0].up=true;
            if(walking() && n>at+40 && !m.peek(0xC265)) {
                check(camera().first==shore.first-16 && camera().second==shore.second,name+": one step up the coast");
                step=5; at=n;
            }
            break;
        case 5:
            if(n<at+2) input.pads[0].one=true;
            if(menu_seen) {
                check(m.peek(0xC30E)==0,name+": facing land on foot, the party stays on foot");
                step=6; at=n;
            }
            check(n<at+600,name+": facing land, the menu opens");
            break;
        case 6:
            if(n>=at+30 && n<at+32) input.pads[0].one=true;
            if(n>at+40 && walking()) {
                check(m.peek(0xC30E)==0 && m.peek(0xC308)==0,name+": after the menu the party walks on Palma, on foot");
                check(m.cpu().sp.uint16_value==walking_sp,name+": the stack is as before the button");
                step=7;
            }
            check(n<at+900,name+": the menu closes");
            break;
        }
        d.run(input,true);
    }
    check(step==7,name+": the session reached its end (step "+std::to_string(step)+")");
    std::cout<<(enhanced ? "Enhanced" : "Original")<<", option "<<(option ? "on" : "off")<<": "
             <<(option ? "boarded, got out, menu facing land" : "menu facing the sea")<<"\n";
}
}

int main(int argc, char** argv) {
    try {
        if(argc<4) { std::cerr<<"usage: hover_button_session ROM RECORDINGS WORK\n"; return 2; }
        std::ifstream f(argv[1],std::ios::binary);
        if(!f) return 77;
        auto rom=std::make_shared<Memory::Rom>(Memory::Rom((std::istreambuf_iterator<char>(f)),{}));
        const auto rec=replay::read(std::filesystem::path(argv[2])/"first-dungeon.psrec");
        for(const bool enhanced:{false,true}) for(const bool option:{false,true}) run(rom,rec,argv[3],enhanced,option);
        std::cout<<"hover button session tests passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
