// SPDX-License-Identifier: GPL-3.0-or-later
#include "rando/patch.h"
#include "game/dungeon.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <map>
#include <mutex>
#include <stdexcept>

namespace psmodern::rando {
namespace {
std::mutex identities_mutex;
std::map<const Memory::Rom*,std::string>& identities() { static std::map<const Memory::Rom*,std::string> m; return m; }
}

Memory::Rom patch(const Memory::Rom& image, const Catalog& catalog, const Placement& placement, bool portuguese) {
    const auto& locations=catalog.locations();
    if(placement.contents.size()!=locations.size() || placement.shuffled.size()!=locations.size())
        throw std::invalid_argument("The placement does not belong to this catalog.");
    Memory::Rom out=image;
    auto word=[&](std::size_t at,std::uint16_t value) { out[at]=static_cast<std::uint8_t>(value); out[at+1]=static_cast<std::uint8_t>(value>>8); };
    if(placement.seeded) {
        // What the logic counts can be neither sold nor dropped: a price of
        // zero, and the "cannot drop" bit.
        for(ItemId id=item::first;id<=item::last;++id)
            if(catalog.kept_in_seeds(id)) {
                word(Catalog::sale_price_entry(id),0);
                out[Catalog::property_entry(id)]=static_cast<std::uint8_t>(out[Catalog::property_entry(id)]|0x04u);
            }
        // The joins write a scratch record and a marker; the session joins
        // the companions in order. Events that asked the party size ask their
        // join's marker.
        for(std::size_t n=0;n<catalog.joins().size();++n) {
            const auto& j=catalog.joins()[n];
            word(j.record_operand,save_tail::scratch_record);
            word(j.party_operand,static_cast<std::uint16_t>(save_tail::join_marker+n));
        }
        for(const auto& [at,marker]:catalog.party_reads()) word(at,marker);
    }
    if(placement.settings.companions && catalog.name_end()) {
        // The placeholder item's name: "ALLY" / "ALIADO".
        const std::string name=portuguese ? "ALIADO" : "ALLY";
        for(unsigned c=0;c<8;++c)
            out[catalog.token_name()+c]=c<name.size() ? static_cast<std::uint8_t>(name[c]) : c==name.size() ? catalog.name_end() : std::uint8_t{' '};
    }
    if(placement.settings.xp_items && catalog.name_end()) {
        // XP as Item: a chest's placeholder is named "EXP" in either language.
        const std::string name="EXP";
        const auto at=catalog.item_name_entry(item::xp_token);
        for(unsigned c=0;c<8;++c)
            out[at+c]=c<name.size() ? static_cast<std::uint8_t>(name[c]) : c==name.size() ? catalog.name_end() : std::uint8_t{' '};
    }
    if(const auto secret=catalog.secret_gift(); secret && placement.seeded && placement.shuffled[*secret]) {
        // Scion's secret is listed as item 40h, which only that shop shows:
        // it takes the name of what the third purchase gives (the
        // placeholder's, ALLY, for a companion), in the cartridge's own text.
        const auto& c=placement.contents[*secret];
        const ItemId shown=c.companion ? item::companion_token : c.item;
        if(ItemSet::valid(shown))
            for(unsigned k=0;k<8;++k) out[catalog.item_name_entry(item::secrets)+k]=out[catalog.item_name_entry(shown)+k];
        // With cheap key items, the row's own price follows the same rule.
        if(placement.settings.cheap_key_items && !c.companion && catalog.progression().contains(ItemSet{c.item}))
            for(const auto& l:locations)
                if(l.kind==LocationKind::shop_slot && l.original_item==item::secrets) { out[l.price]=1; out[l.price+1]=0; }
    }
    for(std::size_t i=0;i<locations.size();++i) {
        if(!placement.shuffled[i]) continue;
        const auto& l=locations[i];
        auto c=placement.contents[i];
        if(l.kind==LocationKind::npc || l.kind==LocationKind::join) continue;     // delivered by the session
        if(c.companion) c={item::companion_token,0,false};
        if(c.xp) {
            if(!(l.kind==LocationKind::item_chest || l.kind==LocationKind::money_chest))
                throw std::invalid_argument("Experience can only be placed in a chest.");
            c={item::xp_token,0,false};
        }
        switch(l.kind) {
        case LocationKind::item_chest: case LocationKind::money_chest: {
            // Record: floor, cell, done flag (2), type, two data bytes. An item
            // chest keeps its trap byte; a former money chest gets none.
            const auto r=l.record;
            if(!c.item && !c.money && l.kind==LocationKind::item_chest) {
                out[r+4]=game::dungeon::item_chest; out[r+5]=0; out[r+6]=image[r+6];   // empty, its trap kept
            } else if(c.item) {
                out[r+4]=game::dungeon::item_chest;
                out[r+5]=c.item;
                out[r+6]=l.kind==LocationKind::item_chest ? image[r+6] : std::uint8_t{0};
            } else {
                out[r+4]=game::dungeon::money_chest;
                out[r+5]=static_cast<std::uint8_t>(c.money);
                out[r+6]=static_cast<std::uint8_t>(c.money>>8);
            }
            break;
        }
        case LocationKind::fight_reward: case LocationKind::gift: case LocationKind::search:
            if(!c.item) throw std::invalid_argument("Money can only be placed in a chest.");
            for(const auto at:l.item_operands) out[at]=c.item;
            break;
        case LocationKind::shop_slot: {
            if(!c.item) throw std::invalid_argument("Money can only be placed in a chest.");
            out[l.item_operands.front()]=c.item;
            const auto price=placement.settings.cheap_key_items && catalog.progression().contains(ItemSet{c.item}) ?
                std::uint16_t{1} : catalog.shop_price(c.item);
            out[l.price]=static_cast<std::uint8_t>(price);
            out[l.price+1]=static_cast<std::uint8_t>(price>>8);
            break;
        }
        }
    }
    return out;
}

std::shared_ptr<const Memory::Rom> patched_session_image(const Memory::Rom& source, const Catalog& catalog,
                                                         const Placement& placement) {
    const auto digest=image_digest(source);
    const bool portuguese=identify_digest(digest)==RomVersion::brazilian;
    auto* raw=new Memory::Rom(patch(source,catalog,placement,portuguese));
    {
        std::lock_guard lock(identities_mutex);
        identities()[raw]=digest;
    }
    return std::shared_ptr<const Memory::Rom>(raw,[](const Memory::Rom* image) {
        { std::lock_guard lock(identities_mutex); identities().erase(image); }
        delete image;
    });
}

std::string image_digest(const Memory::Rom& image) {
    {
        std::lock_guard lock(identities_mutex);
        if(const auto found=identities().find(&image);found!=identities().end()) return found->second;
    }
    return sha1(image);
}
bool is_patched(const Memory::Rom& image) {
    std::lock_guard lock(identities_mutex);
    return identities().count(&image)!=0;
}
}
