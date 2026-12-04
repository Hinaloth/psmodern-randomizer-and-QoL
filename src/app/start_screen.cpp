// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/start_screen.h"
#include "app/localization.h"
#include "PSModernVersion.h"
#include <algorithm>
#include <stdexcept>

namespace psmodern::app {
namespace {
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
StartScreen::StartScreen(const RomList& list,StartAction selected,bool show_open_saves,bool show_translation,bool show_randomizer) {
    if (!list.empty()) entries_.push_back(StartAction::play);
    if (!list.empty() && show_randomizer) entries_.push_back(StartAction::randomizer);
    entries_.insert(entries_.end(),{StartAction::choose,StartAction::controls,StartAction::language});
    if (show_translation) entries_.push_back(StartAction::translation);
    if (show_open_saves) entries_.push_back(StartAction::open_saves);
    entries_.push_back(StartAction::quit);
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
void StartScreen::render(std::span<std::uint32_t> pixels,const RomFont& font,Language language,LanguagePreference preference) const {
    if (pixels.size()!=256*192) throw std::invalid_argument("Expected a 256 by 192 picture.");
    std::fill(pixels.begin(),pixels.end(),0xff000000);
    // Entries every 16 lines between a blank tile row above and below, text
    // two tiles in from the left border as in the Options window. Eight
    // entries (RANDOMIZER and the translation both shown) start higher so the
    // list still ends above the version window.
    const int count=static_cast<int>(entries_.size()),step=16,width=224,height=step*count+24;
    const int x=(256-width)/2,y=std::min((192-height)/16*8,version_window.row*8-height);
    font.window(pixels,x,y,width,height,y+16+step*static_cast<int>(selected_));
    for (int i=0;i<count;++i) {
        const auto action=entries_[i];
        const std::string text=std::string(label(action,language))+
            (action==StartAction::language ? " "+std::string(language_label(preference,language)) : "");
        font.text(pixels,x+16,y+16+step*i,text,menu_style::white);
    }
    // The version in a window of its own at the bottom, as Options' explanation window (milestone 12).
    menu_style::window(pixels,font,version_window);
    const auto version=footer();
    menu_style::text(pixels,font,(menu_style::columns-static_cast<int>(version.size()))/2,version_window.row+1,version,menu_style::grey);
}
const char* StartScreen::label(StartAction action,Language language) {
    switch (action) {
    case StartAction::play: return ui_text(UiText::play,language).data();
    case StartAction::choose: return ui_text(UiText::choose_rom,language).data();
    case StartAction::controls: return ui_text(UiText::controls,language).data();
    case StartAction::translation: return language==Language::english ? "SMS POWER! TRANSLATION" : "TRADUCAO SMS POWER!";
    case StartAction::randomizer: return language==Language::english ? "RANDOMIZER" : "ALEATORIZADOR";
    case StartAction::language: return ui_text(UiText::language,language).data();
    case StartAction::open_saves: return ui_text(UiText::open_saves,language).data();
    case StartAction::quit: return ui_text(UiText::quit,language).data();
    case StartAction::none: break;
    }
    return "";
}
std::string StartScreen::footer() { return std::string("PSMODERN ")+PSMODERN_VERSION; }
std::optional<RomList> prepare_launcher(LauncherPlatform& platform,RomList* unreadable_out) {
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
    if (list.empty() && !choose_rom(platform,list,true,unreadable)) return {};
    if (unreadable_out) *unreadable_out=unreadable;
    return list;
}
std::optional<CartridgeKind> choose_rom(LauncherPlatform& platform,RomList& list,bool first_run,const RomList& unreadable) {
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
                " or the Japanese cartridge for FM sound.",first_run ? "Quit" : "Back")) continue;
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
        platform.show_notice(UiText::sound_rom_needs_game,"The Japanese ROM supplies FM sound. Choose a US Rev-A or Brazilian ROM to play.");
    }
}
const std::filesystem::path& primary_rom(const RomList& list) {
    if (list.empty()) throw std::logic_error("The start screen needs a remembered ROM.");
    return list.us ? *list.us : *list.br;
}
}
