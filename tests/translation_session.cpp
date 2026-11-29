// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_driver.h"
#include "app/retro_font.h"
#include "app/translation_import.h"
#include "temporary_cleanup.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
using namespace psmodern;
using namespace psmodern::app;
namespace {
void check(bool ok,const char* why){if (!ok) throw std::runtime_error(why);}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("psmodern-pack-play-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~Temporary(){test::remove_temporary_folder(path);}
};
using Picture=std::array<std::uint32_t,256*192>;
bool visible_text(const Picture& pixels,int x,int y,std::string_view text,std::uint32_t color,retro::Align align) {
    static thread_local Picture ink{};
    const int y0=text.find('\n')==std::string_view::npos ? std::max(0,y-4) : 0;
    const int y1=text.find('\n')==std::string_view::npos ? std::min(192,y+16) : 192;
    const unsigned first=static_cast<unsigned>(y0)*256u, last=static_cast<unsigned>(y1)*256u;
    std::memset(ink.data()+first,0,(last-first)*sizeof(std::uint32_t));
    retro::text(ink,x,y,text,color,align);
    for (unsigned i=first;i<last;++i) if (ink[i] && ink[i]!=pixels[i]) return false;
    return true;
}
void capture(const std::filesystem::path& folder,const char* name,const Picture& pixels) {
    if (folder.empty() || std::filesystem::exists(folder/name)) return;
    std::filesystem::create_directories(folder);
    std::ofstream out(folder/name,std::ios::binary);
    out<<"P6\n256 192\n255\n";
    for (auto pixel:pixels) for (auto shift:{16,8,0}) out.put(char(pixel>>shift));
}
struct Session {
    FrameDriver driver;
    Picture pixels{};
    unsigned frames=0;
    Session(const SessionRoms& session,const std::filesystem::path& root)
        :driver(session.image(session.active),SaveStore(root,session.source_version)) {driver.configure_languages(session);}
    void step(Pad pad={}) {
        FrameInput input;input.pads[0]=pad;
        auto output=driver.run(input);check(!output.save_error && !output.audio_error,"Game frame failed");
        driver.render_retro(pixels);++frames;
    }
};
void shared_refusal(const SessionRoms& config,const Machine& base,const std::filesystem::path& root) {
    // Both handlers tail-jump with the same text index. The trader's
    // missing-item branch renders its load inline before that jump.
    for (bool trader:{false,true}) {
        Session probe(config,root/(trader ? "trader" : "guard"));
        auto& m=probe.driver.machine();
        m=base;
        probe.driver.set_clean_background(false);probe.driver.set_clean_background(true);
        m.cpu().pc.uint16_value=trader ? 0x525f : 0x4a6f;
        m.cpu().af.uint8_values.at_0&=~0x40;
        m.memory().write(0xc2d3,0);
        const auto& variant=config.preference==LanguagePreference::sms_english ? config.pack->edited : config.pack->literal;
        const auto message=variant.render(trader ? 122 : 46,0,0,0,0).pages.front();
        bool first=false,partial=false,displayed=false;
        for (unsigned frame=0;frame<240 && !displayed;++frame) {
            probe.step();
            const auto visible=[&](std::size_t count) {
                return visible_text(probe.pixels,12,146,message.substr(0,count),retro::white,retro::Align::left);
            };
            if (visible(1) && !visible(2)) first=true;
            if (first && visible(3) && !visible(message.size())) partial=true;
            displayed=visible(message.size());
        }
        check(displayed,"Shared dialogue picked the wrong caller's translation");
        check(first && partial,"Translated NPC dialogue skipped the displayed typewriter frames");
    }
}
void opening(const SessionRoms& session,const std::filesystem::path& root,const std::filesystem::path& images) {
    Session game(session,root);
    const auto& variant=session.preference==LanguagePreference::sms_literal ? session.pack->literal : session.pack->edited;
    const auto& caption=variant.menus.at("OpeningCinema");
    const auto intro=variant.render(0,0,0,0,0);
    const auto first_line=retro::wrap(intro.pages.front(),230).front();
    bool saw_caption=false,after_caption=false,saw_portrait=false;
    bool first_glyph=false,partial_line=false,finished_line=false;
    struct Trace { bool* after_caption; bool* saw_portrait; } trace{&after_caption,&saw_portrait};
    game.driver.machine().set_fast_boundary_observer([](void* ctx,const Machine::Boundary& b) {
        auto& t=*static_cast<Trace*>(ctx);
        if (b.pc==0x4380) *t.after_caption=true;
        if (b.pc==0x337d && *t.after_caption) *t.saw_portrait=true;
    },&trace,true,true);
    for (int n=0;n<4500;++n) {
        game.step({.two=n%37==0});
        if (!after_caption && !saw_caption && visible_text(game.pixels,32,22,caption[1],retro::gold,retro::Align::left)) {
            saw_caption=true;capture(images,"opening.ppm",game.pixels);
        }
        if (saw_portrait) {
            const auto visible=[&](std::size_t count) {
                return visible_text(game.pixels,12,124,first_line.substr(0,count),retro::white,retro::Align::left);
            };
            if (visible(1) && !visible(2)) {
                first_glyph=true;capture(images,"portrait-first.ppm",game.pixels);
            }
            if (first_glyph && visible(6) && !visible(first_line.size())) {
                partial_line=true;capture(images,"portrait-partial.ppm",game.pixels);
            }
            finished_line=visible(first_line.size());
        }
        if (finished_line) {
            check(!visible_text(game.pixels,32,22,caption[1],retro::gold,retro::Align::left),"Caption survived opening");
            capture(images,"portrait.ppm",game.pixels);
            break;
        }
    }
    game.driver.machine().set_fast_boundary_observer(nullptr,nullptr);
    check(saw_caption && saw_portrait,"New Game missed translated opening");
    check(first_glyph && partial_line && finished_line,"Opening portrait skipped the displayed typewriter frames");
}
void title(const SessionRoms& session,const std::filesystem::path& root,const Memory::CartridgeRam& sram,
           bool erase,const std::filesystem::path& images) {
    atomic_save(root/save_name(session.source_version),sram);
    Session game(session,root);
    auto& machine=game.driver.machine();
    const auto word=[&](unsigned address){return machine.peek(address)|(machine.peek(address+1)<<8);};
    std::vector<unsigned> messages;
    bool complete=false;
    struct TitleTrace {
        Machine* m;
        std::vector<unsigned>* messages;
        bool* complete;
        std::uint16_t done_pc;
    } trace{&machine,&messages,&complete,static_cast<std::uint16_t>(erase ? 0x072a : 0x06b4)};
    machine.set_fast_boundary_observer([](void* ctx,const Machine::Boundary& b) {
        auto& t=*static_cast<TitleTrace*>(ctx);
        if (b.pc==0x31cf) {
            const auto sp=t.m->cpu().sp.uint16_value;
            t.messages->push_back((t.m->peek(sp)|(t.m->peek(static_cast<std::uint16_t>(sp+1))<<8))-6);
        }
        if (b.pc==t.done_pc) *t.complete=true;
    },&trace,true,true);
    unsigned selections=0,previous=0,since=0;
    for (unsigned n=0;n<1500 && !complete;++n) {
        Pad pad;
        if (n<150) {pad.down=n==100 || n==101;pad.one=n==104 || n==105;}
        else {
            const unsigned cursor=machine.peek(0xc268) ? word(0xc269) : 0;
            if (cursor!=previous) {since=n;previous=cursor;}
            if (cursor) {
                if (erase && !selections && n-since==5) pad.down=true;
                if (n-since==22) {pad.two=true;++selections;}
            } else if (selections>=2 && n%29==0) pad.two=true;
            if (cursor==unsigned(word(0x37b6)) && !selections && n-since==12)
                capture(images,"continue.ppm",game.pixels);
        }
        game.step(pad);
    }
    machine.set_fast_boundary_observer(nullptr,nullptr);
    const std::vector<unsigned> expected=erase ? std::vector<unsigned>{0x679,0x6c5,0x6d0,0x6e4,0x6ef} :
                                                std::vector<unsigned>{0x679,0x684,0x694};
    check(complete && messages==expected,"Original Continue conversation or return changed");
    if (erase) return;
    check(machine.memory().cartridge_ram()==sram,"Load changed shared cartridge save bytes");
    for (int i=0;i<300 && !game.driver.menu_active();++i) {
        game.step();(void)game.driver.request_menu();
    }
    check(game.driver.menu_active(),"Could not open Options after loading slot");
    const auto previous_image=machine.memory().image();
    game.driver.prepare_language(LanguagePreference::native);
    game.driver.commit_language();
    check(game.driver.effective_interface()==InterfaceMode::enhanced && game.driver.language_pending(),"Live switch applied too soon");
    game.driver.close_menu();
    for (int i=0;i<140 && game.driver.menu_active();++i) game.step();
    check(game.driver.effective_interface()==InterfaceMode::original && !game.driver.language_pending() &&
          game.driver.active_language()==native_language(session.source_version),"Native switch missed safe return");
    for (int i=0;i<140 && !game.driver.menu_active();++i) {game.step();(void)game.driver.request_menu();}
    check(game.driver.menu_active(),"Could not reopen Options");
    game.driver.prepare_language(session.preference);game.driver.commit_language();game.driver.close_menu();
    for (int i=0;i<140 && game.driver.menu_active();++i) game.step();
    check(game.driver.active_language()==Language::english && game.driver.effective_interface()==InterfaceMode::enhanced &&
          game.driver.interface_preference()==InterfaceMode::original && machine.memory().image()==previous_image,
          "SMS switch changed the stored interface or playable cartridge");
    shared_refusal(session,machine,root/"refusals");
    // Start at the native credit sequence with the loaded party/dungeon state.
    // All route commands, the music stop, fade and final return run on the cartridge.
    machine.cpu().pc.uint16_value=0x45dd;
    auto sp=machine.cpu().sp.uint16_value;
    machine.memory().write(--sp,0);machine.memory().write(--sp,0xaf);
    machine.cpu().sp.uint16_value=sp;
    bool marker=false,returned=false,shown=false,expired=false;
    struct FinaleTrace { bool* marker; bool* returned; } finale{&marker,&returned};
    machine.set_fast_boundary_observer([](void* ctx,const Machine::Boundary& b) {
        auto& f=*static_cast<FinaleTrace*>(ctx);
        if (b.pc==0x4668) *f.marker=true;
        if (b.pc==0x4676) {check(*f.marker,"Final return preceded end marker");*f.returned=true;}
    },&finale,true,true);
    const auto card=[&]{return visible_text(game.pixels,128,29,"SMS Power! Retranslation",retro::gold,retro::Align::center);};
    for (unsigned i=0;i<18000 && !expired;++i) {
        game.step();
        if (!returned && i%180==0) check(!card(),"Translator card obscured native credits");
        if (returned && !shown && card()) {
            shown=true;capture(images,"credits.ppm",game.pixels);
            const bool editor=visible_text(game.pixels,128,131,"Frank Cifaldi  -  Localized script editor",retro::white,retro::Align::center);
            check(editor==(session.preference==LanguagePreference::sms_english),"Variant ending attribution");
        }
        if (shown && i%10==0 && !card()) expired=true;
    }
    machine.set_fast_boundary_observer(nullptr,nullptr);
    check(returned && shown && expired,"Native ending did not hand off to the timed translation card");
}
}
int main(int argc,char** argv) try {
    if (argc!=5 && argc!=6) return 1;
    const auto preference=std::string_view(argv[4])=="en" ? LanguagePreference::sms_english : LanguagePreference::sms_literal;
    auto pack=std::make_shared<TranslationPack>(parse_translation(read_translation_archive(std::filesystem::path(argv[1]))));
    auto session=load_session_roms(argv[2],{},preference,false,{},{pack,{}});
    Memory::CartridgeRam sram{};
    check(bool(std::ifstream(argv[3],std::ios::binary).read(reinterpret_cast<char*>(sram.data()),sram.size())),"Missing save fixture");
    const std::filesystem::path images=argc==6 ? argv[5] : "";
    Temporary temp;
    opening(session,temp.path/"new",images);
    title(session,temp.path/"load",sram,false,images);
    title(session,temp.path/"erase",sram,true,images);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
