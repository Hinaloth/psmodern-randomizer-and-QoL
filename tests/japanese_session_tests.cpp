// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_driver.h"
#include "app/retro_font.h"
#include "replay/recording.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace psmodern;
using namespace psmodern::app;
namespace fs=std::filesystem;

void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}

struct Temporary {
    const fs::path path=fs::temp_directory_path()/("psmodern-japanese-session-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    Temporary() {check(fs::create_directory(path),"Could not create a fresh Japanese test profile.");}
    ~Temporary() {test::remove_temporary_folder(path);}
};

void check_japanese(FrameDriver& driver,const SessionRoms& session) {
    check(driver.machine().memory().image()==session.images[0],"Japanese did not use the US game image.");
    check(driver.play_language()==PlayLanguage::japanese && driver.active_language()==Language::english,
          "Japanese game text and English host language were not both active.");
    check(driver.effective_interface()==InterfaceMode::enhanced &&
          driver.interface_preference()==InterfaceMode::original && !driver.active_script(),
          "Japanese did not enable Enhanced independently of the saved interface and imported scripts.");
}

void check_fallback(const SessionRoms& session,const fs::path& path,bool with_fm) {
    check(!session.japanese_available() && !session.japanese_active() && session.language_unavailable &&
          startup_notice(session)==UiText::japanese_missing && session.preference==LanguagePreference::japanese,
          "Missing Japanese prerequisites did not retain the preference and report the fallback.");
    check(session.active==Language::portuguese && session.play_language()==PlayLanguage::portuguese,
          "Missing Japanese prerequisites did not select the BR primary.");
    FrameDriver driver(session.image(session.active),SaveStore::shared(path),{},false,session.sound_rom);
    driver.configure_languages(session);
    check(driver.fm_available()==with_fm && !driver.fm_selected(),
          "FM availability changed when Japanese text was unavailable.");
    check(driver.machine().memory().image()==session.images[1] &&
          driver.effective_interface()==InterfaceMode::original,
          "Fallback started the wrong game or interface.");
}

replay::Recording empty_save_recording(const fs::path& path,const Memory::Rom& image) {
    const auto recording=replay::read(path);
    check(recording.rom_sha1==sha1(image) && recording.cart_ram_sha1==sha1(Memory::CartridgeRam{}),
          "Recording requires a different game image or initial save.");
    return recording;
}

FrameOutput run(FrameDriver& driver,const FrameInput& input={}) {
    auto output=driver.run(input);
    if(output.save_error)throw std::runtime_error(*output.save_error);
    if(output.audio_error)throw std::runtime_error(*output.audio_error);
    if(driver.fm_selected())
        check(output.playback && output.playback_sample_cycles==Fm::sample_cycles,
              "Selected FM did not reach the host.");
    else
        check(output.playback_sample_cycles==Psg::sample_cycles,"Unselected FM replaced PSG playback.");
    return output;
}

using Pixels=std::array<std::uint32_t,retro::width*retro::height>;

void write_frame(const fs::path& folder,const char* filename,const Pixels& pixels) {
    if(folder.empty())return;
    std::ofstream output(folder/filename,std::ios::binary);
    output<<"P6\n"<<retro::width<<' '<<retro::height<<"\n255\n";
    for(const auto pixel:pixels)
        for(const unsigned shift:{16,8,0})output.put(static_cast<char>((pixel>>shift)&255u));
    output.close();
    check(bool(output),"Could not write a private QA frame.");
}

bool contains_katakana(std::string_view text) {
    for(std::size_t i=0;i+2<text.size();++i) {
        const auto bytes=text.substr(i,3);
        if(bytes>="\xe3\x82\xa1" && bytes<="\xe3\x83\xba")return true;
    }
    return false;
}

struct JapaneseDraws final : retro::DrawObserver {
    const std::string_view caption;
    bool caption_seen=false;
    int dialogue_width=0;
    retro::DrawObserver* const previous=retro::set_draw_observer(this);

