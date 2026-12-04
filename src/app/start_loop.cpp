// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/start_loop.h"
#include "app/crt_preference.h"
#include "app/controls_screen.h"
#include "app/retro_font.h"
#include "app/language_screen.h"
#include "app/localization.h"
#include "app/frame_driver.h"
#include "app/start_screen.h"
#include "app/randomizer_screen.h"
#include "app/platform.h"
#ifdef __ANDROID__
#include "app/android_controls.h"
#endif
#include "app/translation_download.h"
#include <array>
#include <fstream>
#include <future>
#include <iostream>

namespace psmodern::app {
namespace {
std::string launcher_title(Language language) {
    return std::string("PSModern - Phantasy Star - ")+std::string(ui_text(UiText::presentation_language,language))+
        ": "+std::string(language_label(language,language));
}
// Dialogs, files and ROM identification for the launcher. Dialogs belong to
// the start screen window once it exists.
class SdlLauncherPlatform : public LauncherPlatform {
public:
#ifdef __ANDROID__
    RomImport stage{production_save_folder()};
    ImportedRom import_picked(const std::filesystem::path& path) override { return stage.publish(path); }
    static constexpr bool show_folder=false;
#else
    static constexpr bool show_folder=true;
#endif
    SDL_Window* window=nullptr;
    Language language=Language::english;
    std::optional<std::filesystem::path> sound_rom;
    std::optional<std::filesystem::path> pick_rom() override { return pick_rom_file(window,language); }
    void show_message(const std::string& text) override {
        show_notice(UiText::rom_refused,text);
    }
    void show_notice(UiText id,const std::string& text) override {
        std::cerr<<text<<'\n';
        const auto translated=std::string(ui_text(id,language));
        if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING,"PSModern",translated.c_str(),window)!=0)
            std::cerr<<"Cannot show message: "<<SDL_GetError()<<'\n';
    }
    bool ask_retry(const std::string& text,const char* give_up) override {
        std::cerr<<text<<'\n';
        const auto again=std::string(ui_text(UiText::choose_again,language));
        const auto back=std::string(ui_text(std::string_view(give_up)=="Quit" ? UiText::quit : UiText::back,language));
        const auto translated=std::string(ui_text(UiText::rom_refused,language))+"\n\n"+std::string(ui_text(UiText::rom_choose_help,language));
        const SDL_MessageBoxButtonData buttons[]={
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,again.c_str()},{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,back.c_str()}};
        const SDL_MessageBoxData data{SDL_MESSAGEBOX_ERROR,window,"PSModern",translated.c_str(),2,buttons,nullptr};
        int pressed=0;
        sdl_check(SDL_ShowMessageBox(&data,&pressed)==0,"Showing a message");
        return pressed==1;
    }
    RomListLoad load_list() override { return load_rom_list(production_save_folder()); }
    void save_list(const RomList& list) override { save_rom_list(production_save_folder(),list); }
    void save_sound_rom(const std::filesystem::path& path) override {
        sound_rom=path;
        save_sound_rom_path(production_save_folder(),path);
    }
    CartridgeKind identify(const std::filesystem::path& path) override {
        // Only a file that is definitely gone is missing; any other failure to
        // look at it (offline share, unplugged drive) may pass.
        std::error_code error;
        const auto status=std::filesystem::status(path,error);
        if (error) throw RomUnreadable(error.message());
        if (status.type()==std::filesystem::file_type::not_found) throw std::runtime_error("The file is missing.");
        return identify_cartridge(path);
    }
};
// The information and actions live in the ordinary launcher event loop.
struct TranslationScreen {
    enum Action : unsigned { download, import_zip, release, back, action_count };
    enum class Error { none, network, source, storage, browser };
    bool visible=false,armed=false;
    unsigned selected=download;
    Error error=Error::none;
    std::atomic_bool cancel=false;
    std::future<std::vector<unsigned char>> transfer;

