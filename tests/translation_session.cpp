// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_driver.h"
#include "app/retro_font.h"
#include "app/translation_import.h"
#include "app/language_mapping.h"
#include "app/translation_credits.h"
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
// The first `count` letters of UTF-8 text: a typewriter shows whole letters,
// and six scripts have accented ones (two or three bytes each).
std::size_t letters(std::string_view text) {
    std::size_t count=0;
    for (const unsigned char c:text) if ((c&0xc0)!=0x80) ++count;
    return count;
}
std::string_view first_letters(std::string_view text,std::size_t count) {
    std::size_t i=0;
    for (;i<text.size();++i) if ((static_cast<unsigned char>(text[i])&0xc0)!=0x80 && count--==0) break;
    return text.substr(0,i);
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
        const auto& variant=*config.pack->script(*choice_script(config.preference));
        const auto message=variant.render(trader ? 122 : 46,0,0,0,0).pages.front();
        bool first=false,partial=false,displayed=false;
        for (unsigned frame=0;frame<240 && !displayed;++frame) {
            probe.step();
            const auto visible=[&](std::size_t count) {
                return visible_text(probe.pixels,12,146,first_letters(message,count),retro::white,retro::Align::left);
            };
            if (visible(1) && !visible(2)) first=true;
            if (first && visible(3) && !visible(letters(message))) partial=true;
            displayed=visible(letters(message));
        }
        check(displayed,"Shared dialogue picked the wrong caller's translation");
        check(first && partial,"Translated NPC dialogue skipped the displayed typewriter frames");
    }
}
void opening(const SessionRoms& session,const std::filesystem::path& root,const std::filesystem::path& images) {
    Session game(session,root);
    const auto& variant=*session.pack->script(*choice_script(session.preference));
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
                return visible_text(game.pixels,12,124,first_letters(first_line,count),retro::white,retro::Align::left);
            };
            if (visible(1) && !visible(2)) {
                first_glyph=true;capture(images,"portrait-first.ppm",game.pixels);
            }
            if (first_glyph && visible(6) && !visible(letters(first_line))) {
                partial_line=true;capture(images,"portrait-partial.ppm",game.pixels);
            }
            finished_line=visible(letters(first_line));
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
    // From cartridge text with the Original interface, the script's first
    // Enhanced activation needs a clean background. Its storage is prepared
    // before language.txt is saved: a failure there keeps the file bytes, the
    // running text and the interface (milestone 23 review).
    check(!game.driver.clean_frame() && game.driver.effective_interface()==InterfaceMode::original,
          "Cartridge text kept the clean background");
    unsigned allocations=0;
    {
        const auto folder=root/"preference";
        std::filesystem::create_directories(folder);
        const std::string before="psmodern-language 1\r\nnative\r\n";
        std::ofstream(folder/language_file_name,std::ios::binary)<<before;
        const auto bytes=[&]{
            std::ifstream in(folder/language_file_name,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
        };
        LanguageFile file(folder);
        game.driver.set_clean_allocator([&](const Console&)->std::unique_ptr<CleanBackground> {++allocations;throw std::bad_alloc();});
        bool refused=false;
        try {(void)save_language_choice(game.driver,file,session.preference);} catch (const std::bad_alloc&) {refused=true;}
        check(refused && allocations==1,"The Enhanced storage was not prepared before Save");
        check(bytes()==before,"A failed preparation changed language.txt");
        check(!game.driver.language_pending() && !game.driver.active_script() &&
              game.driver.effective_interface()==InterfaceMode::original && game.driver.interface_preference()==InterfaceMode::original &&
              game.driver.active_language()==native_language(session.source_version),"A failed preparation changed the running choice");
        game.driver.set_clean_allocator([&](const Console& m) {++allocations;return std::make_unique<CleanBackground>(m);});
        check(!save_language_choice(game.driver,file,session.preference) && allocations==2 && game.driver.language_pending() &&
              bytes()==format_language(session.preference),"Save after a prepared switch");
    }
    game.driver.close_menu();
    for (int i=0;i<140 && game.driver.menu_active();++i) game.step();
    check(allocations==2 && !game.driver.menu_active() && game.driver.effective_interface()==InterfaceMode::enhanced,
          "The verified return allocated instead of adopting the prepared storage");
    game.driver.set_clean_allocator({});
    check(game.driver.active_language()==screen_language(session.preference,session.active) &&
          game.driver.play_language()==play_language(session.preference,session.active) &&
          game.driver.active_script()==choice_script(session.preference) && game.driver.effective_interface()==InterfaceMode::enhanced &&
          game.driver.interface_preference()==InterfaceMode::original && machine.memory().image()==previous_image,
          "SMS switch changed the stored interface or playable cartridge");
    // A switch between two non-English scripts, then back to cartridge text.
    if (session.play_language()!=PlayLanguage::english) {
        const auto other=session.preference==LanguagePreference::sms_german ? LanguagePreference::sms_spanish : LanguagePreference::sms_german;
        const auto choose=[&](LanguagePreference preference) {
            for (int i=0;i<140 && !game.driver.menu_active();++i) {game.step();(void)game.driver.request_menu();}
            check(game.driver.menu_active(),"Could not reopen Options for a script switch");
            game.driver.prepare_language(preference);game.driver.commit_language();game.driver.close_menu();
            for (int i=0;i<140 && game.driver.menu_active();++i) game.step();
            check(!game.driver.menu_active() && !game.driver.language_pending(),"Script switch missed the safe return");
        };
        choose(other);
        check(game.driver.active_script()==choice_script(other) && game.driver.play_language()==play_language(other,session.active) &&
              game.driver.effective_interface()==InterfaceMode::enhanced && machine.memory().image()==previous_image,
              "Switch between two non-English scripts");
        choose(LanguagePreference::native);
        check(!game.driver.active_script() && game.driver.active_language()==native_language(session.source_version) &&
              game.driver.play_language()==play_language(native_language(session.source_version)) &&
              game.driver.effective_interface()==InterfaceMode::original,"Switch back to cartridge text");
        choose(session.preference);
        check(game.driver.active_script()==choice_script(session.preference),"Switch back to the tested script");
    }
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
    // The card names this script's translators in its configuration language.
    const auto script=*choice_script(session.preference);
    const auto language=*language_choice(session.preference).screens;
    const auto heading=std::string(credit_heading(CreditSurface::card,language));
    const auto card=[&]{return visible_text(game.pixels,credits_layout::card_x+credits_layout::card_width/2,credits_layout::card_top,
                                            heading,retro::gold,retro::Align::center);};
    for (unsigned i=0;i<18000 && !expired;++i) {
        game.step();
        if (!returned && i%180==0) check(!card(),"Translator card obscured native credits");
        if (returned && !shown && card()) {
            shown=true;capture(images,"credits.ppm",game.pixels);
            const auto credits=script_credits(script,CreditSurface::card,language);
            for (unsigned row=0;row<credits.size();++row)
                check(visible_text(game.pixels,128,credits_layout::card_row(unsigned(credits.size()),row+1),
                                   credit_line(credits[row],CreditSurface::card),retro::white,retro::Align::center),
                      "Variant ending attribution");
            check(!visible_text(game.pixels,128,credits_layout::card_row(unsigned(credits.size()),unsigned(credits.size())+1),
                                "Frank Cifaldi  -  Localized script editor",retro::white,retro::Align::center),
                  "Ending card shows a line after its last credit");
        }
        if (shown && i%10==0 && !card()) expired=true;
    }
    machine.set_fast_boundary_observer(nullptr,nullptr);
    check(returned && shown && expired,"Native ending did not hand off to the timed translation card");
}
}
int main(int argc,char** argv) try {
    if (argc!=5 && argc!=6) return 1;
    // The upstream folder name of the script to play; anything else is refused.
    const auto script=script_by_name(argv[4]);
    if (!script) throw std::runtime_error("Unknown script name: "+std::string(argv[4]));
    const auto preference=script_choice(*script);
    // Absent local inputs (ZIP, ROM, save fixture) skip, as the other ROM
    // tests do; a present but corrupt one still fails below.
    for (int i=1;i<=3;++i) if (!*argv[i] || !std::filesystem::exists(argv[i])) return 77;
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