    explicit JapaneseDraws(std::string_view heading):caption(heading) {}
    ~JapaneseDraws() override {retro::set_draw_observer(previous);}

    void drawn(const retro::DrawCall& call) override {
        if(call.kind!=retro::DrawKind::text || call.w<=0)return;
        caption_seen|=call.x==32 && call.y==22 && call.text==caption;
        if((call.x==11 || call.x==12) && call.y>=121 && contains_katakana(call.text))
            dialogue_width=std::max(dialogue_width,call.w);
    }
};

void opening(const SessionRoms& japanese,const fs::path& recording_path,const fs::path& root,const fs::path& captures) {
    const auto& image=japanese.image(japanese.active);
    FrameDriver driver(image,SaveStore::shared(root/"opening"),{},false,japanese.sound_rom);
    FrameDriver continuous(image,SaveStore::shared(root/"continuous"),{},false,japanese.sound_rom);
    driver.configure_languages(japanese);
    continuous.configure_languages(japanese);
    check_japanese(driver,japanese);
    check(driver.fm_available() && !driver.fm_selected(),"Japanese text unexpectedly selected FM.");
    continuous.choose_fm(true);
    check(continuous.fm_selected(),"Could not select FM in the independent playback control.");

    const auto recording=empty_save_recording(recording_path,*image);
    const auto& caption=japanese.japanese->text.menus.at("OpeningCinema").at(1);
    Pixels pixels{},portrait{};
    JapaneseDraws draws(caption);
    bool heard_psg=false,matched_fm=false;
    unsigned portrait_frames=0;
    for(std::uint64_t frame=0;frame<recording.frames;++frame) {
        const auto input=recording.input_at(frame);
        const auto output=run(driver,input),reference=run(continuous,input);
        check(output.writes==reference.writes && output.samples==reference.samples &&
              driver.machine().equivalent(continuous.machine()),"FM selection changed the Japanese game machine.");
        if(driver.fm_selected()) {
            check(output.playback==reference.playback,"FM selection lost the continuously running soundtrack.");
            matched_fm|=std::ranges::any_of(output.playback->values,[](auto sample){return sample!=0;});
        } else {
            heard_psg|=std::ranges::any_of(output.samples.values,[](auto sample){return sample!=0;});
        }
        const bool first_caption=!draws.caption_seen;
        const int previous_width=draws.dialogue_width;
        if(driver.render_retro(pixels)) {
            if(frame==540)write_frame(captures,"title.ppm",pixels);
            if(first_caption && draws.caption_seen)write_frame(captures,"opening-caption.ppm",pixels);
            if(!captures.empty() && draws.dialogue_width>previous_width)portrait=pixels;
        }
        // Select FM during the actual opening without changing its text source.
        if(draws.caption_seen)driver.choose_fm(true);
        if(draws.dialogue_width>0 && matched_fm && (captures.empty() || ++portrait_frames==85))break;
    }
    check(draws.caption_seen && draws.dialogue_width>0,"The recording did not draw the Japanese caption and dialogue.");
    write_frame(captures,"opening-portrait.ppm",portrait);
    check(heard_psg && matched_fm,"The Japanese opening did not exercise audible PSG and FM.");
    check_japanese(driver,japanese);
}

void enter_options(FrameDriver& driver) {
    for(unsigned frame=0;frame<120 && !driver.menu_active();++frame) {
        run(driver);
        if(driver.request_menu())run(driver);
    }
    check(driver.menu_active() && driver.menu_purpose()==HostMenu::options,
          "BR town did not enter a native Options hold.");
}

void switch_language(FrameDriver& driver,LanguageFile& settings,LanguagePreference preference) {
    enter_options(driver);
    const auto old_text=driver.play_language();
    const auto old_interface=driver.effective_interface();
    const auto old_image=driver.machine().memory().image();
    const auto before_cycles=driver.machine().cycles();
    const auto before_changes=driver.language_changes();

    check(!save_language_choice(driver,settings,preference),"Could not save the language preference.");
    check(driver.language_pending(),"Saving a different language did not queue a change.");
    for(unsigned frame=0;frame<8;++frame) {
        run(driver);
        check(driver.menu_active() && driver.language_pending() &&
              driver.play_language()==old_text && driver.machine().memory().image()==old_image &&
              driver.effective_interface()==old_interface && driver.language_changes()==before_changes,
              "Saving the language published it before the native Options return.");
    }

    driver.close_menu();
    for(unsigned frame=0;frame<120 && driver.menu_active();++frame)run(driver);
    check(!driver.menu_active() && !driver.language_pending() && driver.language_changes()==before_changes+1 &&
          driver.machine().cycles()>before_cycles && driver.machine().peek(game::dungeon::game_mode)==9,
          "The native Options return did not install the language exactly once in the running town.");
    check(driver.fm_selected(),"Changing the language changed the FM playback choice.");
}

// A draw observer also sees labels that have been clipped out of an
// opening window. Check actual output ink before counting a row as ready.
class CommandCapture final : public retro::DrawObserver {
public:
    CommandCapture(const TranslationVariant& translation,bool battle)
        : menu_(translation.menus.at(battle ? "BattleMenu" : "WorldMenu")), top_(battle ? 23 : 11) {}
    ~CommandCapture() override {retro::set_draw_observer(previous_);}

