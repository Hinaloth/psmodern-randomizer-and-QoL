// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/language.h"
#include "app/language_mapping.h"
#include "app/session_roms.h"
#include "app/interface_mode.h"
#include "app/retro_play_text.h"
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
#include <algorithm>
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
    // and 21 wrote them, version 3 only for the six milestone 23 scripts.
    const std::pair<P,std::string_view> files[]{
        {P::native,"psmodern-language 1\nnative\n"},{P::english,"psmodern-language 1\nen\n"},
        {P::portuguese,"psmodern-language 1\npt-br\n"},{P::sms_english,"psmodern-language 2\nsms-en\n"},
        {P::sms_literal,"psmodern-language 2\nsms-literal\n"},{P::sms_french,"psmodern-language 3\nsms-fr\n"},
        {P::sms_french_extended,"psmodern-language 3\nsms-fr-extended\n"},{P::sms_portuguese,"psmodern-language 3\nsms-pt-br\n"},
        {P::sms_spanish,"psmodern-language 3\nsms-es\n"},{P::sms_catalan,"psmodern-language 3\nsms-ca\n"},
        {P::sms_german,"psmodern-language 3\nsms-de\n"}};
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
    const std::string later="psmodern-language 4\nsms-la\n";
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
        Language language=Language::english) {screen.open(preference,us,br,language,scripts);step({});}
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
    opening.update({},6);opening.update({.down=true},7);check(opening.selected()==3,"focus rearmed");
    Rig rig;
    rig.down();rig.down();check(rig.screen.selected()==2,"Portuguese row");
    check(rig.tap({.accept=true})==A::none && rig.screen.draft()==P::portuguese && rig.screen.visible(),"language selection only changes draft");
    rig.down();check(rig.tap({.accept=true})==A::save && rig.screen.visible(),"Save handed to owner");
    rig.screen.failed();check(rig.screen.visible() && rig.screen.draft()==P::portuguese,"failed Save keeps draft for retry");
    check(rig.tap({.accept=true})==A::save,"Save retries");rig.screen.saved();check(!rig.screen.visible(),"successful Save closes");
    Rig cancel;cancel.up();check(cancel.screen.selected()==4 && cancel.tap({.accept=true})==A::close && !cancel.screen.visible(),"wrap to Cancel discards");
    Rig toggle;check(toggle.tap({.toggle=true})==A::close,"Options shortcut cancels");
    Rig blocked(P::english,false,true);
    check(!blocked.screen.available(P::english) && blocked.screen.available(P::portuguese),"availability uses verified images");
    blocked.down();blocked.tap({.accept=true});check(blocked.screen.draft()==P::portuguese,"available language replaces missing preference");
    Rig missing(P::portuguese,true,false);
    missing.tap({.accept=true});missing.down();check(missing.tap({.accept=true})==A::none && missing.screen.visible(),"unavailable retained preference cannot Save");
    missing.up();missing.up();missing.tap({.accept=true});check(missing.screen.draft()==P::english,"explicit available selection accepted");
    Rig none(P::native,false,false);none.down();none.down();none.down();check(none.tap({.accept=true})==A::none,"no image cannot Save");
    none.tap({.cancel=true});check(!none.screen.visible(),"unavailable languages never trap Cancel");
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
        {P::sms_german,ScriptId::de,G::german,L::english,"SMS DE","Nächste"}};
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
                check(resolve_interface(preference,row.script,recording)==(recording ? InterfaceMode::original :
                      row.script ? InterfaceMode::enhanced : preference),"a script forces Enhanced except while recording");
        }
        if(row.script)check(retro::play_text(retro::PlayText::next,play_language(row.choice,L::english))==row.next &&
                            retro::play_text(retro::PlayText::next,play_language(row.choice,L::portuguese))==row.next,
                            "a script shows its own language's in-play text, whatever the cartridge");
        else check(retro::play_text(retro::PlayText::next,play_language(row.choice,L::english))=="NEXT" &&
                   retro::play_text(retro::PlayText::next,play_language(row.choice,L::portuguese))=="PRÓX.",
                   "a cartridge choice shows the cartridge's in-play text");
        if(row.script)check(language_choice(row.choice).options_label==row.options &&
                            row.options.size()<=std::size_t(options_layout::values_width-2),"short label of the scope table fits the values window");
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
    check(OfferedChoices(ScriptSet{}).count==3 && OfferedChoices(ScriptSet::english_pair()).count==5 &&
          OfferedChoices(ScriptSet::all()).count==11,"5, 7 and 13 list rows with Save and Cancel");
    refuses([&] {(void)language_choice(static_cast<P>(language_choice_count));});
}
// Both list layouts at their first, middle and last choices, by the same
// MenuInput the controller, keyboard and touch buttons produce.
void lists() {
    using P=LanguagePreference;using A=LanguageAction;
    struct Case { ScriptSet scripts; unsigned rows; };
    for(const auto& [scripts,rows]:{Case{{},5},Case{ScriptSet::english_pair(),7},Case{ScriptSet::all(),13}}) {
        Rig rig(P::native,true,true,scripts);
        check(rig.screen.rows()==rows && rig.screen.save_row()==rows-2 && rig.screen.cancel_row()==rows-1,"list rows per pack");
        const unsigned visible=std::min(rows,LanguageScreen::visible_rows);
        for(unsigned row=0;row+1<rows;++row) {
            check(rig.screen.selected()==row && row>=rig.screen.first_visible() && row<rig.screen.first_visible()+visible,"cursor stays visible");
            if(row<rig.screen.save_row()) {
                rig.tap({.accept=true});
                check(rig.screen.draft()==rig.screen.choice(row) && rig.screen.visible(),"every choice can be chosen");
            }
            rig.down();
        }
        check(rig.screen.selected()==rows-1 && rig.screen.first_visible()==rows-visible,"the last row is reachable");
        rig.down();check(rig.screen.selected()==0 && rig.screen.first_visible()==0,"down wraps to the first row");
        rig.up();check(rig.screen.selected()==rows-1 && rig.screen.first_visible()==rows-visible,"up wraps to Cancel");
        check(rig.tap({.accept=true})==A::close && !rig.screen.visible(),"Cancel reachable");
        // Opening on the last choice shows it; Save follows it.
        const auto last=OfferedChoices(scripts).values[rows-3];
        Rig saving(last,true,true,scripts);
        check(saving.screen.selected()==rows-3 && saving.screen.first_visible()==(rows>7 ? rows-3+1-7 : 0),"opening scrolls to the saved choice");
        saving.down();check(saving.tap({.accept=true})==A::save && saving.screen.draft()==last,"Save reachable after the last choice");
        // The middle choice.
        const auto middle=OfferedChoices(scripts).values[(rows-2)/2];
        Rig centre(middle,true,true,scripts);
        check(centre.screen.draft()==middle && centre.screen.selected()==(rows-2)/2,"middle choice opens selected");
        refuses([&] {LanguageScreen screen;screen.open(P::sms_german,true,true,Language::english,ScriptSet::english_pair());});
    }
    // Options: the values window bounded to seven choices that follow the current one.
    for(const auto& [scripts,count]:{std::pair{ScriptSet{},3u},std::pair{ScriptSet::english_pair(),5u},std::pair{ScriptSet::all(),11u}}) {
        OptionsMenu menu;menu.open({},false);menu.update({},0);
        double now=0;
        // Two rows up from the first one, on the first page.
        for(int i=0;i<2;++i) {menu.update({.up=true},now+=1);menu.update({},now+=1);}
        check(menu.selected()==options_layout::language_row,"Language row selected");
        menu.set_language(P::native,{true,true,true},scripts);
        const auto window=menu.values_window(Language::english);
        check(window && window->column==options_layout::values_column && window->width==options_layout::values_width &&
              window->height==options_layout::line_step*int(std::min(count,options_layout::values_visible))+1 &&
              window->row+window->height<=options_layout::list.row+options_layout::list.height,"values window bounded to seven choices");
        for(unsigned choice=0;choice<count;++choice) {
            check(menu.current(options_layout::language_row)==choice,"right moves through every choice");
            const auto first=menu.first_choice(options_layout::language_row);
            check(choice>=first && choice<first+options_layout::values_visible,"the current choice is in the window");
            if(count>options_layout::values_visible)
                check(first==std::min<std::size_t>(choice>3 ? choice-3 : 0,count-options_layout::values_visible),"the window keeps the choice in the middle");
            else check(first==0,"a short list does not move");
            if(choice+1<count) {
                check(menu.update({.right=true},now+=1)==MenuAction::language,"Right changes and saves the language");
                menu.language_saved();menu.update({},now+=1);
            }
        }
        check(menu.update({.right=true},now+=1)==MenuAction::language && menu.language_draft()==P::native,"Right wraps to AUTO");
        menu.update({},now+=1);
        check(menu.update({.left=true},now+=1)==MenuAction::language && menu.language_draft()==OfferedChoices(scripts).values[count-1] &&
              menu.first_choice(options_layout::language_row)==(count>7 ? count-7 : 0),"Left wraps to the last choice");
    }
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
void list_frames(const RomFont& font,Language language,const std::filesystem::path& output) {
    using P=LanguagePreference;
    const std::pair<ScriptSet,std::string_view> packs[]{{ScriptSet{},"none"},{ScriptSet::english_pair(),"old"},{ScriptSet::all(),"new"}};
    for(const auto& [scripts,pack]:packs) {
        const OfferedChoices offered(scripts);
        const unsigned rows=offered.count+2;
        Rig rig(P::native,true,true,scripts,language);
        for(unsigned row=0;row<rows;++row) {
            Frame pixels(256*192,0xff123456);
            rig.screen.render(pixels,font,language);
            const unsigned top=rig.screen.first_visible();
            check(top+std::min(rows,7u)>row && top<=row,"selected row on screen");
            for(int y=0;y<192;++y)for(int x=0;x<256;++x)
                if(x<16 || x>=240 || y<16 || y>=176)check(pixels[y*256+x]==0xff123456,"language screen preserves outside frame");
            for(unsigned i=0;i<7 && top+i<rows;++i) {
                const unsigned index=top+i;const int y=40+16*int(i);
                std::string_view label;std::uint32_t color=menu_style::white;
                if(index==offered.count)label=ui_text(UiText::save,language);
                else if(index==offered.count+1)label=ui_text(UiText::cancel,language);
                else {
                    label=language_label(offered.values[index],language);
                    if(offered.values[index]==P::native)color=menu_style::yellow;
                }
                for(char c:label)check(font.supports(c),"list label uses cartridge glyphs");
                check(shows(pixels,font,32,y,label,color),"list row drawn at the Controls row geometry");
            }
            if(top>0)check(shows(pixels,font,32,24,ui_text(UiText::more_above,language),menu_style::grey),"MORE ABOVE while scrolled");
            else {
                const auto title=ui_text(UiText::language,language);
                check(shows(pixels,font,(256-int(title.size())*8)/2,24,title),"title while at the top");
            }
            check(shows(pixels,font,32,152,ui_text(UiText::more_below,language),menu_style::grey)==(top+7<rows),"MORE BELOW while rows follow");
            // The status line only while MORE BELOW does not take the line above it (mockup A).
            check(shows(pixels,font,32,160,ui_text(UiText::applies_to_app,language))==(top+7>=rows),"status line");
            const std::string_view position=row==0 ? "first" : row==rows/2 ? "middle" : row==rows-1 ? "last" : "";
            if(!position.empty())preview(output,std::string("language-")+std::string(pack)+"-"+std::string(position),language,pixels);
            rig.down();
        }
        // Options, the Language row with the choice at the first, middle and last place.
        OptionsMenu menu;menu.open({},false);menu.update({},0);
        menu.update({.up=true},1);menu.update({},2);menu.update({.up=true},3);
        check(menu.selected()==options_layout::language_row && menu.page()==options_layout::Page::main,"language selected on the first page");
        for(const auto index:{0u,(offered.count-1)/2,offered.count-1}) {
            const auto p=offered.values[index];
            menu.set_language(p,{true,true,true},scripts);
            Frame pixels(256*192,0xff123456);
            menu.render(pixels,font,language);
            const auto win=menu.values_window(language);
            const auto shown=std::min(offered.count,options_layout::values_visible);
            check(win && win->column==20 && win->width==11 && win->height==2*int(shown)+1 && win->row+win->height<=15,
                  "values window of mockup P1");
            const int y=8*options_layout::line_row(menu.position());
            const auto value=menu.inline_value(options_layout::language_row,language);
            check(shows(pixels,font,16,y,ui_text(UiText::language,language)) &&
                  shows(pixels,font,8*(win->column-int(value.size())),y,value,menu_style::grey),
                  "the bounded popup leaves the inline value and language label intact");
            const auto values=menu.choices(options_layout::language_row,language);
            const auto first=menu.first_choice(options_layout::language_row,language);
            for(unsigned line=0;line<shown;++line) {
                const auto& label=values[first+line];
                for(char c:label)check(font.supports(c),"short label uses cartridge glyphs");
                check(shows(pixels,font,8*(win->column+win->width-1-int(label.size())),8*(win->row+1+2*int(line)),label,
                            first+line==index ? menu_style::yellow : menu_style::grey),"seven choices in the popup");
            }
            for(int yy=0;yy<192;++yy)for(int x=0;x<256;++x)
                if(!menu.drawn(x,yy,language))check(pixels[yy*256+x]==0xff123456,"Options preserves the game outside its windows");
            const std::string_view position=index==0 ? "first" : index==offered.count-1 ? "last" : "middle";
            preview(output,std::string("options-")+std::string(pack)+"-"+std::string(position),language,pixels);
        }
    }
}
void localized_screens(const RomFont& font,Language language,const std::filesystem::path& output) {
    RomList list;list.us="C:/us.sms";list.br="C:/br.sms";
    StartScreen start(list);start.update({},0);
    check(start.entries().size()==6,"launcher has six entries with both ROMs");
    for(const auto& choice:language_choices) {
        const auto preference=choice.preference;
        Frame pixels(256*192);start.render(pixels,font,language,preference);
        check(shows(pixels,font,32,96,std::string(ui_text(UiText::language,language))+" "+std::string(language_label(preference,language))),"all global preference labels fit launcher");
    }
    for(unsigned row=0;row<start.entries().size();++row) {
        Frame pixels(256*192);start.render(pixels,font,language,LanguagePreference::portuguese);
        // Six entries: window at (16,32), first label at (32,48).
        check(shows(pixels,font,32,48,ui_text(UiText::play,language)),"launcher play label localized");
        check(shows(pixels,font,32,64,ui_text(UiText::choose_rom,language)),"launcher add ROM label localized");
        check(shows(pixels,font,32,96,std::string(ui_text(UiText::language,language))+" "+std::string(language_label(LanguagePreference::portuguese,language))),"launcher shows the presentation language");
        Frame cursor(256*192);font.window(cursor,16,32,224,120,48+16*int(row));
        for(int y=32;y<152;++y)for(int x=16;x<24;++x)
            check(pixels[y*256+x]==cursor[y*256+x],"launcher cursor matches selected row");
        if(row==0)preview(output,"start",language,pixels);
        start.update({.down=true},2*row+1);start.update({},2*row+2);
    }
    // Options: seven rows per page, the state on the
    // explanation window's last line; options_tests checks the layout in full.
    OptionsMenu menu;menu.open({25,400},false,true,WidescreenMode::fill);menu.update({},0);
    double now=0;
    auto tap=[&](MenuInput input){menu.update({},now+=1);menu.update(input,now+=1);menu.update({},now+=1);};
    // Each page in turn: the first one, then each page of its own, opened from
    // its row and left with button 2.
    std::vector<unsigned> order;
    for(auto page:{options_layout::Page::main,options_layout::Page::quality,options_layout::Page::graphics})
        for(auto row:options_layout::page_rows(page))order.push_back(row);
    for(const auto row:order) {
        if(menu.page()!=options_layout::Page::main && menu.selected()!=row) {
            const auto rows=options_layout::page_rows(menu.page());
            if(std::find(rows.begin(),rows.end(),row)==rows.end())tap({.cancel=true});
        }
        const auto rows=options_layout::page_rows(menu.page());
        if(std::find(rows.begin(),rows.end(),row)==rows.end()) {
            const bool quality=std::find(options_layout::quality_rows.begin(),options_layout::quality_rows.end(),row)!=options_layout::quality_rows.end();
            while(menu.selected()!=(quality ? options_layout::quality_row : options_layout::graphics_row))tap({.down=true});
            tap({.accept=true});
        }
        while(menu.selected()!=row)tap({.down=true});
        Frame pixels(256*192,0xff123456);menu.render(pixels,font,language);
        // Language and Sound save when changed; the other rows when Options closes.
        const bool at_once=row==options_layout::language_row || row==options_layout::sound_row || row==options_layout::crt_row;
        check(shows(pixels,font,16,8*options_layout::state_row,ui_text(at_once ? UiText::saves_when_changed : UiText::saves_on_exit,language),0xffaaaaaa),
            "Options explains when it saves in the current language");
        const auto page=options_layout::page_rows(menu.page());
        for(unsigned line=0;line<page.size();++line)
            check(shows(pixels,font,16,8*options_layout::line_row(line),OptionsMenu::label(page[line],language)),"the page's rows are shown");
        const auto explanation=OptionsMenu::explanation(row,language);
        check(shows(pixels,font,16,8*(options_layout::explanation.row+1),explanation[0]),"the selected row is explained");
        for(int y=0;y<192;++y)for(int x=0;x<256;++x)
            if(!menu.drawn(x,y,language))check(pixels[y*256+x]==0xff123456,"localized Options preserves the game outside its windows");
        if(row==0)preview(output,"options",language,pixels);
        if(row==3) {
            auto check_value=[&](const Frame& frame,std::string_view english,std::string_view portuguese) {
                const auto state=language==Language::english ? english : portuguese;
                check(shows(frame,font,160-8*int(state.size()),8*options_layout::line_row(menu.position()),state,0xffaaaaaa),
                    "selected widescreen value is localized");
            };
            check_value(pixels,"FILL","TOTAL");
            auto on=menu;
            on.update({.left=true},now+.5);
            Frame on_pixels(256*192);
            on.render(on_pixels,font,language);
            check_value(on_pixels,"ON","SIM");
        }
        if(row==options_layout::language_row)preview(output,"options-language",language,pixels);
        if(row==options_layout::sound_row)preview(output,"options-sound",language,pixels);
    }
    menu.failed();Frame failed(256*192);menu.render(failed,font,language);
    check(shows(failed,font,16,8*options_layout::state_row,ui_text(UiText::save_failed,language)),"localized save failure fits Options");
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
    check(shows(map,font,24,16,ui_text(UiText::map,language)),"automap title localized");
    check(shows(map,font,168,16,floor_label_text(-12,language)),"localized floor label fits");
    constexpr UiText legend[]{UiText::you,UiText::chest,UiText::empty,UiText::up,UiText::down,UiText::exit,UiText::door,UiText::locked,UiText::magic,UiText::pit};
    for(unsigned i=0;i<std::size(legend);++i)check(shows(map,font,180,32+14*int(i),ui_text(legend[i],language)),"localized map legend fits");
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
        list_frames(font,language,output);
        for(bool us:{false,true})for(bool br:{false,true})for(auto preference:{LanguagePreference::native,LanguagePreference::english,LanguagePreference::portuguese}) {
            Rig rig(preference,us,br);
            for(unsigned i=0;i<5;++i) {
                std::vector<std::uint32_t> pixels(256*192,0xff123456);
                rig.screen.render(pixels,font,language);
                for(int y=0;y<192;++y)for(int x=0;x<256;++x)
                    if(x<16 || x>=240 || y<16 || y>=176)check(pixels[y*256+x]==0xff123456,"language screen preserves outside frame");
                rig.down();
            }
        }
        if(!output.empty()) {
            Rig rig;rig.down();rig.down();rig.tap({.accept=true});
            std::vector<std::uint32_t> pixels(256*192,0xff000000);rig.screen.render(pixels,font,language);
            preview(output,"language",language,pixels);
        }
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
        check(screen.rows()==13 && screen.available(P::sms_german),"German offered while the new pack was installed");
        LanguageFile file(folder.path);
        check(state.save(P::sms_german,file).result==R::unavailable,"Save accepted a script Play cannot find");
        check(read(folder.path/language_file_name)==before && load_language(folder.path).preference==P::sms_literal,
              "a refused Save keeps the previous preference bytes");
        check(state.preference()==P::sms_literal && state.scripts()==(old_survives ? ScriptSet::english_pair() : ScriptSet{}) &&
              state.draft()==(old_survives ? P::sms_literal : P::native) && state.language()==Language::english,
              "a refused Save refreshes the installation");
        screen.missing(P::sms_german,state.draft(),state.scripts());
        check(screen.visible() && screen.rows()==(old_survives ? 7u : 5u) && !screen.available(P::sms_german) &&
              screen.draft()==state.draft() && screen.missing_script()==P::sms_german,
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
        check(screen.rows()==13 && screen.available(P::sms_portuguese) && screen.draft()==P::sms_portuguese,
              "Portuguese script offered before Save");
        // Choose AUTO, then Save with a writer that throws.
        while(screen.selected()!=0)rig.up();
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
        check(screen.visible() && screen.save_failed() && screen.rows()==OfferedChoices(reduced).count+2 &&
              !screen.available(P::sms_portuguese) && screen.draft()==P::native && screen.selected()==screen.save_row() &&
              !screen.missing_script(),"the open list offers what is installed and shows the failure");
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
