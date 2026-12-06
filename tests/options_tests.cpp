// SPDX-License-Identifier: GPL-3.0-or-later
#include "oracle/native_machine.h"
#include "app/frame_driver.h"
#include "app/options_menu.h"
#include "rom/sha256.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <algorithm>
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
// The page a row is on (options_layout), and a walk to it with taps from
// wherever the menu is: back to the first page, down to the page's entry and
// in, then down to the row.
options_layout::Page page_of(unsigned row){
 namespace l=options_layout;
 for(auto page:{l::Page::main,l::Page::quality,l::Page::graphics}){const auto rows=l::page_rows(page);if(std::find(rows.begin(),rows.end(),row)!=rows.end())return page;}
 throw std::out_of_range("a row on no page");
}
void reach(OptionsMenu& menu,unsigned row,double& now){
 namespace l=options_layout;
 auto tap=[&](MenuInput input){menu.update({},now+=1);menu.update(input,now+=1);menu.update({},now+=1);};
 const auto page=page_of(row);
 if(menu.page()!=l::Page::main && menu.page()!=page)tap({.cancel=true});
 if(menu.page()!=page){
  const auto entry=page==l::Page::quality ? l::quality_row : l::graphics_row;
  for(unsigned i=0;i<8 && menu.selected()!=entry;++i)tap({.down=true});
  tap({.accept=true});
 }
 for(unsigned i=0;i<8 && menu.selected()!=row;++i)tap({.down=true});
 check(menu.selected()==row && menu.page()==page,"the walk reaches the row");
}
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
 // Format 9: the menu cursor and hover button switches after door keys, written only when a record has one on.
 {
  SettingsImage nine{{a,{},true,fill},SettingsRecord{b,{25,400},false,on},{}};
  nine.committed.remember_cursor=true;
  auto text=write_settings(nine);
  check(text.starts_with("psmodern-options 9\ncommitted "+a+" 100 100 1 2 0 0 1 0\n") && parse_settings(text)==nine,"Menu cursor writes format 9");
  nine.committed.remember_cursor=false; nine.committed.hover_button=true;
  text=write_settings(nine);
  check(text.starts_with("psmodern-options 9\ncommitted "+a+" 100 100 1 2 0 0 0 1\n") && parse_settings(text)==nine,"Hover button too");
  nine.committed.hover_button=false;
  check(!write_settings(nine).starts_with("psmodern-options 9\n"),"with both off an older format returns");
  refuses([&]{parse_settings("psmodern-options 9\ncommitted "+a+" 100 100 1 2 0 0 1\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 9\ncommitted "+a+" 100 100 1 2 0 0 2 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 8\ncommitted "+a+" 100 100 1 2 0 0 1 0\npending -\nbackup -\n");});
 }
 // Format 8: a door keys switch after the interface field, written only when a record has it on.
 {
  SettingsImage keys{{a,{},true,fill},SettingsRecord{b,{25,400},false,on},{}};
  keys.committed.door_keys=true;
  const auto text=write_settings(keys);
  check(text.starts_with("psmodern-options 8\ncommitted "+a+" 100 100 1 2 0 1\n") && parse_settings(text)==keys,"Door keys writes format 8");
  keys.committed.door_keys=false;
  check(!write_settings(keys).starts_with("psmodern-options 8\n"),"without Door keys an older format returns");
  refuses([&]{parse_settings("psmodern-options 7\ncommitted "+a+" 100 100 1 2 0 1\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 8\ncommitted "+a+" 100 100 1 2 0 2\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 8\ncommitted "+a+" 100 100 1 2 0\npending -\nbackup -\n");});
 }
 // Format 7: the automap field takes 2, REVEALED. Written only when a record has it.
 {
  SettingsImage revealed{{a,{},true,fill},SettingsRecord{b,{25,400},false,on},{}};
  revealed.committed.revealed_map=true;
  const auto text=write_settings(revealed);
  check(text.starts_with("psmodern-options 7\ncommitted "+a+" 100 100 2 2 0\n") && parse_settings(text)==revealed,"REVEALED writes format 7");
  revealed.committed.revealed_map=false;
  check(write_settings(revealed).starts_with("psmodern-options 5\n"),"without REVEALED the older format returns");
  refuses([&]{parse_settings("psmodern-options 6\ncommitted "+a+" 100 100 2 2 0\npending -\nbackup -\n");});
  refuses([&]{parse_settings("psmodern-options 7\ncommitted "+a+" 100 100 3 2 0\npending -\nbackup -\n");});
 }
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
 for(const auto script:{ScriptVariant::sms_english,ScriptVariant::sms_literal})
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
  store.request_remember_cursor(true);store.request_hover_button(true);
  check(!store.remember_cursor_preference() && !store.hover_button_preference(),"requested Menu cursor and Hover button wait for choose");
  check(!store.choose({0,200},true,initial) && store.remember_cursor_preference() && store.hover_button_preference() &&
        read(sidecar).rfind("psmodern-options 9\n",0)==0,"both applied, format 9");
  store.request_remember_cursor(false);store.request_hover_button(false);
  check(!store.choose({0,200},true,initial) && !store.remember_cursor_preference() && !store.hover_button_preference() &&
        read(sidecar).rfind("psmodern-options 9\n",0)!=0,"both off, an older format");
  store.request_door_keys(true);check(!store.door_keys_preference(),"a requested Door keys is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.door_keys_preference() && read(sidecar).rfind("psmodern-options 8\n",0)==0,"Door keys applied, format 8");
  check(!store.choose({0,200},initial) && store.door_keys_preference(),"applying options alone keeps Door keys");
  store.request_door_keys(false);check(!store.choose({0,200},true,initial) && !store.door_keys_preference() &&
                                       read(sidecar).rfind("psmodern-options 8\n",0)!=0,"Door keys off returns to an older format");
  store.request_revealed_map(true);check(!store.revealed_map_preference(),"a requested REVEALED is not stored until applied");
  check(!store.choose({0,200},true,initial) && store.revealed_map_preference() && read(sidecar).rfind("psmodern-options 7\n",0)==0,"REVEALED applied, format 7");
  check(!store.choose({0,200},initial) && store.revealed_map_preference(),"applying options alone keeps REVEALED");
  store.request_revealed_map(true);check(!store.choose({0,200},false,initial) && !store.revealed_map_preference(),"REVEALED needs the automap on");
  store.request_revealed_map(false);check(!store.choose({0,200},true,initial) && read(sidecar).rfind("psmodern-options 2\n",0)==0,"on again returns to format 2");
  store.request_widescreen(on);check(!store.choose({0,200},true,initial),"widescreen on for the restart");
 }
 {
  SaveStore store(t.path,RomVersion::us_rev_a);check(store.load_preferences(store.load())==game::Options{0,200} && store.automap_preference() && store.widescreen_preference()==on,"automap and widescreen switches survive restart");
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
  check(driver.choose_options({50,400},true,fill).has_value(),"failed FILL Apply reports a write error");
  check(driver.widescreen_option()==on && driver.chosen_options()==game::Options{} &&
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
void encounter_choices(){
 OptionsMenu menu;menu.open({},false);menu.update({},1);
 double now=2;reach(menu,0,now);
 for(unsigned expected:{200u,0u,25u,50u,100u}){menu.update({.right=true},now);now+=1;menu.update({},now);now+=1;check(menu.draft().encounter_percent==expected,"right walks the encounter choices");}
 for(unsigned expected:{50u,25u,0u,200u,100u}){menu.update({.left=true},now);now+=1;menu.update({},now);now+=1;check(menu.draft().encounter_percent==expected,"left walks the encounter choices back");}
 // A saved 50 from before the 25 choice opens on 50 and still steps to its neighbours.
 menu.open({50,400},false);menu.update({},now);now+=1;reach(menu,0,now);
 menu.update({.right=true},now);now+=1;menu.update({},now);now+=1;check(menu.draft().encounter_percent==100,"saved 50 steps to 100");
 menu.update({.left=true},now);now+=1;menu.update({},now);now+=1;menu.update({.left=true},now);now+=1;menu.update({},now);now+=1;
 check(menu.draft().encounter_percent==25,"saved 50 steps back to 25");
}
// The Language row (milestone 12): left and right step through the
// preferences that have a ROM and hand each change to the owner at once.
void language_row(){
 using P=LanguagePreference;
 OptionsMenu menu;double now=0;
 auto tap=[&](MenuInput input){menu.update({},now+=1);auto action=menu.update(input,now+=1);menu.update({},now+=1);return action;};
 menu.open({},false);menu.update({},now);
 check(menu.language_draft()==P::native,"the language defaults to AUTO");
 tap({.up=true});tap({.up=true});check(menu.selected()==options_layout::language_row && menu.page()==options_layout::Page::main,"up wraps through Sound to Language");
 check(tap({.right=true})==MenuAction::language && menu.language_draft()==P::english,"right: AUTO to ENGLISH, handed to the owner");
 menu.language_saved();
 check(tap({.right=true})==MenuAction::language && menu.language_draft()==P::portuguese,"right: ENGLISH to PORTUGUES");
 check(tap({.right=true})==MenuAction::language && menu.language_draft()==P::native,"right wraps to AUTO");
 check(tap({.left=true})==MenuAction::language && menu.language_draft()==P::portuguese,"left wraps back to PORTUGUES");
 check(menu.draft()==game::Options{} && !menu.automap_draft() && menu.widescreen_draft()==off,"the language leaves the other values alone");
 // Held: one change at once, the next after the repeat delay.
 menu.update({},now+=1);check(menu.update({.left=true},now+=1)==MenuAction::language && menu.update({.left=true},now+=.1)==MenuAction::none &&
  menu.update({.left=true},now+=.3)==MenuAction::language && menu.language_draft()==P::native,"a held direction repeats like the other rows");
 // A failed save restores the previous preference and says so.
 tap({.right=true});check(menu.language_draft()==P::english,"draft before the failure");
 menu.language_failed(P::native);
 check(menu.language_draft()==P::native && menu.state(Language::english)=="SAVE FAILED - RETRY","a failed language save reverts and is shown");
 tap({.right=true});menu.language_saved();check(menu.state(Language::english)=="SAVES WHEN CHANGED" && menu.state_quiet(),"a saved retry clears the failure");
 // A preference without its ROM is skipped, and the explanation names the ROM.
 menu.set_language(P::native,{true,true,false});
 check(tap({.right=true})==MenuAction::language && menu.language_draft()==P::english && tap({.right=true})==MenuAction::language && menu.language_draft()==P::native,
  "PORTUGUES without the BR ROM is skipped");
 check(!menu.available(options_layout::language_row,2) && menu.explanation_text(Language::english)[2]=="PORTUGUES NEEDS THE BR ROM.","the missing ROM is named");
 menu.set_language(P::english,{true,false,true});
 check(tap({.left=true})==MenuAction::language && menu.language_draft()==P::native,"a kept preference without its ROM can be left");
 check(tap({.right=true})==MenuAction::language && menu.language_draft()==P::portuguese,"and is not chosen again");
 menu.set_language(P::native,{true,false,false});
 check(tap({.right=true})==MenuAction::none && tap({.left=true})==MenuAction::none && menu.language_draft()==P::native,"with one choice nothing changes");
 // Leaving saves the other values as before; the language was saved already.
 menu.set_language(P::portuguese,{true,true,true});
 check(tap({.cancel=true})==MenuAction::apply && menu.language_draft()==P::portuguese,"leaving keeps the language");
 refuses([&]{menu.set_language(static_cast<P>(7),{true,true,true});});
}
// The Sound row (milestone 17): either direction switches PSG and FM when
// FM can play, handing each change to the owner at once; without FM it shows
// PSG, keeps the saved preference and says what FM lacks.
void sound_row(){
 using S=SoundPreference;using A=SoundAvailability;namespace l=options_layout;
 OptionsMenu menu;double now=0;
 auto tap=[&](MenuInput input){menu.update({},now+=1);auto action=menu.update(input,now+=1);menu.update({},now+=1);return action;};
 menu.open({},false);menu.update({},now);
 check(menu.sound_draft()==S::psg && menu.current(l::sound_row)==0 && !menu.available(l::sound_row,1),"Sound defaults to PSG without the Japanese ROM");
 tap({.up=true});check(menu.selected()==l::sound_row,"up wraps to Sound, the first page's last row");
 check(menu.choices(l::sound_row,Language::english)==std::vector<std::string>{"PSG","FM"} &&
  menu.choices(l::sound_row,Language::portuguese)==std::vector<std::string>{"PSG","FM"},"the chips keep their names in both languages");
 check(OptionsMenu::label(l::sound_row,Language::english)=="SOUND" && OptionsMenu::label(l::sound_row,Language::portuguese)=="SOM","the Sound label");
 check(tap({.right=true})==MenuAction::none && tap({.left=true})==MenuAction::none && menu.sound_draft()==S::psg,"no FM without the Japanese ROM");
 auto lines=menu.explanation_text(Language::english);
 check(lines[0]=="PSG - US AND BRAZIL SOUND." && lines[1]=="FM - JAPANESE SOUND." && lines[2]=="FM NEEDS THE JAPANESE ROM.","the missing ROM is named");
 lines=menu.explanation_text(Language::portuguese);
 check(lines[0]=="PSG - SOM DOS EUA E BRASIL." && lines[1]=="FM - SOM JAPONES." && lines[2]=="FM PRECISA DA ROM JAPONESA.","the missing ROM is named in Portuguese");
 check(menu.state(Language::english)=="SAVES WHEN CHANGED" && menu.state(Language::portuguese)=="SALVA AO MUDAR" && menu.state_quiet(),"Sound saves when changed");
 // A saved FM without the ROM shows PSG and is kept.
 menu.set_sound(S::fm,A::no_rom);
 check(menu.current(l::sound_row)==0 && menu.sound_draft()==S::fm && tap({.right=true})==MenuAction::none && menu.sound_draft()==S::fm,"a saved FM is kept while it cannot play");
 menu.set_sound(S::fm,A::failed);
 check(menu.current(l::sound_row)==0 && !menu.available(l::sound_row,1) && menu.explanation_text(Language::english)[2]=="FM OFF UNTIL POWER CYCLE." &&
  menu.explanation_text(Language::portuguese)[2]=="FM DESLIGADO ATE REINICIAR.","a stopped engine says FM is off until power cycle");
 check(tap({.left=true})==MenuAction::none,"no FM while its engine is stopped");
 // FM stopping while Options is open: the shown value falls back to PSG at
 // once, the saved FM and a save failure on screen stay.
 menu.set_sound(S::fm,A::available);menu.sound_failed(S::fm);
 check(menu.current(l::sound_row)==1 && !menu.state_quiet(),"FM shown, with a failed save on screen");
 menu.sound_available(A::failed);
 check(menu.current(l::sound_row)==0 && !menu.available(l::sound_row,1) && menu.sound_draft()==S::fm &&
  menu.state(Language::english)=="SAVE FAILED - RETRY" && menu.explanation_text(Language::english)[2]=="FM OFF UNTIL POWER CYCLE.","FM stopping inside Options");
 check(tap({.left=true})==MenuAction::none && tap({.right=true})==MenuAction::none && menu.sound_draft()==S::fm,"no switch, the saved FM kept");
 menu.sound_available(A::available);
 check(menu.current(l::sound_row)==1 && menu.sound_draft()==S::fm,"FM shown again when it returns");
 refuses([&]{menu.sound_available(static_cast<A>(7));});
 // With FM: either direction switches and is handed to the owner.
 menu.set_sound(S::psg,A::available);
 check(menu.explanation_text(Language::english)[2]=="PSG IS THE ORIGINAL." && menu.explanation_text(Language::portuguese)[2]=="O ORIGINAL E PSG.","PSG is the original");
 check(tap({.right=true})==MenuAction::sound && menu.sound_draft()==S::fm && menu.current(l::sound_row)==1,"right: PSG to FM, handed to the owner");
 menu.sound_saved();
 check(tap({.right=true})==MenuAction::sound && menu.sound_draft()==S::psg,"right wraps back to PSG");
 check(tap({.left=true})==MenuAction::sound && menu.sound_draft()==S::fm,"left switches too");
 check(menu.draft()==game::Options{} && !menu.automap_draft() && menu.widescreen_draft()==off && menu.language_draft()==LanguagePreference::native,"Sound leaves the other values alone");
 // Held: one change at once, the next after the repeat delay.
 menu.update({},now+=1);check(menu.update({.left=true},now+=1)==MenuAction::sound && menu.update({.left=true},now+=.1)==MenuAction::none &&
  menu.update({.left=true},now+=.3)==MenuAction::sound && menu.sound_draft()==S::fm,"a held direction repeats like the other rows");
 // A failed save restores the previous preference and says so.
 tap({.right=true});check(menu.sound_draft()==S::psg,"draft before the failure");
 menu.sound_failed(S::fm);
 check(menu.sound_draft()==S::fm && menu.current(l::sound_row)==1 && menu.state(Language::english)=="SAVE FAILED - RETRY" && !menu.state_quiet(),"a failed sound save reverts and is shown");
 tap({.right=true});menu.sound_saved();check(menu.state(Language::english)=="SAVES WHEN CHANGED" && menu.state_quiet(),"a saved retry clears the failure");
 // The routine options' pending state shows on their rows, not on Sound's.
 menu.open({},true);menu.set_sound(S::psg,A::available);menu.update({},now+=1);
 check(menu.state(Language::english)=="SAVED - WAITING" && !menu.state_quiet(),"pending on a routine row");
 tap({.up=true});check(menu.selected()==l::sound_row && menu.state(Language::english)=="SAVES WHEN CHANGED" && menu.state_quiet(),"Sound says how it saves");
 tap({.up=true});check(menu.selected()==l::language_row && menu.state(Language::english)=="SAVES WHEN CHANGED","so does Language");
 check(tap({.cancel=true})==MenuAction::apply && menu.sound_draft()==S::psg,"leaving keeps the sound");
 refuses([&]{menu.set_sound(static_cast<S>(7),A::available);});
 refuses([&]{menu.set_sound(S::psg,static_cast<A>(7));});
}
// Layout in tiles, both languages, without the ROM: every label and value
// fits its window, the values window stays on the screen and above the
// explanation window, every explanation and state line fits.
void layout(){
 namespace l=options_layout;using menu_style::TileWindow;
 auto inside=[](const TileWindow& outer,const TileWindow& inner){return inner.column>=outer.column && inner.row>=outer.row &&
  inner.column+inner.width<=outer.column+outer.width && inner.row+inner.height<=outer.row+outer.height;};
 const TileWindow screen{0,0,menu_style::columns,menu_style::rows};
 OptionsMenu labels;
 check(labels.choices(2,Language::english)==std::vector<std::string>{"OFF","ON","REVEALED"} &&
       labels.choices(2,Language::portuguese)==std::vector<std::string>{"NAO","SIM","REVELADO"},"Automap has three localized choices");
 check(labels.choices(3,Language::english)==std::vector<std::string>{"OFF","ON","FILL"},"English widescreen choices");
 check(labels.choices(3,Language::portuguese)==std::vector<std::string>{"NAO","SIM","TOTAL"},"Portuguese widescreen choices");
 check(OptionsMenu::explanation(3,Language::english)==std::array<std::string_view,3>{
       "ON - MORE MAP AT THE SIDES.","FILL - TO THE EDGE, SOFTER.","OFF IS THE ORIGINAL."},"English widescreen help lines");
 check(OptionsMenu::explanation(3,Language::portuguese)==std::array<std::string_view,3>{
       "SIM - MAIS MAPA NAS LATERAIS","TOTAL - ATE A BORDA, SUAVE.","O ORIGINAL E NAO."},"Portuguese widescreen help lines");
 check(inside(screen,l::list) && inside(screen,l::explanation) && l::list.row+l::list.height<=l::explanation.row,"list and explanation on the screen, apart");
 check(l::list.height==l::line_step*int(l::visible_rows)+1 && l::line_row(0)==l::list.row+1,"a line every two tile rows, as the game's windows");
 check(l::explanation.height==l::line_step*int(l::explanation_lines+1)+1 && l::state_row==l::explanation.row+1+l::line_step*int(l::explanation_lines),"three lines and the state line");
 check(int(l::line_limit)<=l::explanation.width-2,"explanation lines fit the window");
 for(auto language:{Language::english,Language::portuguese})
 for(bool pending:{false,true})
 for(auto choices:{game::Options{},game::Options{25,400},game::Options{50,200},game::Options{200,100}})
 for(bool on:{false,true})for(unsigned preference=0;preference<3;++preference) {
  OptionsMenu menu;menu.open(choices,pending,on,on ? WidescreenMode::off : WidescreenMode::fill);
  menu.set_language(LanguagePreference(preference),{true,preference!=2,preference!=1});
  menu.set_sound(on ? SoundPreference::fm : SoundPreference::psg,SoundAvailability(preference));
  const auto state=menu.state(language);
  check(!state.empty() && state.size()<=l::line_limit,"the state line fits");
  menu.failed();check(menu.state(language).size()<=l::line_limit,"the failure line fits");
  menu.open(choices,pending,on,on ? WidescreenMode::off : WidescreenMode::fill);menu.update({},0);
  double now=0;
  for(unsigned row=0;row<l::rows;++row) {
   reach(menu,row,now);
   const int line=l::line_row(menu.position());
   const auto label=OptionsMenu::label(row,language);const auto values=menu.choices(row,language);
   // Label, a blank column, the value right-aligned against the right border.
   std::size_t longest=0;for(const auto& value:values)longest=std::max(longest,value.size());
   check(label.size()+(values.empty() ? 0 : 1+longest)<=std::size_t(l::list.width-2),"the label and its value fit the list");
   check(values.empty()==(row==l::controls_row || row==l::quality_row || row==l::graphics_row),"every row but Controls and the two pages has values");
   const auto window=menu.values_window(language);
   check(window.has_value()==!values.empty(),"a values window for every row with values");
   if(window) {
    check(window->column==l::values_column && window->width==l::values_width && window->height==l::line_step*int(values.size())+1,"the values window's size");
    // Its first choice on the row's line, or moved up whole lines only as far as needed to end with the list.
    check((window->row+1-l::line_row(0))%l::line_step==0 && window->row<=line-1 && window->row+window->height>=line+1 &&
     (window->row==line-1 || window->row+window->height+l::line_step>l::list.row+l::list.height),"the values window sits beside the row");
    check(inside(screen,*window) && window->row+window->height<=l::list.row+l::list.height,"the values window stays on the screen, apart from the explanation");
    check(longest<=std::size_t(window->width-2) && menu.current(row)<values.size(),"every value fits the values window");
   }
   for(const auto& line:menu.explanation_text(language)) {
    check(!line.empty() && line.size()<=l::line_limit,"explanation line fits");
    for(char c:line)check((c>='A'&&c<='Z')||(c>='0'&&c<='9')||std::string_view(" .,%/-").find(c)!=std::string_view::npos,"explanations use plain uppercase");
   }
  }
 }
 // Each page fits the list's seven lines.
 for(auto page:{l::Page::main,l::Page::quality,l::Page::graphics})check(l::page_rows(page).size()<=l::visible_rows,"a page fits the list");
 std::vector<unsigned> every;
 for(auto page:{l::Page::main,l::Page::quality,l::Page::graphics})for(auto row:l::page_rows(page))every.push_back(row);
 std::sort(every.begin(),every.end());
 check(every.size()==l::rows && std::adjacent_find(every.begin(),every.end())==every.end() && every.back()==l::rows-1,"every row on exactly one page");
 check(OptionsMenu::label(1,Language::english)=="EXP / MESETA" && OptionsMenu::label(1,Language::portuguese)=="EXP / MESETA" &&
  OptionsMenu::label(3,Language::english)=="WIDESCREEN" && OptionsMenu::label(3,Language::portuguese)=="WIDESCREEN","the short labels");
 // The old suffixes left the values for the explanations.
 OptionsMenu menu;menu.open({25,400},false);
 check(menu.choices(0,Language::english)[menu.current(0)]=="25%" && menu.choices(1,Language::english)[menu.current(1)]=="400%","plain percentages");
 check(OptionsMenu::explanation(0,Language::english)[2]=="25% IS RECOMMENDED." && OptionsMenu::explanation(1,Language::english)[2]=="400% IS RECOMMENDED.","recommendations in the explanations");
 check(game::switch_like_encounter_percent==25 && game::switch_like_experience_percent==400,"the recommended values named in the texts");
}
void navigation(){
 namespace l=options_layout;using A=MenuAction;
 constexpr auto en=Language::english, pt=Language::portuguese;
 OptionsMenu menu;menu.open({},false);
 check(menu.update({.accept=true},0)==A::none,"opening held buttons consumed");menu.update({},1);
 check(menu.page()==l::Page::main && menu.selected()==l::quality_row && menu.position()==0,"Options opens on the first page, on QUALITY OF LIFE");
 check(OptionsMenu::label(l::quality_row,en)=="QUALITY OF LIFE" && OptionsMenu::label(l::quality_row,pt)=="QUALIDADE DE VIDA" &&
       OptionsMenu::label(l::graphics_row,en)=="GRAPHICS" && OptionsMenu::label(l::graphics_row,pt)=="GRAFICOS","the two pages are named in both languages");
 double now=2;
 auto tap=[&](MenuInput input){menu.update({},now+=1);const auto action=menu.update(input,now+=1);menu.update({},now+=1);return action;};
 // The first page: QUALITY OF LIFE, GRAPHICS, CONTROLS, LANGUAGE, SOUND, round again.
 for(auto row:{l::graphics_row,l::controls_row,l::language_row,l::sound_row,l::quality_row}){tap({.down=true});check(menu.selected()==row && menu.page()==l::Page::main,"down walks the first page");}
 tap({.up=true});check(menu.selected()==l::sound_row && menu.position()==4,"up wraps to SOUND");
 tap({.down=true});
 check(tap({.right=true})==A::none && tap({.left=true})==A::none && menu.page()==l::Page::main && menu.draft()==game::Options{},"left and right do nothing on a page's row");
 // Quality of life.
 check(tap({.accept=true})==A::none && menu.page()==l::Page::quality && menu.selected()==0 && menu.position()==0,"button 1 on QUALITY OF LIFE opens its page on ENCOUNTERS");
 menu.update({.right=true},now+=1);check(menu.draft().encounter_percent==200,"right cycles encounter choices");
 menu.update({.right=true},now+=.1);check(menu.draft().encounter_percent==200,"held input delay");
 menu.update({.right=true},now+=.3);check(menu.draft().encounter_percent==0,"held repeat bounded");menu.update({},now+=1);
 tap({.down=true});tap({.right=true});check(menu.selected()==1 && menu.draft().experience_percent==200,"XP choices");
 tap({.down=true});check(menu.selected()==2 && !menu.automap_draft(),"the automap switch, off by default");
 tap({.right=true});check(menu.automap_draft() && !menu.revealed_draft() && menu.draft()==game::Options{0,200},"right turns the automap on and leaves the rates");
 tap({.left=true});check(!menu.automap_draft(),"left turns it off");
 tap({.left=true});check(menu.automap_draft() && menu.revealed_draft(),"left from off reaches REVEALED");
 tap({.right=true});check(!menu.automap_draft() && !menu.revealed_draft(),"right from REVEALED wraps to off");
 tap({.right=true});tap({.right=true});check(menu.automap_draft() && menu.revealed_draft(),"right steps off, on, REVEALED");
 tap({.left=true});check(menu.automap_draft() && !menu.revealed_draft(),"left steps back to on");
 tap({.down=true});
 check(menu.selected()==l::door_keys_row && !menu.door_keys_draft() && menu.current(l::door_keys_row)==0,"Door keys follows the automap, off");
 check(menu.choices(l::door_keys_row,en)==std::vector<std::string>{"OFF","ON"} && menu.label(l::door_keys_row,en)=="DOOR KEYS" &&
       menu.label(l::door_keys_row,pt)=="CHAVES","Door keys is named in both languages");
 tap({.right=true});check(menu.door_keys_draft(),"right turns Door keys on");
 tap({.left=true});check(!menu.door_keys_draft(),"left turns it off");
 tap({.left=true});check(menu.door_keys_draft() && menu.automap_draft(),"either direction toggles, the rest untouched");
 tap({.down=true});
 check(menu.selected()==l::cursor_row && !menu.remember_cursor_draft() && menu.label(l::cursor_row,en)=="MENU CURSOR","Menu cursor follows Door keys, off");
 tap({.right=true});check(menu.remember_cursor_draft() && menu.door_keys_draft(),"right turns Menu cursor on");
 tap({.down=true});
 check(menu.selected()==l::hover_row && !menu.hover_button_draft() && menu.label(l::hover_row,en)=="HOVER BUTTON","Hover button follows, off");
 tap({.left=true});check(menu.hover_button_draft() && menu.remember_cursor_draft(),"left turns Hover button on");
 tap({.down=true});check(menu.selected()==l::interface_row && menu.interface_draft()==InterfaceMode::original,"Interface ends the page, ORIGINAL");
 tap({.right=true});check(menu.interface_draft()==InterfaceMode::enhanced,"Interface changes to ENHANCED");
 tap({.down=true});check(menu.selected()==0 && menu.page()==l::Page::quality,"the page wraps down to ENCOUNTERS");
 tap({.up=true});check(menu.selected()==l::interface_row,"and up to INTERFACE");
 check(tap({.accept=true})==A::none && menu.page()==l::Page::main && menu.selected()==l::quality_row,"button 1 comes back to the first page, on its row");
 tap({.accept=true});tap({.down=true});
 check(tap({.cancel=true})==A::none && menu.page()==l::Page::main && menu.selected()==l::quality_row,"so does button 2");
 tap({.accept=true});check(tap({.toggle=true})==A::apply,"the Options shortcut saves and leaves from a page");
 check(menu.draft()==game::Options{0,200} && menu.automap_draft() && menu.door_keys_draft() && menu.remember_cursor_draft() && menu.hover_button_draft() &&
       menu.interface_draft()==InterfaceMode::enhanced,"with every value shown");
 // Graphics.
 menu.open({},false);menu.update({},now+=1);
 tap({.down=true});check(tap({.accept=true})==A::none && menu.page()==l::Page::graphics && menu.selected()==3 && menu.widescreen_draft()==off,
  "button 1 on GRAPHICS opens its page on WIDESCREEN, off by default");
 auto cycle=[&](MenuInput direction,std::array<WidescreenMode,3> expected) {
  for(const auto mode:expected) {
   tap(direction);
   check(menu.widescreen_draft()==mode && menu.current(3)==std::size_t(mode),direction.right ? "right cycles OFF, ON, FILL" : "left reverses the widescreen cycle");
  }
 };
 cycle({.right=true},{on,fill,off});
 cycle({.left=true},{fill,on,off});
 tap({.left=true});check(menu.widescreen_draft()==fill && menu.draft()==game::Options{},"widescreen cycles leave the other drafts alone");
 tap({.down=true});check(menu.selected()==l::crt_row && !menu.crt_draft() && menu.position()==1,"CRT TV follows Widescreen and defaults off");
 menu.update({},now+=1);check(menu.update({.right=true},now+=1)==A::crt && menu.crt_draft(),"CRT applies immediately");
 menu.crt_failed(false);check(!menu.crt_draft() && !menu.state_quiet(),"failed CRT save restores the old setting");
 menu.update({},now+=1);check(menu.update({.left=true},now+=1)==A::crt && menu.crt_draft(),"left retries the CRT toggle");
 menu.set_crt(true);check(menu.state_quiet(),"saved CRT choice clears the error");
 tap({.down=true});check(menu.selected()==3,"the page wraps down to WIDESCREEN");
 tap({.up=true});check(menu.selected()==l::crt_row,"and up to CRT TV");
 check(tap({.cancel=true})==A::none && menu.page()==l::Page::main && menu.selected()==l::graphics_row,"button 2 comes back on GRAPHICS");
 // Controls, Language and Sound on the first page.
 tap({.down=true});check(menu.selected()==l::controls_row,"CONTROLS follows GRAPHICS");
 check(tap({.right=true})==A::none && tap({.left=true})==A::none && menu.widescreen_draft()==fill,"left and right do nothing on CONTROLS");
 menu.update({},now+=1);check(menu.update({.accept=true},now+=1)==A::controls,"accept on Controls opens Controls");
 menu.resume();check(menu.visible() && menu.selected()==l::controls_row && menu.widescreen_draft()==fill,"resume keeps row and draft");
 check(menu.update({.toggle=true},now+=1)==A::none && menu.update({.accept=true},now+=1)==A::none,"resume waits for neutral input");
 menu.update({},now+=1);check(menu.update({.accept=true},now+=1)==A::controls,"re-armed after resume");
 menu.resume();menu.update({},now+=1);check(menu.update({.toggle=true},now+=1)==A::apply,"Options saves on exit after round trip");
 menu.open({},false);menu.update({},now+=1);
 tap({.down=true});tap({.down=true});tap({.down=true});check(menu.selected()==l::language_row,"Language follows Controls");
 check(tap({.accept=true})==A::apply,"accept on Language saves and leaves, as on the value rows");
 tap({.down=true});check(menu.selected()==l::sound_row,"Sound ends the first page");
 tap({.right=true});tap({.left=true});check(menu.sound_draft()==SoundPreference::psg,"without the Japanese ROM left and right leave Sound on PSG");
 check(tap({.accept=true})==A::apply,"accept on Sound saves and leaves, as on the value rows");
 menu.update({},now+=1);check(menu.update({.map=true},now+=1)==A::none,"the map key does nothing in Options");
 // Every row: the shortcut saves and leaves at once; button 2 leaves from the
 // first page and comes back to it from the others; the values are kept.
 for(bool toggle:{false,true})for(unsigned row=0;row<l::rows;++row) {
  menu.open({50,400},false,true,fill);menu.update({},now+=1);
  reach(menu,0,now);tap({.right=true});
  reach(menu,row,now);
  if(toggle) check(tap({.toggle=true})==A::apply,"the shortcut saves from every row");
  else if(menu.page()==l::Page::main) check(tap({.cancel=true})==A::apply,"button 2 saves from every row of the first page");
  else check(tap({.cancel=true})==A::none && menu.page()==l::Page::main && tap({.cancel=true})==A::apply,"button 2 leaves a page, then Options");
  check(menu.draft()==game::Options{100u,400} && menu.automap_draft() && menu.widescreen_draft()==fill,"exit retains the displayed rates, automap and widescreen");
 }
 InputRelease release;release.consume();FrameInput held;held.pause=true;held.reset=true;held.pads[0].one=true;
 auto consumed=release.filter(held);check(!consumed.pause&&!consumed.reset&&!consumed.pads[0].one,"menu pause reset actions consumed");
 release.filter({});check(release.filter(held).pause,"fresh game input restored");
}
using Frame=std::vector<std::uint32_t>;
void write_frame(const std::filesystem::path& folder,const std::string& name,const Frame& pixels){
 if(folder.empty())return;
 std::filesystem::create_directories(folder);std::ofstream f(folder/(name+".ppm"),std::ios::binary);
 f<<"P6\n256 192\n255\n";for(auto pixel:pixels)for(unsigned shift:{16,8,0})f.put(char((pixel>>shift)&255));
 check(bool(f),"frame written");
}
// Every lit pixel of the text drawn alone is in the frame, in that colour.
bool shows(const Frame& frame,const RomFont& font,int column,int row,std::string_view text,std::uint32_t color){
 Frame own(256*192,0);menu_style::text(own,font,column,row,text,color);
 bool any=false;
 for(std::size_t i=0;i<own.size();++i)if(own[i]){any=true;if(frame[i]!=color)return false;}
 return any;
}
// The real screen with the cartridge font: every row selected, both
// languages, every state; pixels outside the windows are the game's.
void options_frames(const RomFont& font,const std::filesystem::path& output){
 namespace l=options_layout;using namespace menu_style;
 constexpr std::uint32_t backdrop=0xff123456;
 // The host opens its list, choices and explanation one tile row per
 // game frame. Check exposed interiors as well as untouched background.
 {
  OptionsMenu opening;
  opening.open({},false);
  const auto values=*opening.values_window(Language::english);
  const int after_choices=l::list.height+values.height;
  for(int rows=0;rows<=after_choices+l::explanation.height;++rows) {
   Frame image(256*192,backdrop);
   opening.render(image,font,Language::english,rows);
   for(int y=0;y<192;++y)for(int x=0;x<256;++x) {
    const bool in_list=l::list.contains(x,y) && y/8-l::list.row<rows;
    const bool in_values=values.contains(x,y) && y/8-values.row<rows-l::list.height;
    const bool in_help=l::explanation.contains(x,y) && y/8-l::explanation.row<rows-after_choices;
    check((image[y*256+x]!=backdrop)==(in_list || in_values || in_help),"partial Options windows out of order");
   }
  }
 }
 struct State {const char* name;bool pending,failed,language_failed,sound_failed;};
 constexpr State states[]{{"normal",false,false,false,false},{"pending",true,false,false,false},{"failed",false,true,false,false},
  {"language-failed",false,false,true,false},{"sound-failed",false,false,false,true}};
 for(auto language:{Language::english,Language::portuguese}) {
  const std::string suffix=language==Language::english ? "-en" : "-pt";
  for(const auto& state:states)for(unsigned row=0;row<l::rows;++row)for(bool missing:{false,true}) {
   OptionsMenu menu;menu.open({25,400},state.pending,true,fill);
   menu.set_language(LanguagePreference::english,{true,true,!missing});
   menu.set_sound(SoundPreference::fm,missing ? SoundAvailability::no_rom : SoundAvailability::available);
   if(state.failed)menu.failed();
   if(state.language_failed)menu.language_failed(LanguagePreference::english);
   if(state.sound_failed)menu.sound_failed(SoundPreference::fm);
   menu.update({},0);double now=0;reach(menu,row,now);
   Frame pixels(256*192,backdrop);menu.render(pixels,font,language);
   for(int y=0;y<192;++y)for(int x=0;x<256;++x) {
    const auto p=pixels[y*256+x];
    if(!menu.drawn(x,y,language))check(p==backdrop,"Options draws only inside its windows");
    else check(p==black||p==white||p==grey||p==yellow||p==dim,"Options uses black, white, grey, yellow and dark grey");
   }
   // The middle of the screen shows the game.
   for(int y=0;y<8*l::explanation.row;++y)for(int x=0;x<256;++x)
    if(y>=8*(l::list.row+l::list.height) || x>=8*(l::values_column+l::values_width))check(pixels[y*256+x]==backdrop,"the scene shows at the right and between the windows");
   // Labels and grey values in the list, the cursor in its left border.
   const auto page=l::page_rows(menu.page());
   for(unsigned line=0;line<page.size();++line) {
    const auto r=page[line];
    check(shows(pixels,font,l::list.column+1,l::line_row(line),OptionsMenu::label(r,language),white),"list label");
    const auto values=menu.choices(r,language);
    if(!values.empty()) {
     const auto value=menu.inline_value(r,language);
     check(shows(pixels,font,l::list.column+l::list.width-1-int(value.size()),l::line_row(line),value,grey),"the current value repeated in grey");
    }
   }
   Frame cursor(256*192,backdrop);menu_style::window(cursor,font,l::list,l::line_row(menu.position()));
   for(int y=8*l::list.row;y<8*(l::list.row+l::list.height);++y)for(int x=8*l::list.column;x<8*(l::list.column+1);++x)
    check(pixels[y*256+x]==cursor[y*256+x],"the cursor sits in the list's border on the selected row");
   // The values window: current yellow, the others grey (dark grey without their ROM).
   if(const auto window=menu.values_window(language)) {
    const auto values=menu.choices(row,language);
    for(std::size_t i=0;i<values.size();++i)
     check(shows(pixels,font,window->column+window->width-1-int(values[i].size()),window->row+1+l::line_step*int(i),values[i],
      i==menu.current(row) ? yellow : menu.available(row,i) ? grey : dim),"a choice in the values window");
   } else check(row==l::controls_row || row==l::quality_row || row==l::graphics_row,"only Controls and the pages have no values window");
   const auto lines=menu.explanation_text(language);
   for(unsigned i=0;i<l::explanation_lines;++i)check(shows(pixels,font,l::explanation.column+1,l::explanation.row+1+l::line_step*int(i),lines[i],white),"explanation line");
   const bool quiet=!state.failed && !state.language_failed && !state.sound_failed && (!state.pending || row==l::language_row || row==l::sound_row || row==l::crt_row);
   check(menu.state_quiet()==quiet,"quiet only for how saving works");
   check(shows(pixels,font,l::explanation.column+1,l::state_row,menu.state(language),quiet ? grey : white),"the state line");
   for(const auto& line:lines)for(char c:line)check(font.supports(c),"explanation in the ROM font");
   for(char c:menu.state(language))check(font.supports(c),"state in the ROM font");
   for(unsigned r=0;r<l::rows;++r){for(char c:OptionsMenu::label(r,language))check(font.supports(c),"label in the ROM font");
    for(const auto& value:menu.choices(r,language))for(char c:value)check(font.supports(c),"value in the ROM font");}
   if(!missing && (std::string_view(state.name)=="normal" || row==0))
    write_frame(output,"options"+suffix+"-row"+std::to_string(row)+(std::string_view(state.name)=="normal" ? "" : "-"+std::string(state.name)),pixels);
   if(missing && row==l::language_row && std::string_view(state.name)=="normal")write_frame(output,"options"+suffix+"-language-no-br",pixels);
   if(missing && row==l::sound_row && std::string_view(state.name)=="normal")write_frame(output,"options"+suffix+"-sound-no-jp",pixels);
  }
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
 options_frames(font,output ? std::filesystem::path(output) : std::filesystem::path());
 Temporary temp;FrameDriver app(bytes,SaveStore(temp.path,identify_digest(sha1(*bytes))));
 check(!app.choose_options({50,400}),"real ROM Apply");app.machine().cpu().pc.uint16_value=0xaf;app.run({});check(app.effective_options()==game::Options{50,400},"real ROM dispatcher applies");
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
 else{scaffold.emplace(oracle::Scaffold::authored);codec();interface_codec();interface_persistence();settings_durability();persistence();widescreen_rotation();failures();driver();widescreen_driver();encounter_choices();navigation();language_row();sound_row();layout();}
 std::cout<<"Options tests passed.\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