    bool ready(FrameDriver& driver,Pixels& pixels) {
        labels_.fill({});
        if(!driver.render_retro(pixels))return false;
        for(const auto& label:labels_) {
            unsigned ink=0;
            for(int line=label.y-2;label.width>0 && line<label.y+8;++line)
                for(int x=17;x<std::min(retro::width,17+label.width);++x) {
                    const auto pixel=pixels[line*retro::width+x];
                    if(((pixel>>16)&255u)+((pixel>>8)&255u)+(pixel&255u)>320)++ink;
                }
            if(ink<8)return false;
        }
        return true;
    }

    void drawn(const retro::DrawCall& call) override {
        if(call.kind!=retro::DrawKind::text || call.x!=17 || call.y<top_ || call.y>top_+48)return;
        for(unsigned row=0;row<labels_.size();++row)
            if(call.text==menu_.at(row+1))labels_[row]={call.y,call.w};
    }

private:
    const std::vector<std::string>& menu_;
    const int top_;
    struct Label { int y=0,width=0; };
    std::array<Label,5> labels_{};
    retro::DrawObserver* const previous_=retro::set_draw_observer(this);
};

void capture_field(FrameDriver& driver,const TranslationVariant& translation,const fs::path& captures) {
    // Let the field resume drawing after the Options hold before opening its
    // actual command menu. Require a fully drawn list through several frames.
    for(unsigned frame=0;frame<40;++frame)run(driver);
    Pixels pixels{};
    check(driver.render_retro(pixels),"Japanese field render was unavailable.");
    write_frame(captures,"field.ppm",pixels);
    CommandCapture commands(translation,false);
    const FrameInput menu_button{{Pad{.two=true},{}}};
    unsigned stable=0;
    for(unsigned frame=0;frame<180;++frame) {
        run(driver,frame<6 ? menu_button : FrameInput{});
        stable=commands.ready(driver,pixels) ? stable+1 : 0;
        if(stable==8) {
            write_frame(captures,"field-menu.ppm",pixels);
            return;
        }
    }
    throw std::runtime_error("Could not capture all five Japanese field commands after the fade.");
}

void live_switch(const SessionRoms& session,const fs::path& recording_path,const fs::path& root,const fs::path& captures) {
    const auto& image=session.image(session.active);
    FrameDriver driver(image,SaveStore::shared(root),{},false,session.sound_rom);
    driver.configure_languages(session);
    driver.choose_fm(true);
    const auto recording=empty_save_recording(recording_path,*image);
    constexpr unsigned town_frame=3400; // Same Camineet boundary as language_session_tests.
    check(recording.frames>=town_frame,"BR town recording ends before the Options boundary.");
    for(unsigned frame=0;frame<town_frame;++frame)run(driver,recording.input_at(frame));
    check(driver.machine().peek(game::dungeon::game_mode)==9 &&
          driver.play_language()==PlayLanguage::portuguese,"The BR recording did not reach native town.");
    const auto path=driver.store().path();
    const auto ram=driver.machine().memory().cartridge_ram();
    const auto* tables=driver.dungeon_tables();
    const auto exploration=*driver.exploration();

    LanguageFile settings(root);
    switch_language(driver,settings,LanguagePreference::japanese);
    check_japanese(driver,session);
    check(load_language(root).preference==LanguagePreference::japanese,"Japanese language preference was not saved.");
    switch_language(driver,settings,LanguagePreference::native);
    check(driver.play_language()==PlayLanguage::portuguese && driver.active_language()==Language::portuguese &&
          driver.machine().memory().image()==image && driver.effective_interface()==InterfaceMode::original,
          "Auto after Japanese did not restore the BR game and its chosen Original interface.");
    check(load_language(root).preference==LanguagePreference::native,"Returning to Auto was not persisted.");
    check(driver.store().path()==path && driver.machine().memory().cartridge_ram()==ram &&
          driver.dungeon_tables()==tables && *driver.exploration()==exploration,
          "Switching to Japanese and back changed the shared save or exploration.");

    if(!captures.empty()) {
        switch_language(driver,settings,LanguagePreference::japanese);
        capture_field(driver,session.japanese->text,captures);
    }
}

void check_ending(const SessionRoms& session,const fs::path& recording_path,const fs::path& seed,
                  const fs::path& root,const fs::path& captures) {
    const auto& image=session.image(session.active);
    const auto recording=replay::read(recording_path);
    Memory::CartridgeRam ram{};
    std::ifstream input(seed,std::ios::binary);
    input.read(reinterpret_cast<char*>(ram.data()),static_cast<std::streamsize>(ram.size()));
    check(input && input.peek()==std::char_traits<char>::eof() &&
          recording.cart_ram_sha1==sha1(ram) && recording.rom_sha1==sha1(*image),
          "The Japanese ending needs the identified recording and its initial save.");

    auto seeded_store=[&](const char* profile) {
        auto store=SaveStore::shared(root/profile);
        fs::create_directories(store.path().parent_path());
        atomic_save(store.path(),ram);
        return store;
    };
    FrameDriver driver(image,seeded_store("ending"));
    std::uint64_t first=0;
    {
        // The recording's earlier timed movement and button edges belong to
        // the native US presentation. Obtain the last complete frame before
        // the finale, using its real input and save, with no injected state.
        FrameDriver native(image,seeded_store("ending-reference"),{},true);
        const auto* entry=native.routines().find({1,0x454e});
        check(entry,"Missing native finale entry.");
        for(;first<recording.frames;++first) {
            driver.machine()=native.machine();
            run(native,recording.input_at(first));
            if(entry->counters.cpp_calls)break;
        }
        check(first<recording.frames,"The native recording never began the finale.");
    }
    // Seed the Japanese renderer from the captured machine, rather than
    // from the power-on state. The first Japanese frame enters the finale.
    driver.configure_languages(session);
    check_japanese(driver,session);

    const auto* finale=driver.routines().find({1,0x454e});
    const auto* credits=driver.routines().find({1,0x45dd});
    const auto* marker=driver.routines().find({1,0x4668});
    const auto* returned=driver.routines().find({1,0x4676});
    check(finale && credits && marker && returned,"Missing native ending trace entries.");
    JapaneseDraws draws({});
    Pixels pixels{},portrait{};
    bool title=false;
    std::uint64_t frame=first;
    // Japanese page timing can outlast the reference's final button pulses.
    // Extend an already reached ending with fresh presses, never a held button.
    for(;frame<recording.frames+4800;++frame) {
        if(frame>=recording.frames && !finale->counters.cpp_calls)break;
        FrameInput buttons;
        if(frame<recording.frames)buttons=recording.input_at(frame);
        else buttons.pads[0].two=(frame-recording.frames)%30<2;
        run(driver,buttons);

        if(finale->counters.cpp_calls && !credits->counters.cpp_calls) {
            const int old_width=draws.dialogue_width;
            if(driver.render_retro(pixels) && draws.dialogue_width>old_width)portrait=pixels;
        }
        if(returned->counters.cpp_calls && driver.machine().peek(game::dungeon::game_mode)==3) {
            title=true;
            break;
        }
    }
    if(!finale->counters.cpp_calls || !credits->counters.cpp_calls || !marker->counters.cpp_calls || !title)
        throw std::runtime_error("Japanese ending did not return to the title at frame "+std::to_string(frame)+
            " (mode "+std::to_string(driver.machine().peek(game::dungeon::game_mode))+
            ", finale "+std::to_string(finale->counters.cpp_calls)+
            ", credits "+std::to_string(credits->counters.cpp_calls)+
            ", marker "+std::to_string(marker->counters.cpp_calls)+").");
    check(draws.dialogue_width>0,"Native ending ran without a rendered Japanese portrait dialogue.");
    write_frame(captures,"ending-portrait.ppm",portrait);
    std::cout<<"Japanese finale from native checkpoint at frame "<<first
             <<": portrait dialogue, credits marker and return to the title at frame "<<frame<<".\n";
}
}

