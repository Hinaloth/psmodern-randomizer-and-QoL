// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/japanese_text.h"
#include "rom/rom.h"
#include <algorithm>
#include <iostream>
#include <set>

using namespace psmodern;
using namespace psmodern::app;
namespace {
void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_records(const TranslationVariant& variant) {
    using Op=TranslationOp;
    struct Operand { unsigned location,bank,record; };
    constexpr Operand operands[]{
#include "app/translation_operands.inc"
    };
    constexpr int slots[]{
#include "app/translation_slots.inc"
    };
    require(variant.records.size()==japanese_indexed_record_base+std::size(slots),
            "Wrong Japanese record inventory.");
    for (const auto& operand:operands)
        require(!variant.records.at(operand.record).empty(),"Missing direct Japanese record.");
    for (unsigned slot=0;slot<std::size(slots);++slot)
        require(variant.records.at(japanese_indexed_record_base+slot).empty()==(slots[slot]<0),
                "Wrong Japanese indexed record inventory.");

    std::set<Op> seen;
    for (unsigned record=0;record<variant.records.size();++record) {
        const auto& tokens=variant.records[record];
        if (tokens.empty()) continue;
        const auto ending=tokens.back().op;
        require(ending==Op::end || ending==Op::delay || ending==Op::wait,
                "Japanese record is missing its terminating command.");
        const auto script=variant.render(record,1,1,1,489);
        for (const auto& token:tokens) {
            seen.insert(token.op);
            const auto contains=[&](std::string_view needle) {
                return std::ranges::any_of(script.pages,[&](const auto& page){return page.find(needle)!=page.npos;});
            };
            if (token.op==Op::player) require(contains(variant.players.at(1).name),"Player token not expanded.");
            if (token.op==Op::item) require(contains(variant.items.at(1).name),"Item token not expanded.");
            if (token.op==Op::monster) require(contains(variant.monsters.at(1).name),"Enemy token not expanded.");
            if (token.op==Op::number) require(contains("489"),"Number token not expanded.");
        }
    }
    require(seen==std::set{Op::text,Op::more,Op::line,Op::wait,Op::end,Op::delay,
                           Op::player,Op::item,Op::monster,Op::number},
            "Japanese script commands changed.");
    require(slots[0]==slots[1] &&
            variant.render(japanese_indexed_record_base,0,0,0,0).pages !=
            variant.render(japanese_indexed_record_base+1,0,0,0,0).pages,
            "Distinct Japanese dialogue was collapsed into a translation record.");
    require(variant.render(461,0,0,0,2).ending==retro::TextEnd::delay,
            "Japanese Continue countdown lost its timed ending.");
    require(variant.render(304,0,0,0,0).ending==retro::TextEnd::immediate &&
            variant.render(311,0,0,0,0).ending==retro::TextEnd::delay,
            "Japanese finale stream endings changed.");
}

void check_menus(const TranslationVariant& variant) {
    const auto& caption=variant.menus.at("OpeningCinema");
    require(caption.size()==4 && caption.at(1).size()==13 && !caption.at(2).empty(),
            "Japanese opening caption tiles did not decode.");
    require(variant.players.size()==4 && variant.items.size()==65 && variant.monsters.size()==75,
            "Wrong Japanese name inventory.");
    require(!variant.items.at(64).name.empty() && !variant.monsters.at(74).name.empty(),
            "Missing end of a Japanese name table.");

    constexpr std::pair<std::string_view,unsigned> menus[]{
        {"BattleMenu",5},{"WorldMenu",5},{"ChoiceMenu",2},{"ItemActionMenu",3},
        {"ToolShopMenu",2},{"HapsbyTravelMenu",3},{"BattleSpellsAlisa",5},
        {"BattleSpellsMyau",4},{"BattleSpellsLutz",5},{"OverworldSpellsAlisa",2},
        {"OverworldSpellsMyau",3},{"OverworldSpellsLutz",5},
    };
    for (const auto& [name,count]:menus) {
        const auto& rows=variant.menus.at(std::string(name));
        require(rows.size()==count+1 && std::ranges::all_of(rows.begin()+1,rows.end(),
                    [](const auto& row){return !row.empty();}),"Missing Japanese menu text.");
    }
}
}

int main(int argc,char** argv) {
    if (argc!=2 || !std::filesystem::is_regular_file(argv[1])) return 77;
    try {
        auto rom=read_rom_image(argv[1]);
        const auto variant=load_japanese_text(rom);
        check_menus(variant);
        check_records(variant);
        rom.front()^=1;
        bool refused=false;
        try { (void)load_japanese_text(rom); }
        catch (const std::runtime_error&) { refused=true; }
        require(refused,"Japanese text accepted a cartridge with an unrecognized digest.");
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
