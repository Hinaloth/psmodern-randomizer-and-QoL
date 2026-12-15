// SPDX-License-Identifier: GPL-3.0-or-later
#include "rando/session.h"
#include <algorithm>

namespace psmodern::rando {
Session::Session(Catalog catalog, const Placement& placement, std::span<const std::uint8_t> image,
                 const std::array<std::string,65>* portuguese_names)
    :catalog_(std::move(catalog)),placement_(placement) {
    for(const auto& join:catalog_.joins()) {
        std::vector<std::pair<std::uint8_t,std::uint8_t>> gear;
        for(const auto& [field,at]:join.gear) gear.push_back({field,image[at]});
        gear_.push_back(std::move(gear));
    }
    if(portuguese_names) names_pt_=*portuguese_names;
    // 01:7FAB, a byte per item; 00:2763 tests bit 2 before an item may be dropped.
    constexpr std::size_t properties=0x7FAB;
    // XP as Item: the chests and the level tables. 00:17BF holds four
    // `ld iy,record; ld de,table` pairs, ten bytes apart.
    if(placement_.settings.xp_items) {
        for(unsigned k=0;k<4;++k) {
            const std::size_t at=0x17BF+10u*k;
            if(at+6<image.size() && image[at]==0xFD && image[at+1]==0x21 && image[at+4]==0x11 &&
               (image[at+2]|(image[at+3]<<8))==party::leader+16u*k) {
                const unsigned table=image[at+5]|(image[at+6]<<8);
                for(unsigned l=1;l<=30;++l) {
                    const std::size_t row=3*0x4000u+((table+l*8u+4u)&0x3FFFu);
                    if(row+1<image.size()) thresholds_[k][l]=static_cast<std::uint16_t>(image[row]|(image[row+1]<<8));
                }
            }
        }
        for(std::size_t i=0;i<placement_.contents.size() && xp_chests_.size()<32;++i)
            if(placement_.contents[i].xp && placement_.shuffled[i] && catalog_.locations()[i].record) {
                const auto r=catalog_.locations()[i].record;
                xp_chests_.push_back({i,static_cast<std::uint16_t>(image[r+2]|(image[r+3]<<8)),placement_.contents[i].xp});
            }
    }
    for(ItemId id=item::first;id<=item::last;++id)
        if((properties+id<image.size() && image[properties+id]!=0xFF && (image[properties+id]&0x04)) ||
           (placement_.seeded && catalog_.kept_in_seeds(id))) kept_.add(id);
    const auto& locations=catalog_.locations();
    for(std::size_t i=0;i<locations.size();++i)
        if(locations[i].kind==LocationKind::npc || locations[i].kind==LocationKind::join) delivered_.push_back(i);
}

std::optional<std::string> Session::refused_purchase(const Ram& ram, ItemId item, bool portuguese) const {
    if(!kept_.has(item)) return std::nullopt;
    const unsigned count=std::min<unsigned>(ram.peek(party::inventory_count),party::inventory_slots);
    unsigned held=0;
    for(unsigned slot=0;slot<count;++slot) held+=ram.peek(static_cast<std::uint16_t>(party::inventory+slot))==item;
    if(held<(item==item::laconian_pot ? 2u : 1u)) return std::nullopt;
    return (portuguese ? "Você já tem " : "You already have ")+name(item,portuguese)+".";
}

bool party::carries(const Ram& ram, ItemId item) {
    for(unsigned slot=0;slot<inventory_slots;++slot)
        if(ram.peek(static_cast<std::uint16_t>(inventory+slot))==item) return true;
    return false;
}

bool Session::give_anyway(const Ram& ram, std::uint16_t back, ItemId item) const {
    if(!placement_.seeded) return false;
    const auto& locations=catalog_.locations();
    for(std::size_t i=0;i<locations.size();++i) {
        const auto& l=locations[i];
        if(!l.spent_first || !placement_.shuffled[i]) continue;
        if(std::find(l.carry_checks.begin(),l.carry_checks.end(),back)==l.carry_checks.end()) continue;
        if(l.kind==LocationKind::search && ram.peek(party::area)!=l.area) continue;
        return party::carries(ram,item);
    }
    return false;
}

// XP as Item: the EXP placeholders leave the bag, opened XP chests pay, and
// members whose experience has passed their next thresholds get those levels
// (then the game's refresh). True when something happened.
bool Session::give_experience(Ram& ram, bool portuguese, Result& result) const {
    bool acted=false;
    // The placeholders.
    for(unsigned count=std::min<unsigned>(ram.peek(party::inventory_count),party::inventory_slots),slot=0;slot<count;) {
        if(ram.peek(static_cast<std::uint16_t>(party::inventory+slot))!=item::xp_token) { ++slot; continue; }
        for(unsigned k=slot;k+1<count;++k)
            ram.poke(static_cast<std::uint16_t>(party::inventory+k),ram.peek(static_cast<std::uint16_t>(party::inventory+k+1)));
        ram.poke(static_cast<std::uint16_t>(party::inventory+count-1),0);
        ram.poke(party::inventory_count,static_cast<std::uint8_t>(--count));
        acted=true;
    }
    auto record=[](unsigned k) { return static_cast<std::uint16_t>(party::leader+16u*k); };
    auto word=[&](std::uint16_t at) { return static_cast<unsigned>(ram.peek(at)|(ram.peek(static_cast<std::uint16_t>(at+1))<<8)); };
    auto put=[&](std::uint16_t at, unsigned v) { ram.poke(at,static_cast<std::uint8_t>(v)); ram.poke(static_cast<std::uint16_t>(at+1),static_cast<std::uint8_t>(v>>8)); };
    // Opened chests that have not paid.
    for(std::size_t n=0;n<xp_chests_.size();++n) {
        const auto& chest=xp_chests_[n];
        const auto byte=static_cast<std::uint16_t>(save_tail::xp_paid+n/8);
        const auto bit=static_cast<std::uint8_t>(1u<<(n%8));
        if(ram.peek(chest.flag)!=0xFF || (ram.peek(byte)&bit)) continue;
        ram.poke(byte,static_cast<std::uint8_t>(ram.peek(byte)|bit));
        for(unsigned k=0;k<4;++k) {
            const auto r=record(k);
            const bool joined=ram.peek(static_cast<std::uint16_t>(r+party::level))!=0;
            const bool active=(ram.peek(r)&1)!=0;
            // In the party and alive, or a companion still to come (banked).
            if(joined ? !active : k==0) continue;
            const auto at=static_cast<std::uint16_t>(r+party::experience);
            put(at,std::min(0xFFFFu,word(at)+chest.xp));
        }
        result.notices.push_back((portuguese ? "Recebeu " : "Received ")+std::to_string(chest.xp)+" XP");
        acted=true;
    }
    // Levels: every active member whose experience has passed its next
    // thresholds (Alis's table at bank 3, the rest likewise).
    bool raised=false;
    for(unsigned k=0;k<4;++k) {
        if(!thresholds_[k][30]) continue;                    // no table read
        const auto r=record(k);
        const auto level_at=static_cast<std::uint16_t>(r+party::level);
        unsigned level=ram.peek(level_at);
        if(!(ram.peek(r)&1) || level==0 || level>=30) continue;
        const unsigned xp=word(static_cast<std::uint16_t>(r+party::experience));
        const unsigned before=level;
        while(level<30 && xp>=thresholds_[k][level+1]) ++level;
        if(level==before) continue;
        ram.poke(level_at,static_cast<std::uint8_t>(level));
        const auto who=k==0 ? leader_name_ : companion_name(k-1,portuguese);
        result.notices.push_back(who+(portuguese ? " chegou ao nível " : " reached level ")+std::to_string(level));
        raised=true;
    }
    if(raised) { result.calls.push_back({party::refresh,0,0,{}}); acted=true; }
    return acted;
}

std::string Session::companion_name(unsigned index, bool) const {
    return index<companion_names_.size() ? companion_names_[index] : "?";
}
std::string Session::name(ItemId id, bool portuguese) const {
    if(portuguese && ItemSet::valid(id) && !names_pt_[id].empty()) return names_pt_[id];
    return catalog_.item_name(id);
}

// Writes the next companion's gear and the party size, and asks the host to
// call the join routine for its record (the original joins' order of work).
bool Session::join_next(Ram& ram, bool portuguese, Result& result) {
    const auto joined=ram.peek(save_tail::companions);
    if(joined>=catalog_.joins().size()) return false;
    const auto& join=catalog_.joins()[joined];
    for(const auto& [field,value]:gear_[joined]) ram.poke(static_cast<std::uint16_t>(join.record+field),value);
    ram.poke(party::size,join.party_size);
    ram.poke(save_tail::companions,static_cast<std::uint8_t>(joined+1));
    result.notices.push_back(companion_name(joined,portuguese)+(portuguese ? " entrou para o grupo!" : " joins the party!"));
    result.calls.push_back({party::join_routine,0,join.record,{}});
    return true;
}

// The chest's steps for one item, read from the running cartridge so its
// message (and its language) is the one a chest shows. False when the code
// there is not the chest's (the caller then puts the item in directly).
std::optional<std::uint8_t> Session::found_sound(const Ram& ram) const {
    const auto at=[&](unsigned offset) { return ram.peek(static_cast<std::uint16_t>(party::chest_found+offset)); };
    const std::uint8_t expected[][2]{{0,0x21},{3,0xCD},{4,0xCF},{5,0x31},{6,0xCD},{7,0x9F},{8,0x27},{9,0x3E},{11,0x32},{12,0x00},{13,0xC9}};
    for(const auto& [offset,value]:expected) if(at(offset)!=value) return std::nullopt;
    return at(10);
}

std::optional<std::string> Session::received(const Ram& ram, ItemId item, bool portuguese) const {
    if(item==item::companion_token || !ItemSet::valid(item)) return std::nullopt;
    if(ram.peek(party::inventory_count)>=party::inventory_slots) return std::nullopt;
    return (portuguese ? "Recebeu " : "Received ")+name(item,portuguese);
}

Session::Result Session::service(Ram& ram, bool portuguese, std::uint64_t frame) {
    Result result;
    // A party with a gap: seeds made before 2026-12-04 let the join events run
    // as the original's, and Odin's or Noah's sets a party size that counts
    // the companions before him whether they came or not. A companion who has
    // joined keeps a level (dead or alive); a slot never joined is empty. The
    // companions present become the first ones, in order: the later records
    // are cleared and the owed companions join through the join routine.
    {
        const auto& joins=catalog_.joins();
        unsigned present=0, in_order=0;
        bool gap=false;
        for(std::size_t k=0;k<joins.size();++k) {
            const bool here=ram.peek(static_cast<std::uint16_t>(joins[k].record+party::level))!=0;
            if(here) { ++present; if(gap) continue; ++in_order; }
            else gap=true;
        }
        if(present>in_order || ram.peek(party::size)>in_order+owed_joins_) {
            if(present>in_order) {
                for(std::size_t k=in_order;k<joins.size();++k)
                    for(unsigned b=0;b<16;++b) ram.poke(static_cast<std::uint16_t>(joins[k].record+b),0);
                owed_joins_=present-in_order;
            }
            ram.poke(party::size,static_cast<std::uint8_t>(in_order));
            ram.poke(save_tail::companions,static_cast<std::uint8_t>(in_order));
        }
        if(owed_joins_ && join_next(ram,portuguese,result)) { --owed_joins_; return result; }
        owed_joins_=0;
    }
    // A party already larger than the session's count (a save from before the
    // session counted joins) is taken as joined.
    if(ram.peek(save_tail::companions)<ram.peek(party::size) && ram.peek(party::size)<=catalog_.joins().size())
        ram.poke(save_tail::companions,ram.peek(party::size));
    // A Progressive Companion that arrived as the placeholder item.
    if(placement_.settings.companions) {
        const unsigned count=std::min<unsigned>(ram.peek(party::inventory_count),party::inventory_slots);
        for(unsigned slot=0;slot<count;++slot) {
            if(ram.peek(static_cast<std::uint16_t>(party::inventory+slot))!=item::companion_token) continue;
            for(unsigned k=slot;k+1<count;++k)
                ram.poke(static_cast<std::uint16_t>(party::inventory+k),ram.peek(static_cast<std::uint16_t>(party::inventory+k+1)));
            ram.poke(static_cast<std::uint16_t>(party::inventory+count-1),0);
            ram.poke(party::inventory_count,static_cast<std::uint8_t>(count-1));
            join_next(ram,portuguese,result);
            return result;                                  // one join per boundary
        }
    }
    if(placement_.settings.xp_items && give_experience(ram,portuguese,result)) return result;
    // Events whose byte is now set and whose content has not been given.
    const auto& locations=catalog_.locations();
    auto paid=ram.peek(save_tail::paid);
    for(std::size_t bit=0;bit<delivered_.size();++bit) {
        const auto i=delivered_[bit];
        const auto& l=locations[i];
        if(paid & (1u<<bit)) continue;
        const auto value=ram.peek(l.flag);
        if(l.flag_when_zero ? value!=0 : value==0) continue;
        if(l.kind==LocationKind::npc && !placement_.settings.npc_checks) continue;
        const auto& c=placement_.contents[i];
        if(c.companion) {
            paid=static_cast<std::uint8_t>(paid|(1u<<bit)); ram.poke(save_tail::paid,paid);
            if(join_next(ram,portuguese,result)) return result;
            continue;
        }
        if(c.item) {
            const auto count=ram.peek(party::inventory_count);
            if(count>=party::inventory_slots) {
                if(!full_notice_shown_ || frame>=full_notice_frame_+60*30) {
                    full_notice_shown_=true; full_notice_frame_=frame;
                    result.notices.push_back((portuguese ? "Bolsa cheia: libere espaço para " : "Bag full: make room for ")+name(c.item,portuguese));
                }
                continue;
            }
            ram.poke(static_cast<std::uint16_t>(party::inventory+count),c.item);
            ram.poke(party::inventory_count,static_cast<std::uint8_t>(count+1));
            if(const auto sound=found_sound(ram)) ram.poke(party::sound_request,*sound);
            result.notices.push_back((portuguese ? "Recebeu " : "Received ")+name(c.item,portuguese));
            paid=static_cast<std::uint8_t>(paid|(1u<<bit)); ram.poke(save_tail::paid,paid);
            return result;                                   // one pickup sound per boundary
        } else if(c.money) {
            const unsigned had=ram.peek(party::money)|(ram.peek(party::money+1)<<8);
            const unsigned now=std::min(0xFFFFu,had+c.money);
            ram.poke(party::money,static_cast<std::uint8_t>(now)); ram.poke(party::money+1,static_cast<std::uint8_t>(now>>8));
            result.notices.push_back((portuguese ? "Recebeu " : "Received ")+std::to_string(c.money)+(portuguese ? " mesetas" : " meseta"));
        }
        paid=static_cast<std::uint8_t>(paid|(1u<<bit)); ram.poke(save_tail::paid,paid);
        if(!result.calls.empty()) return result;             // one message per boundary
    }
    // Hints after the content, so they follow its note.
    for(const auto person:told_)
        for(const auto& h:placement_.hints)
            if(h.person==person) result.hints.push_back((portuguese ? "Dica: " : "Hint: ")+hint_text(catalog_,placement_,h,portuguese));
    told_.clear();
    return result;
}

bool Session::heard(std::uint16_t message, Ram& ram) {
    if(placement_.settings.npc_checks) {
        const auto& locations=catalog_.locations();
        for(std::size_t bit=0;bit<delivered_.size();++bit) {
            const auto i=delivered_[bit];
            const auto& l=locations[i];
            if(l.kind!=LocationKind::npc || !l.question_message) continue;
            if(message==l.question_message) asked_=std::pair{i,ram.peek(l.flag)};
            else if(asked_ && asked_->first==i && l.hint && message==l.hint_message) {
                const bool paid=ram.peek(save_tail::paid) & (1u<<bit);
                const auto happened=static_cast<std::uint8_t>(l.flag_when_zero ? 0 : 1);
                ram.poke(l.flag,paid ? asked_->second : happened);
                asked_.reset();
            }
        }
    }
    return heard(message);
}

bool Session::heard(std::uint16_t message) {
    ++messages_heard_;
    if(!placement_.settings.npc_checks) return false;
    const auto& locations=catalog_.locations();
    for(std::size_t i=0;i<locations.size();++i) {
        const auto& l=locations[i];
        if(l.kind!=LocationKind::npc || !l.hint || l.hint_message!=message) continue;
        if(std::find(told_.begin(),told_.end(),i)==told_.end()) told_.push_back(i);
        return true;
    }
    return false;
}
}
