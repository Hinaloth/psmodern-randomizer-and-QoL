// SPDX-License-Identifier: GPL-3.0-or-later
#include "oracle/native_machine.h"
#include "app/frame_driver.h"
#include "app/options_menu.h"
#include "rom/sha256.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <cstdlib>
using namespace psmodern;
using namespace psmodern::app;
namespace {
using enum WidescreenMode;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
template<class F>void refuses(F operation){bool refused=false;try{operation();}catch(const std::exception&){refused=true;}check(refused,"invalid input accepted");}
struct Temporary {
 std::filesystem::path path=std::filesystem::temp_directory_path()/("psmodern-options-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 Temporary(){std::filesystem::create_directories(path);}~Temporary(){test::remove_temporary_folder(path);}
};
std::shared_ptr<Memory::Rom> program(){auto rom=std::make_shared<Memory::Rom>(512*1024,0);(*rom)[0]=0xc3;(*rom)[1]=0xaf;(*rom)[0xaf]=0xc3;(*rom)[0xb0]=0xaf;(*rom)[0x100]=0xc3;(*rom)[0x102]=1;return rom;}
void change(Memory& memory,unsigned value){memory.write(0xfffc,8);memory.write(0x8000,value);}
std::string read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void codec(){
 const std::string a(64,'a'),b(64,'b'),c(64,'c');
 SettingsImage image{{a,{100,100}},SettingsRecord{b,{50,400}},SettingsRecord{c,{0,200}}};
 const auto text=write_settings(image);check(parse_settings(text)==image,"settings round trip");
 check(image.matching(a)==game::Options{} && image.matching(b)==game::Options{50,400} && image.matching(c)==game::Options{0,200},"digest selection");
 image.pending->digest=a;image.backup->digest=a;check(image.matching(a)==game::Options{50,400},"pending wins digest tie");
 image.pending.reset();check(image.matching(a)==game::Options{},"committed wins backup tie");
 refuses([&]{parse_settings("");});refuses([&]{parse_settings("psmodern-options 2\n");});refuses([&]{parse_settings(text+"junk\n");});
 refuses([&]{parse_settings("psmodern-options 4\ncommitted "+a+" 100 100 0 0\npending -\nbackup -\n");});
 {
  const auto legacy="psmodern-options 4\ncommitted "+a+" 25 400 1 0 1\npending "+b+" 50 100 0 1 0\nbackup "+c+" 0 200 1 0 1\n";
  SettingsImage expected{{a,{25,400},true,off},SettingsRecord{b,{50,100},false,on},SettingsRecord{c,{0,200},true,off}};
  const auto migrated=parse_settings(legacy);
  check(migrated==expected,"retired preference leaves all other settings intact");
  check(write_settings(migrated).starts_with("psmodern-options 3\n") && parse_settings(write_settings(migrated))==expected,"legacy settings save in the widescreen format");
  const auto narrow=parse_settings("psmodern-options 4\ncommitted "+a+" 0 100 0 0 1\npending -\nbackup -\n");
  check(write_settings(narrow)=="psmodern-options 2\ncommitted "+a+" 0 100 0\npending -\nbackup -\n","legacy settings without widescreen return to format 2");
  refuses([&]{parse_settings("psmodern-options 4\ncommitted "+a+" 100 100 0 0 2\npending -\nbackup -\n");});
 }
 // A saved 25 (the recommended encounter rate) and an older saved 50 are both valid; 24 is not.
 {
  SettingsImage rates{{a,{25,400},false},SettingsRecord{b,{50,400},false},std::nullopt};
  check(parse_settings(write_settings(rates))==rates,"25 and 50 both round trip");
  refuses([&]{parse_settings("psmodern-options 2\ncommitted "+a+" 24 400 0\npending -\nbackup -\n");});
 }
 // Format 7 also protects new EXP values; earlier formats read as "same as experience".
 {
  SettingsImage split{{a,{25,200,800},true,on,InterfaceMode::enhanced},SettingsRecord{b,{50,400},false},std::nullopt};
  const auto written=write_settings(split);
  check(written=="psmodern-options 7\ncommitted "+a+" 25 200 1 1 1 800\npending "+b+" 50 400 0 0 0 0\nbackup -\n","format 7 records");
  check(parse_settings(written)==split && parse_settings(written).committed.automap.value==AutomapMode::button,"legacy On");
  for(int row=0;row<3;++row) {
   auto radar=split;radar.backup=SettingsRecord{c,{}};
   (row==0 ? radar.committed : row==1 ? *radar.pending : *radar.backup).automap=AutomapMode::side;
   const auto bytes=write_settings(radar);
   check(bytes.starts_with("psmodern-options 8\n") && parse_settings(bytes)==radar,"Side in any row");
  }
  for(auto token:{"7 2","8 3","8 02"}) {
   std::string bad=token;
   refuses([&]{parse_settings("psmodern-options "+bad.substr(0,1)+"\ncommitted "+a+" 25 200 "+bad.substr(2)+" 1 1 800\npending -\nbackup -\n");});
  }
  check(parse_settings("psmodern-options 6\ncommitted "+a+" 25 300 1 1 1\npending -\nbackup -\n").committed.options.meseta_percent==
        game::meseta_follows_experience,"format 6 meseta follows experience");
  split.committed.options.meseta_percent=game::meseta_follows_experience;
  check(write_settings(split).starts_with("psmodern-options 6\n"),"no separate meseta keeps format 6");
  refuses([&]{parse_settings("psmodern-options 7\ncommitted "+a+" 25 200 1 1 1 300\npending -\nbackup -\n");});
  // Without a meseta rate a 7 row is the randomizer branch's former format 7.
  check(parse_settings("psmodern-options 7\ncommitted "+a+" 25 200 1 1 1\npending -\nbackup -\n").committed.options.meseta_percent==
        game::meseta_follows_experience,"a 7 row without meseta reads as the branch's former 7");
  refuses([&]{parse_settings("psmodern-options 7\ncommitted "+a+" 25 200 1 1 1 800 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 9\ncommitted "+a+" 25 200 1 1 1 800\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 8\ncommitted "+a+" 25 200 1 1 1 800 2\npending -\nbackup -\n");});
  for(auto rate:{game::Options{100,150},game::Options{100,300},game::Options{100,100,100}}) {
   split.backup=SettingsRecord{c,{},false};
   for(auto* record:{&split.committed,&*split.pending,&*split.backup}) {
    const auto old=record->options;
    record->options=rate;
    const auto text=write_settings(split);
    check(text.starts_with("psmodern-options 7\n") && parse_settings(text)==split,"every incompatible row requires v7");
    record->options=old;
    check(write_settings(split).starts_with("psmodern-options 6\n"),"compatible again");
   }
  }
 }
 // Format 2 is written while no record has widescreen on; the automap switch sits beside the options.
 check(text.rfind("psmodern-options 2\n",0)==0,"settings are written as format 2");
 {
  SettingsImage with_map{{a,{50,400},true},SettingsRecord{b,{0,200},false},std::nullopt};
  const auto written=write_settings(with_map);
  check(written=="psmodern-options 2\ncommitted "+a+" 50 400 1\npending "+b+" 0 200 0\nbackup -\n","format 2 records");
  check(parse_settings(written)==with_map && parse_settings(written).select(a)->automap && !parse_settings(written).select(b)->automap,"format 2 round trip keeps the automap switch");
  // Format 1 (release 0.1.0) reads as automap off.
  const auto old=parse_settings("psmodern-options 1\ncommitted "+a+" 50 400\npending -\nbackup "+c+" 0 200\n");
  check(old.committed==SettingsRecord{a,{50,400},false} && old.backup==SettingsRecord{c,{0,200},false},"format 1 reads with automap off");
  check(write_settings(old).rfind("psmodern-options 2\n",0)==0,"format 1 is rewritten as format 2");
  for(const auto& token:{std::string("2"),std::string("01"),std::string("-1"),std::string("on"),std::string("")}) {
   auto bad="psmodern-options 2\ncommitted "+a+" 50 400 "+token+"\npending -\nbackup -\n";
   refuses([&]{parse_settings(bad);});
  }
  refuses([&]{parse_settings("psmodern-options 2\ncommitted "+a+" 50 400 1 1\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 1\ncommitted "+a+" 50 400 1\npending -\nbackup -\n");});
 }
 // Format 3 (milestone 10): the widescreen token. Formats 1 and 2 read as off;
 // format 2 stays the written format until some record has widescreen on.
 {
  const auto old2=parse_settings("psmodern-options 2\ncommitted "+a+" 50 400 1\npending -\nbackup "+c+" 0 200 0\n");
  check(old2.committed.widescreen==off && old2.backup->widescreen==off && old2.committed.automap,"format 2 reads with widescreen off");
  check(parse_settings("psmodern-options 1\ncommitted "+a+" 50 400\npending -\nbackup -\n").committed.widescreen==off,"format 1 reads with widescreen off");
  check(write_settings(old2).rfind("psmodern-options 2\n",0)==0 && write_settings(old2).find(" 0 0\n")==std::string::npos,"widescreen off keeps format 2 for release 0.4.0");
  for(int slot=0;slot<3;++slot) {
   SettingsImage wide{{a,{50,400},true,slot==0 ? on : off},SettingsRecord{b,{0,200},false,slot==1 ? on : off},SettingsRecord{c,{100,100},true,slot==2 ? on : off}};
   const auto written=write_settings(wide);
   check(written.rfind("psmodern-options 3\n",0)==0,"any widescreen record writes format 3");
   check(parse_settings(written)==wide,"format 3 round trip");
  }
  SettingsImage wide{{a,{50,400},true,on},SettingsRecord{b,{0,200},false,off},std::nullopt};
  check(write_settings(wide)=="psmodern-options 3\ncommitted "+a+" 50 400 1 1\npending "+b+" 0 200 0 0\nbackup -\n","format 3 records");
  check(write_settings(parse_settings(write_settings(wide)))==write_settings(wide),"format 3 is stable");
  for(const auto& token:{std::string("2"),std::string("01"),std::string("-1"),std::string("on"),std::string("")})
   refuses([&]{parse_settings("psmodern-options 3\ncommitted "+a+" 50 400 1 "+token+"\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 3\ncommitted "+a+" 50 400 1\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 3\ncommitted "+a+" 50 400 1 0 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 3\ncommitted "+a+" 50 400 1 1\npending "+b+" 0 200 0\nbackup -\n");});
 }
 // A lone FILL in any record upgrades the whole file, even a backup
 // that does not match the current SRAM. The other two tokens stay binary.
 const std::array slot_names{"lone committed FILL writes format 5","lone pending FILL writes format 5","lone backup FILL writes format 5"};
 for(unsigned slot=0;slot<slot_names.size();++slot) {
  const SettingsImage fill_image{{a,{50,400},true,slot==0 ? fill : off},
   SettingsRecord{b,{0,200},false,slot==1 ? fill : off},SettingsRecord{c,{100,100},true,slot==2 ? fill : off}};
  const auto written=write_settings(fill_image);
  check(written.starts_with("psmodern-options 5\n"),slot_names[slot]);
  check(parse_settings(written)==fill_image,"format 5 keeps FILL in the written slot");
 }
 const auto mixed_rows="committed "+a+" 50 400 1 0\npending "+b+" 0 200 0 2\nbackup "+c+" 100 100 1 1\n";
 const SettingsImage mixed{{a,{50,400},true,off},SettingsRecord{b,{0,200},false,fill},SettingsRecord{c,{100,100},true,on}};
 check(write_settings(mixed)=="psmodern-options 5\n"+mixed_rows,"mixed format 5 writes exact tokens");
 auto decoded=parse_settings("psmodern-options 5\n"+mixed_rows);
 check(decoded.select(a)==mixed.committed && decoded.select(b)==mixed.pending && decoded.select(c)==mixed.backup,"format 5 digest selection");
 decoded.committed.digest=b;decoded.backup->digest=b;
 check(decoded.select(b)->widescreen==fill,"format 5 pending beats committed and backup");
 decoded.pending.reset();
 check(decoded.select(b)->widescreen==off,"format 5 committed beats backup");
 for(const auto token:{"","3","02","-1","fill","2 0"})
  refuses([&]{parse_settings("psmodern-options 5\ncommitted "+a+" 50 400 1 "+token+"\npending -\nbackup -\n");});
 refuses([&]{parse_settings("psmodern-options 4\ncommitted "+a+" 50 400 1 2 0\npending -\nbackup -\n");});
 auto full="psmodern-options 5\n"+mixed_rows;
 const auto end_of_committed=full.find('\n',full.find('\n')+1);
 full.insert(end_of_committed,1024-full.size(),' ');
 check(parse_settings(full)==mixed,"format 5 accepts exactly 1024 bytes");
 full.insert(end_of_committed,1,' ');
 refuses([&]{parse_settings(full);});
 for(const auto& bad:{std::string("-4294967196"),std::string("+100"),std::string("4294967396"),std::string("100x")}) {
  auto invalid=text;invalid.replace(invalid.find("100"),3,bad);refuses([&]{parse_settings(invalid);});
 }
 for(std::size_t length=0;length<text.size()-1;++length)refuses([&]{parse_settings(text.substr(0,length));});
 image.committed.digest="x";refuses([&]{write_settings(image);});
}
void interface_codec() {
 const std::string a(64,'a'),b(64,'b'),c(64,'c');
 SettingsImage image{{a,{},true,fill},SettingsRecord{b,{25,400},false,on},SettingsRecord{c,{50,200},false,off}};
 for(auto* record:{&image.committed,&*image.pending,&*image.backup}) {
  record->interface_preference=InterfaceMode::enhanced;
  auto text=write_settings(image);
  check(text.starts_with("psmodern-options 6\n") && parse_settings(text)==image,"any enhanced record retains format 6 alongside FILL");
  record->interface_preference=InterfaceMode::original;
  check(write_settings(image).starts_with("psmodern-options 5\n"),"without enhanced references FILL returns to release 1.4.0 format");
 }
 for(auto token:{"","-1","2","01","1 0"})
  refuses([&]{parse_settings("psmodern-options 6\ncommitted "+a+" 100 100 1 2 "+token+"\npending -\nbackup -\n");});
}
void interface_persistence() {
 Temporary t;Memory::CartridgeRam initial{};initial[0]=33;
 const auto path=t.path/save_name(RomVersion::us_rev_a);atomic_save(path,initial);
 const auto original=InterfaceMode::original,enhanced=InterfaceMode::enhanced;
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(!store.choose({},false,fill,enhanced,initial),"apply ENHANCED");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(!store.choose({25,400},true,initial) && store.interface_preference()==enhanced && store.widescreen_preference()==fill,
        "lazy automap-only Apply keeps both saved presentation choices");
  check(!store.choose({50,400},initial) && store.interface_preference()==enhanced,"rates-only Apply keeps the interface");
  check(!store.choose({},false,off,original,initial),"apply ORIGINAL");
  Memory memory(program(),initial);change(memory,44);
  check(!store.flush(memory),"stage interface with the new SRAM digest");
  const auto file=read(store.settings_path());const auto records=parse_settings(file);
  check(file.starts_with("psmodern-options 6\n") && records.committed.interface_preference==original &&
        records.pending->interface_preference==original && records.backup->interface_preference==enhanced,"backup alone retains format 6");
  check(parse_settings(read(store.settings_path().string()+".bak")).select(sha256(initial))->interface_preference==enhanced,"backup pair recovers ENHANCED");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(!store.choose({},false,store.load()) && store.interface_preference()==original &&
        read(store.settings_path()).starts_with("psmodern-options 2\n"),"rotating out the backup restores downgrade-compatible format 2");
 }
 for(const auto script:all_scripts)
  check(resolve_interface(original,script,false)==enhanced && resolve_interface(enhanced,script,true)==original,
        "script and recording overrides are independent of saved interface preference");
}
void settings_durability() {
 Temporary t;Memory::CartridgeRam initial{};
 bool fail_before=false,fail_after=false;
 auto writer=[&](const auto& path,const auto& text) {
  if(fail_before)throw std::runtime_error("write failed before rename");
  atomic_settings(path,text);
  if(fail_after && path.extension()==".options")throw PublishedWithoutSync("injected directory flush failure");
 };
 SaveStore store(t.path,RomVersion::us_rev_a,atomic_save,writer);
 const auto enhanced=InterfaceMode::enhanced,original=InterfaceMode::original;
 check(!store.choose({},false,off,original,initial),"publish original settings");
 fail_before=true;
 check(store.choose({25,400},true,fill,enhanced,initial).has_value() && !store.durability_warning() &&
       store.interface_preference()==original && parse_settings(read(store.settings_path())).committed.interface_preference==original,
       "a pre-rename failure changes neither disk nor live preferences");
 fail_before=false;fail_after=true;
 check(!store.choose({25,400},true,fill,enhanced,initial) && store.durability_warning() &&
       store.interface_preference()==enhanced && store.preferences()==game::Options{25,400} &&
       parse_settings(read(store.settings_path())).committed.interface_preference==enhanced,
       "a post-rename failure applies the visible record and raises a durability warning");
 Memory memory(program(),initial);
 check(store.flush(memory,true).has_value() && store.durability_warning(),"exit retries a settings-only directory flush and reports persistent uncertainty");
 fail_after=false;
 check(!store.flush(memory,true) && !store.durability_warning() && !std::filesystem::exists(store.path()),"successful durability retry clears the warning without touching SRAM");
 fail_after=true;change(memory,22);
 check(store.flush(memory).has_value() && memory.cartridge_ram_dirty() && store.load()==initial,"an uncertain staged companion delays SRAM publication");
 fail_after=false;check(!store.flush(memory) && !memory.cartridge_ram_dirty() && store.load()[0]==22,"staging retries the visible pending digest");
}
void persistence(){
 Temporary t;Memory::CartridgeRam initial{};initial[8]=19;const auto name=t.path/save_name(RomVersion::us_rev_a);atomic_save(name,initial);
 // A request made before the settings are loaded survives the lazy load inside choose().
 {
  Temporary lazy;atomic_save(lazy.path/save_name(RomVersion::us_rev_a),initial);
  {
   SaveStore store(lazy.path,RomVersion::us_rev_a);store.request_widescreen(fill);
   check(!store.choose({50,400},true,initial) && store.widescreen_preference()==fill && store.automap_preference(),"widescreen request survives the lazy settings load");
  }
  SaveStore again(lazy.path,RomVersion::us_rev_a);again.load_preferences(again.load());check(again.widescreen_preference()==fill,"lazily requested widescreen persisted");
 }
 std::filesystem::path sidecar;
 {
  SaveStore store(t.path,RomVersion::us_rev_a);sidecar=store.settings_path();
  check(store.load_preferences(store.load())==game::Options{},"missing metadata original");
  check(!store.choose({50,400},initial),"settings-only apply");check(read(name).size()==8192 && store.load()==initial && store.writes()==0,"settings-only raw unchanged");
  check(!store.choose({0,200},initial),"second settings-only apply");
  check(!store.automap_preference() && !store.choose({0,200},true,initial) && store.automap_preference(),"automap switch applied beside the options");
  check(!store.choose({0,200},initial) && store.automap_preference(),"applying options alone keeps the automap switch");
  check(store.widescreen_preference()==off && read(sidecar).rfind("psmodern-options 2\n",0)==0,"widescreen off keeps the file format 2");
  store.request_widescreen(on);check(store.widescreen_preference()==off,"a requested switch is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.widescreen_preference()==on && read(sidecar).rfind("psmodern-options 3\n",0)==0,"widescreen applied beside the options, file written as format 3");
  check(!store.choose({0,200},initial) && store.widescreen_preference()==on && store.automap_preference(),"applying options alone keeps the widescreen switch");
  store.request_widescreen(off);check(!store.choose({0,200},true,initial) && store.widescreen_preference()==off && read(sidecar).rfind("psmodern-options 2\n",0)==0,"widescreen off again returns to format 2");
  store.request_widescreen(on);check(!store.choose({0,200},true,initial),"widescreen on for the restart");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{0,200} && store.automap_preference() && store.widescreen_preference()==on,"automap and widescreen switches survive restart");
  check(!store.choose({0,200},AutomapMode::side,store.load()),"apply Side");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(store.load_preferences(store.load())==game::Options{0,200} &&
        store.automap_preference().value==AutomapMode::side,"Side survives restart");
  store.request_widescreen(off);
  check(!store.choose({0,200},false,store.load()) && !store.automap_preference(),"automap off applied");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{0,200} && !store.automap_preference(),"settings restart");
  Memory memory(program(),initial);change(memory,7);check(!store.flush(memory),"raw with settings");
  change(memory,8);check(!store.flush(memory),"second raw with settings");change(memory,9);check(!store.flush(memory),"third raw with settings");
  auto backup=store.path();backup+=".bak";check(read(backup)==std::string(reinterpret_cast<const char*>(initial.data()),initial.size()),"session backup raw");
  check(!store.choose({50,400},memory.cartridge_ram()),"settings after several saves");
 }
 // Restore only raw backup: the persistent backup association survives later
 // writes, explicit choices, process restart and retired committed records.
 auto backup=name;backup+=".bak";std::filesystem::copy_file(backup,name,std::filesystem::copy_options::overwrite_existing);
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{0,200},"restored session backup association");
 }
 // Importing different raw bytes has no recognized association.
 initial[4]=88;atomic_save(name,initial);const auto evidence=read(sidecar);
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{} && store.settings_warning(),"mismatch original and warning");
  Memory memory(program(),initial);change(memory,33);check(!store.flush(memory),"mismatch does not block raw saves");
  check(read(sidecar)==evidence,"mismatched companion preserved");
  check(!store.choose({50,400},memory.cartridge_ram()),"explicit action resolves mismatch");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{50,400},"resolved settings restart");
 }
 // Malformed/unsupported/oversized/non-file evidence stays untouched while
 // normal raw SRAM saves continue; explicit Apply to a directory still fails.
 for(const auto& bad:{std::string("invalid\n"),std::string("psmodern-options 99\n"),std::string(2048,'x')}) {
  {std::ofstream file(sidecar,std::ios::binary);file<<bad;}
  SaveStore store(t.path,RomVersion::us_rev_a);auto raw=store.load();check(store.load_preferences(raw)==game::Options{},"malformed original");
  Memory memory(program(),raw);change(memory,raw[0]+1);check(!store.flush(memory),"malformed metadata cannot block raw");check(read(sidecar)==bad,"malformed evidence unchanged");
 }
 std::filesystem::remove(sidecar);std::filesystem::create_directory(sidecar);
 {SaveStore store(t.path,RomVersion::us_rev_a);auto raw=store.load();store.load_preferences(raw);Memory memory(program(),raw);change(memory,raw[0]+1);check(!store.flush(memory),"directory companion raw save");check(store.choose({50,400},memory.cartridge_ram()).has_value(),"explicit directory refusal");}
}
void widescreen_rotation(){
 Temporary t;Memory::CartridgeRam initial{};initial[0]=1;
 const auto name=t.path/save_name(RomVersion::us_rev_a);
 atomic_save(name,initial);
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  store.request_widescreen(fill);
  check(!store.choose({50,400},true,initial),"write FILL before rotation");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(store.load_preferences(store.load())==game::Options{50,400} && store.widescreen_preference()==fill,"restart selects saved FILL");
  store.request_widescreen(on);
  check(!store.choose({0,200},false,initial),"apply ON over FILL");
  Memory memory(program(),initial);change(memory,2);check(!store.flush(memory),"stage ON for changed SRAM");
  const auto text=read(store.settings_path());const auto image=parse_settings(text);
  check(text.starts_with("psmodern-options 5\n") && image.committed.widescreen==on && image.pending->widescreen==on &&
        image.backup->widescreen==fill && image.backup->digest==sha256(initial),"backup alone keeps format 5 across a raw save");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(store.load_preferences(store.load())==game::Options{0,200} && store.widescreen_preference()==on,"new SRAM digest selects ON");
  store.request_widescreen(off);
  check(!store.choose({},false,store.load()) && read(store.settings_path()).starts_with("psmodern-options 3\n"),
        "rotating out FILL leaves format 3 with ON in backup");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);
  check(store.load_preferences(store.load())==game::Options{} && store.widescreen_preference()==off,"shared digest reloads original rates and Widescreen OFF");
  Memory memory(program(),store.load());change(memory,3);check(!store.flush(memory),"stage OFF after rotating ON out");
  check(read(store.settings_path()).starts_with("psmodern-options 2\n"),"rotating out ON leaves format 2");
 }
}
void failures(){
 for(unsigned phase=0;phase<4;++phase) {
  Temporary t;const auto name=t.path/save_name(RomVersion::us_rev_a);Memory::CartridgeRam original{};original[0]=44;atomic_save(name,original);
  bool failing=false;unsigned calls=0;auto metadata=[&](const auto& path,const auto& text){if(failing && calls++==phase)throw std::runtime_error("injected companion failure");atomic_settings(path,text);};
  bool raw_fail=false;auto writer=[&](const auto& path,const auto& image){if(raw_fail)throw std::runtime_error("injected SRAM failure");atomic_save(path,image);};
  {
   SaveStore store(t.path,RomVersion::us_rev_a,writer,metadata);store.load_preferences(store.load());check(!store.choose({50,400},original),"initial choice");
   Memory memory(program(),original);change(memory,45);failing=true;raw_fail=true;
   check(store.flush(memory).has_value() && memory.cartridge_ram_dirty() && store.load()==original,"failure preserves disk and dirty image");
   failing=false;raw_fail=false;check(!store.flush(memory) && !memory.cartridge_ram_dirty() && store.load()[0]==45,"failed publication retry");
  }
  {SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{50,400},"recovered staged options");}
 }
 Temporary t;SaveStore store(t.path,RomVersion::us_rev_a);auto zero=store.load();store.load_preferences(zero);
 check(!store.choose({50,400},zero) && !std::filesystem::exists(store.path()),"zero/no raw settings-only choice");
 Temporary equal;const auto name=equal.path/save_name(RomVersion::us_rev_a);atomic_save(name,zero);
 std::filesystem::path sidecar;
 {SaveStore same(equal.path,RomVersion::us_rev_a);sidecar=same.settings_path();same.load_preferences(same.load());check(!same.choose({50,400},zero),"equal digest first choice");check(!same.choose({0,200},zero),"equal digest second choice");}
 {SaveStore same(equal.path,RomVersion::us_rev_a);check(same.load_preferences(same.load())==game::Options{0,200},"equal digest loads latest choice");}
 auto companion_backup=sidecar;companion_backup+=".bak";std::filesystem::copy_file(companion_backup,sidecar,std::filesystem::copy_options::overwrite_existing);
 {SaveStore same(equal.path,RomVersion::us_rev_a);check(same.load_preferences(same.load())==game::Options{},"matching companion backup restores historical equal-digest choice");}
 Temporary blocked;auto backup_failure=[](const auto&,const auto&){throw std::runtime_error("metadata backup unavailable");};
 SaveStore failing(blocked.path,RomVersion::us_rev_a,atomic_save,backup_failure);Memory changed(program());change(changed,21);
 check(failing.flush(changed).has_value() && changed.cartridge_ram_dirty() && !std::filesystem::exists(failing.path()),"companion backup failure prevents raw publication");
 // A distinct raw-backup publication failure occurs after the companion
 // backup was published, before staging the main companion or live SRAM.
 Temporary raw_backup;const auto raw_name=raw_backup.path/save_name(RomVersion::us_rev_a);Memory::CartridgeRam original{};original[0]=44;atomic_save(raw_name,original);
 {SaveStore setup(raw_backup.path,RomVersion::us_rev_a);setup.load_preferences(setup.load());check(!setup.choose({50,400},original),"raw backup failure fixture settings");}
 auto obstructed=raw_name;obstructed+=".bak";std::filesystem::remove(obstructed);std::filesystem::create_directory(obstructed);
 auto main_companion=raw_name;main_companion+=".options";const auto before=read(main_companion);
 {
  SaveStore retry(raw_backup.path,RomVersion::us_rev_a);retry.load_preferences(retry.load());Memory memory(program(),original);change(memory,45);
  for(unsigned attempt=0;attempt<2;++attempt)check(retry.flush(memory).has_value() && memory.cartridge_ram_dirty() && retry.writes()==0 && retry.load()==original && read(main_companion)==before,"failed raw backup keeps live SRAM/main companion/dirty retry unchanged");
  for(const auto& item:std::filesystem::directory_iterator(raw_backup.path))check(item.path().filename().string().find(".tmp-")==std::string::npos,"raw backup failure cleans its temporary file");
  std::filesystem::remove(obstructed);check(!retry.flush(memory) && !memory.cartridge_ram_dirty() && retry.load()[0]==45,"raw backup publication retries after obstacle removal");
 }
 {SaveStore recovered(raw_backup.path,RomVersion::us_rev_a);check(recovered.load()[0]==45 && recovered.load_preferences(recovered.load())==game::Options{50,400},"raw backup failure recovery survives restart");}
}
void driver(){
 Temporary t;
 {
  FrameDriver driver(program(),SaveStore(t.path,RomVersion::us_rev_a));
  driver.machine().cpu().pc.uint16_value=0x100;
  check(!driver.choose_options({50,400}) && driver.options_pending() && driver.effective_options()==game::Options{},"Apply queued and durable");
  driver.run({});check(driver.options_pending(),"busy native path leaves old complete registry");
  check(!driver.choose_options({0,200}),"new Apply supersedes pending");
  driver.machine().cpu().pc.uint16_value=0xaf;driver.run({});check(!driver.options_pending() && driver.effective_options()==game::Options{0,200},"dispatcher activates newest choice");
  check(!driver.choose_options({50,400}) && !driver.power_cycle() && driver.effective_options()==game::Options{50,400},"F5 starts latest chosen settings");
  // The automap switch takes effect when applied and never makes routine
  // options pending; an unidentified image has no tracker, so no map.
  check(!driver.choose_options({50,400},true) && driver.automap_option() && !driver.options_pending(),"automap Apply never pending");
  check(!driver.automap_tracking() && !driver.automap_enabled() && !driver.request_menu(HostMenu::map),"no tracker without an identified image");
  check(!driver.choose_options({50,400},false) && !driver.automap_option(),"automap off applied");
 }
 // Milestone 14: the only restricted session left is recording mode.
 for(bool recording:{false,true}) {
  game::OptionOverrides overrides;overrides.experience=100;
  FrameDriver driver(program(),SaveStore(t.path,RomVersion::us_rev_a),overrides,recording);
  check(driver.configured_options()==game::Options{50,400},"stored preferences retained");
  check(driver.effective_options()==(recording?game::Options{}:game::Options{50,100}),"per-field explicit100 or restricted originals");
  change(driver.machine().memory(),recording?2:1);check(!driver.flush(),"session SRAM flush");
  if(recording)check(driver.choose_options({0,400}).has_value() && driver.choose_options({},true).has_value(),"restricted changes refused");
 }
 {
  FrameDriver recording(program(),SaveStore(t.path,RomVersion::us_rev_a),{},true);
  check(recording.effective_options()==game::Options{} && recording.configured_options()==game::Options{50,400},"recording forced original");
  change(recording.machine().memory(),3);check(!recording.flush(),"recording SRAM write");
 }
 {FrameDriver driver(program(),SaveStore(t.path,RomVersion::us_rev_a));check(driver.effective_options()==game::Options{50,400},"CLI and forced sessions never stored overrides");}
}
void widescreen_driver(){
 Temporary t;
 bool fail=false;
 auto writer=[&](const auto& path,const auto& text) {
  if(fail)throw std::runtime_error("injected settings write failure");
  atomic_settings(path,text);
 };
 {
  FrameDriver driver(program(),SaveStore(t.path,RomVersion::us_rev_a,atomic_save,writer));
  check(!driver.choose_options({},false,on),"apply ON before testing rollback");
  const auto previous=read(driver.store().settings_path());
  fail=true;
  check(driver.choose_options({50,400},AutomapMode::side,fill).has_value(),"failed FILL Apply reports a write error");
  check(!driver.automap_option() && !driver.store().automap_preference() &&
        driver.widescreen_option()==on && driver.chosen_options()==game::Options{} &&
        read(driver.store().settings_path())==previous,"failed FILL Apply preserves ON on disk and in the driver");
  fail=false;
  check(!driver.choose_options({},false) && driver.widescreen_option()==on,"failed FILL Apply restores the previous request");
  check(!driver.choose_options({},false,fill,InterfaceMode::enhanced),"FILL and ENHANCED retry succeeds");
  check(driver.interface_preference()==InterfaceMode::enhanced && driver.effective_interface()==InterfaceMode::original,
        "an interface Apply waits for verified Options return");
 }
 {
  FrameDriver restricted(program(),SaveStore(t.path,RomVersion::us_rev_a),{},true);
  check(restricted.store().widescreen_preference()==fill && restricted.widescreen_option()==off,"restricted mode forces OFF over persisted FILL");
  check(restricted.interface_preference()==InterfaceMode::enhanced && restricted.effective_interface()==InterfaceMode::original,
        "recording starts on the original interface with saved ENHANCED preserved");
  check(restricted.choose_options({},false,on).has_value(),"restricted mode refuses changing FILL");
 }
 {
  FrameDriver ordinary(program(),SaveStore(t.path,RomVersion::us_rev_a));
  check(ordinary.effective_interface()==InterfaceMode::enhanced,"saved ENHANCED starts before frame zero in ordinary play");
 }
}
// The encounter row visits 0, 25, 50, 100 and 200 in order, in both directions.
struct MenuRig {
 OptionsMenu menu;
 double now=0;
 explicit MenuRig(OptionsValues values={},LanguagePreference language=LanguagePreference::native) {
  menu.open(values,false,language);menu.update({},now++);
 }
 MenuAction tap(MenuInput input) {
  const auto action=menu.update(input,now++);
  menu.update({},now++);
  return action;
 }
 void gameplay() {tap({.down=true});tap({.down=true});tap({.accept=true});}
 void audiovisual() {tap({.down=true});tap({.accept=true});}
};
void encounter_choices() {
 MenuRig rig;
 rig.gameplay();
 for(unsigned expected:{200u,0u,25u,50u,100u}) {
  rig.tap({.right=true});check(rig.menu.draft().rates.encounter_percent==expected,"right walks the encounter choices");
 }
 for(unsigned expected:{50u,25u,0u,200u,100u}) {
  rig.tap({.left=true});check(rig.menu.draft().rates.encounter_percent==expected,"left walks the encounter choices");
 }
 MenuRig saved({.rates={50,400}});saved.gameplay();saved.tap({.left=true});
 check(saved.menu.draft().rates==game::Options{25,400},"old preferences retain their meaning");
}
void reward_choices() {
 MenuRig rig;
 rig.gameplay();rig.tap({.down=true});
 for(unsigned xp:{150u,200u,300u,400u,100u}) {
  rig.tap({.right=true});
  check(rig.menu.draft().rates==game::Options{100,xp} && game::meseta_rate(rig.menu.draft().rates)==xp,"linked reward");
 }
 rig.tap({.left=true});rig.tap({.down=true});
 for(unsigned money:{100u,200u,400u,800u,0u}) {
  rig.tap({.right=true});
  check(rig.menu.draft().rates==game::Options{100,400,money},"independent reward");
 }
 rig.tap({.left=true});rig.tap({.cancel=true});
 check(rig.menu.draft().rates==game::Options{},"cancel restores both rewards");
 Temporary t;
 {
  FrameDriver d(program(),SaveStore(t.path,RomVersion::us_rev_a));
  check(!d.choose_options({25,150,800}) && d.options_pending() && d.effective_options()==game::Options{},"rates queued");
  check(!d.power_cycle() && d.effective_options()==game::Options{25,150,800},"apply on reset");
 }
 for(bool recording:{false,true}) {
  game::OptionOverrides flags;flags.experience=300;
  FrameDriver d(program(),SaveStore(t.path,RomVersion::us_rev_a),flags,recording);
  check(d.effective_options()==(recording ? game::Options{} : game::Options{25,300,800}),"EXP override preserves fixed money");
 }
 game::OptionOverrides flags;flags.meseta=100;
 FrameDriver d(program(),SaveStore(t.path,RomVersion::us_rev_a),flags);
 check(d.effective_options()==game::Options{25,150,100},"explicit 100 overrides saved money only");
}
void navigation() {
 MenuRig rig;
 check(rig.tap({.accept=true})==MenuAction::language,"hub opens language picker");
 rig.menu.resume();rig.menu.update({},rig.now++);
 rig.tap({.up=true});
 check(rig.tap({.accept=true})==MenuAction::controls,"hub opens controls");
 rig.menu.resume();rig.menu.update({},rig.now++);
 check(rig.menu.page()==OptionsPage::home && rig.menu.selected()==4,"return keeps category focus");
 rig.tap({.up=true});rig.tap({.up=true});rig.tap({.accept=true});
 check(rig.menu.page()==OptionsPage::gameplay,"category opens Gameplay");
 // Encounters 200; Experience 150 then 200; Meseta 800; automap; windows.
 rig.tap({.right=true});rig.tap({.down=true});rig.tap({.right=true});rig.tap({.right=true});
 rig.tap({.down=true});rig.tap({.left=true});rig.tap({.down=true});rig.tap({.right=true});
 check(rig.menu.draft().automap.value==AutomapMode::button,"Off to Button");
 rig.tap({.right=true});rig.tap({.right=true});check(!rig.menu.draft().automap,"Side wraps to Off");
 rig.tap({.left=true});check(rig.menu.draft().automap.value==AutomapMode::side,"Off back to Side");
 rig.tap({.down=true});rig.tap({.right=true});
 check(rig.menu.draft().rates==game::Options{200,200,800} && rig.menu.draft().automap &&
       rig.menu.draft().interface_mode==InterfaceMode::enhanced,"all gameplay changes are staged");
 rig.tap({.down=true});
 check(rig.tap({.accept=true})==MenuAction::apply && rig.menu.shared_changed(),"only Save hands the draft to the owner");
 rig.menu.failed();check(rig.tap({.accept=true})==MenuAction::apply,"failed page stays ready to retry");
 rig.menu.shared_saved();rig.menu.saved(false);rig.menu.update({},rig.now++);
 check(rig.menu.page()==OptionsPage::home && rig.menu.selected()==2 && !rig.menu.shared_changed(),"save returns to the original category");
 rig.tap({.accept=true});rig.tap({.left=true});rig.tap({.cancel=true});
 check(rig.menu.draft().rates==game::Options{200,200,800} && !rig.menu.shared_changed(),"Back discards new edits only");
 check(rig.tap({.cancel=true})==MenuAction::close,"Back at the hub returns to play");
 MenuRig translated({},LanguagePreference::sms_spanish);translated.gameplay();translated.tap({.up=true});translated.tap({.up=true});
 translated.tap({.right=true});check(translated.menu.draft().interface_mode==InterfaceMode::original,"the script lock preserves the stored interface mode");
 InputRelease release;release.consume();FrameInput held;held.pause=true;held.reset=true;held.pads[0].one=true;
 auto consumed=release.filter(held);check(!consumed.pause&&!consumed.reset&&!consumed.pads[0].one,"menu pause reset actions consumed");
 release.filter({});check(release.filter(held).pause,"fresh game input restored");
}
// The randomizer branch's settings: its own header when a record has one of
// its switches on, PSModern's formats otherwise; its former formats 7 to 11
// still read.
void quality_settings() {
 const std::string a(64,'a'),b(64,'b');
 {
  SettingsImage own{{a,{},true,fill},SettingsRecord{b,{25,400},false,on},{}};
  for(auto field:{&SettingsRecord::revealed_map,&SettingsRecord::door_keys,&SettingsRecord::remember_cursor,
                  &SettingsRecord::hover_button,&SettingsRecord::fake_walls,&SettingsRecord::pitfalls}) {
   (*own.pending).*field=true;
   const auto text=write_settings(own);
   check(text.starts_with("psmodern-randomizer-options 1\ncommitted "+a+" 100 100 1 2 0 0 0 0 0 0 0 0\n") &&
         parse_settings(text)==own,"each switch writes the branch's header");
   (*own.pending).*field=false;
  }
  check(write_settings(own).starts_with("psmodern-options ") && parse_settings(write_settings(own))==own,
        "with them all off PSModern's own format returns");
  own.pending->automap=AutomapMode::side;own.pending->revealed_map=true;own.pending->options.meseta_percent=800;
  const auto text=write_settings(own);
  check(text.find("\npending "+b+" 25 400 2 1 0 800 1 0 0 0 0 0\n")!=std::string::npos && parse_settings(text)==own,
        "Side, meseta and Revealed together");
  refuses([&]{parse_settings("psmodern-randomizer-options 1\ncommitted "+a+" 100 100 1 2 0 0 0 0 0 0 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-randomizer-options 1\ncommitted "+a+" 100 100 1 2 0 0 0 0 0 0 0 2\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-randomizer-options 2\ncommitted "+a+" 100 100 1 2 0 0 0 0 0 0 0 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 12\ncommitted "+a+" 100 100 1 2 0 0 0 0 1 0\npending -\nbackup -\n");});
 }
 // The branch's former formats.
 {
  auto one=[&](const std::string& head,const std::string& row) {
   return parse_settings(head+"\ncommitted "+a+" "+row+"\npending -\nbackup -\n").committed;
  };
  auto r=one("psmodern-options 7","100 100 2 2 0");
  check(r.automap.value==AutomapMode::button && r.revealed_map && r.options.meseta_percent==game::meseta_follows_experience,
        "former 7: 2 in the automap field is on and revealed");
  r=one("psmodern-options 8","100 100 2 2 0 1");
  check(r.automap.value==AutomapMode::button && r.revealed_map && r.door_keys,"former 8: door keys");
  r=one("psmodern-options 8","100 100 2 2 0 0");
  check(r.automap.value==AutomapMode::side && !r.revealed_map && !r.door_keys,"PSModern's 8: Side, meseta following experience");
  r=one("psmodern-options 9","100 100 1 2 0 0 1 0");
  check(r.remember_cursor && !r.hover_button,"former 9: menu cursor and hover button");
  r=one("psmodern-options 10","100 100 1 2 0 0 0 1 1");
  check(r.hover_button && r.fake_walls,"former 10: fake walls");
  r=one("psmodern-options 11","100 100 1 2 0 1 0 0 0 1");
  check(r.door_keys && r.pitfalls && !r.fake_walls,"former 11: pitfalls");
  refuses([&]{parse_settings("psmodern-options 9\ncommitted "+a+" 100 100 1 2 0 0 1\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 10\ncommitted "+a+" 100 100 1 2 0 0 0 0 2\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 8\ncommitted "+a+" 100 100 1 2 0 2\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 6\ncommitted "+a+" 100 100 2 2 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 7\ncommitted "+a+" 100 100 3 2 0\npending -\nbackup -\n");});
 }
 Temporary t;Memory::CartridgeRam initial{};initial[8]=19;atomic_save(t.path/save_name(RomVersion::us_rev_a),initial);
 SaveStore store(t.path,RomVersion::us_rev_a);const auto sidecar=store.settings_path();
 store.load_preferences(store.load());
  store.request_fake_walls(true);check(!store.fake_walls_preference(),"a requested Fake walls is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.fake_walls_preference() && read(sidecar).rfind("psmodern-randomizer-options 1\n",0)==0,"Fake walls applied, the branch's header");
  store.request_fake_walls(false);check(!store.choose({0,200},true,initial) && !store.fake_walls_preference() &&
                                        read(sidecar).rfind("psmodern-options ",0)==0,"Fake walls off returns to PSModern's format");
  store.request_pitfalls(true);check(!store.pitfalls_preference(),"a requested Pitfalls is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.pitfalls_preference() && read(sidecar).rfind("psmodern-randomizer-options 1\n",0)==0,"Pitfalls applied, the branch's header");
  store.load_preferences(store.load());check(store.pitfalls_preference(),"Pitfalls read back");
  store.request_pitfalls(false);check(!store.choose({0,200},true,initial) && !store.pitfalls_preference() &&
                                      read(sidecar).rfind("psmodern-options ",0)==0,"Pitfalls off returns to PSModern's format");
  store.request_remember_cursor(true);store.request_hover_button(true);
  check(!store.remember_cursor_preference() && !store.hover_button_preference(),"requested Menu cursor and Hover button wait for choose");
  check(!store.choose({0,200},true,initial) && store.remember_cursor_preference() && store.hover_button_preference() &&
        read(sidecar).rfind("psmodern-randomizer-options 1\n",0)==0,"both applied, the branch's header");
  store.request_remember_cursor(false);store.request_hover_button(false);
  check(!store.choose({0,200},true,initial) && !store.remember_cursor_preference() && !store.hover_button_preference() &&
        read(sidecar).rfind("psmodern-options ",0)==0,"both off, PSModern's format");
  store.request_door_keys(true);check(!store.door_keys_preference(),"a requested Door keys is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.door_keys_preference() && read(sidecar).rfind("psmodern-randomizer-options 1\n",0)==0,"Door keys applied, the branch's header");
  check(!store.choose({0,200},initial) && store.door_keys_preference(),"applying options alone keeps Door keys");
  store.request_door_keys(false);check(!store.choose({0,200},true,initial) && !store.door_keys_preference() &&
                                       read(sidecar).rfind("psmodern-options ",0)==0,"Door keys off returns to PSModern's format");
  store.request_revealed_map(true);check(!store.revealed_map_preference(),"a requested REVEALED is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.revealed_map_preference() && read(sidecar).rfind("psmodern-randomizer-options 1\n",0)==0,"REVEALED applied, the branch's header");
  check(!store.choose({0,200},initial) && store.revealed_map_preference(),"applying options alone keeps REVEALED");
}
// The randomizer branch's Quality of life page (Door keys, Menu cursor, Hover
// button, Revealed map, Fake walls, Pitfalls), saved like the other values.
void quality_of_life() {
 MenuRig rig;
 rig.tap({.down=true});rig.tap({.down=true});rig.tap({.down=true});rig.tap({.accept=true});
 check(rig.menu.page()==OptionsPage::quality,"the fourth category opens Quality of life");
 rig.tap({.right=true});rig.tap({.down=true});rig.tap({.right=true});rig.tap({.down=true});rig.tap({.right=true});
 check(rig.menu.draft().door_keys && rig.menu.draft().remember_cursor && rig.menu.draft().hover_button &&
       rig.menu.shared_changed(),"door keys, cursor and Hovercraft are staged");
 rig.tap({.down=true});rig.tap({.right=true});check(rig.menu.draft().revealed_map,"Revealed map is the fourth");
 rig.tap({.down=true});rig.tap({.right=true});check(rig.menu.draft().fake_walls,"Fake walls the fifth");
 rig.tap({.down=true});rig.tap({.right=true});check(rig.menu.draft().pitfalls,"Pitfalls the sixth");
 rig.tap({.down=true});
 check(rig.tap({.accept=true})==MenuAction::apply,"Quality of life has its Save");
 rig.menu.shared_saved();
 check(!rig.menu.shared_changed(),"saved with the shared settings");
}
void sound_row() {
 MenuRig rig;
 rig.audiovisual();
 rig.menu.sound_available(SoundAvailability::available);
 rig.tap({.right=true});rig.tap({.down=true});rig.tap({.right=true});rig.tap({.down=true});rig.tap({.right=true});
 check(rig.menu.draft().widescreen==WidescreenMode::on && rig.menu.crt_changed() && rig.menu.sound_changed(),
       "picture, filter, and FM are staged");
 rig.tap({.down=true});
 check(rig.tap({.accept=true})==MenuAction::apply,"the picture page has an explicit Save");
 rig.menu.shared_saved();rig.menu.crt_saved();rig.menu.failed();
 check(!rig.menu.shared_changed() && !rig.menu.crt_changed() && rig.menu.sound_changed(),"retry retains already published settings");
 rig.tap({.accept=true});rig.menu.sound_saved();rig.menu.saved(false);
 rig.menu.update({},rig.now++);rig.tap({.accept=true});rig.tap({.up=true});rig.tap({.up=true});
 rig.menu.sound_available(SoundAvailability::failed);rig.tap({.right=true});
 check(!rig.menu.sound_changed() && rig.menu.draft().sound==SoundPreference::fm,"a failed engine keeps the saved FM preference");
}
using Frame=std::vector<std::uint32_t>;
void write_frame(const std::filesystem::path& folder,const std::string& name,const Frame& pixels){
 if(folder.empty())return;
 std::filesystem::create_directories(folder);std::ofstream f(folder/(name+".ppm"),std::ios::binary);
 f<<"P6\n256 192\n255\n";for(auto pixel:pixels)for(unsigned shift:{16,8,0})f.put(char((pixel>>shift)&255));
 check(bool(f),"frame written");
}
void options_frames(const std::filesystem::path& output) {
 for(const auto language:{Language::english,Language::portuguese}) {
  const std::string prefix=language==Language::english ? "en-" : "pt-";
  auto render=[&](const MenuRig& rig,const std::string& name) {
   constexpr std::uint32_t backdrop=0xff123456;
   Frame pixels(256*192,backdrop);
   rig.menu.render(pixels,language);
   check(pixels[7*256+15]==settings_style::panel,"RPG window uses its violet background");
   for(int y=0;y<192;++y)for(int x=0;x<256;++x)
    if(x<8 || x>=248 || y<5 || y>=187)check(pixels[y*256+x]==backdrop,"Options preserves the game outside the frame");
   write_frame(output,prefix+name,pixels);
  };
  MenuRig game({.rates={25,400},.automap=true});render(game,"options");
  game.gameplay();render(game,"gameplay");
  game.tap({.down=true});game.tap({.down=true});render(game,"meseta");game.tap({.up=true});game.tap({.up=true});
  game.tap({.up=true});game.menu.failed();render(game,"save-failed");
  MenuRig picture({.widescreen=WidescreenMode::fill});picture.audiovisual();render(picture,"picture-sound");
  picture.tap({.down=true});picture.tap({.down=true});render(picture,"fm-unavailable");
  MenuRig quality({.door_keys=true,.hover_button=true});quality.tap({.down=true});quality.tap({.down=true});quality.tap({.down=true});
  quality.tap({.accept=true});quality.tap({.down=true});quality.tap({.down=true});render(quality,"quality-of-life");
  quality.tap({.down=true});render(quality,"revealed-map");
  quality.tap({.down=true});render(quality,"fake-walls");
  quality.tap({.down=true});render(quality,"pitfalls");
 }
}

void rom(const char* path,const char* output){
 std::ifstream file(path,std::ios::binary);auto bytes=std::make_shared<Memory::Rom>(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());RomFont font(*bytes);
 for(char c='A';c<='Z';++c)check(font.supports(c),"missing uppercase menu glyph");
 for(char c='0';c<='9';++c)check(font.supports(c),"missing numeric menu glyph");
 check(font.supports(' ')&&font.supports('-'),"missing menu separator glyph");
 check(font.supports('%')&&font.supports('/')&&font.supports('(')&&font.supports(')'),"required host punctuation composed");
 check(!font.supports(':'),"unneeded punctuation stays unsupported");
 check(font.supports('.') && font.supports(','),"the cartridge's period and comma for the explanations");
 Machine original(bytes);original.memory().write(0xffff,16);auto& cpu=original.cpu();cpu.pc.uint16_value=0x03cd;cpu.hl.uint16_value=0xbad8;cpu.de.uint16_value=0x5800;cpu.sp.uint16_value=0xdf00;cpu.iff1=cpu.iff2=0;
 original.memory().write(0xdf00,0x80);original.memory().write(0xdf01,0x01);
 unsigned count=0;while(cpu.pc.uint16_value!=0x180 && count++<100000)original.step();check(cpu.pc.uint16_value==0x180,"original font loader returned");
 for(unsigned code=32;code<=95;++code) {
  if(code=='%'||code=='/'||code=='('||code==')')continue;
  const auto tile=bytes->at(0x7d17+(code-32)*2+1);
  for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){unsigned color=0;for(unsigned p=0;p<4;++p)color|=((original.vdp().vram()[tile*32+y*4+p]>>(7-x))&1)<<p;
   check(bool(font.glyphs()[code-32][y]&(1u<<(7-x)))==(color==2),"font differs from original loaded VRAM");}
 }
 // Composed punctuation uses only the documented original source strokes.
 const auto& g=font.glyphs();
 for(unsigned y=0;y<8;++y) {
  unsigned left=0,right=0,slash=0;const unsigned source_y=1+y*5/7;
  for(unsigned x=0;x<3;++x)if(g['C'-32][y]&(1u<<(7-x))){left|=1u<<(6-x);right|=1u<<(1+x);}
  for(unsigned x=6-source_y;x<=7-source_y;++x)if(g['Z'-32][source_y]&(1u<<(7-x)))slash|=1u<<(7-x);
  check(g['('-32][y]==left&&g[')'-32][y]==right&&g['/'-32][y]==slash,"punctuation preserves ROM source strokes");
 }
 // Independently execute the original second loader for window/cursor art.
 cpu.pc.uint16_value=0x03cd;cpu.hl.uint16_value=0xbd58;cpu.de.uint16_value=0x7e00;cpu.sp.uint16_value=0xdf00;
 count=0;while(cpu.pc.uint16_value!=0x180 && count++<100000)original.step();check(cpu.pc.uint16_value==0x180,"original window loader returned");
 std::array<std::uint32_t,256*192> pixels{};pixels.fill(0xff123456);font.window(pixels,24,40,208,120,72);
 for(unsigned tile_y=0;tile_y<15;++tile_y)for(unsigned tile_x=0;tile_x<26;++tile_x) {
  const bool edge_x=tile_x==0||tile_x==25,edge_y=tile_y==0||tile_y==14;
  if(!edge_x&&!edge_y)continue;
  const unsigned index=edge_y ? (edge_x ? 1 : 2) : tile_x==0&&tile_y==4 ? 0 : 3;
  for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
   unsigned color=0,px=tile_x==25 ? 7-x : x,py=tile_y==14 ? 7-y : y;
   for(unsigned plane=0;plane<4;++plane)color|=((original.vdp().vram()[(0x1f0+index)*32+py*4+plane]>>(7-px))&1)<<plane;
   check(pixels[(40+tile_y*8+y)*256+24+tile_x*8+x]==(color==2 ? 0xffffffff : 0xff000000),"window/cursor differs from original loaded VRAM");
  }
 }
 options_frames(output ? std::filesystem::path(output) : std::filesystem::path());
 Temporary temp;FrameDriver app(bytes,SaveStore(temp.path,identify_digest(sha1(*bytes))));
 check(!app.choose_options({50,400,100}) && app.options_pending() && app.effective_options()==game::Options{},"real ROM Apply");app.machine().cpu().pc.uint16_value=0xaf;app.run({});check(app.effective_options()==game::Options{50,400,100},"real ROM dispatcher applies");
}
int crash_worker(const char* folder,std::string_view phase){
 const std::filesystem::path root(folder);const auto raw=root/save_name(RomVersion::us_rev_a);
 auto crash=[&](std::string_view point){if(phase==point)std::_Exit(23);};
 auto metadata=[&](const auto& path,const auto& text){
  const bool backup=path.extension()==".bak";
  crash(backup?"backup-before":"metadata-before");atomic_settings(path,text);
  crash(backup?"backup-after":"metadata-after");
 };
 auto writer=[&](const auto& path,const auto& bytes){crash("raw-before");atomic_save(path,bytes);crash("raw-after");};
 SaveStore store(root,RomVersion::us_rev_a,writer,metadata);auto bytes=store.load();
 check(store.load_preferences(bytes)==game::Options{50,400},"crash fixture preferences");
 Memory memory(program(),bytes);change(memory,45);check(!store.flush(memory),"crash worker flush");return 0;
}
}
int main(int argc,char**argv){
    // The authored programs' code that no test renders runs on the oracle's
    // core; the real ROM's runs with the game's registry get no scaffolding
    // (review R1 H-1): only its registry-less original does.
    std::optional<oracle::Scaffold> scaffold;
    try{
 if(argc==4 && std::string_view(argv[1])=="--crash-worker")return crash_worker(argv[2],argv[3]);
 if(argc>1){if(!std::filesystem::is_regular_file(argv[1]))return 77;scaffold.emplace(oracle::Scaffold::originals);rom(argv[1],argc>2?argv[2]:nullptr);}
 else{scaffold.emplace(oracle::Scaffold::authored);codec();interface_codec();interface_persistence();settings_durability();persistence();widescreen_rotation();failures();driver();widescreen_driver();encounter_choices();reward_choices();navigation();quality_of_life();quality_settings();sound_row();}
 std::cout<<"Options tests passed.\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