    ~TranslationScreen() { cancel=true; } // The future joins before cancel is destroyed.
    void open() {
        visible=true;
        armed=false;
        selected=download;
        error=Error::none;
    }
    void finish_download(InstalledTranslation& installed) {
        try {
            auto bytes=transfer.get();
            if (!cancel) {
                error=Error::storage;
                installed=TranslationImport(production_save_folder()).publish(bytes);
                if (installed.warning) std::cerr<<*installed.warning<<'\n';
                error=Error::none;
            }
        } catch (const std::exception& e) {
            if (!cancel) {
                std::cerr<<e.what()<<'\n';
                if (error==Error::none) error=Error::network;
            }
        }
    }
    void update(MenuInput input,SdlLauncherPlatform& platform,InstalledTranslation& installed) {
        if (transfer.valid()) {
            if (input.focused && (input.cancel || input.toggle)) cancel=true;
            if (transfer.wait_for(std::chrono::seconds(0))==std::future_status::ready) finish_download(installed);
            armed=false;
            return;
        }
        if (!input.focused) {armed=false;return;}
        if (!input.any()) {armed=true;return;}
        if (!armed) return;
        armed=false;
        if (input.cancel || input.toggle) {visible=false;return;}
        if (input.up!=input.down) {selected=(selected+(input.down ? 1 : action_count-1))%action_count;return;}
        if (!input.accept) return;
        error=Error::none;
        try {
            if (selected==back) {visible=false;return;}
            if (selected==release) {
                if (SDL_OpenURL("https://github.com/maxim-zhao/psrp/releases/tag/v2.6.1")!=0) {
                    error=Error::browser;
                    throw std::runtime_error(SDL_GetError());
                }
                return;
            }
            if (selected==download) {
                cancel=false;
                transfer=std::async(std::launch::async,[this] {
                    TranslationDownload body(cancel);
                    fetch_translation(body);
                    return std::move(body.bytes);
                });
                return;
            }
            TranslationImport importer(production_save_folder());
            const auto path=pick_translation_file(platform.window,platform.language);
            if (!path) return;
#ifdef __ANDROID__
            struct Cleanup { std::filesystem::path path; ~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);} } cleanup{*path};
#endif
            installed=importer.publish(*path);
            if (installed.warning) std::cerr<<*installed.warning<<'\n';
        } catch(const TranslationSourceRequired& e) {
            std::cerr<<e.what()<<'\n';
            error=Error::source;
        } catch(const std::exception& e) {
            std::cerr<<e.what()<<'\n';
            if (error==Error::none) error=selected==download ? Error::network : Error::storage;
        }
    }
    void render(std::span<std::uint32_t> pixels,Language language,const InstalledTranslation& installed) const {
        const bool br=language==Language::portuguese;
        std::fill(pixels.begin(),pixels.end(),retro::black);
        retro::box(pixels,4,3,248,186);
        retro::text(pixels,128,10,"SMS Power! v2.6.1",retro::gold,retro::Align::center);
        const std::array roles{
            br ? "Maxim - coordenação e programação" : "Maxim - project lead and programming",
            br ? "Z80 Gaiden - programação" : "Z80 Gaiden - programming",
            br ? "Paul Jensen - tradução e edição" : "Paul Jensen - translation and editing",
            br ? "Satsu - tradução adicional" : "Satsu - additional translation",
            br ? "Popfan - revisão do texto literal" : "Popfan - literal script revisions",
            br ? "Frank Cifaldi - edição localizada" : "Frank Cifaldi - localized script editing"};
        for (unsigned i=0;i<roles.size();++i) retro::text(pixels,14,27+12*i,roles[i]);
        retro::divider(pixels,14,102,228);
        const std::array<const char*,action_count> actions{br ? "Baixar e instalar" : "Download and install",
                                 br ? "Importar Source code (zip)" : "Import Source code (zip)",
                                 br ? "Abrir página oficial" : "Open official release",
                                 br ? "Voltar" : "Back"};
        for (unsigned i=0;i<actions.size();++i) {
            if (i==selected) retro::text(pixels,14,109+15*i,"▸",retro::gold);
            retro::text(pixels,25,109+15*i,actions[i],i==selected ? retro::gold : retro::white);
        }
        const char* status=nullptr;
        if (transfer.valid()) {
            if (cancel) status=br ? "Cancelando..." : "Cancelling...";
            else status=br ? "Baixando... Voltar cancela." : "Downloading... Back cancels.";
        } else switch (error) {
        case Error::network: status=br ? "Falha no download. Tente novamente." : "Download failed. Try again.";break;
        case Error::browser: status=br ? "Falha ao abrir a página oficial." : "Could not open the release page.";break;
        case Error::source: status=br ? "Escolha Source code (zip) da v2.6.1." : "Choose Source code (zip) for v2.6.1.";break;
        case Error::storage: status=br ? "Falha ao instalar. Verifique ZIP e pasta." : "Install failed. Check ZIP and folder.";break;
        case Error::none:
            if (installed.warning) status=br ? "Verifique ou reimporte o pacote." : "Check or reimport the pack.";
            else if (installed.pack) status=br ? "Duas variantes disponíveis em Idioma." : "Both variants available in Language.";
            else status=br ? "Baixe ou importe psrp-2.6.1.zip." : "Download or import psrp-2.6.1.zip.";
        }
        retro::text(pixels,14,166,status,retro::cyan);
    }
};
}
std::filesystem::path randomizer_folder(const rando::Settings& settings) {
    return production_save_folder()/"randomizer"/settings.text();
}
std::filesystem::path randomizer_last_settings_file() { return production_save_folder()/"randomizer"/"last-settings.txt"; }
namespace {
// The settings last started, or a fresh random seed with the defaults.
rando::Settings remembered_randomizer_settings() {
    std::ifstream in(randomizer_last_settings_file());
    std::string line;
    if (in && std::getline(in,line)) {
        while (!line.empty() && (line.back()=='\r' || line.back()==' ')) line.pop_back();
        if (const auto s=rando::Settings::parse(line)) return *s;
    }
    rando::Settings fresh; fresh.seed=RandomizerScreen::random_seed();
    return fresh;
}
void remember_randomizer_settings(const rando::Settings& settings) {
    std::error_code error;
    std::filesystem::create_directories(randomizer_last_settings_file().parent_path(),error);
    std::ofstream out(randomizer_last_settings_file(),std::ios::trunc);
    out<<settings.text()<<'\n';
    if (!out) std::cerr<<"Cannot remember the randomizer settings in "<<randomizer_last_settings_file().string()<<'\n';
}
bool randomizer_save_exists(const rando::Settings& settings) {
    std::error_code error;
    return std::filesystem::exists(randomizer_folder(settings)/"shared",error);
}
}
std::optional<LauncherChoice> run_launcher(std::optional<Display>& display,Language* current_language) {
    SdlLauncherPlatform platform;
    const auto remembered_sound=load_sound_rom_path(production_save_folder());
    platform.sound_rom=remembered_sound.path;
    if (remembered_sound.warning) std::cerr<<*remembered_sound.warning<<'\n';
    const auto loaded_language=load_language(production_save_folder());
    LanguageFile language_file(production_save_folder());
    auto preference=loaded_language.preference;
    auto installed=load_translation(production_save_folder());
    if (installed.warning) std::cerr<<*installed.warning<<'\n';
    const auto remembered_language=load_rom_list(production_save_folder()).list;
    const auto initial_profile=!remembered_language.us && remembered_language.br ? RomVersion::brazilian : RomVersion::us_rev_a;
    platform.language=sms_language(preference) && !installed.pack ? native_language(initial_profile) : resolve_language(preference,initial_profile);
    if(current_language)*current_language=platform.language;
    RomList unreadable;
    auto list=prepare_launcher(platform,&unreadable);
    if (!list) return {};
    auto refresh_language=[&]() {
        const auto profile=list->us ? RomVersion::us_rev_a : RomVersion::brazilian;
        const auto wanted=resolve_language(preference,profile);
        platform.language=sms_language(preference) ? (installed.pack ? Language::english : native_language(profile)) :
            list->get(language_rom(wanted)) ? wanted : native_language(profile);
        if(platform.window)SDL_SetWindowTitle(platform.window,launcher_title(platform.language).c_str());
        if(current_language)*current_language=platform.language;
    };
    refresh_language();
    if(loaded_language.warning)platform.show_notice(UiText::language_file_warning,*loaded_language.warning);
    const RomFont font(*load_rom(primary_rom(*list)).rom);
    display.emplace(open_display(launcher_title(platform.language)));
    set_crt(*display,load_crt_preference(production_save_folder()));
    auto* window=display->window.get();
    platform.window=window;
    Controller controller; controller.refresh(); auto& enter=controller.enter();
    // The player's controls, for the Controls screen and the fullscreen button. A damaged file is reported and never blocks.
    const auto loaded=load_bindings(production_save_folder());
    if (loaded.warning) std::cerr<<*loaded.warning<<'\n';
    controller.set_bindings(loaded.bindings);
    ControlsScreen controls;
    LanguageScreen languages;
    TranslationScreen translation;
    RandomizerScreen randomizer;
    auto start_screen=[&](StartAction selected=StartAction::none) { return StartScreen(*list,selected,platform.show_folder,true,true); };
    auto screen=start_screen();
#ifdef __ANDROID__
    AndroidControls mobile(*display,font,controller.connected());
#endif
    std::array<std::uint32_t,256*192> pixels{};
    const double frequency=static_cast<double>(SDL_GetPerformanceFrequency());
    auto now=[&]() { return SDL_GetPerformanceCounter()/frequency; };
    for (;;) {
#ifdef __ANDROID__
        if (android_foreground()) mobile.layout(false,false);
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type==SDL_QUIT) return {};
#ifdef __ANDROID__
            if (event.type==SDL_APP_WILLENTERBACKGROUND) mobile.clear();
            if (android_foreground()) mobile.event(event);
#else
            reset_picture_textures(*display,event.type);
#endif
            if (event.type==SDL_CONTROLLERDEVICEADDED || event.type==SDL_CONTROLLERDEVICEREMOVED) controller.refresh();
            // The randomizer's seed is typed on the keyboard.
            if (randomizer.visible() && event.type==SDL_KEYDOWN) {
                const auto key=event.key.keysym.sym;
                if (key>=SDLK_0 && key<=SDLK_9) randomizer.digit(static_cast<char>('0'+(key-SDLK_0)));
                else if (key>=SDLK_KP_1 && key<=SDLK_KP_9) randomizer.digit(static_cast<char>('1'+(key-SDLK_KP_1)));
                else if (key==SDLK_KP_0) randomizer.digit('0');
                else if (key==SDLK_BACKSPACE) randomizer.erase();
            }
            const auto pad=controller.translate(event);
            if (pad && pad->down && !controls.visible() && !languages.visible() && controller.bindings().pads[Action::fullscreen]==pad->input) toggle_fullscreen(window);
            if ((event.type==SDL_KEYDOWN || event.type==SDL_KEYUP) && event.key.keysym.sym==SDLK_RETURN &&
                enter.event(event.type==SDL_KEYDOWN,event.key.keysym.mod&KMOD_ALT,event.key.repeat)) toggle_fullscreen(window);
        }
