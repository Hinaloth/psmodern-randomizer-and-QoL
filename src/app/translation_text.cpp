// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_text.h"
#include "app/japanese_text.h"
#include <stdexcept>
namespace psmodern::app {
TranslationText::TranslationText(const TranslationVariant& variant,std::span<const std::uint8_t> rom,bool japanese)
    :variant_(variant),japanese_(japanese) {
    const std::array<std::uint8_t,8192> empty{};
    const retro::Cartridge cart(rom,empty);

    const auto indexed=cart.byte(0x575b);
    const auto base=cart.word(0x5760);
    const auto add=[&](unsigned bank,unsigned address,unsigned record,unsigned operand) {
        const auto [it,inserted]=bindings_.emplace(std::pair{bank,address},Binding{record,operand});
        if (!inserted && it->second.record!=record &&
            (!japanese_ || variant_.records.at(it->second.record)!=variant_.records.at(record)))
            throw std::logic_error("Ambiguous translation text event.");
    };
    struct Operand {unsigned location,bank,record;};
    constexpr Operand operands[]={
#include "translation_operands.inc"
    };
    for (const auto& [location,bank,record]:operands) add(bank,cart.word(location),record,location);
    constexpr int slots[]={
#include "translation_slots.inc"
    };
    static_assert(std::size(slots)==341);
    for (unsigned slot=0;slot<std::size(slots);++slot)
        if (slots[slot]>=0) add(indexed,cart.word(base+2*(slot+1),indexed),
                                japanese_ ? japanese_indexed_record_base+slot : unsigned(slots[slot]),0);
}
retro::Script TranslationText::resolve(retro::TextKey key,const retro::TextArguments& args) const {
    if (key.event==retro::TextEvent::close) return {};
    const auto binding=bindings_.find({key.bank,key.address});
    if (binding==bindings_.end()) throw std::runtime_error("Unbound cartridge dialogue at bank "+
        std::to_string(key.bank)+", address "+std::to_string(key.address));
    auto [record,operand]=binding->second;
    // The guard and the trader share one cartridge refusal. The trader's
    // item-search branch supplies the context for the localized wording.
    if (!japanese_ && record==46 && args.trader_refusal) record=122;
    if (!japanese_ && record==377 && args.number==1) record=378;
    const bool first=operand==0x4574 || operand==0x4580 || operand==0x458c || operand==0x45cf;
    const bool finale=record==304 || record==305 || record==306 || record==311;
    // The Japanese finale prints these passages once. The second US print
    // still flows through the native printer, keeping the Japanese text up.
    if (japanese_ && finale && !first) {
        retro::Script script;
        script.keep_display=true;
        return script;
    }
    auto script=variant_.render(record,args.player_id,args.item_id,args.monster_id,args.number);
    // Each title prompt replaces the previous question or instruction.
    if (operand>=0x067a && operand<=0x06f0) script.keep_previous=false;
    if (record>=459 && (!japanese_ || record<japanese_indexed_record_base)) {
        // The original load/delete UI owns the selector. Both variants keep
        // its immediate handoffs and its skippable countdown before loading.
        script.ending=record==461 ? retro::TextEnd::interruptible : retro::TextEnd::immediate;
    }
    if (!japanese_) split_ending(script,variant_.script,record,first);
    else if (finale && record!=311) script.ending=retro::TextEnd::delay;
    return script;
}
void split_ending(retro::Script& script,ScriptId id,unsigned record,bool first_call) {
    // The finale prints each of these sentences through two successive
    // native calls. The first gets the reviewed number of words of page 0;
    // the second the rest of that page, every later page and the record's
    // own ending. The import already proved each cut lies in plain text.
    const auto words=ending_cut_words(id,record);
    if (!words) return;
    auto& page=script.pages.at(0);
    std::size_t cut=0;
    for (unsigned i=0;i<words;++i) {
        const auto next=page.find(' ',cut);
        if (next==page.npos) throw std::logic_error("Missing finale text split.");
        cut=next+1;
    }
    if (first_call) {
        page.resize(cut-1);
        script.pages.resize(1);
        script.ending=retro::TextEnd::delay;
    } else page.erase(0,cut);
}
}
