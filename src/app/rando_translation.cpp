// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/rando_translation.h"

namespace psmodern::app {
namespace {
// The randomizer's ALLY and EXP tokens in a script's item list. English keeps
// the article class it had; the other scripts (milestone 23) keep the
// article of the unused item the token takes over, and name it in their
// language.
TranslationName token_name(const char* text, unsigned article) {
    TranslationName n;
    n.name=text;
    n.article=article;
    n.parts.push_back({0,text});
    return n;
}
const char* ally_name(ScriptId script) {
    switch(script) {
    case ScriptId::fr: case ScriptId::fr_extended: return "Alli\xc3\xa9";
    case ScriptId::pt_br: case ScriptId::es: return "Aliado";
    case ScriptId::ca: return "Aliat";
    case ScriptId::de: return "Gef\xc3\xa4hrte";
    default: return "Ally";
    }
}
void apply(TranslationVariant& v, const rando::Catalog& catalog, const rando::Placement& placement) {
    if(v.items.size()<=rando::item::secrets) return;
    const bool english=v.script==ScriptId::en || v.script==ScriptId::literal;
    auto& ally=v.items[rando::item::companion_token];
    auto& exp=v.items[rando::item::xp_token];
    if(placement.settings.companions) ally=token_name(ally_name(v.script),english ? 2 : ally.article);
    if(placement.settings.xp_items) exp=token_name("EXP",english ? 2 : exp.article);
    if(const auto secret=catalog.secret_gift(); secret && placement.seeded && placement.shuffled[*secret]) {
        const auto& c=placement.contents[*secret];
        const rando::ItemId shown=c.companion ? rando::item::companion_token : c.item;
        if(rando::ItemSet::valid(shown)) v.items[rando::item::secrets]=v.items[shown];
    }
}
}

std::shared_ptr<const TranslationPack> seed_translation(const TranslationPack& pack, const rando::Catalog& catalog,
                                                        const rando::Placement& placement) {
    auto out=std::make_shared<TranslationPack>(pack);
    apply(out->edited,catalog,placement);
    apply(out->literal,catalog,placement);
    for(auto& added:out->added) if(added) apply(*added,catalog,placement);
    return out;
}
}
