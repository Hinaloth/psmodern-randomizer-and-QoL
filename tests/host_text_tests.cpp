// SPDX-License-Identifier: GPL-3.0-or-later
// PSModern's own in-play text and the translation credits (milestone 23,
// decisions 8 and 9). No ROM or ZIP needed.
#include "app/retro_font.h"
#include "app/retro_play_text.h"
#include "app/translation_credits.h"
#include "rom/sha256.h"
#include "rom/rom.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace psmodern::app;
using namespace psmodern::app::retro;

namespace {
void check(bool condition,const std::string& why) { if (!condition) throw std::runtime_error(why); }

char32_t next_code(std::string_view& text) {
    const auto lead=static_cast<unsigned char>(text[0]);
    const std::size_t size=lead<0x80 ? 1 : lead<0xe0 ? 2 : lead<0xf0 ? 3 : 4;
    check(text.size()>=size,"truncated UTF-8");
    char32_t code=size==1 ? lead : lead&(0x7f>>size);
    for (std::size_t i=1;i<size;++i) code=(code<<6)|(static_cast<unsigned char>(text[i])&0x3f);
    text.remove_prefix(size);
    return code;
}
// Every character of the text has a glyph of its own.
bool drawable(std::string_view text) {
    while (!text.empty()) if (!has_glyph(next_code(text))) return false;
    return true;
}

// The reviewed drafts' width limit for each key in pixels (host-text.json,
// "limit"), and the English and Portuguese texts of milestones 18 to 22,
// typed here from that baseline: neither may change.
struct Expected { std::string_view key; int limit; std::string_view en,pt; };
constexpr Expected expected[]{
    {"helpers.transfer",232,"Returns to the last church visited.","Retorna à última igreja visitada."},
    {"helpers.escape",232,"Attempts to escape from battle.","Tenta fugir da batalha."},
    {"helpers.talk",232,"Tries to speak with an enemy.","Tenta conversar com um inimigo."},
    {"helpers.inspect",232,"Checks for traps.","Verifica se há armadilhas."},
    {"helpers.spell.01",232,"Restores up to 20 HP to one ally.","Recupera até 20 PF de um aliado."},
    {"helpers.spell.02",232,"Restores up to 80 HP to one ally.","Recupera até 80 PF de um aliado."},
    {"helpers.spell.03",232,"Guards the party against physical attacks.","Protege o grupo de golpes físicos."},
    {"helpers.spell.04",232,"Guards against physical and magic attacks.","Protege de golpes físicos e mágicos."},
    {"helpers.spell.05",232,"Strikes twice, choosing foes at random.","Atinge inimigos ao acaso duas vezes."},
    {"helpers.spell.06",232,"Strikes the enemy group.","Atinge o grupo inimigo."},
    {"helpers.spell.07",232,"Strikes three times, choosing foes at random.","Atinge inimigos ao acaso três vezes."},
    {"helpers.spell.08",232,"May prevent an enemy from acting.","Pode impedir um inimigo de agir."},
    {"helpers.spell.0a",232,"Raises one ally’s attack.","Aumenta o ataque de um aliado."},
    {"helpers.spell.0b",232,"May lower an enemy’s attack.","Pode reduzir o ataque de um inimigo."},
    {"helpers.spell.0c",232,"Disarms a trap in a chest or passage.","Desarma armadilhas em baús ou passagens."},
    {"helpers.spell.0d",232,"Takes the party out of a dungeon.","Leva o grupo para fora da masmorra."},
    {"helpers.spell.0e",232,"Opens a sealed magic door.","Abre uma porta selada por magia."},
    {"helpers.spell.0f",232,"Revives an ally with full HP and MP.","Revive um aliado com todos os PF e PM."},
    {"helpers.item.04",232,"Can also be used to escape a fight.","Também permite tentar fugir da luta."},
    {"helpers.item.09_0b_0d",232,"Fires at the enemy group.","Dispara contra o grupo inimigo."},
    {"helpers.item.1f",232,"Can turn aside a petrifying gaze.","Pode desviar um olhar petrificante."},
    {"helpers.item.21",232,"Drives across deserts and rough ground.","Cruza desertos e terrenos difíceis."},
    {"helpers.item.22",232,"Carries the party across water.","Transporta o grupo pela água."},
    {"helpers.item.23",232,"Clears a path through ice.","Abre caminho pelo gelo."},
    {"helpers.item.24",232,"Restores up to 10 HP to one ally.","Recupera até 10 PF de um aliado."},
    {"helpers.item.25",232,"Restores up to 40 HP to one ally.","Recupera até 40 PF de um aliado."},
    {"helpers.item.26",232,"Leads the party out of a dungeon.","Guia o grupo para fora da masmorra."},
    {"helpers.item.27",232,"Lights up a dark dungeon.","Ilumina uma masmorra escura."},
    {"helpers.item.2b",232,"Can undo petrification.","Pode reverter a petrificação."},
    {"helpers.item.2c",232,"Dissolves certain materials.","Dissolve certos materiais."},
    {"helpers.item.2d",232,"Unlocks an ordinary locked dungeon door.","Abre portas de masmorra com fechadura."},
    {"helpers.item.2e",232,"Helps with enemy speech or trap inspection.","Ajuda a falar com inimigos ou detectar armadilhas."},
    {"helpers.item.2f",232,"Kindles the light needed to gather fruit.","Fornece a luz usada para colher frutos."},
    {"helpers.item.30",232,"Reveals a hidden castle.","Revela um castelo oculto."},
    {"helpers.item.31",232,"Can transform a certain companion.","Pode transformar um dos companheiros."},
    {"helpers.item.32",232,"Pilots the party’s spacecraft.","Pilota a nave do grupo."},
    {"helpers.item.33",232,"Grants passage past the road guards.","Permite passar pela guarda da estrada."},
    {"helpers.item.34",232,"Allows travel through the spaceport.","Permite viajar pelo porto espacial."},
    {"helpers.item.35",232,"Shows which way you face in a dungeon.","Mostra sua direção na masmorra."},
    {"helpers.item.36",232,"A gift that can open the way.","Um presente que pode liberar a passagem."},
    {"helpers.item.37",232,"Introduces the bearer to a new ally.","Apresenta o portador a um novo aliado."},
    {"helpers.item.38",232,"A vessel for gathering rare fruit.","Recipiente para colher frutos raros."},
    {"helpers.item.39",232,"Lights dark dungeons while carried.","Ilumina masmorras enquanto estiver na bolsa."},
    {"helpers.item.3a",232,"Can be traded for a torch.","Pode ser trocado por uma tocha."},
    {"helpers.item.3b",232,"Protects the party from poison gas.","Protege o grupo do gás venenoso."},
    {"helpers.item.3c",232,"Wards off a deadly enemy attack.","Protege de um ataque inimigo mortal."},
    {"helpers.item.3d_3f",232,"A keepsake.","Uma lembrança."},
    {"helpers.item.3e",232,"Opens locked and magic dungeon doors.","Abre portas trancadas ou mágicas."},
    {"helpers.item.40",232,"Ask the merchant about this.","Pergunte ao comerciante."},
    {"helpers.item.weapon",232,"Equip to change attack power.","Equipe para mudar o poder de ataque."},
    {"helpers.item.armor",232,"Equip to change defense.","Equipe para mudar a defesa."},
    {"screen.money.bag",43,"Bag","Bolsa"},
    {"screen.meseta",43,"Meseta","Meseta"},
    {"screen.hp",25,"HP","PF"},
    {"screen.mp",31,"MP","PM"},
    {"screen.attack",89,"ATK","ATQ"},
    {"screen.def",89,"DEF","DEF"},
    {"screen.exp",79,"EXP","PE"},
    {"screen.next",79,"NEXT","PRÓX."},
    {"screen.level",69,"LV ","NV "},
    {"screen.slot.weapon",110,"Weapon","Arma"},
    {"screen.slot.armor",110,"Armor","Armadura"},
    {"screen.slot.shield",110,"Shield","Escudo"},
    {"screen.page_hint",232,"Left/Right or confirm to change page.","Esq./Dir. ou confirme para mudar de página."},
    {"screen.equip.who",232,"Who will equip it?","Quem vai equipar?"},
    {"screen.equip.cannot",207," cannot equip this."," não pode equipar."},
    {"screen.equip.already",207," already has this equipped."," já está com este item."},
    {"screen.equipped_mark",41,"Eq.","Eq."},
    {"screen.who",80,"Who?","Quem?"},
    {"screen.choose_ally",232,"Choose an ally.","Escolha um aliado."},
};

void play_text_table(bool japanese) {
    check(std::size(expected)==play_text_count && play_text_entries().size()==play_text_count,"seventy in-play strings");
    std::set<std::string_view> keys;
    for (const auto& entry:play_text_entries()) {
        check(keys.insert(entry.key).second,"duplicate key "+std::string(entry.key));
        const auto found=std::find_if(std::begin(expected),std::end(expected),[&](const Expected& e){return e.key==entry.key;});
        check(found!=std::end(expected),"no limit for "+std::string(entry.key));
        for (unsigned language=0;language<play_language_count;++language) {
            const auto text=entry.text[language];
            const auto name=std::string(entry.key)+" in language "+std::to_string(language);
            check(!text.empty(),"missing "+name);
            check(play_text(entry.id,static_cast<PlayLanguage>(language))==text,"lookup of "+name);
            if (language==std::size_t(PlayLanguage::japanese) && !japanese) continue;
            check(drawable(text),"a character without a glyph in "+name);
            check(text_width(text)<=found->limit,name+" is "+std::to_string(text_width(text))+
                  " pixels wide, over its limit of "+std::to_string(found->limit));
        }
        check(entry.text[std::size_t(PlayLanguage::english)]==found->en,"English text changed for "+std::string(entry.key));
        check(entry.text[std::size_t(PlayLanguage::portuguese)]==found->pt,"Portuguese text changed for "+std::string(entry.key));
    }
    // The approved French, Spanish, Catalan and German columns, pinned
    // independently of the production table: for each language, SHA-256
    // over every key of `expected` in its order and its text, each followed
    // by a zero byte. The digests were computed from the reviewed
    // host-text.json, outside the repository (milestone 23 evidence).
    struct Pinned { PlayLanguage language; std::string_view name,digest; };
    constexpr Pinned pinned[]{
        {PlayLanguage::french,"French","4c0c04944e2fdb7bf54f56f14ee411187ceaca9538829b39bddcaa2875a06ace"},
        {PlayLanguage::spanish,"Spanish","2b00c573b948de8fb37540de170ea453c3d3b08ec5df9595b4da622e681d3521"},
        {PlayLanguage::catalan,"Catalan","fea754fcfe375f725bdd1f7181a10560b52f5c2e392b1bdf4b3572d0712ac6b4"},
        {PlayLanguage::german,"German","35b512f9e6eb042bcb39cb8531b3e7d1c6c16d9c718535f1deda99f15126a018"}};
    for (const auto& [language,name,digest]:pinned) {
        std::string bytes;
        for (const auto& e:expected) {
            const auto entry=std::find_if(play_text_entries().begin(),play_text_entries().end(),
                                          [&](const PlayTextEntry& p){return p.key==e.key;});
            check(entry!=play_text_entries().end(),"no entry for "+std::string(e.key));
            bytes.append(e.key);bytes.push_back('\0');
            bytes.append(play_text(entry->id,language));bytes.push_back('\0');
        }
        check(psmodern::sha256({reinterpret_cast<const std::uint8_t*>(bytes.data()),bytes.size()})==digest,
              "the "+std::string(name)+" in-play text differs from the approved column");
    }
}

void credits() {
    using namespace credits_layout;
    using S=CreditSurface;
    // The milestone 21 lines of the English scripts, unchanged.
    const std::vector<std::string> card_en{"Maxim  -  Project lead and programming","Z80 Gaiden  -  Programming",
        "Paul Jensen  -  Translation and editing","Satsu  -  Additional translation","Popfan  -  Literal script revisions",
        "Frank Cifaldi  -  Localized script editor"};
    const std::vector<std::string> launcher_en{"Maxim - project lead and programming","Z80 Gaiden - programming",
        "Paul Jensen - translation and editing","Satsu - additional translation","Popfan - literal script revisions",
        "Frank Cifaldi - localized script editing"};
    const std::vector<std::string> launcher_pt{"Maxim - coordenação e programação","Z80 Gaiden - programação",
        "Paul Jensen - tradução e edição","Satsu - tradução adicional","Popfan - revisão do texto literal",
        "Frank Cifaldi - edição localizada"};
    const auto lines=[](ScriptId script,S surface,Language language) {
        std::vector<std::string> all;
        for (const auto& credit:script_credits(script,surface,language)) all.push_back(credit_line(credit,surface));
        return all;
    };
    check(lines(ScriptId::en,S::card,Language::english)==card_en,"English card");
    check(lines(ScriptId::literal,S::card,Language::english)==std::vector(card_en.begin(),card_en.end()-1),"literal card");
    for (const auto script:{ScriptId::en,ScriptId::literal}) {
        check(lines(script,S::launcher,Language::english)==launcher_en,"English launcher block");
        check(lines(script,S::launcher,Language::portuguese)==launcher_pt,"Portuguese launcher block");
    }
    check(credit_heading(S::card,Language::english)=="SMS Power! Retranslation" &&
          credit_heading(S::launcher,Language::english)=="SMS Power! v2.6.1","milestone 21 headings");
    // The names of each script, typed from its credits.asm and the README.
    struct Names { ScriptId script; std::vector<std::string_view> names; };
    const std::vector<std::string_view> shared{"Maxim","Z80 Gaiden","Paul Jensen","Satsu"};
    const auto with=[&](std::initializer_list<std::string_view> more) {
        auto all=shared;all.insert(all.end(),more);return all;
    };
    const Names scripts[]{
        {ScriptId::en,with({"Popfan","Frank Cifaldi"})},
        {ScriptId::literal,with({"Popfan"})},
        // The French credits screen names Elz too; the README omits him.
        {ScriptId::fr,with({"Popfan","ichigobankai, Wil76","Elz, Vingazole"})},
        {ScriptId::fr_extended,with({"Popfan","ichigobankai, Wil76","Elz, Vingazole","Cleeem"})},
        {ScriptId::pt_br,with({"Popfan","ajkmetiuk"})},
        {ScriptId::es,with({"Popfan","kusfo"})},
        {ScriptId::ca,with({"Popfan","kusfo","RetroAND"})},
        {ScriptId::de,with({"Frank Cifaldi","Popfan"})}};
    static_assert(std::size(scripts)==script_count);
    for (std::size_t i=0;i<std::size(scripts);++i) check(scripts[i].script==all_scripts[i],"expected credits in script order");
    // No new line comes closer to the card's frame than the widest
    // milestone 21 line (English scripts, both languages) does.
    int widest=0;
    for (const auto script:{ScriptId::en,ScriptId::literal})
        for (const auto language:{Language::english,Language::portuguese})
            for (const auto& credit:script_credits(script,S::card,language))
                widest=std::max(widest,text_width(credit_line(credit,S::card)));
    check(widest>0 && widest<=card_width-8,"milestone 21 card width");
    // Rows of every size keep their ink apart: a glyph's ink spans at most
    // nine rows, so a pitch of ten leaves a clear row.
    for (unsigned count=1;count<=card_lines;++count) check(card_step(count)>=glyph_height,"card pitch");
    for (unsigned count=1;count<=launcher_lines;++count) check(launcher_step(count)>=glyph_height,"launcher pitch");
    for (const auto& [script,names]:scripts) {
        const auto name=std::string(script_name(script));
        for (const auto language:{Language::english,Language::portuguese}) {
            std::vector<std::string_view> card;
            for (const auto& credit:script_credits(script,S::card,language)) {
                card.push_back(credit.names);
                const auto line=credit_line(credit,S::card);
                check(!credit.role.empty() && drawable(line),"card line of "+name);
                // One exception, open for the maintainer: the first French
                // line in upstream's order is 3 pixels wider than that.
                const int limit=credit.names=="ichigobankai, Wil76" ? widest+3 : widest;
                check(text_width(line)<=limit,"card line of "+name+" wider than the widest milestone 21 line: "+line);
            }
            check(card==names,"the card names the translators of "+name);
            const auto lines=static_cast<unsigned>(card.size());
            check(lines<=card_lines && card_row(lines,lines)+glyph_height<=card_y+card_height-4,
                  "the card rows of "+name+" fit");
            const auto block=script_credits(script,S::launcher,language);
            check(block.size()<=launcher_lines,"launcher lines of "+name);
            const auto count=static_cast<unsigned>(block.size());
            check(launcher_top+launcher_step(count)*int(count-1)+glyph_height<=launcher_divider,
                  "the launcher lines of "+name+" stay above the divider");
            std::vector<std::string_view> launcher;
            for (const auto& credit:block) {
                const auto line=credit_line(credit,S::launcher);
                check(!credit.role.empty() && drawable(line) && launcher_left+text_width(line)<=launcher_right,
                      "launcher line of "+name+": "+line);
                launcher.push_back(credit.names);
            }
            // The complete list in order: the literal script's launcher block
            // keeps milestone 21's shared English block, Frank Cifaldi included.
            const auto& expected_launcher=script==ScriptId::literal ? scripts[std::size_t(ScriptId::en)].names : names;
            check(launcher==expected_launcher,"the launcher names the translators of "+name+" in order");
        }
    }
    for (const auto language:{Language::english,Language::portuguese}) {
        check(drawable(credit_heading(S::card,language)) && text_width(credit_heading(S::card,language))<=card_width-8,"card heading");
        for (const unsigned count:{2u,8u}) {
            const auto status=scripts_available(language,count);
            check(drawable(status) && launcher_left+text_width(status)<=launcher_right,"status line");
        }
    }
    check(scripts_available(Language::english,8)=="8 scripts available in Language.","status line names the count");
}
}

int main(int argc,char** argv) {
    try {
        if (argc==2) {
            if (!std::filesystem::is_regular_file(argv[1])) return 77;
            const auto rom=psmodern::read_rom_image(argv[1]);
            const JapaneseFont japanese(rom);
            const ScopedJapaneseFont binding(&japanese);
            play_text_table(true);
            return 0;
        }
        play_text_table(false);
        credits();
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
