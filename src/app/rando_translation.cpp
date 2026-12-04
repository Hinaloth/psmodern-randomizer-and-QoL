// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/rando_translation.h"

namespace psmodern::app {
namespace {
void apply(TranslationVariant& v, const rando::Catalog& catalog, const rando::Placement& placement) {
    if(v.items.size()<=rando::item::secrets) return;
    if(placement.settings.companions) v.items[rando::item::companion_token]={"Ally",2,""};
    if(placement.settings.xp_items) v.items[rando::item::xp_token]={"EXP",2,""};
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
    return out;
}
}
