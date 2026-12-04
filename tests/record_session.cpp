// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/sdl_host.h"
#include "app/frame_driver.h"
#include "oracle/native_machine.h"
#include "replay/recording.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <fstream>
#include <chrono>
#include <iostream>
#include <stdexcept>
static unsigned sampled=0;
static bool sent_f5=false;
static bool sent_quit=false;
// The scripted session as the original runs it: the oracle's native machine
// (a Machine without a registry is no longer an independent original).
static std::unique_ptr<psmodern::oracle::NativeMachine> shadow;
static std::vector<std::string> pictures;
static std::vector<psmodern::FrameInput> scripted;
static SDL_Window* game_window=nullptr;
static std::string expected_recording_title;
static int scripted_poll(SDL_Event* e) {
    if(sampled>=32&&!sent_quit){sent_quit=true;e->type=SDL_QUIT;return 1;}
    // A real power-cycle key press in the game window, which recording ignores.
    if(sampled>=4&&!sent_f5){
        sent_f5=true;e->type=SDL_KEYDOWN;e->key.windowID=SDL_GetWindowID(game_window);e->key.repeat=0;
        e->key.keysym.scancode=SDL_SCANCODE_F5;e->key.keysym.sym=SDLK_F5;e->key.keysym.mod=KMOD_NONE;return 1;
    }
    return 0;
}
static psmodern::FrameInput scripted_input(SDL_Window* w,const psmodern::app::Controller&,const psmodern::app::EnterKey&) {
    game_window=w;
    if(std::string(SDL_GetWindowTitle(w)).find(expected_recording_title)==std::string::npos)throw std::runtime_error("Missing localized recording title");
    psmodern::FrameInput input{};input.pads[0].one=sampled>=4&&sampled<8;input.pads[1].up=sampled==12;input.pause=sampled==20;
    ++sampled;scripted.push_back(input);shadow->run_frame(input);shadow->take_psg_writes();shadow->take_samples();
    pictures.push_back(psmodern::sha1(shadow->picture()));return input;
}
static int checked_upload(psmodern::app::FrameDriver& driver,SDL_Texture* t,const SDL_Rect* r,const void* pixels,int pitch) {
    if(driver.fm_available() || driver.fm_selected())throw std::runtime_error("Recording enabled the saved FM soundtrack");
    const auto& app=driver.machine();
    const auto* rgb=static_cast<const std::uint32_t*>(pixels);
    for(std::size_t i=0;i<shadow->picture().size();++i)if(rgb[i]!=psmodern::app::rgb(shadow->picture()[i]))throw std::runtime_error("App picture differs from replay");
    // The picture is still blank in these first frames, so also require the app's
    // own machine to match the scripted one in every field. Two fields differ by
    // construction: the app loads its own ROM copy, and its save flush clears the
    // dirty flag. An F5 power cycle while recording would show up here.
    // Milestone 14: the app's frame may end after the segment that crosses the
    // frame end; the scripted machine catches up to that boundary first.
    while(shadow->cycles()<app.cycles())shadow->step();
    // The pinned core's bookkeeping of its last step (cycles, cycle_limit,
    // r7, start_cycle) is not machine state; the oracle's documented equality
    // leaves it out too, and the app runs fewer core steps since milestone 14.
    auto scratch=[](const std::string& f){return f=="cpu.cycles"||f=="cpu.cycle_limit"||f=="cpu.r7"||f=="cpu.start_cycle";};
    std::string fields;unsigned count=0;
    for(const auto& d:shadow->differences(app))if(d.field!="memory.rom"&&d.field!="memory.cartridge_ram_dirty"&&!scratch(d.field)&&++count<=8)fields+=" "+d.field;
    if(count)throw std::runtime_error("App machine differs from the scripted session in "+std::to_string(count)+" fields:"+fields);
    return SDL_UpdateTexture(t,r,pixels,pitch);
}
// The scripted sessions pass their own argv and never reach the start screen.
#include "app/start_loop.h"
#include "app/platform.h"
#define utf8_arguments(argc,argv) std::vector<std::string>(argv,argv+argc)
#define attach_parent_console()
#define run_launcher(...) std::optional<psmodern::app::LauncherChoice>()
// The launcher (start_loop.cpp) is not linked here: its randomizer folder is
// never reached, since the stubbed launcher never chooses a seed.
namespace psmodern::app { std::filesystem::path randomizer_folder(const rando::Settings&) { return {}; } }
#define main recorded_app_main
#define SDL_PollEvent scripted_poll
#define sample_input scripted_input
#define SDL_UpdateTexture(t,r,p,pitch) checked_upload(driver,t,r,p,pitch)
#include "../src/app/main.cpp"
#undef main
#undef utf8_arguments
#undef attach_parent_console
#undef run_launcher
#undef SDL_PollEvent
#undef sample_input
#undef SDL_UpdateTexture
int main(int argc,char** argv) {
    // The original runs of this test (no registry) step the oracle's core.
    oracle::Scaffold scaffold(oracle::Scaffold::originals);
    if(argc!=5)return 1;
    if(!*argv[1]||!std::filesystem::exists(argv[1]))return 77;
    try {
        const std::string_view region=argv[3];
        if(region!="us"&&region!="br")throw std::runtime_error("Expected ROM version us or br");
        expected_recording_title=region=="us" ? "RECORDING (F5: POWER CYCLE DISABLED)" : "GRAVANDO (F5: REINICIO DESATIVADO)";
        if(psmodern::identify_rom(argv[1])!=(region=="us"?psmodern::RomVersion::us_rev_a:psmodern::RomVersion::brazilian))throw std::runtime_error("Wrong ROM version.");
        const auto out=std::filesystem::path(argv[2])/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(out);
        SDL_setenv("APPDATA",out.string().c_str(),1);SDL_setenv("SDL_VIDEODRIVER","dummy",1);SDL_setenv("SDL_AUDIODRIVER","dummy",1);SDL_setenv("SDL_RENDER_DRIVER","software",1);
    for(const char* driver:{SDL_HINT_JOYSTICK_RAWINPUT,SDL_HINT_JOYSTICK_HIDAPI,SDL_HINT_JOYSTICK_WGI,SDL_HINT_XINPUT_ENABLED,SDL_HINT_DIRECTINPUT_ENABLED})
        SDL_SetHintWithPriority(driver,"0",SDL_HINT_OVERRIDE);
        const auto folder=psmodern::app::production_save_folder();
        psmodern::app::save_sound_preference(folder,psmodern::app::SoundPreference::fm);
        if(*argv[4])psmodern::app::save_sound_rom_path(folder,argv[4]);
        std::ifstream f(argv[1],std::ios::binary);auto rom=std::make_shared<psmodern::Memory::Rom>(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
        shadow=std::make_unique<psmodern::oracle::NativeMachine>(rom);
        std::string rec=(out/"session.psrec").string();char flag[]="--record";char* args[]={argv[0],argv[1],flag,rec.data()};
        if(recorded_app_main(4,args)!=0)return 1;
        const auto recording=psmodern::replay::read(rec);if(recording.frames!=sampled||!sent_f5)throw std::runtime_error("Wrong recorded frame count");
        // The file must hold exactly the scripted inputs, and replaying it must
        // reproduce the scripted session.
        for(unsigned n=0;n<sampled;++n){const auto recorded=recording.input_at(n);if(recorded.pads!=scripted[n].pads||recorded.pause!=scripted[n].pause||recorded.reset!=scripted[n].reset)throw std::runtime_error("Recorded input differs from the scripted input");}
        psmodern::oracle::NativeMachine replay(rom);
        {
        std::ofstream hashes(out/"app-pictures.txt",std::ios::binary);
        for(unsigned n=0;n<sampled;++n){replay.run_frame(recording.input_at(n));replay.take_psg_writes();replay.take_samples();if(psmodern::sha1(replay.picture())!=pictures[n])throw std::runtime_error("Recorded frames differ");hashes<<n+1<<' '<<pictures[n]<<'\n';}
        }
        if(!replay.equivalent(*shadow))throw std::runtime_error("Replayed machine differs from the scripted session");
        // A failed run keeps its folder as evidence; a passed one removes it.
        psmodern::test::remove_temporary_folder(out);
        std::cout<<"Scripted SDL record session: "<<sampled<<" identical frames; F5 disabled\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
