// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_driver.h"
#include "app/rom_list.h"
#include "app/session_roms.h"
#include "app/start_screen.h"
#include "app/randomizer_screen.h"
#include "app/touch_controls.h"
#include "temporary_cleanup.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace psmodern;
using namespace psmodern::app;
// Absolute roots for the made-up ROM paths: the list refuses relative paths,
// and "C:/" is only absolute on Windows.
#ifdef _WIN32
#define ROOT_C "C:/"
#define ROOT_D "D:/"
#else
#define ROOT_C "/C/"
#define ROOT_D "/D/"
#endif
namespace {
void check(bool ok,const char* text) { if (!ok) throw std::runtime_error(text); }
template<class F> void refuses(F f,const char* text) {
    bool refused=false; try { f(); } catch (const std::exception&) { refused=true; }
    check(refused,text);
}
// The folder name is non-ASCII on purpose: the production folder is under the user's profile.
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/std::filesystem::path(
        u8"psmodern-launcher-\u00e7\u00e3o-\u65e5\u672c-"+std::u8string(reinterpret_cast<const char8_t*>(
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()).c_str())));
    Temporary() { check(std::filesystem::create_directory(path),"unique temporary folder"); }
    ~Temporary() { test::remove_temporary_folder(path); }
};
std::filesystem::path unicode_rom() { return std::filesystem::path(u8"" ROOT_C "Jogos/\u00e7\u00e3o/\u65e5\u672c/ps.sms"); }
void write_file(const std::filesystem::path& path,const std::string& text) {
    std::ofstream file(path,std::ios::binary); file.write(text.data(),static_cast<std::streamsize>(text.size()));
    check(bool(file),"writing a test file");
}
std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());
}
const std::string header="psmodern-roms 1\n";

