// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_text.h"
#include "app/translation_download.h"
#include "app/frame_driver.h"
#include "app/retro_font.h"
#include "game/routines.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <functional>
#include <stdexcept>

using namespace psmodern::app;
namespace {
void check(bool ok,const char* message) { if (!ok) throw std::runtime_error(message); }
// Generated fixtures contain only invented labels. The archive manifest is
// tested independently of the script grammar and is never relaxed for tests.
TranslationMembers fixture() {
    TranslationMembers m;
    for (unsigned i=0;i<459;++i) {
        const auto key="- offsets: "+std::to_string(i)+"\n";
        m["script.yaml"]+=key+"  literal: Test<end>\n";
        m["en/script.yaml"]+=key+"  en: Edited<wait>\n";
    }
    m["script.yaml"]+=" - ignored\n- offsets: # inactive\n  literal: Ignored<unknown>\n";
    for (std::string key:{"#07e3","#07ee","#07fe","#082f","#083a"}) {
        m["script.yaml"]+="- offsets: "+key+"\n  literal: Fixture<end>\n";
        m["en/script.yaml"]+="- offsets: "+key+"\n  en: Fixture<end>\n";
    }
    m["menus.yaml"]="- name: Panel\n  all: Common\n  literal: Literal\n- name: Shared\n  all: Same\n";
    m["en/menus.yaml"]="- name: Panel\n  en: Edited\n";
    for (std::string dir:{"en/","literal/"}) {
        auto& list=m[dir+"lists.asm"];
        for (const auto& [name,count]:{std::pair{"Items:",65},{"Names:",4},{"Enemies:",75}}) {
            list+=std::string(name)+"\n";
            for (int i=0;i<count;++i)
                list+=i==0 && count!=4 ? "String \" \"\n" : "String \"<An> Example\"\n";
        }
        auto& articles=m[dir+"articles.asm"];
        for (auto name:{"_a","_an","_the","_A","_An","_The"})
            articles+=std::string(name)+": Article \" na\"\n";
        auto& pronouns=m[dir+"pronouns.asm"];
        for (auto name:{"_PronounShe","_PronounHer","_PronounHe","_PronounHis"})
            pronouns+=std::string(name)+": String \"test\"\n";
        m[dir+"plurals.asm"]=".stringmap script \"s\"\n";
    }
    m["literal/script.yaml"]="- offsets: unused\n";
    m["literal/menus.yaml"]="- name: unused\n";
    return m;
}
void refuses(const std::function<void()>& fn) {
    try { fn(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Invalid input accepted.");
}
void synthetic() {
    auto m=fixture();
    const auto first=m["en/script.yaml"].find("Edited<wait>");
    const std::string value="<number> unit<s><wait more><article><item><end>";
    m["en/script.yaml"].replace(first,12,value);
    const auto p=parse_translation(m);
    check(p.edited.render(0,0,1,1,0).pages==std::vector<std::string>{"0 units","an Example"},"Plural zero and article");
    check(p.edited.render(0,0,1,1,1).pages.front()=="1 unit","Singular");
    check(p.edited.render(0,0,1,1,2).pages.front()=="2 units","Plural two");
    check(p.literal.render(0,0,1,1,0).pages.front()=="Test","Independent literal");
    check(p.literal.menus.at("Panel").front()=="Literal" && p.edited.menus.at("Panel").front()=="Edited" &&
          p.edited.menus.at("Shared").front()=="Same","Menu precedence");
    for (std::string invalid:{"<future><end>","X","X<end>X","\xf0\x9f\x99\x82<end>"}) {
        auto broken=m;
        broken["en/script.yaml"].replace(first,value.size(),invalid);
        refuses([&]{parse_translation(broken);});
    }
    std::string too_many;
    for (int i=0;i<64;++i) too_many+="<player>";
    auto broken=m;
    broken["en/script.yaml"].replace(first,value.size(),too_many+"<end>");
    refuses([&]{parse_translation(broken);});
    std::atomic_bool cancelled=false;
    TranslationDownload transfer(cancelled);
    std::array<unsigned char,22> empty{};
    transfer.append(empty);
    cancelled=true;
    refuses([&]{transfer.append(empty);});
    check(transfer.bytes.size()==empty.size(),"Cancelled transfer accepted more data");
    cancelled=false;
    transfer.bytes.resize(translation_zip_limit-1);
    refuses([&]{transfer.append(empty);});
    refuses([&]{read_translation_archive(empty);});
}
void verify(const TranslationVariant& variant) {
    check(variant.records.size()==459,"Active record count");
    for (const auto& prompt:variant.title) check(!prompt.empty(),"Original Continue prompt");
    check(variant.menus.size()==43,"Menu inventory");
    for (unsigned i=0;i<variant.records.size();++i)
        for (unsigned number:{0,1,2}) check(!variant.render(i,0,1,1,number).pages.empty(),"Render record");
    for (auto name:{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                    "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"}) {
        const auto& rows=variant.menus.at(name);
        check(rows.size()<=6,"Too many spell rows");
        for (const auto& label:rows) check(psmodern::app::retro::text_width(label)<=90,"Spell label too wide");
    }
}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("psmodern-m21-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary() {std::filesystem::create_directories(path);}
    ~Temporary(){psmodern::test::remove_temporary_folder(path);}
};
void storage(const std::filesystem::path& zip) {
    Temporary temp;
    TranslationImport importer(temp.path);
    check(!load_translation(temp.path).pack,"New profile already has a pack");
    const auto published=importer.publish(zip);
    check(bool(published.pack) && !published.warning,"Atomic import");
    const auto archive=read_text_file(zip,translation_zip_limit,"test ZIP");
    const auto* data=reinterpret_cast<const unsigned char*>(archive.data());
    check(bool(importer.publish({data,archive.size()}).pack),"Downloaded archive failed to install");
    refuses([&]{importer.publish({data,archive.size()-1});});
    check(bool(load_translation(temp.path).pack),"Interrupted download damaged the installation");
    const auto invalid=temp.path/"invalid.zip";
    std::ofstream(invalid,std::ios::binary)<<"incomplete";
    refuses([&]{importer.publish(invalid);});
    check(bool(load_translation(temp.path).pack),"Failed replacement lost previous pack");
    std::ofstream(temp.path/"translations"/"sms-power-v2.6.1.pack",std::ios::binary)<<"damaged";
    const auto damaged=load_translation(temp.path);
    check(!damaged.pack && damaged.warning.has_value(),"Corrupt installed pack accepted");
}
void startup(const std::filesystem::path& path,const TranslationPack& pack) {
    Temporary temp;
    InstalledTranslation installed{std::make_shared<TranslationPack>(pack),{}};
    for (auto preference:{LanguagePreference::sms_english,LanguagePreference::sms_literal}) {
        save_language(temp.path,preference);
        const auto session=load_session_roms(path,{},load_language(temp.path).preference,false,{},installed);
        check(session.available(preference) && session.host_language()==Language::english &&
              session.active==native_language(session.source_version),"Single-cartridge SMS startup");
        FrameDriver driver(session.image(session.active),SaveStore(temp.path,session.source_version));
        driver.configure_languages(session);
        check(!driver.machine().cycles() && driver.effective_interface()==InterfaceMode::enhanced &&
              driver.interface_preference()==InterfaceMode::original && driver.active_language()==Language::english,
              "Pack must be active before frame zero");
        const auto fallback=load_session_roms(path,{},preference);
        check(fallback.language_unavailable && fallback.host_language()==native_language(session.source_version) &&
              load_language(temp.path).preference==preference,"Native fallback must preserve preference");
        const auto restricted=load_session_roms(path,{},preference,true,{},installed);
        check(!restricted.pack && restricted.host_language()==native_language(restricted.source_version),
              "Recording must start with native source");
    }
}
// Use distinct marker sentences so that two records with the same English
// words still have to select the correct identity on both cartridges.
void inventory(const LoadedRom& rom,TranslationVariant variant) {
    enum Kind {indexed,shared_index,direct,alternate,split,upstream_only};
    struct Row {Kind kind;unsigned probe;};
    constexpr Row disposition[]={
#include "translation_inventory.inc"
    };
    static_assert(std::size(disposition)==459);
    for (unsigned i=0;i<variant.records.size();++i) {
        const auto marker="["+std::to_string(i)+"]";
        variant.records[i]={{TranslationOp::text,marker+" two three four five six seven eight nine "+marker},
                            {TranslationOp::end,{}}};
    }
    const TranslationText source(variant,*rom.rom);
    std::array<std::uint8_t,8192> ram{};
    const retro::Cartridge c(*rom.rom,ram);
    const auto check_event=[&](unsigned record,unsigned bank,unsigned address,const retro::TextArguments& args) {
        const auto result=source.resolve({retro::TextEvent::fresh,bank,address},args);
        check(result.pages.front().find("["+std::to_string(record)+"]")!=std::string::npos,"Source disposition mismatch");
    };
    unsigned unreachable=0;
    for (unsigned i=0;i<std::size(disposition);++i) {
        auto [kind,probe]=disposition[i];
        unsigned bank=kind==alternate ? 2 : c.byte(0x31d0);
        unsigned address=c.word(probe);
        retro::TextArguments args{};
        if (kind==upstream_only) {++unreachable;continue;}
        if (kind==indexed || kind==shared_index || i==46 || i==122) {
            bank=c.byte(0x575b);
            const auto offset=(i==46 || i==122) ? c.word(probe+1) : 2*(probe+1);
            address=c.word(c.word(0x5760)+offset,bank);
            args.trader_refusal=i==122;
        } else if (i==311) bank=2;
        if (i==378) args.number=1;
        check_event(i,bank,address,args);
    }
    check(unreachable==4,"Upstream-only disposition count");
    // Independent event inventory: walk immediate cartridge calls/jumps to
    // each of the three text entries. Then cover their indirect reply tables.
    for (unsigned pc=3;pc<0x7ffe;++pc) {
        if ((c.byte(pc)!=0xcd && c.byte(pc)!=0xc3) || c.byte(pc-3)!=0x21) continue;
        const auto destination=c.word(pc+1);
        auto address=c.word(pc-2);
        unsigned bank=c.byte(0x31d0);
        if (destination==0x575a) {bank=c.byte(0x575b);address=c.word(c.word(0x5760)+address,bank);}
        else if (destination==0x337d) bank=2;
        else if (destination!=0x31cf) continue;
        (void)source.resolve({retro::TextEvent::fresh,bank,address},{});
    }
    for (const auto& [operand,count]:{std::pair{0x1978,9},std::pair{0x1b5c,10}}) {
        const auto table=c.word(operand);
        for (int i=0;i<count;++i) (void)source.resolve({retro::TextEvent::fresh,c.byte(0x31d0),c.word(table+2*i)},{});
    }
}
void waits(const LoadedRom& rom,const TranslationVariant& variant) {
    using namespace psmodern;
    RoutineRegistry registry;
    game::register_routines(registry,sha1(*rom.rom),{});
    Machine boot(rom.rom);
    for (int i=0;i<128;++i) {boot.run_frame({},registry);boot.take_samples();boot.take_psg_writes();}
    TranslationText source(variant,*rom.rom);
    for (bool chest:{true,false}) {
        auto machine=boot;
        retro::RetroTextSession session(&source);
        const retro::Cartridge cart(*rom.rom,machine.memory().ram());
        const auto address=cart.word(chest ? 0x28dc : 0x4389);
        const auto script=source.resolve({chest ? retro::TextEvent::fresh : retro::TextEvent::alternate_layout,
                                           chest ? cart.byte(0x31d0) : 2,address},{});
        // The cartridge's chest CALL returns directly to another CALL, the
        // yes/no selector. The portrait printer returns to its scene.
        machine.cpu().pc.uint16_value=chest ? 0x28db : 0x4388;
        machine.cpu().sp.uint16_value=0xdfd0;
        const unsigned caller=chest ? 0x28e1 : 0x438e;
        Machine::Hook hook=[&](auto pc,auto mapping)->std::optional<std::uint16_t>{
            if (mapping==Memory::Mapping{Memory::Kind::rom,0}) return session.observe(machine,pc);
            return {};
        };
        unsigned pages=0;
        for (const auto& paragraph:script.pages) pages+=retro::paginate(paragraph,230,4).size();
        const auto expected=pages-1+(script.ending==retro::TextEnd::button);
        unsigned presses=0,age=0,frames=0;
        std::uint64_t revision=0,last_frame=~std::uint64_t{};
        while (machine.cpu().pc.uint16_value!=caller && frames<2400) {
            const auto frame=machine.cycles()/Machine::frame_cycles;
            if (last_frame!=frame) {
                last_frame=frame;++frames;
                const auto& view=session.view();
                session.presented(view);
                if (revision!=view.revision) {revision=view.revision;age=0;}
                FrameInput input;
                if (revision && ++age==5 && presses<expected) {input.pads[0].two=true;++presses;}
                machine.set_input(session.input(input));
                machine.take_samples();machine.take_psg_writes();
            }
            machine.step(registry,hook);
        }
        check(frames<2400 && presses==expected && machine.cpu().sp.uint16_value==0xdfd0,
              "Translation consumed an incorrect press or resumed the wrong caller");
        if (chest) {
            machine.step(registry,hook);
            check(machine.cpu().pc.uint16_value==0x37a3,"Chest failed to resume yes/no selector");
        }
    }
}
}
int main(int argc,char** argv) {
    try {
        if (argc==1) { synthetic();return 0; }
        if (argc!=2 && argc!=3) return 1;
        const auto pack=parse_translation(read_translation_archive(std::filesystem::path(argv[1])));
        verify(pack.edited);
        verify(pack.literal);
        if (argc==2) storage(argv[1]);
        if (argc==3) {
            startup(argv[2],pack);
            const auto rom=load_rom(argv[2]);
            std::array<std::uint8_t,8192> ram{};
            const retro::Cartridge cart(*rom.rom,ram);
            for (const auto* variant:{&pack.edited,&pack.literal}) {
                inventory(rom,*variant);
                waits(rom,*variant);
                retro::Cartridge translated(*rom.rom,ram,variant);
                constexpr std::array spells{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                    "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"};
                bool has_five=false;
                for (unsigned group=0;group<spells.size();++group) {
                    const auto& rows=variant->menus.at(spells[group]);
                    for (unsigned i=0;i+1<rows.size() && !rows[i+1].empty();++i) {
                        const auto cost=translated.spell_cost(translated.spell_id(group,i));
                        const auto price=std::to_string(cost)+(group<3 ? "" : " MP");
                        const auto label=translated.spell_name(group,i);
                        check(label==rows[i+1] && retro::text_width(label)+3+retro::text_width(price)<=(group<3 ? 75 : 112),
                              "Spell label overlaps its cost");
                        check(23+int(i)*(group<3 ? 10 : 11)+retro::glyph_height<=4+22+5*(group<3 ? 10 : 11),
                              "Fifth spell escaped panel");
                        has_five|=i==4;
                    }
                }
                check(has_five && translated.item_name(55).find('[')==std::string::npos,"Spell height and compact item name");
                TranslationText source(*variant,*rom.rom);
                const auto check_binding=[&](unsigned record,unsigned bank,unsigned address) {
                    const auto actual=source.resolve({retro::TextEvent::fresh,bank,address},{});
                    const auto expected=variant->render(record,0,0,0,0);
                    check(actual.pages==expected.pages && actual.ending==(record<459 ? expected.ending :
                          record==461 ? retro::TextEnd::interruptible : retro::TextEnd::immediate),"Cartridge text binding");
                };
                check_binding(0,2,cart.word(0x4389));
                check_binding(376,cart.byte(0x31d0),cart.word(0x28dc));
                check_binding(4,cart.byte(0x575b),cart.word(0x8000,cart.byte(0x575b)));
                unsigned i=459;
                for (unsigned site:{0x067a,0x0685,0x0695,0x06c6,0x06d1})
                    check_binding(i++,cart.byte(0x31d0),cart.word(site));
            }
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
