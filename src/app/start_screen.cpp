// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/start_screen.h"
#include "app/localization.h"
#include "app/retro_font.h"
#include "PSModernVersion.h"
#include <algorithm>
#include <stdexcept>

namespace psmodern::app {
namespace {
constexpr int setup_top=121,setup_step=18;

std::string_view localized(Language language,std::string_view en,std::string_view pt) {
    return language==Language::portuguese ? pt : en;
}

std::string utf8(const std::filesystem::path& path) {
    const auto text=path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()),text.size());
}
// A ROM that cannot be remembered can still be played in this session.
void remember(LauncherPlatform& platform,const RomList& list,const RomList& unreadable) {
    RomList saved=list;
    for (const auto version:{RomVersion::us_rev_a,RomVersion::brazilian})
        if (!saved.get(version) && unreadable.get(version)) saved.set(version,*unreadable.get(version));
    try { platform.save_list(saved); }
    catch (const std::exception& e) { platform.show_notice(UiText::cannot_remember_roms,std::string("PSModern cannot remember the chosen ROMs: ")+e.what()); }
}
}
StartScreen::StartScreen(const RomList& list,StartAction selected,bool show_open_saves,bool show_translation,bool show_randomizer)
    :setup_(list.empty()) {
    if (setup_) entries_={StartAction::choose,StartAction::quit};
    else {
        entries_={StartAction::play,StartAction::choose,StartAction::controls,StartAction::language};
        if (show_randomizer) entries_.insert(entries_.begin()+1,StartAction::randomizer);
        if (show_translation) entries_.push_back(StartAction::translation);
        if (show_open_saves) entries_.push_back(StartAction::open_saves);
        entries_.push_back(StartAction::quit);
    }
    const auto found=std::find(entries_.begin(),entries_.end(),selected);
    if (found!=entries_.end()) selected_=static_cast<unsigned>(found-entries_.begin());
}
StartAction StartScreen::update(const MenuInput& input,double now) {
    // The arming rule of OptionsMenu: a button held when the screen appears
    // (the dialog's Enter, the accept that came back here) does nothing.
    if (!input.focused) { armed_=false;previous_=input;return StartAction::none; }
    if (!armed_) { if (!input.any()) armed_=true;previous_=input;return StartAction::none; }
    const bool cancel=input.cancel && !previous_.cancel;
    const bool accept=input.accept && !previous_.accept;
    const bool fresh=(input.up && !previous_.up) || (input.down && !previous_.down);
    const bool move=input.up!=input.down && (fresh || now>=next_repeat_);
    previous_=input;
    if (cancel) return StartAction::quit;
    if (move) {
        next_repeat_=now+(fresh ? .35 : .12);
        const auto count=static_cast<unsigned>(entries_.size());
        selected_=(selected_+(input.down ? 1 : count-1))%count;
    }
    return accept ? entries_[selected_] : StartAction::none;
}
StartAction StartScreen::tap_setup(int x,int y) {
    const int offset=y-(setup_top-3);
    if (!setup_ || !armed_ || x<16 || x>=240 || offset<0 || offset>=2*setup_step || offset%setup_step>=12)
        return StartAction::none;
    selected_=unsigned(offset/setup_step);
    return entries_[selected_];
}
void StartScreen::render(std::span<std::uint32_t> pixels,Language language,LanguagePreference preference) const {
    using namespace settings_style;
    if (pixels.size()!=retro::width*retro::height) throw std::invalid_argument("Expected a 256 by 192 picture.");
    std::fill(pixels.begin(),pixels.end(),retro::black);
    frame(pixels);
    heading(pixels,setup_ ? localized(language,"PSModern setup","Configuração do PSModern") : "PSModern");
    if (setup_) {
        retro::text(pixels,20,39,localized(language,"Choose a cartridge to play","Escolha um cartucho para jogar"),gold);
        paragraph(pixels,54,localized(language,"Select your uncompressed .sms ROM.","Selecione sua ROM .sms descompactada."));
        paragraph(pixels,76,localized(language,"Use the US Rev-A or Brazilian Tec Toy version.",
            "Use a versão americana Rev-A ou a brasileira da Tec Toy."));
        retro::divider(pixels,18,107,220,edge);
    }
    // Eight entries (RANDOMIZER and the translation both shown) are 16 lines
    // apart, so the last one still ends above the footer's rule.
    const int step=entries_.size()>7 ? 16 : 18;
    for (unsigned i=0;i<entries_.size();++i) {
        const auto action=entries_[i];
        const int y=setup_ ? setup_top+setup_step*int(i) : 35+step*int(i);
        if (i==selected_) highlight(pixels,y);
        const auto title=setup_ && action==StartAction::choose ?
            localized(language,"Choose ROM file","Escolher arquivo de ROM") : label(action,language);
        retro::text(pixels,25,y,title,i==selected_ ? gold : retro::white);
        if (action==StartAction::language)
            retro::text(pixels,231,y,language_label(preference,language),muted,retro::Align::right);
        if (!setup_ && i+1<entries_.size()) retro::divider(pixels,19,y+12,218,rule);
    }
    retro::divider(pixels,18,169,220,edge);
    retro::text(pixels,232,176,footer(),muted,retro::Align::right);
}
std::string_view StartScreen::label(StartAction action,Language language) {
    switch (action) {
    case StartAction::play: return localized(language,"Play","Jogar");
    case StartAction::choose: return localized(language,"Add ROM","Adicionar ROM");
    case StartAction::controls: return localized(language,"Controls","Controles");
    case StartAction::translation: return localized(language,"SMS Power! translation","Tradução SMS Power!");
    case StartAction::randomizer: return localized(language,"Randomizer","Aleatorizador");
    case StartAction::language: return localized(language,"Language","Idioma");
    case StartAction::open_saves: return localized(language,"Open saves folder","Abrir pasta de saves");
    case StartAction::quit: return localized(language,"Quit","Sair");
    case StartAction::none: break;
    }
    return "";
}
std::string StartScreen::footer() { return std::string("PSModern ")+PSMODERN_VERSION; }
RomList prepare_launcher(LauncherPlatform& platform,RomList* unreadable_out) {
    auto [list,warning]=platform.load_list();
    if (warning) platform.show_notice(UiText::rom_missing_or_changed,*warning);
    std::string forgotten,unreadable_text;
    RomList unreadable;
    for (const auto version:{RomVersion::us_rev_a,RomVersion::brazilian}) {
        const auto path=list.get(version);
        if (!path) continue;
        std::string reason;
        try { if (playable_version(platform.identify(*path))!=version) reason="it is now a different cartridge."; }
        catch (const RomUnreadable& e) {
            unreadable_text+="\n\n"+utf8(*path)+"\n"+e.what();
            unreadable.set(version,*path);list.clear(version);
            continue;
        }
        catch (const std::exception& e) { reason=e.what(); }
        if (!reason.empty()) { forgotten+="\n\n"+utf8(*path)+"\n"+reason; list.clear(version); }
    }
    std::string message;
    if (!forgotten.empty()) message="PSModern forgot these ROMs because they are missing or have changed:"+forgotten;
    if (!unreadable_text.empty())
        message+=(message.empty() ? "" : "\n\n")+std::string("These ROMs could not be read now; still remembered:")+unreadable_text;
    if (!message.empty()) platform.show_notice(forgotten.empty() ? UiText::rom_unreadable : UiText::rom_missing_or_changed,message);
    if (!forgotten.empty()) remember(platform,list,unreadable);
    if (unreadable_out) *unreadable_out=unreadable;
    return list;
}
std::optional<CartridgeKind> choose_rom(LauncherPlatform& platform,RomList& list,const RomList& unreadable) {
    for (;;) {
        std::optional<std::filesystem::path> path;
        ImportedRom imported;
        try {
            path=platform.pick_rom();
            if (!path) return {};
            imported=platform.import_picked(*path);
        } catch (const std::exception& e) {
            if (platform.ask_retry((path ? utf8(path->filename()) : "Document")+" cannot be used: "+e.what()+
                "\n\nChoose your uncompressed .sms dump of the US Rev-A or Brazilian Tec Toy cartridge to play,"
                " or the Japanese cartridge for Japanese text and FM sound.")) continue;
            return {};
        }
        if (const auto version=playable_version(imported.kind)) {
            list.set(*version,imported.path);
            remember(platform,list,unreadable);
            return imported.kind;
        }
        try { platform.save_sound_rom(imported.path); }
        catch (const std::exception& e) { platform.show_notice(UiText::cannot_remember_roms,std::string("PSModern cannot remember the sound ROM: ")+e.what()); }
        if (!list.empty()) return imported.kind;
        platform.show_notice(UiText::sound_rom_needs_game,"Choose US Rev-A to play in Japanese, or a Brazilian ROM to play in Portuguese.");
    }
}
const std::filesystem::path& primary_rom(const RomList& list) {
    if (list.empty()) throw std::logic_error("The start screen needs a remembered ROM.");
    return list.us ? *list.us : *list.br;
}
}