int main(int argc,char** argv) {
    try {
        const bool ending=argc>=6 && std::string_view(argv[5])=="--ending";
        check(ending ? argc==7 || argc==8 : argc==5 || argc==6,
              "Expected US, BR, JP, recordings, optionally --ending reference-dir, and optional QA folder.");
        for(int i=1;i<=3;++i)if(!*argv[i] || !fs::is_regular_file(argv[i]))return 77;
        const fs::path us=argv[1],br=argv[2],jp=argv[3],recordings=argv[4];
        const RomList remembered{us,br};
        const auto seed=ending ? fs::path(argv[6])/"us"/"ending"/"cart-ram.bin" : fs::path{};
        if(ending && (!*argv[6] || !fs::is_regular_file(seed)))return 77;
        const int capture_index=ending ? 7 : 5;
        const fs::path captures=argc>capture_index ? fs::path(argv[capture_index]) : fs::path{};
        if(!captures.empty())fs::create_directories(captures);
        const Temporary temporary;
        save_language(temporary.path,LanguagePreference::japanese);
        const auto preference=load_language(temporary.path).preference;
        const auto japanese=load_session_roms(br,remembered,preference,false,jp);
        if(!japanese.warnings.empty())throw std::runtime_error(japanese.warnings.front());
        check(japanese.source_version==RomVersion::brazilian && japanese.active==Language::english &&
              japanese.japanese_available() && japanese.japanese_active() && !startup_notice(japanese),
              "The saved Japanese choice could not start from a BR primary with both required ROMs.");
        if(ending) {
            check_ending(japanese,recordings/"us"/"ending.psrec",seed,temporary.path,captures);
            return 0;
        }
        check_fallback(load_session_roms(br,remembered,preference),temporary.path/"without-jp",false);
        check_fallback(load_session_roms(br,{},preference,false,jp),temporary.path/"without-us",true);
        check(load_language(temporary.path).preference==LanguagePreference::japanese,
              "Fallback overwrote the saved Japanese preference.");

        opening(japanese,recordings/"us"/"opening.psrec",temporary.path,captures);
        auto native=japanese;
        native.preference=LanguagePreference::native;
        settle_language(native,{});
        check(native.active==Language::portuguese,"Auto did not select the BR primary.");
        live_switch(native,recordings/"br"/"first-battle.psrec",temporary.path/"town",captures);
        std::cout<<"Japanese startup, opening dialogue, BR live round trip and independent FM passed.\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