#ifdef __ANDROID__
        if (!android_foreground()) { SDL_Delay(5); continue; }
#endif
        auto start_input_now=[&]() {
            auto input=sample_start_input(window,controller,enter);
#ifdef __ANDROID__
            input=mobile.menu(input,!languages.visible() && !translation.visible && !randomizer.visible(),true);
#endif
            return input;
        };
        if (randomizer.visible()) {
            switch (randomizer.update(start_input_now())) {
            case RandomizerScreen::Result::reroll: randomizer.set_seed(RandomizerScreen::random_seed()); break;
            case RandomizerScreen::Result::open_folder: {
                std::error_code error;
                std::filesystem::create_directories(production_save_folder()/"randomizer",error);
                try { open_folder(production_save_folder()/"randomizer"); }
                catch (const std::exception& e) { platform.show_notice(UiText::cannot_open_saves,std::string("Cannot open the seeds folder: ")+e.what()); }
                break;
            }
            case RandomizerScreen::Result::start: {
                const auto settings=randomizer.settings();
                remember_randomizer_settings(settings);
                return LauncherChoice{load_session_roms(primary_rom(*list),*list,preference,false,platform.sound_rom,
                                                        load_translation(production_save_folder())),settings};
            }
            case RandomizerScreen::Result::back: screen=start_screen(StartAction::randomizer); break;
            case RandomizerScreen::Result::none: break;
            }
        } else if (translation.visible) {
            translation.update(start_input_now(),platform,installed);
            if (!translation.visible) {refresh_language();screen=start_screen(StartAction::translation);}
        } else if(languages.visible()) {
            if(languages.update(start_input_now(),now())==LanguageAction::save) {
                try {
                    const auto warning=language_file.save(languages.draft());
                    if (warning) platform.show_notice(UiText::language_durability,*warning);
                    preference=languages.draft();refresh_language();languages.saved();
                } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';languages.failed();}
            }
            if(!languages.visible())screen=start_screen(StartAction::language);
        } else if (controls.visible()) {
            auto input=sample_controls_input(window,controller,enter);
#ifdef __ANDROID__
            input=mobile.navigation(input,controls.capturing());
#endif
            if (controls.update(input,now())==ControlsAction::save) {
                try {
                    save_bindings(production_save_folder(),controls.draft());
                    controller.set_bindings(controls.draft());
                    controls.saved();
                } catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; controls.failed(); }
            }
            // Back on the start screen it waits for a neutral input again, with the cursor on CONTROLS.
            if (!controls.visible()) screen=start_screen(StartAction::controls);
        } else switch (screen.update(start_input_now(),now())) {
        case StartAction::play: return LauncherChoice{load_session_roms(primary_rom(*list),*list,preference,false,platform.sound_rom,
                                                        load_translation(production_save_folder())),std::nullopt};
        case StartAction::randomizer: randomizer.open(remembered_randomizer_settings(),platform.show_folder); break;
        case StartAction::quit: return {};
        case StartAction::choose: {
            // The new screen waits for a neutral input again, with the cursor
            // on PLAY after a ROM was added, or back on this entry.
            const auto added=choose_rom(platform,*list,false,unreadable);
            refresh_language();
            screen=start_screen(added ? StartAction::play : StartAction::choose);
            break;
        }
        case StartAction::translation: translation.open();break;
        case StartAction::controls: controls.open(controller.bindings()); break;
        case StartAction::language: {
            const auto available=load_session_roms(primary_rom(*list),*list,preference);
            const auto draft=sms_language(preference) && !installed.pack ? LanguagePreference::native : preference;
            languages.open(draft,available.available(Language::english),available.available(Language::portuguese),
                           platform.language,bool(installed.pack));
            break;
        }
        case StartAction::open_saves:
            try { open_folder(production_save_folder()); }
            catch (const std::exception& e) { platform.show_notice(UiText::cannot_open_saves,std::string("Cannot open the saves folder: ")+e.what()); }
            break;
        case StartAction::none: break;
        }
        if (!(SDL_GetWindowFlags(window)&SDL_WINDOW_MINIMIZED)) {
            if (randomizer.visible()) randomizer.render(pixels,platform.language,randomizer.has_seed() && randomizer_save_exists(randomizer.settings()));
            else if (translation.visible) translation.render(pixels,platform.language,installed);
            else if(languages.visible())languages.render(pixels,font,platform.language);
            else if (controls.visible()) controls.render(pixels,font,platform.language);
            else screen.render(pixels,font,platform.language,preference);
            // The start screen is always the narrow canvas: the texture's first 256 columns.
            const auto centre=centre_rect(*display);
            sdl_check(SDL_UpdateTexture(display->texture.get(),&centre,pixels.data(),256*sizeof(std::uint32_t))==0,"Uploading picture");
            capture_crt_centre(*display,pixels);
#ifdef __ANDROID__
            mobile.present(platform.language,1);
#else
            present(*display);
#endif
        }
#ifdef __ANDROID__
        mobile.end_poll();
#endif
        SDL_Delay(10);
    }
}
}
