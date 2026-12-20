// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/language.h"
#include "app/language_mapping.h"
#include "app/session_roms.h"
#include "app/interface_mode.h"
#include "app/retro_play_text.h"
#include "app/retro_font.h"
#include "app/save_store.h"
#include "app/language_screen.h"
#include "app/localization.h"
#include "app/bindings.h"
#include "app/start_screen.h"
#include "app/controls_screen.h"
#include "app/automap_screen.h"
#include "app/launcher_language.h"
#include "app/translation_credits.h"
#include "temporary_cleanup.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace psmodern;
using namespace psmodern::app;
namespace {
void check(bool value,const char* reason) { if(!value)throw std::runtime_error(reason); }
void check(bool value,const std::string& reason) { check(value,reason.c_str()); }
template<class F> void refuses(F function) {
    bool refused=false;try { function(); } catch(const std::exception&) { refused=true; }
    check(refused,"invalid language input was accepted");
}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/std::filesystem::path(
        u8"psmodern-language-\u00e7\u00e3o-\u6e2c-"+std::u8string(reinterpret_cast<const char8_t*>(
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()).c_str())));
    Temporary() { check(std::filesystem::create_directory(path),"create temporary folder"); }
    ~Temporary() { test::remove_temporary_folder(path); }
};
std::string read(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
void write(const std::filesystem::path& path,std::string_view value) {
    std::ofstream file(path,std::ios::binary);file<<value;check(bool(file),"write fixture");
}
void storage() {
    using P=LanguagePreference;
    // Every choice, byte for byte: versions 1 and 2 exactly as milestones 9
    // and 21 wrote them, version 3 for milestone 23 and version 4 for Japanese.
    const std::pair<P,std::string_view> files[]{
        {P::native,"psmodern-language 1\nnative\n"},{P::english,"psmodern-language 1\nen\n"},
        {P::portuguese,"psmodern-language 1\npt-br\n"},{P::sms_english,"psmodern-language 2\nsms-en\n"},
        {P::sms_literal,"psmodern-language 2\nsms-literal\n"},{P::sms_french,"psmodern-language 3\nsms-fr\n"},
        {P::sms_french_extended,"psmodern-language 3\nsms-fr-extended\n"},{P::sms_portuguese,"psmodern-language 3\nsms-pt-br\n"},
        {P::sms_spanish,"psmodern-language 3\nsms-es\n"},{P::sms_catalan,"psmodern-language 3\nsms-ca\n"},
        {P::sms_german,"psmodern-language 3\nsms-de\n"},{P::japanese,"psmodern-language 4\nja\n"}};
    static_assert(std::size(files)==language_choice_count);
    for(const auto& [preference,expected]:files) {
        const auto text=format_language(preference);
        check(text==expected,"language file bytes per version");
        check(parse_language(text)==preference,"language format round trip");
        for(std::size_t length=0;length<text.size();++length)refuses([&] {parse_language(text.substr(0,length));});
    }
    check(parse_language("psmodern-language 1\r\npt-br\r\n")==P::portuguese,"CRLF read");
    check(parse_language("psmodern-language 3\r\nsms-de\r\n")==P::sms_german,"CRLF read of version 3");
    // A token is accepted only under the version that writes it.
    for(const auto bad:{"psmodern-language 2\nen\n","psmodern-language 1\nEN\n","psmodern-language 1\npt\n",
        "psmodern-language 1\nen\n\n","psmodern-language 1\nen \n","psmodern-language 1\nen\npt-br\n",
        "psmodern-language 3\nsms-en\n","psmodern-language 3\nsms-literal\n","psmodern-language 3\nnative\n",
        "psmodern-language 2\nsms-fr\n","psmodern-language 1\nsms-de\n","psmodern-language 3\nsms-FR\n",
        "psmodern-language 3\nfr\n","psmodern-language 3\nsms-pt\n","psmodern-language 4\nsms-fr\n",
        "psmodern-language 0\nnative\n","psmodern-language 03\nsms-fr\n"})
        refuses([&] {parse_language(bad);});
    refuses([&] {parse_language(std::string(language_file_limit+1,'x'));});
    refuses([&] {format_language(static_cast<P>(99));});
    Temporary folder;
    check(load_language(folder.path).preference==P::native && !load_language(folder.path).warning,"missing preference native");
    check(std::filesystem::is_empty(folder.path),"reading default writes nothing");
    int syncs=0;
    LanguageFile uncertain(folder.path,[](const auto& dir,P preference){
        save_language(dir,preference);
        throw PublishedWithoutSync("Injected post-rename flush failure");
    },[&](const auto&) {if (++syncs==1) throw std::runtime_error("Injected retry failure");});
    check(uncertain.save(P::sms_literal).has_value() && load_language(folder.path).preference==P::sms_literal,
          "Post-rename failure must retain the visible SMS choice");
    check(uncertain.retry().has_value() && !uncertain.retry() && !uncertain.retry() && syncs==2,
          "Retry directory sync until successful");
    save_language(folder.path,P::portuguese);
    check(load_language(folder.path).preference==P::portuguese && !load_language(folder.path).warning,"global Portuguese persists");
    save_language(folder.path,P::english);
    check(load_language(folder.path).preference==P::english,"atomic replacement persists");
    check(std::distance(std::filesystem::directory_iterator(folder.path),{})==1,"only language.txt created");
    // A version this release does not know (a later one) keeps today's
    // behaviour: native, a warning, and the file untouched until Save.
    const std::string later="psmodern-language 5\nsms-la\n";
    write(folder.path/language_file_name,later);
    auto unknown=load_language(folder.path);
    check(unknown.preference==P::native && unknown.warning && read(folder.path/language_file_name)==later,"unknown version warned and preserved");
    save_language(folder.path,P::sms_catalan);
    check(load_language(folder.path).preference==P::sms_catalan && read(folder.path/language_file_name)=="psmodern-language 3\nsms-ca\n",
          "version 3 Save replaces an unknown version");
    const std::string broken="not a language preference\n";
    write(folder.path/language_file_name,broken);
    auto loaded=load_language(folder.path);
    check(loaded.preference==P::native && loaded.warning && read(folder.path/language_file_name)==broken,"bad preference warned and preserved");
    save_language(folder.path,P::native);
    check(!load_language(folder.path).warning,"explicit Save repairs file");
    write(folder.path/language_file_name,std::string(language_file_limit+1,'x'));
    check(load_language(folder.path).warning.has_value(),"oversize file bounded");
    const auto nested=folder.path/"nested";
    save_language(nested,P::portuguese);check(load_language(nested).preference==P::portuguese,"Save creates folder");
    Temporary directory;
    std::filesystem::create_directory(directory.path/language_file_name);
    check(load_language(directory.path).warning.has_value(),"directory warning");
    refuses([&] {save_language(directory.path,P::english);});
    check(std::filesystem::is_directory(directory.path/language_file_name),"directory never replaced");
    write(directory.path/"blocked","keep");
    refuses([&] {save_language(directory.path/"blocked",P::english);});
    check(read(directory.path/"blocked")=="keep","failed Save preserves blocking file");
    check(resolve_language(P::native,RomVersion::us_rev_a)==Language::english && resolve_language(P::native,RomVersion::brazilian)==Language::portuguese,"native follows fixed profile");
    check(resolve_language(P::portuguese,RomVersion::us_rev_a)==Language::portuguese && resolve_language(P::english,RomVersion::brazilian)==Language::english,"global preference crosses profiles");
}
struct Rig {
    LanguageScreen screen;
    double now=0;
    Rig(LanguagePreference preference=LanguagePreference::native,bool us=true,bool br=true,ScriptSet scripts={},
        Language language=Language::english,bool japanese=false) {screen.open(preference,us,br,language,scripts,true,japanese);step({});}
    LanguageAction step(MenuInput input,double elapsed=.02) {now+=elapsed;return screen.update(input,now);}
    LanguageAction tap(MenuInput input) {step({});auto result=step(input);step({});return result;}
    void down() {tap({.down=true});}
    void up() {tap({.up=true});}
};
void navigation() {
    using P=LanguagePreference;using A=LanguageAction;
    LanguageScreen opening;opening.open(P::native,true,true);
    check(opening.update({.accept=true},0)==A::none && opening.update({.down=true},1)==A::none && opening.selected()==0,"opening buttons consumed");
    opening.update({},2);opening.update({.down=true},3);
    check(opening.selected()==1,"focused release arms");
    opening.update({.down=true},3.1);check(opening.selected()==1,"first repeat delay");
    opening.update({.down=true},3.36);check(opening.selected()==2,"held direction repeats");
    opening.update({.down=true,.focused=false},4);opening.update({.down=true},5);
    check(opening.selected()==2,"focus return does not move held direction");
    opening.update({},6);opening.update({.down=true},7);check(opening.choice(opening.selected())==P::japanese,"focus rearmed");
    Rig rig;
    rig.down();rig.down();
    check(rig.screen.draft()==P::portuguese && rig.tap({.accept=true})==A::none &&
          rig.screen.selected()==rig.screen.save_row(),"preview reaches Apply without saving");
    check(rig.tap({.accept=true})==A::save && rig.screen.visible(),"Apply hands the draft to its owner");
    rig.screen.failed();
    check(rig.screen.visible() && rig.screen.draft()==P::portuguese && rig.tap({.accept=true})==A::save,"failed Apply keeps the choice for retry");
    rig.screen.saved();check(!rig.screen.visible(),"successful Apply closes");
    Rig cancel;cancel.down();check(cancel.tap({.cancel=true})==A::close,"Back discards a preview");
    Rig toggle;check(toggle.tap({.toggle=true})==A::close,"Options shortcut cancels");
    Rig missing(P::portuguese,true,false);
    missing.down();missing.down();
    check(!missing.screen.available(P::portuguese) && missing.tap({.accept=true})==A::none &&
          missing.screen.selected()==2,"unavailable ROM cannot focus Apply from its choice");
    missing.up();missing.tap({.accept=true});
    check(missing.tap({.accept=true})==A::save && missing.screen.draft()==P::english,"explicit available selection accepted");
    Rig none(P::native,false,false);none.up();
    check(none.tap({.accept=true})==A::none && none.tap({.cancel=true})==A::close,"no image cannot Save or trap Back");
    Rig japan(P::japanese,true,false,{},Language::english,true);
    check(japan.screen.available(P::japanese) && !japan.screen.sms_source() && japan.screen.draft()==P::japanese,
          "Japanese is an available cartridge choice with both dumps");
    Rig select_japan(P::native,true,false,{},Language::english,true);
    select_japan.up();
    select_japan.up();
    check(select_japan.screen.draft()==P::japanese,"selecting the last cartridge choice previews Japanese");
    select_japan.tap({.accept=true});
    check(select_japan.tap({.accept=true})==A::save,"Japanese can be applied");
    Rig no_us(P::japanese,false,true,{},Language::portuguese,true);
    check(!no_us.screen.available(P::japanese) && no_us.screen.missing_choice()==P::japanese,
          "the Japanese dump alone doesn't enable Japanese");
}
// The one mapping (milestone 23, decision 7), checked against a table typed
// here independently of language_mapping.h, for every choice and every
// question its consumers ask.
void mapping() {
    using P=LanguagePreference;using L=Language;using G=PlayLanguage;
    // `next`: the status window's next-level label a script shows in play
    // (one per in-play language, all different).
    struct Row { P choice; std::optional<ScriptId> script; std::optional<G> play; std::optional<L> screens; std::string_view options,next; };
    const Row rows[]{
        {P::native,{},{},{},"AUTO",""},{P::english,{},{},{},"ENGLISH",""},{P::portuguese,{},{},{},"PORTUGUES",""},
        {P::sms_english,ScriptId::en,G::english,L::english,"SMS EN","NEXT"},
        {P::sms_literal,ScriptId::literal,G::english,L::english,"SMS LIT","NEXT"},
        {P::sms_french,ScriptId::fr,G::french,L::english,"SMS FR","SUIV."},
        {P::sms_french_extended,ScriptId::fr_extended,G::french,L::english,"SMS FR EX","SUIV."},
        {P::sms_portuguese,ScriptId::pt_br,G::portuguese,L::portuguese,"SMS PT","PRÓX."},
        {P::sms_spanish,ScriptId::es,G::spanish,L::english,"SMS ES","SIG."},
        {P::sms_catalan,ScriptId::ca,G::catalan,L::english,"SMS CA","SEG."},
        {P::sms_german,ScriptId::de,G::german,L::english,"SMS DE","Nächste"},
        {P::japanese,{},G::japanese,L::english,"JAPANESE","ツギ"}};
    static_assert(std::size(rows)==language_choice_count);
    // A pack holding both English scripts (the milestone 21 file) and one
    // holding all eight; the tests need no imported text.
    const auto pair=std::make_shared<TranslationPack>();
    auto full=std::make_shared<TranslationPack>();
    for(auto& added:full->added)added.emplace();
    check(installed_scripts({pair,{}})==ScriptSet::english_pair() && installed_scripts({full,{}})==ScriptSet::all() &&
          installed_scripts({}).empty(),"availability is asked per script");
    for(unsigned i=0;i<std::size(rows);++i) {
        const auto& row=rows[i];
        check(unsigned(row.choice)==i && language_choice(row.choice).preference==row.choice,"table order follows the enumeration");
        check(choice_script(row.choice)==row.script,"choice plays its script");
        if(row.script)check(script_choice(*row.script)==row.choice,"script names its choice");
        for(const auto cartridge:{L::english,L::portuguese}) {
            check(play_language(row.choice,cartridge)==(row.play ? *row.play : play_language(cartridge)),"in-play language");
            check(screen_language(row.choice,cartridge)==(row.screens ? *row.screens : cartridge),"configuration language");
            for(const bool recording:{false,true})for(const auto preference:{InterfaceMode::original,InterfaceMode::enhanced})
                check(resolve_interface(preference,row.script,recording,row.choice==P::japanese)==(recording ? InterfaceMode::original :
                      row.play ? InterfaceMode::enhanced : preference),"replacement text forces Enhanced except while recording");
        }
        if(row.play)check(retro::play_text(retro::PlayText::next,play_language(row.choice,L::english))==row.next &&
                            retro::play_text(retro::PlayText::next,play_language(row.choice,L::portuguese))==row.next,
                            "a script shows its own language's in-play text, whatever the cartridge");
        else check(retro::play_text(retro::PlayText::next,play_language(row.choice,L::english))=="NEXT" &&
                   retro::play_text(retro::PlayText::next,play_language(row.choice,L::portuguese))=="PRÓX.",
                   "a cartridge choice shows the cartridge's in-play text");
        if(row.script)check(language_choice(row.choice).options_label==row.options,"short language label mapping");
        check(language_label(row.choice,L::english).size()<=22 && language_label(row.choice,L::portuguese).size()<=22,
              "Language screen label leaves the saved-choice mark free");
        // SessionRoms answers start-up, launcher, Options and touch-label
        // questions; every pack situation, both cartridges, recording.
        for(const auto& pack:{std::shared_ptr<TranslationPack>{},pair,full})
        for(const auto active:{L::english,L::portuguese})
        for(const bool restricted:{false,true}) {
            SessionRoms session;
            session.source_version=active==L::english ? RomVersion::us_rev_a : RomVersion::brazilian;
            session.active=active;session.preference=row.choice;session.pack=pack;session.restricted=restricted;
            const bool installed=row.script && pack && !restricted && (pack==full || *row.script==ScriptId::en || *row.script==ScriptId::literal);
            check(session.script_active()==installed,"a script runs only while installed");
            if(row.script)check(session.available(row.choice)==installed,"availability of a script choice");
            check(session.host_language()==(installed ? *row.screens : active),"host language falls back to the cartridge");
            check(session.play_language()==(installed ? *row.play : play_language(active)),"in-play language falls back to the cartridge");
        }
    }
    check(OfferedChoices(ScriptSet{}).count==4 && OfferedChoices(ScriptSet::english_pair()).count==6 &&
          OfferedChoices(ScriptSet::all()).count==12,"four cartridge choices plus the eight possible scripts");
    refuses([&] {(void)language_choice(static_cast<P>(language_choice_count));});
}
void lists() {
    using P=LanguagePreference;using A=LanguageAction;
    for(const auto scripts:{ScriptSet{},ScriptSet::english_pair(),ScriptSet::all()}) {
        Rig rig(P::native,true,true,scripts);
        check(rig.screen.choice_count()==cartridge_language_count && !rig.screen.sms_source(),"cartridge choices are independent of installed scripts");
        rig.tap({.right=true});
        const OfferedChoices offered(scripts);
        const unsigned count=offered.count-cartridge_language_count;
        check(rig.screen.sms_source() && rig.screen.choice_count()==count,"the SMS source contains the installed variants");
        if(!count)check(rig.tap({.accept=true})==A::translations,"launcher opens the installer from an empty SMS source");
        for(unsigned i=0;i<count;++i) {
            check(rig.screen.choice(i)==offered.values[i+cartridge_language_count] &&
                rig.screen.draft()==rig.screen.choice(i),"the cursor previews each script in order");
            check(rig.screen.first_visible()<=i && i<rig.screen.first_visible()+LanguageScreen::visible_rows,"visible focus follows the scripts");
            rig.down();
        }
        if(count) {
            check(rig.screen.selected()==rig.screen.save_row() && rig.tap({.accept=true})==A::save,"Apply confirms the preview");
            rig.down();check(rig.tap({.accept=true})==A::translations,"installed pack can be managed from the launcher");
        }
        rig.tap({.left=true});
        check(!rig.screen.sms_source() && rig.screen.draft()==P::native,"switching sources does not change the applied choice");
    }
    LanguageScreen game;game.open(P::native,true,true,Language::english,{},false);
    game.update({},0);game.update({.right=true},1);game.update({},2);
    check(game.update({.accept=true},3)==A::none,"the installer is not an in-game action");
}
using Frame=std::vector<std::uint32_t>;
void preview(const std::filesystem::path& output,std::string_view name,Language language,const Frame& pixels) {
    if(output.empty())return;
    std::filesystem::create_directories(output);
    const auto suffix=language==Language::english ? "-en.ppm" : "-pt.ppm";
    std::ofstream file(output/(std::string(name)+suffix),std::ios::binary);
    file<<"P6\n256 192\n255\n";for(auto pixel:pixels)for(int shift:{16,8,0})file.put(char(pixel>>shift));
    check(bool(file),"write localized screen preview");
}
bool shows(const Frame& pixels,const RomFont& font,int x,int y,std::string_view text,std::uint32_t color=0xffffffff) {
    check(x>=8 && x+int(text.size())*8<=248 && y>=8 && y+8<=184,"localized label fits inside border");
    Frame expected(256*192,0);font.text(expected,x,y,text,color);
    bool drawn=false;
    for(std::size_t i=0;i<expected.size();++i)if(expected[i]) {drawn=true;if(pixels[i]!=expected[i])return false;}
    return drawn;
}
// The Language screen (mockup A) and the Options values window (mockup P1)
// in the three pack situations, at their first, middle and last rows.
void list_frames(Language language,const std::filesystem::path& output) {
    using P=LanguagePreference;
    for(const auto scripts:{ScriptSet{},ScriptSet::english_pair(),ScriptSet::all()}) {
        Rig rig(P::native,true,true,scripts,language);
        const auto name=scripts.empty() ? "language-none" : scripts==ScriptSet::english_pair() ? "language-old" : "language-new";
        Frame pixels(256*192,0xff123456);
        rig.screen.render(pixels,language);
        preview(output,std::string(name)+"-cartridge",language,pixels);
        rig.tap({.right=true});
        for(unsigned i=0;i<std::max(1u,rig.screen.choice_count());++i) {
            pixels.assign(256*192,0xff123456);
            rig.screen.render(pixels,language);
            for(int y=0;y<192;++y)for(int x=0;x<256;++x)
                if(x<8 || x>=248 || y<5 || y>=187)check(pixels[y*256+x]==0xff123456,"Language preserves the game outside its frame");
            preview(output,std::string(name)+"-sms-"+std::to_string(i),language,pixels);
            rig.down();
        }
    }
}
void localized_screens(const RomFont& font,Language language,const std::filesystem::path& output) {
    RomList list;list.us="C:/us.sms";list.br="C:/br.sms";
    auto shows_label=[](const Frame& pixels,int x,int y,std::string_view label,std::uint32_t ink,
                        retro::Align alignment=retro::Align::left) {
        Frame expected(256*192);
        retro::text(expected,x,y,label,ink,alignment);
        bool drawn=false;
        for(std::size_t i=0;i<expected.size();++i)if(expected[i]) {drawn=true;if(pixels[i]!=expected[i])return false;}
        return drawn;
    };
    Frame setup(256*192);
    StartScreen({}).render(setup,language);
    check(shows_label(setup,25,121,language==Language::english ? "Choose ROM file" : "Escolher arquivo de ROM",
                      settings_style::gold),"setup draws its localized primary action without a cartridge font");
    preview(output,"setup",language,setup);
    Frame installer(256*192);
    render_translation_screen(installer,language,ScriptId::en,0,
                              translation_status(language,{},TranslationError::none,false,false));
    preview(output,"installer",language,installer);

    StartScreen start(list,StartAction::play,true,true);start.update({},0);
    check(start.entries().size()==7,"desktop launcher has seven entries with the translation installer");
    for(const auto& choice:language_choices) {
        const auto preference=choice.preference;
        Frame pixels(256*192);start.render(pixels,language,preference);
        const auto name=language_label(preference,language);
        check(231-retro::text_width(name)>25+retro::text_width(StartScreen::label(StartAction::language,language)),
              "language label and preference fit beside one another");
        check(shows_label(pixels,231,89,name,settings_style::muted,retro::Align::right),
              "all global preference labels are drawn");
    }
    for(unsigned row=0;row<start.entries().size();++row) {
        Frame pixels(256*192);start.render(pixels,language,LanguagePreference::portuguese);
        const int y=35+18*int(row);
        check(shows_label(pixels,25,y,StartScreen::label(start.entries()[row],language),settings_style::gold),
              "launcher highlights the selected localized action");
        check(pixels[y*256+18]==settings_style::gold,"launcher cursor matches selected row");
        if(row==0)preview(output,"start",language,pixels);
        start.update({.down=true},2*row+1);start.update({},2*row+2);
    }
    OptionsMenu menu;menu.open({.rates={25,400},.automap=true,.widescreen=WidescreenMode::fill},false,LanguagePreference::native);
    Frame options(256*192,0xff123456);menu.render(options,language);
    preview(output,"options",language,options);
    ControlsScreen controls;controls.open(Bindings::defaults());controls.update({},0);
    for(unsigned row=0;row<controls_layout::rows;++row) {
        Frame pixels(256*192);controls.render(pixels,font,language);
        const auto title=ui_text(UiText::controls,language);
        check(shows(pixels,font,(256-int(title.size())*8)/2,8,title),"Controls title localized");
        check(shows(pixels,font,112,24,ui_text(UiText::keyboard,language)),"Controls keyboard header localized");
        check(shows(pixels,font,language==Language::portuguese ? 184 : 192,24,ui_text(UiText::gamepad,language)),"Controls gamepad header stays inside border");
        if(row==0)preview(output,"controls",language,pixels);
        if(row==controls_layout::save_row)preview(output,"controls-save",language,pixels);
        controls.update({},2*row+.2);InputSnapshot down;down.keys[81]=true;controls.update(down,2*row+1);
    }
    controls.open(Bindings::defaults());controls.update({},0);
    InputSnapshot accept;accept.keys[40]=true;controls.update(accept,.1);
    const auto capture=std::string(ui_text(UiText::press_key_for,language))+std::string(ui_action_label(Action::up,language));
    check(controls.localized_status(language)==capture,"capture status resolves language dynamically");
    Frame capture_pixels(256*192);controls.render(capture_pixels,font,language);
    check(shows(capture_pixels,font,controls_layout::status_x,controls_layout::status_y,capture),"localized capture status is fully rendered");
    preview(output,"controls-capture",language,capture_pixels);
    controls.failed();check(controls.localized_status(language)==ui_text(UiText::save_failed,language),"failure status resolves language dynamically");
    game::MapView view{};view.floor_level=-12;view.party_ahead=-16;
    Frame map(256*192);render_automap(map,font,view,language);
    const bool pt=language==Language::portuguese;
    check(shows_label(map,25,15,pt?"Mapa da masmorra":"Dungeon map",0xff50e4f6),"localized map title");
    check(shows_label(map,237,15,pt?"Andar B12":"Floor B12",0xffc1e6fc,retro::Align::right),"floor fits");
    const char* en[]{"You","Chest","Empty","Up","Down","Exit","Door","Locked","Magic","Pit"};
    const char* br[]{"Você","Baú","Baú vazio","Subir","Descer","Saída","Porta","Trancada","Mágica","Buraco"};
    for(int i=0;i<10;++i)check(shows_label(map,179,34+i*13+(i>=3?3:0)+(i>=6?3:0),pt?br[i]:en[i],
        i==0?0xffffd54a:i==3?0xff52e5fa:i==4?0xffff8cb5:0xffc1e6fc),"localized map key");
    preview(output,"map",language,map);
}
void rom(const std::filesystem::path& path,const std::filesystem::path& output) {
    std::ifstream file(path,std::ios::binary);
    Memory::Rom bytes{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
    RomFont font(bytes);
    for(const auto language:{Language::english,Language::portuguese}) {
        for(unsigned i=0;i<unsigned(UiText::choose_again);++i)
            for(const char c:ui_text(UiText(i),language))check(font.supports(c),"catalog label requires unsupported ROM glyph");
        for(unsigned i=0;i<unsigned(Action::count);++i) {
            const auto label=ui_action_label(Action(i),language);
            check(label.size()<=11,"action fits Controls column");
            for(const char c:label)check(font.supports(c),"action uses ROM glyph");
            for(const auto prefix:{UiText::press_key_for,UiText::press_button_for,UiText::swapped_with,UiText::key_used_by,UiText::button_used_by})
                check(ui_text(prefix,language).size()+label.size()<=28,"localized Controls status fits");
        }
        for(const auto entry:key_table)check(ui_key_label(entry.key,language).size()<=9,"key label fits Controls column");
        for(unsigned i=0;i<unsigned(PadInput::count);++i)check(ui_pad_label(PadInput(i),language).size()<=7,"localized pad label fits Controls column");
        localized_screens(font,language,output);
        list_frames(language,output);
    }
}
}
// Pack stand-ins: the milestone 21 file (both English scripts) and the
// eight-script file; no imported text is needed.
std::shared_ptr<const TranslationPack> english_pack() { return std::make_shared<TranslationPack>(); }
std::shared_ptr<const TranslationPack> full_pack() {
    auto pack=std::make_shared<TranslationPack>();
    for(auto& added:pack->added)added.emplace();
    return pack;
}
// Launcher Save asks the installation Play will read (milestone 23 review):
// the new pack removed between opening the list and Save, with the old pack
// surviving or with nothing left.
void launcher_save() {
    using P=LanguagePreference;using R=LauncherLanguage::SaveResult;
    for(const bool old_survives:{false,true}) {
        Temporary folder;
        const std::string before="psmodern-language 2\r\nsms-literal\r\n";
        write(folder.path/language_file_name,before);
        // On disk when the list opened; on disk at Save (nothing at all is
        // the real empty folder).
        InstalledTranslation later=old_survives ? InstalledTranslation{english_pack(),{}} : load_translation(folder.path);
        LauncherLanguage state(load_language(folder.path).preference,{full_pack(),{}},RomVersion::us_rev_a,[&] {return later;});
        RomList list;list.us="us.sms";state.roms(list);
        check(state.preference()==P::sms_literal && state.scripts()==ScriptSet::all() && state.language()==Language::english,
              "launcher opens with the new pack");
        LanguageScreen screen;screen.open(state.draft(),true,false,state.language(),state.scripts());
        check(screen.choice_count()==8 && screen.available(P::sms_german),"German offered while the new pack was installed");
        LanguageFile file(folder.path);
        check(state.save(P::sms_german,file).result==R::unavailable,"Save accepted a script Play cannot find");
        check(read(folder.path/language_file_name)==before && load_language(folder.path).preference==P::sms_literal,
              "a refused Save keeps the previous preference bytes");
        check(state.preference()==P::sms_literal && state.scripts()==(old_survives ? ScriptSet::english_pair() : ScriptSet{}) &&
              state.draft()==(old_survives ? P::sms_literal : P::native) && state.language()==Language::english,
              "a refused Save refreshes the installation");
        screen.missing(P::sms_german,state.draft(),state.scripts());
        check(screen.visible() && screen.choice_count()==(old_survives ? 2u : cartridge_language_count) && !screen.available(P::sms_german) &&
              screen.draft()==state.draft() && screen.missing_choice()==P::sms_german,
              "the list offers what is installed and names the missing script");
        // With the script back, the same Save writes it.
        later={full_pack(),{}};
        check(state.save(P::sms_german,file).result==R::saved && read(folder.path/language_file_name)==format_language(P::sms_german) &&
              state.preference()==P::sms_german,"Save of an installed script");
    }
}
// A Save whose write fails after the installation was read again (review D,
// finding 4): US cartridge, sms-pt-br saved with the new pack, the new pack
// removed before Save, AUTO chosen and the writer throwing. The file keeps
// its bytes and the choice; the language, the credits and the offered list
// follow the reduced installation; the screen stays open with SAVE FAILED.
void launcher_save_failure() {
    using P=LanguagePreference;
    for(const bool old_survives:{false,true}) {
        Temporary folder;
        const std::string before="psmodern-language 3\r\nsms-pt-br\r\n";
        write(folder.path/language_file_name,before);
        const InstalledTranslation later=old_survives ? InstalledTranslation{english_pack(),{}} : InstalledTranslation{};
        LauncherLanguage state(load_language(folder.path).preference,{full_pack(),{}},RomVersion::us_rev_a,[&] {return later;});
        RomList list;list.us="us.sms";state.roms(list);
        check(state.preference()==P::sms_portuguese && state.language()==Language::portuguese &&
              state.credits_script()==ScriptId::pt_br,"launcher opens in Portuguese with the new pack");
        Rig rig(state.draft(),true,false,state.scripts(),state.language());
        auto& screen=rig.screen;
        check(screen.choice_count()==8 && screen.available(P::sms_portuguese) && screen.draft()==P::sms_portuguese,
              "Portuguese script offered before Save");
        // Choose AUTO, then Save with a writer that throws.
        rig.tap({.left=true});
        rig.tap({.accept=true});
        check(screen.draft()==P::native,"AUTO chosen");
        unsigned writes=0;
        LanguageFile file(folder.path,[&](const std::filesystem::path&,P) {++writes;throw std::runtime_error("disk full");});
        const auto report=save_from_screen(state,screen,file);
        check(writes==1 && report.error==std::string("disk full") && !report.missing && !report.warning,
              "the write error reaches the caller");
        check(read(folder.path/language_file_name)==before && load_language(folder.path).preference==P::sms_portuguese,
              "a failed Save keeps the previous preference bytes");
        const auto reduced=old_survives ? ScriptSet::english_pair() : ScriptSet{};
        check(state.preference()==P::sms_portuguese && state.scripts()==reduced && state.language()==Language::english &&
              state.credits_script()==ScriptId::en && state.draft()==P::native,
              "a failed Save refreshes the language from the installation read again");
        check(screen.visible() && screen.save_failed() && screen.choice_count()==cartridge_language_count &&
              !screen.available(P::sms_portuguese) && screen.draft()==P::native && screen.selected()==screen.save_row() &&
              !screen.missing_choice(),"the open list offers what is installed and shows the failure");
        std::vector<std::uint32_t> frame(256*192),expected(256*192);
        render_translation_frame(frame,state,1,TranslationError::none);
        render_translation_screen(expected,Language::english,ScriptId::en,1,
                                  translation_status(Language::english,later,TranslationError::none,false,false));
        check(frame==expected,"the launcher frame follows the reduced installation");
    }
}
// The first frame after an import, with the translation screen still open:
// its credits, roles, actions and status follow the newly installed script
// in both directions of the review (US with Portuguese, BR with French).
void launcher_import() {
    using P=LanguagePreference;
    struct Case { RomVersion cartridge; P preference; Language before,after; ScriptId credits; };
    for(const auto& c:{Case{RomVersion::us_rev_a,P::sms_portuguese,Language::english,Language::portuguese,ScriptId::pt_br},
                       Case{RomVersion::brazilian,P::sms_french,Language::portuguese,Language::english,ScriptId::fr}}) {
        LauncherLanguage state(c.preference,{english_pack(),{}},c.cartridge,{});
        RomList list;list.set(c.cartridge,"rom.sms");state.roms(list);
        check(state.language()==c.before && state.credits_script()==ScriptId::en,"old pack only: cartridge language and English credits");
        std::vector<std::uint32_t> frame(256*192),expected(256*192),stale(256*192);
        state.published({full_pack(),{}});
        render_translation_frame(frame,state,1,TranslationError::none);
        render_translation_screen(expected,c.after,c.credits,1,scripts_available(c.after,8));
        render_translation_screen(stale,c.before,c.credits,1,scripts_available(c.before,8));
        check(state.language()==c.after && frame==expected && frame!=stale,"first frame after an import");
    }
}
// The notice start-up presents for a saved script it cannot play.
void startup_notices() {
    const std::string_view en="The selected SMS Power! script is unavailable. Using cartridge language. Import the ZIP again.";
    const std::string_view pt="A variante SMS Power! escolhida esta indisponivel. Usando o idioma do cartucho. Importe o ZIP novamente.";
    struct Case { const char* name; InstalledTranslation installed; };
    const Case cases[]{{"old only",{english_pack(),{}}},{"damaged new with valid old",{english_pack(),"damaged new pack"}},
                       {"no pack",{}}};
    for(const auto& [name,installed]:cases)for(const auto cartridge:{RomVersion::us_rev_a,RomVersion::brazilian}) {
        SessionRoms session;
        session.source_version=cartridge;session.active=native_language(cartridge);session.preference=LanguagePreference::sms_german;
        settle_language(session,installed);
        const auto notice=startup_notice(session);
        check(session.language_unavailable && notice==UiText::translation_missing &&
              session.warnings.size()==(installed.warning ? 1u : 0u),std::string("notice for ")+name);
        check(ui_text(*notice,Language::english)==en && ui_text(*notice,Language::portuguese)==pt,
              std::string("the notice names the selected script, not the pack: ")+name);
        SessionRoms english=session;english.preference=LanguagePreference::sms_literal;english.warnings.clear();
        english.language_unavailable=false;settle_language(english,installed);
        check(startup_notice(english).has_value()==!installed.pack,std::string("an installed English script plays: ")+name);
    }
}
// An unavailable saved script on disk, without ROM or ZIP: start-up, the
// launcher's list and a refused Save never rewrite language.txt; the file is
// CRLF, so even a rewrite of the same choice would be seen.
void unavailable_preference_files() {
    using P=LanguagePreference;
    {
        Temporary folder;
        const std::string saved="psmodern-language 4\r\nja\r\n";
        write(folder.path/language_file_name,saved);
        LauncherLanguage state(P::japanese,{},RomVersion::us_rev_a,{});
        RomList list;list.us="us.sms";state.roms(list);
        LanguageFile file(folder.path);
        check(state.draft()==P::native && state.save(P::japanese,file).result==LauncherLanguage::SaveResult::unavailable,
              "the launcher cannot apply Japanese without both ROMs");
        check(read(folder.path/language_file_name)==saved,"missing Japanese text keeps the saved language bytes");
        state.japanese_available(true);
        check(state.draft()==P::japanese && state.language()==Language::english,
              "re-registering the ROM restores the saved Japanese choice");
    }
    const std::string crlf="psmodern-language 3\r\nsms-de\r\n";
    enum class Pack { none, damaged_new, old_only };
    for(const auto situation:{Pack::none,Pack::damaged_new,Pack::old_only}) {
        Temporary folder;
        write(folder.path/language_file_name,crlf);
        if(situation==Pack::damaged_new) {
            std::filesystem::create_directories(folder.path/"translations");
            write(folder.path/"translations"/std::string(translation_pack_filename()),"damaged");
        }
        const LauncherLanguage::Loader loader=situation==Pack::old_only ?
            LauncherLanguage::Loader([] {return InstalledTranslation{english_pack(),{}};}) :
            LauncherLanguage::Loader([&] {return load_translation(folder.path);});
        const auto installed=loader();
        check(installed.warning.has_value()==(situation==Pack::damaged_new),"pack fixture warning");
        const auto loaded=load_language(folder.path);
        check(loaded.preference==P::sms_german && !loaded.warning,"CRLF version 3 read");
        SessionRoms session;session.preference=loaded.preference;settle_language(session,installed);
        check(session.language_unavailable && !session.script_active() && session.host_language()==Language::english &&
              startup_notice(session)==UiText::translation_missing,"start-up falls back to the cartridge");
        LauncherLanguage state(loaded.preference,installed,RomVersion::us_rev_a,loader);
        RomList list;list.us="us.sms";state.roms(list);
        check(state.draft()==P::native && state.language()==Language::english,"launcher list opens on the cartridge choice");
        LanguageFile file(folder.path);
        check(state.save(P::sms_german,file).result==LauncherLanguage::SaveResult::unavailable,"unavailable Save refused");
        check(read(folder.path/language_file_name)==crlf && load_language(folder.path).preference==P::sms_german,
              "the unavailable preference keeps its bytes");
    }
}
int main(int argc,char** argv) {try {
    if(argc>1) {
        if(std::string_view(argv[1]).empty() || !std::filesystem::exists(argv[1]))return 77;
        rom(argv[1],argc>2 ? argv[2] : std::filesystem::path{});
    } else {storage();mapping();navigation();lists();launcher_save();launcher_save_failure();launcher_import();startup_notices();unavailable_preference_files();}
    std::cout<<"Language checks passed.\n";return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