void rom_list_round_trip() {
    RomList both;both.set(RomVersion::us_rev_a,ROOT_C "Games/ps us.sms");both.set(RomVersion::brazilian,ROOT_D "br.sms");
    const auto text=format_rom_list(both);
    check(text=="psmodern-roms 1\nus " ROOT_C "Games/ps us.sms\nbr " ROOT_D "br.sms\n","format is header, us, br, LF");
    check(parse_rom_list(text)==both,"round trip with both versions");
    RomList only_br;only_br.set(RomVersion::brazilian,ROOT_D "br.sms");
    check(format_rom_list(only_br)=="psmodern-roms 1\nbr " ROOT_D "br.sms\n" && parse_rom_list(format_rom_list(only_br))==only_br,"one version");
    check(format_rom_list({})==header && parse_rom_list(header).empty(),"empty list is just the header");
    check(both.get(RomVersion::us_rev_a)==both.us && both.get(RomVersion::brazilian)==both.br,"get picks the slot");
    both.clear(RomVersion::us_rev_a);check(!both.us && both.br,"clear empties one slot");
}
void rom_list_rejects() {
    refuses([] { parse_rom_list(""); },"empty text");
    refuses([] { parse_rom_list("psmodern-roms 2\n"); },"wrong version");
    refuses([] { parse_rom_list("psmodern-options 1\n"); },"wrong header");
    refuses([] { parse_rom_list("psmodern-roms 1"); },"header without newline is truncated");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a.sms"); },"last line without newline is truncated");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a.sms\nus " ROOT_C "b.sms\n"); },"duplicate tag");
    refuses([] { parse_rom_list(header+"xx " ROOT_C "a.sms\n"); },"unknown tag");
    refuses([] { parse_rom_list(header+"br " ROOT_C "a.sms\nus " ROOT_C "b.sms\n"); },"out of order");
    refuses([] { parse_rom_list(header+"us a.sms\n"); },"relative path");
    refuses([] { parse_rom_list(header+"us ../a.sms\n"); },"relative path with dots");
    refuses([] { parse_rom_list(header+"us \n"); },"empty path");
    refuses([] { parse_rom_list(header+"us\n"); },"tag without path");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a\tb.sms\n"); },"control character");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a\rb.sms\n"); },"carriage return inside a path");
    refuses([] { parse_rom_list(header+"us " ROOT_C "\xc0\xaf.sms\n"); },"overlong UTF-8");
    refuses([] { parse_rom_list(header+"us " ROOT_C "\xed\xa0\x80.sms\n"); },"UTF-8 surrogate");
    refuses([] { parse_rom_list(header+"us " ROOT_C "\xe6\x97.sms\n"); },"truncated UTF-8 sequence");
    refuses([] { parse_rom_list(header+"us " ROOT_C "\xf4\x90\x80\x80.sms\n"); },"UTF-8 past U+10FFFF");
    check(parse_rom_list(header+"us " ROOT_C "\xf0\x9f\x8e\xae.sms\n").us==std::filesystem::path(u8"" ROOT_C "\U0001F3AE.sms"),"four-byte UTF-8 accepted");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a.sms\n\n"); },"trailing blank line");
    refuses([] { parse_rom_list(header+"us " ROOT_C "a.sms\nzzz"); },"trailing data");
    refuses([] { parse_rom_list(header+"us " ROOT_C+std::string(rom_list_limit,'a')+"\n"); },"oversize");
    RomList bad;bad.set(RomVersion::us_rev_a,"relative.sms");
    refuses([&] { format_rom_list(bad); },"format refuses a relative path");
    bad.set(RomVersion::us_rev_a,ROOT_C "a\nb.sms");
    refuses([&] { format_rom_list(bad); },"format refuses control characters");
    RomList limit;limit.set(RomVersion::us_rev_a,ROOT_C+std::string(rom_list_limit,'a'));
    refuses([&] { format_rom_list(limit); },"format refuses an oversize list");
}
void rom_list_crlf() {
    const auto list=parse_rom_list("psmodern-roms 1\r\nus " ROOT_C "a.sms\r\nbr " ROOT_D "b.sms\r\n");
    check(list.us==std::filesystem::path(ROOT_C "a.sms") && list.br==std::filesystem::path(ROOT_D "b.sms"),"CRLF accepted");
}
void rom_list_unicode() {
    RomList list;list.set(RomVersion::us_rev_a,unicode_rom());list.set(RomVersion::brazilian,unicode_rom().parent_path()/u8"\u00e9.sms");
    const auto text=format_rom_list(list);
    check(text.find(ROOT_C "Jogos/\xc3\xa7\xc3\xa3o/\xe6\x97\xa5\xe6\x9c\xac/ps.sms")!=std::string::npos,"paths are written as UTF-8");
    check(parse_rom_list(text)==list,"non-ASCII round trip through format and parse");
    Temporary folder;
    save_rom_list(folder.path,list);
    const auto loaded=load_rom_list(folder.path);
    check(!loaded.warning && loaded.list==list,"non-ASCII round trip through save and load in a non-ASCII folder");
    check(read_file(folder.path/rom_list_name)==text,"the file holds exactly the formatted text");
}
void rom_list_storage() {
    Temporary folder;
    auto loaded=load_rom_list(folder.path);
    check(loaded.list.empty() && !loaded.warning,"a missing file is empty without a warning");
    loaded=load_rom_list(folder.path/"not-created");
    check(loaded.list.empty() && !loaded.warning,"a missing folder is empty without a warning");
    const auto nested=folder.path/"a"/"b";
    RomList list;list.set(RomVersion::us_rev_a,ROOT_C "a.sms");
    save_rom_list(nested,list);
    check(load_rom_list(nested).list==list,"save creates the folder");
    list.set(RomVersion::brazilian,ROOT_D "b.sms");save_rom_list(nested,list);
    check(load_rom_list(nested).list==list,"save replaces the file");
    for (const auto& entry:std::filesystem::directory_iterator(nested)) check(entry.path().filename()==rom_list_name,"no temporary file is left behind");
}
void rom_list_corrupt() {
    Temporary folder;
    const auto file=folder.path/rom_list_name;
    for (const auto& text:{std::string("garbage"),header+"us relative\n",header+"us " ROOT_C "a.sms\nus " ROOT_C "b.sms\n",std::string(rom_list_limit+1,'x')}) {
        write_file(file,text);
        const auto loaded=load_rom_list(folder.path);
        check(loaded.list.empty() && loaded.warning && !loaded.warning->empty(),"a corrupt or oversize file loads empty with one warning");
    }
    write_file(file,header+"us " ROOT_C "\xff\xfe.sms\n");
    const auto invalid=load_rom_list(folder.path);
    check(invalid.list.empty() && invalid.warning && !invalid.warning->empty(),"invalid UTF-8 loads empty with one warning");
    RomList list;list.set(RomVersion::us_rev_a,ROOT_C "a.sms");
    save_rom_list(folder.path,list);
    const auto fixed=load_rom_list(folder.path);
    check(fixed.list==list && !fixed.warning,"the next save replaces a corrupt file");
}
void rom_list_directory() {
    Temporary folder;
    std::filesystem::create_directory(folder.path/rom_list_name);
    const auto loaded=load_rom_list(folder.path);
    check(loaded.list.empty() && loaded.warning,"a directory named roms.txt is refused with a warning");
    RomList list;list.set(RomVersion::us_rev_a,ROOT_C "a.sms");
    refuses([&] { save_rom_list(folder.path,list); },"saving never replaces a directory");
    check(std::filesystem::is_directory(folder.path/rom_list_name),"the directory is untouched");
}
RomList rom_list(std::optional<std::filesystem::path> us,std::optional<std::filesystem::path> br) { RomList list;list.us=us;list.br=br;return list; }
using A=StartAction;
MenuInput neutral() { return {}; }
MenuInput press(bool MenuInput::*button) { MenuInput input;input.*button=true;return input; }
void start_screen_entries() {
    const StartScreen mobile({},A::quit,false);
    check(mobile.entries()==std::vector<A>{A::choose,A::controls,A::language,A::quit} &&
          mobile.entries()[mobile.selected()]==A::quit,"mobile launcher hides the desktop folder action");
    auto expect=[&](const RomList& list,std::vector<A> entries,const char* text) {
        entries.insert(entries.end(),{A::choose,A::controls,A::language,A::open_saves,A::quit});check(StartScreen(list).entries()==entries,text);
    };
    expect({},{},"no remembered ROM: choose, controls, saves and quit");
    expect(rom_list(ROOT_C "us.sms",{}),{A::play},"US only");
    expect(rom_list({},ROOT_C "br.sms"),{A::play},"BR only");
    expect(rom_list(ROOT_C "us.sms",ROOT_C "br.sms"),{A::play},"both ROMs have one play entry");
    check(primary_rom(rom_list(ROOT_C "us.sms",ROOT_C "br.sms"))==std::filesystem::path(ROOT_C "us.sms"),"US is primary when both are present");
    check(primary_rom(rom_list({},ROOT_C "br.sms"))==std::filesystem::path(ROOT_C "br.sms"),"BR is primary when it is the only ROM");
    check(StartScreen({}).selected()==0,"cursor starts on the first entry");
    check(StartScreen(rom_list(ROOT_C "us.sms",ROOT_C "br.sms"),A::play).selected()==0,"cursor can start on PLAY");
    check(StartScreen(rom_list(ROOT_C "us.sms",ROOT_C "br.sms"),A::controls).selected()==2,"the cursor can come back to CONTROLS");
    check(StartScreen({},A::play).selected()==0,"an absent entry leaves the cursor on the first");
    check(std::string(StartScreen::label(A::play))=="PLAY" && std::string(StartScreen::label(A::play,Language::portuguese))=="JOGAR" &&
          std::string(StartScreen::label(A::choose))=="ADD ROM" && std::string(StartScreen::label(A::choose,Language::portuguese))=="ADICIONAR ROM" &&
          std::string(StartScreen::label(A::controls))=="CONTROLS" && std::string(StartScreen::label(A::open_saves))=="OPEN SAVES FOLDER" &&
          std::string(StartScreen::label(A::quit))=="QUIT" && StartScreen::footer()=="PSMODERN 1.7.0","labels and footer");
}
// Milestone 24: RANDOMIZER under PLAY, and its screen.
void randomizer_entry_and_screen() {
    const auto both=rom_list(ROOT_C "us.sms",ROOT_C "br.sms");
    check(StartScreen(both,A::none,true,true,true).entries()==
          std::vector<A>{A::play,A::randomizer,A::choose,A::controls,A::language,A::translation,A::open_saves,A::quit},
          "RANDOMIZER follows PLAY");
    check(StartScreen({},A::none,true,true,true).entries().front()==A::choose,"no ROM: no RANDOMIZER");
    check(std::string(StartScreen::label(A::randomizer))=="RANDOMIZER" &&
          std::string(StartScreen::label(A::randomizer,Language::portuguese))=="ALEATORIZADOR","RANDOMIZER labels");
    using R=RandomizerScreen;
    R screen;
    rando::Settings initial; initial.seed=42;
    screen.open(initial,true);
    auto act=[&](MenuInput input) { screen.update(neutral()); return screen.update(input); };
    check(screen.visible() && screen.selected()==R::start && screen.settings()==initial,"opens on START with the remembered settings");
    // Up from START reaches the last setting.
    act(press(&MenuInput::up));
    check(screen.selected()==R::xp,"up from START reaches XP as Item");
    act(press(&MenuInput::accept));
    check(screen.settings().xp_items,"accept turns XP as Item on");
    act(press(&MenuInput::right));
    check(!screen.settings().xp_items,"either direction toggles it");
    act(press(&MenuInput::left));
    check(screen.settings().xp_items,"and back on");
    act(press(&MenuInput::up));
    check(screen.selected()==R::empty,"then empty chests");
    act(press(&MenuInput::accept));
    check(screen.settings().empty_chests==rando::EmptyChests::shuffled,"accept steps empty chests to shuffled");
    act(press(&MenuInput::right));
    check(screen.settings().empty_chests==rando::EmptyChests::filled,"right steps them to filled");
    act(press(&MenuInput::right)); act(press(&MenuInput::left));
    check(screen.settings().empty_chests==rando::EmptyChests::filled,"right wraps to vanilla, left back to filled");
    act(press(&MenuInput::up));
    check(screen.selected()==R::cheap,"then cheap key items");
    act(press(&MenuInput::accept));
    check(screen.settings().cheap_key_items,"accept switches cheap key items");
    act(press(&MenuInput::up));
    check(screen.selected()==R::npc,"then NPC checks");
    act(press(&MenuInput::accept));
    check(screen.settings().npc_checks,"accept switches NPC checks");
    act(press(&MenuInput::up)); act(press(&MenuInput::left));
    check(screen.settings().companions,"left switches progressive companions");
    act(press(&MenuInput::up)); act(press(&MenuInput::right));
    check(screen.settings().money_chests,"right switches money chests");
    act(press(&MenuInput::up)); act(press(&MenuInput::accept));
    check(screen.settings().shops==rando::ShopMode::off,"accept switches the shops");
    act(press(&MenuInput::up));
    check(act(press(&MenuInput::accept))==R::Result::reroll,"NEW RANDOM SEED asks for a seed");
    act(press(&MenuInput::up));
    check(screen.selected()==R::seed,"the seed row");
    screen.erase(); screen.erase(); screen.erase();
    check(!screen.has_seed(),"Backspace empties the seed");
    for (const char d:std::string("0123")) screen.digit(d);
    check(screen.seed_text()=="123","a leading zero is replaced by the next digit");
    screen.digit('x');
    check(screen.seed_text()=="123","only digits are typed");
    for (int i=0;i<30;++i) screen.digit('9');
    check(screen.seed_text().size()==19,"at most 19 digits");
    screen.erase(); screen.erase();
    act(press(&MenuInput::right));
    check(screen.settings().seed==std::stoull(screen.seed_text()),"the typed seed is the setting");
    // START refuses an empty seed, then starts.
    while (screen.has_seed()) screen.erase();
    for (int i=0;i<9;++i) act(press(&MenuInput::down));
    check(screen.selected()==R::start,"down from the seed reaches START past the settings");
    check(act(press(&MenuInput::accept))==R::Result::none && screen.visible(),"START needs a seed");
    for (int i=0;i<9;++i) act(press(&MenuInput::up));
    screen.digit('7');
    for (int i=0;i<9;++i) act(press(&MenuInput::down));
    const auto started=act(press(&MenuInput::accept));
    check(started==R::Result::start && !screen.visible() && screen.settings().seed==7,"START with a seed");
    check(screen.settings().text()=="7-off-1-1-1-1-filled-xp","the settings chosen on the screen");
    // Without the folder row (mobile), down from START goes to BACK; cancel leaves.
    screen.open(initial,false);
    act(press(&MenuInput::down));
    check(screen.selected()==R::back,"no folder row on mobile");
    check(act(press(&MenuInput::cancel))==R::Result::back && !screen.visible(),"cancel goes back");
    // The screen draws in both languages.
    std::vector<std::uint32_t> pixels(256*192);
    screen.open(initial,true);
    screen.render(pixels,Language::english,true);
    screen.render(pixels,Language::portuguese,false);
    check(R::random_seed()<10'000'000'000ull,"a random seed has at most ten digits");
}
void start_screen_input() {
    const auto both=rom_list(ROOT_C "us.sms",ROOT_C "br.sms");
    {
        StartScreen screen(both);
        check(screen.update(press(&MenuInput::accept),0)==A::none,"accept held when the screen appears is ignored");
        check(screen.update(press(&MenuInput::accept),1)==A::none,"still held: still ignored");
        check(screen.update(neutral(),2)==A::none,"neutral input arms");
        check(screen.update(press(&MenuInput::accept),3)==A::play,"Z, Enter, A or Start accepts the selected entry");
        check(screen.update(press(&MenuInput::accept),4)==A::none,"a held accept is taken once");
    }
    // Every entry returns its own action; down moves one entry per press.
    for (unsigned target=0;target<6;++target) {
        StartScreen screen(both);screen.update(neutral(),0);
        double now=1;
        for (unsigned i=0;i<target;++i) { screen.update(press(&MenuInput::down),now);screen.update(neutral(),now+.01);now+=1; }
        check(screen.selected()==target,"down moves one entry per press");
        check(screen.update(press(&MenuInput::accept),now)==screen.entries()[target],"accept returns the selected entry");
    }
    {
        StartScreen screen(both);screen.update(neutral(),0);
        screen.update(press(&MenuInput::up),1);check(screen.selected()==5,"up from the first entry wraps to QUIT");
        screen.update(neutral(),1.1);screen.update(press(&MenuInput::down),2);check(screen.selected()==0,"down from QUIT wraps to the first entry");
        screen.update(neutral(),2.1);
        auto both_ways=press(&MenuInput::up);both_ways.down=true;
        screen.update(both_ways,3);check(screen.selected()==0,"up and down together do not move");
        screen.update(neutral(),3.1);screen.update(press(&MenuInput::left),4);screen.update(press(&MenuInput::right),5);
        check(screen.selected()==0,"left and right do not move");
    }
    {
        // OptionsMenu's repeat: first move at once, the next after .35 s, then every .12 s.
        StartScreen screen(both);screen.update(neutral(),0);
        const auto down=press(&MenuInput::down);
        screen.update(down,10);check(screen.selected()==1,"fresh press moves");
        screen.update(down,10.34);check(screen.selected()==1,"no repeat before .35 s");
        screen.update(down,10.36);check(screen.selected()==2,"repeat after .35 s");
        screen.update(down,10.47);check(screen.selected()==2,"no repeat before .12 s");
        screen.update(down,10.49);check(screen.selected()==3,"repeat every .12 s");
    }
    {
        StartScreen screen(both);screen.update(neutral(),0);
        check(screen.update(press(&MenuInput::cancel),1)==A::quit,"Esc quits");
        StartScreen held(both);
        check(held.update(press(&MenuInput::cancel),0)==A::none && held.update(press(&MenuInput::cancel),1)==A::none,"Esc held at start is ignored");
        check(held.update(neutral(),2)==A::none && held.update(press(&MenuInput::cancel),3)==A::quit,"Esc after a release quits");
        StartScreen toggle(both);toggle.update(neutral(),0);
        check(toggle.update(press(&MenuInput::toggle),1)==A::none,"the Options toggle does nothing here");
    }
    {
        StartScreen screen(both);screen.update(neutral(),0);
        auto unfocused=press(&MenuInput::accept);unfocused.focused=false;
        check(screen.update(unfocused,1)==A::none,"input without focus is ignored");
        check(screen.update(press(&MenuInput::accept),2)==A::none,"a button held when focus returns is ignored");
        auto lost=neutral();lost.focused=false;
        screen.update(neutral(),3);screen.update(lost,4);
        check(screen.update(press(&MenuInput::accept),5)==A::none,"losing focus disarms even after a neutral snapshot");
        check(screen.update(neutral(),6)==A::none && screen.update(press(&MenuInput::accept),7)==A::play,"neutral focused input arms again");
    }
}
// The launcher's decisions against scripted dialogs and files.
struct FakePlatform : LauncherPlatform {
    RomListLoad stored;
    std::vector<std::optional<std::filesystem::path>> picks;
    std::map<std::filesystem::path,CartridgeKind> roms;
    std::set<std::filesystem::path> offline;
    std::vector<bool> answers;
    std::vector<std::string> messages,questions,give_ups;
    std::vector<UiText> notices;
    std::vector<RomList> saves;
    std::vector<std::filesystem::path> sound_saves;
    bool save_fails=false;
    std::size_t picked=0;
    std::optional<std::filesystem::path> pick_rom() override {
        check(picked<picks.size(),"unexpected dialog");return picks[picked++];
    }
    void show_message(const std::string& text) override { messages.push_back(text); }
    void show_notice(UiText id,const std::string& detail) override { notices.push_back(id);LauncherPlatform::show_notice(id,detail); }
    bool ask_retry(const std::string& text,const char* give_up) override {
        check(questions.size()<answers.size(),"unexpected question");
        questions.push_back(text);give_ups.push_back(give_up);return answers[questions.size()-1];
    }
    RomListLoad load_list() override { return stored; }
    void save_list(const RomList& list) override { if (save_fails) throw std::runtime_error("disk full"); saves.push_back(list); }
    void save_sound_rom(const std::filesystem::path& path) override {
        if (save_fails) throw std::runtime_error("disk full");
        sound_saves.push_back(path);
    }
    CartridgeKind identify(const std::filesystem::path& path) override {
        if (offline.count(path)) throw RomUnreadable("Cannot open ROM file.");
        const auto found=roms.find(path);
        if (found==roms.end()) throw std::runtime_error("Unknown ROM dump.");
        return found->second;
    }
};
const std::filesystem::path us_a=ROOT_C "roms/us-a.sms",us_b=ROOT_C "roms/us-b.sms",br_a=ROOT_C "roms/br-a.sms",bad=ROOT_C "roms/other.sms";
const std::filesystem::path jp_a=ROOT_C "roms/jp-a.sms",jp_b=ROOT_C "roms/jp-b.sms";
FakePlatform platform() {
    FakePlatform fake;
    fake.roms={{us_a,CartridgeKind::us_rev_a},{us_b,CartridgeKind::us_rev_a},{br_a,CartridgeKind::brazilian},
               {jp_a,CartridgeKind::japanese_sound},{jp_b,CartridgeKind::japanese_sound}};
    return fake;
}
void launcher_flow() {
    {
        auto fake=platform();fake.picks={std::nullopt};
        check(!prepare_launcher(fake) && fake.saves.empty() && fake.messages.empty(),"cancelling the first dialog exits and writes nothing");
    }
    {
        auto fake=platform();fake.picks={bad};fake.answers={false};
        check(!prepare_launcher(fake) && fake.saves.empty(),"Quit after an unsupported file writes nothing");
        check(fake.give_ups==std::vector<std::string>{"Quit"},"the first run offers Quit");
    }
    {
        auto fake=platform();fake.picks={bad,us_a};fake.answers={true};
        const auto list=prepare_launcher(fake);
        check(list && *list==rom_list(us_a,{}),"choose again after an unsupported file, then a supported one");
        check(fake.saves==std::vector<RomList>{rom_list(us_a,{})},"the pick is remembered once");
        const auto& text=fake.questions.at(0);
        for (const char* part:{"other.sms","Unknown ROM dump.","uncompressed .sms","US Rev-A","Brazilian Tec Toy"})
            check(text.find(part)!=std::string::npos,"the refusal names the file, the reason and the accepted dumps");
    }
    {
        auto fake=platform();fake.stored.list=rom_list(us_a,br_a);
        check(prepare_launcher(fake)==rom_list(us_a,br_a) && fake.saves.empty() && fake.messages.empty() && !fake.picked,
              "usable remembered ROMs go straight to the start screen untouched");
    }
    {
        auto fake=platform();fake.stored.list=rom_list(us_a,br_a);fake.roms.erase(br_a);
        check(prepare_launcher(fake)==rom_list(us_a,{}) && !fake.picked,"a missing ROM is forgotten, the other kept");
        check(fake.messages.size()==1 && fake.messages[0].find("br-a.sms")!=std::string::npos,"one message names it");
        check(fake.notices==std::vector<UiText>{UiText::rom_missing_or_changed},"missing ROM notice carries semantic translation ID");
        check(fake.saves==std::vector<RomList>{rom_list(us_a,{})},"and the list is rewritten");
    }
    {
        // br-a is on an unplugged drive: kept, not offered, named once, and written back by later saves.
        auto fake=platform();fake.stored.list=rom_list(us_a,br_a);fake.offline.insert(br_a);
        RomList unreadable;
        check(prepare_launcher(fake,&unreadable)==rom_list(us_a,{}) && unreadable==rom_list({},br_a) && !fake.picked,"an unreadable ROM is not offered");
        check(fake.saves.empty(),"and the list is not rewritten");
        check(fake.messages.size()==1 && fake.messages[0].find("br-a.sms")!=std::string::npos &&
              fake.messages[0].find("could not be read now; still remembered")!=std::string::npos &&
              fake.messages[0].find("forgot")==std::string::npos,"one message says it is still remembered");
        auto list=rom_list(us_a,{});fake.picks={us_b};
        check(choose_rom(fake,list,false,unreadable)==CartridgeKind::us_rev_a && fake.saves==std::vector<RomList>{rom_list(us_b,br_a)},
              "a later save keeps the unreadable ROM");
    }
    {
        // One message when one ROM is forgotten and the other cannot be read; the save keeps the unreadable one.
        auto fake=platform();fake.stored.list=rom_list(us_a,br_a);fake.roms.erase(us_a);fake.offline.insert(br_a);fake.picks={us_b};
        RomList unreadable;
        const auto list=prepare_launcher(fake,&unreadable);
        check(list==rom_list(us_b,{}) && unreadable==rom_list({},br_a),"with the other ROM forgotten the dialog opens and the unreadable one stays");
        check(fake.messages.size()==1 && fake.messages[0].find("us-a.sms")!=std::string::npos && fake.messages[0].find("br-a.sms")!=std::string::npos,
              "one message covers both");
        check(fake.saves==std::vector<RomList>{rom_list({},br_a),rom_list(us_b,br_a)},"every save keeps the unreadable ROM");
    }
    {
        // us-b now holds the Brazilian dump and br-a is gone: both forgotten in one message, then the dialog.
        auto fake=platform();fake.stored.list=rom_list(us_b,br_a);fake.roms[us_b]=CartridgeKind::brazilian;fake.roms.erase(br_a);
        fake.picks={std::nullopt};
        check(!prepare_launcher(fake),"with nothing left the dialog opens, and cancel exits");
        check(fake.messages.size()==1 && fake.messages[0].find("us-b.sms")!=std::string::npos && fake.messages[0].find("br-a.sms")!=std::string::npos,
              "one message lists every forgotten ROM");
        check(fake.saves==std::vector<RomList>{RomList{}},"the emptied list is written once, nothing after the cancel");
    }
    {
        auto fake=platform();fake.stored.warning="Ignoring the remembered ROM list";fake.picks={us_a};
        check(prepare_launcher(fake)==rom_list(us_a,{}) && fake.messages==std::vector<std::string>{"Ignoring the remembered ROM list"},
              "a corrupt list is reported and replaced by the next pick");
        check(fake.notices==std::vector<UiText>{UiText::rom_missing_or_changed},"corrupt list has localized notice and canonical detail");
    }
    {
        auto fake=platform();fake.picks={us_a};fake.save_fails=true;
        check(prepare_launcher(fake)==rom_list(us_a,{}) && fake.messages.size()==1 && fake.messages[0].find("disk full")!=std::string::npos,
              "a pick that cannot be remembered is reported and still played");
        check(fake.notices==std::vector<UiText>{UiText::cannot_remember_roms},"remember failure has translation ID without parsing exception text");
    }
    {
        auto fake=platform();fake.picks={br_a};auto list=rom_list(us_a,{});
        check(choose_rom(fake,list,false)==CartridgeKind::brazilian && list==rom_list(us_a,br_a),"the other version is added beside");
        check(fake.saves==std::vector<RomList>{rom_list(us_a,br_a)},"and remembered");
    }
    {
        auto fake=platform();fake.picks={us_b};auto list=rom_list(us_a,br_a);
        check(choose_rom(fake,list,false)==CartridgeKind::us_rev_a && list==rom_list(us_b,br_a),"the same version is replaced");
    }
    {
        auto fake=platform();fake.picks={bad};fake.answers={false};auto list=rom_list(us_a,{});
        check(!choose_rom(fake,list,false) && list==rom_list(us_a,{}) && fake.saves.empty(),"Back after an unsupported file changes nothing");
        check(fake.give_ups==std::vector<std::string>{"Back"},"the start screen offers Back");
        fake.picks.push_back(std::nullopt);
        check(!choose_rom(fake,list,false) && fake.saves.empty(),"cancel from the start screen changes nothing");
    }
    {
        const std::filesystem::path relative="relative.sms";
        auto fake=platform();fake.picks={relative};fake.roms[relative]=CartridgeKind::us_rev_a;
        RomList list;
        check(choose_rom(fake,list,true) && list.us && list.us->is_absolute(),"the remembered path is absolute");
    }
    check(primary_rom(rom_list(us_a,br_a))==us_a && primary_rom(rom_list({},br_a))==br_a,"the font comes from the US ROM when there is one");
    refuses([] { primary_rom({}); },"no font without a ROM");
}
void sound_launcher_flow() {
    {
        auto fake=platform();fake.picks={jp_a,std::nullopt};
        check(!prepare_launcher(fake) && fake.picked==2 && fake.saves.empty(),
              "JP alone continues to the native picker and cannot open the start screen");
        check(fake.sound_saves==std::vector{jp_a} && fake.notices==std::vector{UiText::sound_rom_needs_game},
              "JP alone is remembered when the follow-up picker is cancelled");
    }
    {
        auto fake=platform();fake.picks={jp_a,br_a};
        check(prepare_launcher(fake)==rom_list({},br_a) && fake.saves==std::vector{rom_list({},br_a)},
              "picking Japanese first and Brazilian next enables only the Brazilian game");
        check(fake.sound_saves==std::vector{jp_a},"the Brazilian pick does not redo or overwrite the sound record");
    }
    {
        auto fake=platform();fake.picks={jp_a,jp_b};
        auto list=rom_list(us_a,br_a);
        check(choose_rom(fake,list,false)==CartridgeKind::japanese_sound &&
              choose_rom(fake,list,false)==CartridgeKind::japanese_sound,
              "the launcher accepts a Japanese add or replacement beside both playable ROMs");
        check(list==rom_list(us_a,br_a) && fake.saves.empty() && fake.sound_saves==std::vector{jp_a,jp_b},
              "adding or replacing the sound ROM never rewrites the playable list");
    }
    {
        auto fake=platform();fake.stored.list=rom_list(us_a,br_a);
        fake.roms[us_a]=CartridgeKind::japanese_sound;
        check(prepare_launcher(fake)==rom_list({},br_a) && fake.sound_saves.empty(),
              "a Japanese file replacing a remembered playable path never becomes a game or registers itself");
    }
}
void import_failures() {
    Temporary temp;
    const auto folder=temp.path/"roms";
    std::filesystem::create_directories(folder);
    const auto canonical=folder/"phantasy-star-us-rev-a.sms";
    write_file(canonical,"previous");
    write_file(folder/".import.sms","interrupted");
    {
        RomImport stage(temp.path);
        const auto sms=stage.staging_file(".sms"),zip=stage.staging_file(".zip");
        check(!std::filesystem::exists(sms),"startup removes the abandoned import");
        write_file(sms,"partial");
        refuses([&]{ RomImport other(temp.path); },"overlapping pick cannot clear a live stage");
        check(read_file(sms)=="partial","live staged data survived concurrent pick");
        refuses([&]{stage.publish(sms);},"short pick rejected");
        write_file(sms,std::string(512*1024+1,'x'));
        refuses([&]{stage.publish(sms);},"overlong pick rejected");
        write_file(sms,std::string(512*1024,'x'));
        refuses([&]{stage.publish(sms);},"unknown digest rejected");
        write_file(zip,"archive");
        refuses([&]{stage.publish(zip);},"zip rejected");
        refuses([&]{stage.publish(canonical);},"only reserved staging files can be published");
        refuses([&]{stage.staging_file("../rom.sms");},"untrusted suffix refused");
    }
    check(!std::filesystem::exists(folder/".import.sms") && !std::filesystem::exists(folder/".import.zip") &&
          read_file(canonical)=="previous","failed imports leave the canonical file intact");
}
// Needs the player's ROM: every label is in that ROM's font, the screen draws,
// and a copy in a non-ASCII folder is identified.
int rom_checks(const std::filesystem::path& rom,std::string_view version) {
    if (rom.empty() || !std::filesystem::exists(rom)) return 77;
    const auto expected=version=="us" ? RomVersion::us_rev_a : RomVersion::brazilian;
    const auto loaded=load_rom(rom);
    check(loaded.version==expected,"wrong ROM for this test");
    const auto automatic=load_session_roms(rom,{},LanguagePreference::native);
    check(automatic.source_version==expected && automatic.active==native_language(expected) && !automatic.language_unavailable,
          "automatic selects the available primary ROM language");
    const auto unavailable=expected==RomVersion::us_rev_a ? LanguagePreference::portuguese : LanguagePreference::english;
    const auto fallback=load_session_roms(rom,{},unavailable);
    check(fallback.active==native_language(expected) && fallback.language_unavailable && fallback.preference==unavailable,
          "unavailable language falls back and retains the saved preference");
    const RomFont font(*loaded.rom);
    for (const auto action:{A::play,A::choose,A::controls,A::language,A::open_saves,A::quit})
        for (const char c:std::string(StartScreen::label(action))) check(font.supports(c),"every start screen label is in the ROM font");
    for (const char c:StartScreen::footer()) check(font.supports(c),"the footer is in the ROM font");
    std::vector<std::uint32_t> pixels(256*192);
    for (const auto& list:{rom_list(ROOT_C "us.sms",{}),rom_list({},ROOT_C "br.sms"),rom_list(ROOT_C "us.sms",ROOT_C "br.sms")}) {
        StartScreen screen(list);screen.update(neutral(),0);
        for (std::size_t i=0;i<screen.entries().size();++i) {
            std::fill(pixels.begin(),pixels.end(),0xff123456);
            screen.render(pixels,font);
            check(std::all_of(pixels.begin(),pixels.end(),[](auto p) { return p==0xff000000 || p==0xffffffff || p==0xffaaaaaa; }),
                  "the screen is black with a white window and text and a grey footer");
            check(std::count(pixels.begin(),pixels.end(),0xffaaaaaa)>0,"the footer is drawn");
            if (screen.entries().size()==6)
                check(std::all_of(pixels.begin()+152*256,pixels.begin()+160*256,[](auto p) { return p==0xff000000; }),"six entries end above the version window");
            // The version in its own window (milestone 12), centred on its middle row.
            {
                std::vector<std::uint32_t> expected(256*192,0xff000000);
                menu_style::window(expected,font,version_window);
                const auto version=StartScreen::footer();
                menu_style::text(expected,font,(32-int(version.size()))/2,version_window.row+1,version,0xffaaaaaa);
                for (int y=8*version_window.row;y<8*(version_window.row+version_window.height);++y)
                    for (int x=0;x<256;++x) check(pixels[y*256+x]==expected[y*256+x],"the version window");
                check(std::all_of(pixels.begin()+184*256,pixels.end(),[](auto p) { return p==0xff000000; }),"nothing under the version window");
            }
            screen.update(press(&MenuInput::down),double(2*i+1));screen.update(neutral(),double(2*i+2));
        }
    }
    Temporary folder;
    const auto copy=folder.path/std::filesystem::path(u8"\u00e7\u00e3o \u65e5\u672c")/std::filesystem::path(u8"Phantasy Star \u00e9.sms");
    std::filesystem::create_directory(copy.parent_path());
    std::filesystem::copy_file(rom,copy);
    RomImport stage(folder.path);
    const auto staged=stage.staging_file(".sms");
    struct Picker : FakePlatform {
        RomImport& import;
        explicit Picker(RomImport& stage):import(stage) {}
        ImportedRom import_picked(const std::filesystem::path& path) override { return import.publish(path); }
    } picker(stage);
    const auto permanent=staged.parent_path()/(expected==RomVersion::us_rev_a ? "phantasy-star-us-rev-a.sms" : "phantasy-star-brazil.sms");
    for (int attempt=0;attempt<2;++attempt) {
        std::filesystem::copy_file(copy,staged);
        picker.picks.push_back(staged);
        RomList list;
        const auto chosen=choose_rom(picker,list,true);
        check(chosen && playable_version(*chosen)==expected && picker.saves.back().get(expected)==permanent &&
              !std::filesystem::exists(staged),"picker remembers the published copy on first import and replacement");
    }
    for (auto language:{Language::english,Language::portuguese}) {
        for (Action action:{Action::button1,Action::button2,Action::pause,Action::speed,Action::options,Action::map}) {
            for (unsigned speed:{1u,2u,4u}) {
                std::vector<std::uint32_t> texture(56*24);
                draw_touch_button(font,texture,56,action,language,speed,false);
                check(std::count(texture.begin(),texture.end(),menu_style::white)>0,"localized ROM glyphs are visible");
                check(std::count(texture.begin(),texture.end(),menu_style::grey)>0,"cartridge border is visible");
                const auto idle=texture;
                draw_touch_button(font,texture,56,action,language,speed,true);
                for (std::size_t i=0;i<idle.size();++i)
                    check(texture[i]==(idle[i]==menu_style::black ? menu_style::black : menu_style::yellow),
                          "pressed button highlights the same border and glyph pixels");
                for (unsigned y=0;y<8;++y) for (unsigned x=0;x<8;++x)
                    check((texture[y*56+x]==menu_style::yellow)==bool(font.window_tiles()[1][y]&(1u<<(7-x))),
                          "touch texture corner matches the decoded cartridge tile at its own stride");
            }
        }
    }
    {
        // The cross: the cartridge cursor (window tile 0 right of its border) as four arrows.
        const auto& cursor=font.window_tiles()[0];
        int lit=0,cx=8,cy=8;
        for (int y=0;y<8;++y) for (int x=3;x<8;++x) if (cursor[y]&(1u<<(7-x))) { ++lit; cx=std::min(cx,x); cy=std::min(cy,y); }
        check(lit>0,"the cartridge window tiles hold a menu cursor");
        std::vector<std::uint32_t> idle(72*72);
        draw_touch_cross(font,idle,Action::count);
        check(std::count(idle.begin(),idle.end(),menu_style::white)==4*9*lit &&
              std::count(idle.begin(),idle.end(),menu_style::yellow)==0,"four idle arrows of cursor pixels at three times");
        auto grey=[&](int x,int y){return idle[y*72+x]==menu_style::grey;};
        for (int y=0;y<72;++y) for (int x=0;x<72;++x) {
            const bool arm=(x>=24 && x<48) || (y>=24 && y<48);
            check((idle[y*72+x]!=0)==arm,"the cross is opaque on its arms and centre only");
            check(grey(x,y)==grey(71-x,y) && grey(x,y)==grey(x,71-y) && grey(x,y)==grey(y,x),"the cross border is symmetric");
        }
        for (unsigned y=0;y<8;++y) for (unsigned x=0;x<8;++x)
            check(grey(24+x,y)==bool(font.window_tiles()[1][y]&(1u<<(7-x))),"the up arm starts with the decoded cartridge corner");
        // The right arrow is the cursor itself, the left one its mirror image,
        // and the down and up ones the same two turned.
        int ax=72,ay=72;
        for (int y=24;y<48;++y) for (int x=48;x<72;++x) if (idle[y*72+x]==menu_style::white) { ax=std::min(ax,x); ay=std::min(ay,y); }
        auto white=[&](int x,int y){return x>=0 && x<72 && y>=0 && y<72 && idle[y*72+x]==menu_style::white;};
        for (int y=0;y<24;++y) for (int x=0;x<24;++x) {
            const int tx=cx+x/3,ty=cy+y/3;
            const bool want=tx<8 && ty<8 && (cursor[ty]&(1u<<(7-tx)));
            check(white(ax+x,ay+y)==want && white(71-ax-x,ay+y)==want,"right and left arrows are the cursor and its mirror");
            check(white(ay+y,ax+x)==want && white(ay+y,71-ax-x)==want,"down and up arrows are the cursor turned");
        }
        for (Action held:{Action::up,Action::down,Action::left,Action::right}) {
            std::vector<std::uint32_t> pressed(72*72);
            draw_touch_cross(font,pressed,held);
            const int x0=held==Action::left ? 0 : held==Action::right ? 48 : 24,y0=held==Action::up ? 0 : held==Action::down ? 48 : 24;
            for (int y=0;y<72;++y) for (int x=0;x<72;++x) {
                const bool own=white(x,y) && x>=x0 && x<x0+24 && y>=y0 && y<y0+24;
                check(pressed[y*72+x]==(own ? menu_style::yellow : idle[y*72+x]),"only the held arrow turns yellow");
            }
        }
    }
    check(identify_rom(copy)==expected && load_rom(copy).version==expected,"a ROM in a non-ASCII folder is identified and loaded");
    std::filesystem::remove(copy);
    check(identify_rom(permanent)==expected,"import survives removal of the source document");
    std::cout<<"Start screen ("<<version<<"): labels and footer in the ROM font, 3 lists rendered at every cursor position, non-ASCII ROM path identified.\n";
    return 0;
}
}
int main(int argc,char** argv) {
    try {
        if (argc==3) return rom_checks(argv[1],argv[2]);
        rom_list_round_trip(); rom_list_rejects(); rom_list_crlf(); rom_list_unicode(); rom_list_storage(); rom_list_corrupt(); rom_list_directory();
        start_screen_entries(); randomizer_entry_and_screen(); start_screen_input(); launcher_flow(); sound_launcher_flow(); import_failures();
        std::cout<<"Launcher and ROM staging checks passed (no SDL or ROM).\n"; return 0;
    } catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
