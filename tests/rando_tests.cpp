// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer (the randomizer branch). Without arguments: the requirement algebra
// and the settings text. With a cartridge: the catalog read from it, the
// logic on the original placement, thousands of seeds (beatable, repeatable,
// the same items moved), and the image patch.
#include "game/automap.h"
#include "game/dungeon_tables.h"
#include "rando/patch.h"
#include "rando/session.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace psmodern;
using namespace psmodern::rando;
static unsigned npc_deliveries_checked=0;
namespace {
void check(bool condition, const std::string& message) { if(!condition) throw std::runtime_error(message); }

void requirement_algebra() {
    using namespace item;
    const auto a=Requirement::all({road_pass}), b=Requirement::all({passport});
    check(Requirement::always().met({}),"always is met with nothing");
    check(!Requirement::never().met(ItemSet{road_pass}),"never is never met");
    check(!(a&b).met({road_pass}) && (a&b).met({road_pass,passport}),"and needs both");
    check((a|b).met({passport}) && (a|b).options().size()==2,"or needs either");
    check((a|(a&b)).options().size()==1,"an option asking for more than another is dropped");
    check((Requirement::never()&a)==Requirement::never(),"never absorbs and");
    check((Requirement::never()|a)==a,"never is neutral for or");
}
// Palma's east opens by the manhole (the Road Pass, the Passport and the
// Letter) or by the Hovercraft alone (maintainer, 2026-12-21); the lost
// island's tower and Drasgow's dungeon by the Hovercraft alone.
void hovercraft_gates() {
    using namespace item;
    const auto east=gate::palma_east();
    check(east.met(ItemSet{hovercraft}),"the Hovercraft alone opens Palma's east");
    check(east.met(ItemSet{road_pass,passport,letter}),"the manhole still opens Palma's east");
    check(!east.met(ItemSet{road_pass,passport}) && !east.met(ItemSet{road_pass}),"Palma's east needs one whole way");
    check(gate::entrance(0,23,0).met(ItemSet{hovercraft}) && !gate::entrance(0,23,0).met(ItemSet{road_pass,passport,letter}),
          "the lost island's tower by the Hovercraft alone");
    check(gate::entrance(6,21,0).met(ItemSet{hovercraft}) && !gate::entrance(6,21,0).met(ItemSet{road_pass}),
          "Drasgow's dungeon by the Hovercraft alone");
    // Uzo, Casba, their caves and Dezoris: by Luveno's ship, or by the
    // spaceport and the Hovercraft (maintainer, 2026-12-21); Sopia with the
    // Gas Shield either way.
    const ItemSet sea{road_pass,passport,hovercraft}, ship{road_pass,passport,letter,dungeon_key,hapsby};
    for(const auto [floor,what]:{std::pair{36u,"Tajim's Cave"},{39u,"Casba Cave"}})
        check(gate::entrance(1,floor,0).met(sea) && gate::entrance(1,floor,0).met(ship) &&
              !gate::entrance(1,floor,0).met(ItemSet{road_pass,hovercraft}),std::string(what)+" by the sea or the ship");
    check(gate::entrance(2,43,0).met(sea) && gate::entrance(2,43,0).met(ship) && gate::shop(24).met(sea) && gate::shop(20).met(sea),
          "Dezoris, Uzo and Casba by the sea or the ship");
    check(!gate::entrance(2,43,0).met(ItemSet{road_pass,passport}),"Dezoris needs more than the spaceport");
}
// Sopia's leader and the Mirror Shield buried on the lake's island (whose dig
// checks the leader's story byte): the Gas Shield, by the ship or by the sea.
void sopia_locations(const Catalog& catalog) {
    using namespace item;
    const ItemSet sea{road_pass,passport,hovercraft,gas_shield}, ship{road_pass,passport,letter,dungeon_key,hapsby,gas_shield};
    unsigned seen=0;
    for(const auto& l:catalog.locations()) {
        if(l.name!="Sopia's leader" && l.name!="Buried shield") continue;
        ++seen;
        const ItemSet more=l.name=="Buried shield" ? ItemSet{hovercraft} : ItemSet{};
        check(l.requirement.met(sea|more) && l.requirement.met(ship|more),l.name+" by the sea or the ship");
        check(!l.requirement.met(ItemSet{road_pass,passport,hovercraft}),l.name+" needs the Gas Shield");
    }
    check(seen==2,"Sopia's leader and the buried shield are in the catalog");
}
void paseo_locations(const Memory::Rom& image, const Catalog& catalog) {
    // Paseo's side: Paseo, its shops, the passageway to its palace, Maharu Cave.
    std::set<std::string> regions;
    for(const auto& l:catalog.locations()) if(paseo_side(l)) regions.insert(l.region_en);
    check(regions.count("Paseo") && regions.count("Maharu Cave") && regions.count("Paseo's Armory"),"Paseo's side holds Paseo, its shops and Maharu Cave");
    for(const auto& r:regions) check(r.find("Paseo")!=std::string::npos || r=="Maharu Cave","nothing else is on Paseo's side: "+r);
    // In a seed what the logic counts can be neither sold nor dropped.
    {
        Settings s; s.seed=7;
        const auto image_p=patched_session_image(image,catalog,generate(catalog,s));
        for(const auto id:{item::cake,item::passport,item::gas_shield,item::polymaterial,item::laconian_sword,item::crystal,item::ice_digger}) {
            check(catalog.kept_in_seeds(id),"the logic counts item "+std::to_string(id));
            const auto at=Catalog::sale_price_entry(id);
            check(((*image_p)[at]|(*image_p)[at+1])==0 && ((*image_p)[Catalog::property_entry(id)]&4),
                  "a seed keeps item "+std::to_string(id)+": no sale price, cannot be dropped");
        }
        check(!catalog.kept_in_seeds(0x24),"everyday items stay as they are");
    }
    // The flute's search marks itself searched, Laerma's tree takes the
    // torch, before its carry check; every gift that asks first keeps the
    // check's return, and the searches their location numbers.
    const std::map<std::string,std::uint16_t> asks{{"the secret",0x2C74},{"Passport office",0x4B3F},{"Governor's letter",0x4CAB},
        {"Gas shield seller",0x4FD4},{"Cake seller",0x5153},{"Damor's crystal",0x5333},{"Tajim's reward",0x5444},
        {"Dr. Mad's reward",0x4A2E},{"Hapsby",0x554E},{"Hovercraft",0x557E},{"Laerma nuts",0x2585},
        {"Buried flute",0x28B7},{"Buried shield",0x28B7}};
    for(const auto& l:catalog.locations()) {
        if(l.kind!=LocationKind::search && l.kind!=LocationKind::gift) continue;
        check(l.spent_first==(l.name=="Buried flute" || l.name=="Laerma nuts"),l.name+": something spent before the carry check, or not");
        const auto at=asks.find(l.name);
        check(at==asks.end() ? l.carry_checks.empty() : l.carry_checks==std::vector<std::uint16_t>{at->second},l.name+": its carry check");
        if(l.kind==LocationKind::search) check(l.area==(l.name=="Buried flute" ? 7 : 1),l.name+": its location number");
    }
    // The Passport office sells nothing once Luveno's ship is the party's.
    bool office=false;
    for(const auto& l:catalog.locations()) if(l.name=="Passport office") office=l.missable;
    check(office,"the Passport office only holds what the ending does not need");
}

void settings_text() {
    Settings s; s.seed=18446744073709551615ull; s.shops=ShopMode::off; s.money_chests=true;
    check(Settings::parse(s.text())==s && s.text()=="18446744073709551615-off-1","settings text round trip");
    s.companions=true;
    check(s.text()=="18446744073709551615-off-1-1-0" && Settings::parse(s.text())==s,"the long form with companions");
    check(!Settings::parse("12-stock-0-0-0"),"the long form only when an option is on");
    s.companions=false; s.cheap_key_items=true;
    check(s.text()=="18446744073709551615-off-1-0-0-1" && Settings::parse(s.text())==s,"cheap key items add a sixth field");
    check(!Settings::parse("12-stock-0-0-0-0"),"the sixth field only when cheap key items are on");
    s.cheap_key_items=false; s.empty_chests=EmptyChests::shuffled;
    check(s.text()=="18446744073709551615-off-1-0-0-0-shuffled" && Settings::parse(s.text())==s,"shuffled empty chests add a seventh field");
    s.empty_chests=EmptyChests::filled;
    check(s.text()=="18446744073709551615-off-1-0-0-0-filled" && Settings::parse(s.text())==s,"filled empty chests too");
    // XP as Item: every field written, the empty chests' included, then "-xp".
    s.empty_chests=EmptyChests::vanilla; s.xp_items=true;
    check(s.text()=="18446744073709551615-off-1-0-0-0-vanilla-xp" && Settings::parse(s.text())==s,"XP as Item adds -xp after every field");
    s.xp_max=true;
    check(s.text()=="18446744073709551615-off-1-0-0-0-vanilla-xpmax" && Settings::parse(s.text())==s,"Max writes -xpmax");
    s.xp_max=false;
    s.empty_chests=EmptyChests::filled; s.cheap_key_items=true;
    check(s.text()=="18446744073709551615-off-1-0-0-1-filled-xp" && Settings::parse(s.text())==s,"with the others too");
    s.empty_chests=EmptyChests::vanilla; s.cheap_key_items=false; s.xp_items=false;
    for(const auto bad:{"12-stock-0-0-0-0-vanilla","12-stock-0-0-0-0-x","12-stock-0-0-0-0-filled-1","12-stock-0-0-0-0-vanilla-x",
                        "12-stock-0-0-0-0--xp","12-stock-0-xp","12-stock-0-0-0-0-xp"})
        check(!Settings::parse(bad),std::string("rejected settings text: ")+bad);
    for(const auto bad:{"","12","12-stock","x-stock-0","12-shop-0","12-stock-2","-stock-0","99999999999999999999999-off-0"})
        check(!Settings::parse(bad),std::string("rejected settings text: ")+bad);
}

// Every shuffled content but experience, by (item, money).
std::map<std::pair<ItemId,std::uint16_t>,int> contents_of(const Placement& p) {
    std::map<std::pair<ItemId,std::uint16_t>,int> m;
    for(std::size_t i=0;i<p.contents.size();++i) if(p.shuffled[i] && !p.contents[i].xp) ++m[{p.contents[i].item,p.contents[i].money}];
    return m;
}
// The original contents a seed shuffles: a spare copy of a kept item (the
// Passport of Paseo's Second-Hand Shop) is a Burger, the Laconian Pot keeps two.
std::map<std::pair<ItemId,std::uint16_t>,int> pool_of(const Catalog& catalog, Placement o) {
    auto m=contents_of(o);
    for(auto& [k,n]:m)
        if(k.first && !k.second && n>1 && catalog.kept_in_seeds(k.first) && k.first!=item::laconian_pot) {
            m[{item::burger,0}]+=n-1;
            n=1;
        }
    return m;
}
bool everyday(ItemId it) { return it==0x24 || it==0x25 || it==item::flash || it==0x28 || it==0x29; }

// XP as Item in the session: an opened XP chest pays once, to the members in
// the party and (banked, level left at 0) to companions still to come; levels
// follow the cartridge's table at once, with the game's refresh; a banked
// companion catches up once its join has set level 1.
void xp_session(const Memory::Rom& image, const Catalog& catalog) {
    struct FakeRam : Ram {
        std::array<std::uint8_t,0x10000> bytes{};
        std::uint8_t peek(std::uint16_t a) const override { return bytes[a]; }
        void poke(std::uint16_t a,std::uint8_t v) override { bytes[a]=v; }
    } ram;
    Settings s; s.seed=4242; s.xp_items=true;
    const auto p=generate(catalog,s);
    // Standard: nineteen bundles, 25,900 in all; Max: twenty-three, 65,900.
    for(const bool max:{false,true}) {
        Settings m=s; m.xp_max=max;
        const auto q=generate(catalog,m);
        unsigned count=0,total=0;
        for(const auto& c:q.contents) if(c.xp) { ++count; total+=c.xp; }
        check(count==(max ? 23u : 19u) && total==(max ? 65900u : 25900u),
              std::string(max ? "Max" : "XP as Item")+": "+std::to_string(count)+" bundles, "+std::to_string(total)+" XP");
    }
    std::optional<std::size_t> big;
    for(std::size_t i=0;i<p.contents.size();++i) if(p.contents[i].xp==10000) big=i;
    check(big.has_value(),"the seed holds the 10,000 bundle");
    if(!big) return;
    const auto r=catalog.locations()[*big].record;
    const std::uint16_t flag=static_cast<std::uint16_t>(image[r+2]|(image[r+3]<<8));
    // Alis and Myau in the party at level 1; Odin and Noah still to come.
    for(const std::uint16_t rec:{std::uint16_t{0xC400},std::uint16_t{0xC410}}) { ram.poke(rec,1); ram.poke(static_cast<std::uint16_t>(rec+5),1); }
    ram.poke(party::size,1);
    ram.poke(party::inventory,item::xp_token); ram.poke(party::inventory_count,1);
    Session session(catalog,p,image);
    auto quiet=session.service(ram,false,0);
    check(ram.peek(party::inventory_count)==0,"the EXP placeholder leaves the bag");
    check(quiet.calls.empty() && ram.peek(0xC403)==0,"a closed chest pays nothing");
    ram.poke(flag,0xFF);                                            // the chest has been opened
    const auto paid=session.service(ram,false,0);
    auto xp=[&](std::uint16_t rec) { return ram.peek(static_cast<std::uint16_t>(rec+3))|(ram.peek(static_cast<std::uint16_t>(rec+4))<<8); };
    check(xp(0xC400)==10000 && xp(0xC410)==10000,"the party members get the whole bundle");
    check(xp(0xC420)==10000 && xp(0xC430)==10000,"the companions still to come bank it");
    check(ram.peek(0xC425)==0 && ram.peek(0xC435)==0 && ram.peek(0xC420)==0,"banked experience does not make a companion joined");
    // The cartridge's thresholds: 10,000 is Alis's level 21 and Myau's 20.
    check(ram.peek(0xC405)==21 && ram.peek(0xC415)==20,"levels follow the table at once ("+std::to_string(ram.peek(0xC405))+", "+std::to_string(ram.peek(0xC415))+")");
    check(paid.calls.size()==1 && paid.calls[0].routine==party::refresh,"the game's refresh runs for the new stats");
    check(paid.notices.size()==3 && paid.notices[0]=="Received 10000 XP" && paid.notices[1]=="Alis reached level 21",
          "notes name the bundle and each level");
    const auto again=session.service(ram,false,0);
    check(again.calls.empty() && again.notices.empty() && xp(0xC400)==10000,"a chest pays once");
    // Odin joins: the join routine sets level 1 and the active flag; his
    // banked 10,000 is his level 19.
    ram.poke(0xC420,1); ram.poke(0xC425,1); ram.poke(party::size,2); ram.poke(save_tail::companions,2);
    const auto joined=session.service(ram,false,0);
    check(ram.peek(0xC425)==19 && joined.calls.size()==1 && joined.calls[0].routine==party::refresh,
          "a companion's banked experience counts once he has joined ("+std::to_string(ram.peek(0xC425))+")");
    // A dead member (inactive, with a level) gets nothing, as after a battle.
    ram.poke(0xC410,0);
    for(std::size_t i=0;i<p.contents.size();++i)
        if(p.contents[i].xp==50) { const auto q=catalog.locations()[i].record; ram.poke(static_cast<std::uint16_t>(image[q+2]|(image[q+3]<<8)),0xFF); break; }
    session.service(ram,false,0);
    check(xp(0xC400)==10050 && xp(0xC410)==10000,"a dead member gets nothing");
    std::cout<<"XP as Item: Alis "<<unsigned(ram.peek(0xC405))<<", Myau "<<unsigned(ram.peek(0xC415))<<", Odin "<<unsigned(ram.peek(0xC425))
             <<", Noah banked "<<xp(0xC430)<<" at level "<<unsigned(ram.peek(0xC435))<<"\n";
}

void with_cartridge(const Memory::Rom& image) {
    (void)identify_digest(sha1(image));
    const Catalog catalog(image);
    const auto& locations=catalog.locations();
    xp_session(image,catalog);
    paseo_locations(image,catalog);
    sopia_locations(catalog);
    std::map<LocationKind,int> kinds;
    for(const auto& l:locations) {
        ++kinds[l.kind];
        check(l.requirement.possible(),"every catalogued location can be reached: "+l.name);
    }
    std::cout<<"locations: "<<kinds[LocationKind::item_chest]<<" item chests, "<<kinds[LocationKind::money_chest]
             <<" money chests, "<<kinds[LocationKind::fight_reward]<<" fight rewards, "<<kinds[LocationKind::gift]
             <<" gifts, "<<kinds[LocationKind::search]<<" searches, "<<kinds[LocationKind::shop_slot]<<" shop slots, "
             <<kinds[LocationKind::npc]<<" people, "<<kinds[LocationKind::join]<<" joins\n";
    check(kinds[LocationKind::npc]==5 && kinds[LocationKind::join]==3,"five people and three joins");
    check(catalog.joins().size()==3 && catalog.party_reads().size()==4,"join sites and party-size reads");
    check(kinds[LocationKind::gift]==14 && kinds[LocationKind::search]==2,"the gift and search sites");
    check(kinds[LocationKind::fight_reward]==6,"six fixed fights hold a reward");
    std::map<std::uint16_t,int> ids;
    for(const auto& l:locations) check(++ids[l.id]==1,"location identifiers are unique");

    // The original game is beatable under the logic: if this fails, the logic
    // asks for something the original never needs, or misses a way in.
    check(beatable(catalog,original_placement(catalog)),"the original placement is beatable under the logic");

    // The original placement patches nothing.
    check(patch(image,catalog,original_placement(catalog))==image,"the original placement leaves the image unchanged");
    {
        auto p=original_placement(catalog);
        std::fill(p.shuffled.begin(),p.shuffled.end(),true);
        check(patch(image,catalog,p)==image,"writing every original content back leaves the image unchanged");
    }

    for(const auto shops:{ShopMode::off,ShopMode::stock}) for(const bool money:{false,true}) for(const int extra:{0,1,2,3,4,7,8,16,15,23,32,39,55}) {
        Settings s; s.shops=shops; s.money_chests=money; s.companions=extra&1; s.npc_checks=extra&2; s.cheap_key_items=extra&4;
        s.empty_chests=extra&8 ? EmptyChests::shuffled : extra&16 ? EmptyChests::filled : EmptyChests::vanilla;
        s.xp_items=extra&32;
        const bool settings_companions=s.companions, settings_npc=s.npc_checks;
        const int seeds=400;
        for(int n=0;n<seeds;++n) {
            s.seed=static_cast<std::uint64_t>(n)*7919u+1u;
            const auto p=generate(catalog,s);
            check(beatable(catalog,p),"seed "+s.text()+" is beatable");
            for(std::size_t i=0;i<locations.size();++i)
                check(!(p.contents[i].item==item::land_rover && paseo_side(locations[i])),"seed "+s.text()+": no Land Rover on Paseo's side");
            if(s.xp_items) {
                // XP as Item: the bundles, in chests only; what they replaced
                // is everyday filler or small money, and nothing else changes
                // (bar Filled's extras).
                std::map<std::uint16_t,int> bundles;
                for(std::size_t i=0;i<locations.size();++i) if(p.contents[i].xp) {
                    ++bundles[p.contents[i].xp];
                    check(p.shuffled[i] && locations[i].record && (locations[i].kind==LocationKind::item_chest || locations[i].kind==LocationKind::money_chest) &&
                          !p.contents[i].item && !p.contents[i].money && !p.contents[i].companion,"seed "+s.text()+": experience only in a chest");
                }
                check(bundles==std::map<std::uint16_t,int>{{50,8},{500,5},{1000,3},{5000,2},{10000,1}},"seed "+s.text()+" holds the XP bundles");
                auto have=contents_of(p);
                auto o=original_placement(catalog); o.shuffled=p.shuffled;
                auto expected=pool_of(catalog,o);
                int empties=0;
                for(std::size_t i=0;i<locations.size();++i) empties+=p.shuffled[i] && locations[i].empty_chest;
                if(s.empty_chests==EmptyChests::filled) expected[{0,0}]-=empties;
                int added=0, removed=0;
                std::set<std::pair<ItemId,std::uint16_t>> keys;
                for(const auto& [k,v]:have) keys.insert(k);
                for(const auto& [k,v]:expected) keys.insert(k);
                for(const auto& k:keys) {
                    const int diff=have[k]-expected[k];
                    if(diff>0) { check(s.empty_chests==EmptyChests::filled && !k.second && everyday(k.first),"seed "+s.text()+": only Filled adds"); added+=diff; }
                    if(diff<0) { check((k.first && everyday(k.first) && !k.second) || (!k.first && k.second && k.second<=100),
                                       "seed "+s.text()+": XP replaces everyday filler only"); removed-=diff; }
                }
                check(added-removed==(s.empty_chests==EmptyChests::filled ? empties : 0)-19,"seed "+s.text()+": nineteen fillers became XP");
            } else if(s.empty_chests!=EmptyChests::filled)
                check(contents_of(p)==pool_of(catalog,[&]{ auto o=original_placement(catalog); o.shuffled=p.shuffled; return o; }()),
                      "seed "+s.text()+" moves the original contents without adding or losing any");
            else {
                // Filled: the original contents, and one everyday item for each empty chest.
                auto have=contents_of(p);
                auto o=original_placement(catalog); o.shuffled=p.shuffled;
                int empties=0;
                for(std::size_t i=0;i<locations.size();++i) empties+=p.shuffled[i] && locations[i].empty_chest;
                auto expected=pool_of(catalog,o);
                expected[{0,0}]-=empties;                        // (companions count as {0,0} too)
                for(const auto& [content,count]:expected) have[content]-=count;
                int extras=0;
                for(const auto& [content,count]:have) {
                    if(!count) continue;
                    const auto it=content.first;
                    check(count>0 && content.second==0 && (it==0x24 || it==0x25 || it==item::flash || it==0x28 || it==0x29),
                          "seed "+s.text()+" fills empty chests with everyday items only");
                    extras+=count;
                }
                check(empties==35 && extras==empties,"seed "+s.text()+" fills every empty chest");
            }
            if(n<40) check(generate(catalog,s)==p,"seed "+s.text()+" gives the same placement twice");
            if(n<40 && s.shops==ShopMode::stock) {
                // Key items in shops: 1 meseta with cheap key items, else their price.
                const auto patched=patch(image,catalog,p);
                for(std::size_t i=0;i<locations.size();++i) {
                    const auto& l=locations[i];
                    if(l.kind!=LocationKind::shop_slot || !p.shuffled[i]) continue;
                    const auto item=p.contents[i].item;
                    const unsigned price=patched[l.price]|(patched[l.price+1]<<8);
                    const bool key=catalog.progression().contains(ItemSet{item});
                    check(price==(key && s.cheap_key_items ? 1u : catalog.shop_price(item)),"seed "+s.text()+": the price of "+catalog.item_name(item));
                }
            }
            for(std::size_t i=0;i<locations.size();++i) {
                const auto& l=locations[i];
                if(!p.shuffled[i]) check(p.contents[i]==original_content(l),"an unshuffled location keeps its content");
                const bool chest=l.kind==LocationKind::item_chest || l.kind==LocationKind::money_chest;
                const bool delivered=l.kind==LocationKind::npc || l.kind==LocationKind::join;
                if(p.contents[i].item==0 && !p.contents[i].companion) check(chest || delivered,"money only in chests and delivered events");
                if(p.contents[i].companion) check(chest || delivered || l.kind==LocationKind::fight_reward,"a companion only where it is given once");
                if(l.kind==LocationKind::npc) check(p.shuffled[i]==settings_npc,"NPC checks follow their setting");
                if(l.kind==LocationKind::join) check(p.shuffled[i]==settings_companions,"join events follow the companion setting");
                if(l.kind==LocationKind::shop_slot) check(p.shuffled[i]==(shops==ShopMode::stock && !l.fixed),"shop slots follow the shop setting");
                if(l.kind==LocationKind::money_chest) check(p.shuffled[i]==money,"money chests follow their setting");
                if(l.empty_chest) check(p.shuffled[i]==(s.empty_chests!=EmptyChests::vanilla),"empty chests follow their setting");
                if(!p.contents[i].item && !p.contents[i].money && !p.contents[i].companion && !p.contents[i].xp)
                    check(l.kind==LocationKind::item_chest,"nothing only in an item chest");
            }
            {
                // The seed stays beatable if every missable gift is lost.
                auto lost=p;
                for(std::size_t i=0;i<locations.size();++i) if(locations[i].missable) lost.contents[i]={};
                check(beatable(catalog,lost),"seed "+s.text()+" does not depend on a missable gift");
            }
            {
                // Two Laconian Pots stay reachable: Myau's trade takes one.
                int pots=0;
                for(const auto& c:p.contents) pots+=c.item==item::laconian_pot;
                check(pots>=2,"seed "+s.text()+" keeps both Laconian Pots");
            }
            if(n==0) {
                // (the session names the placeholder in its cartridge's language)
                const auto patched=patch(image,catalog,p,identify_digest(sha1(image))==RomVersion::brazilian);
                check(patched.size()==image.size(),"the patch keeps the size");
                const auto session=patched_session_image(image,catalog,p);
                check(*session==patched && is_patched(*session),"the session image is the patch");
                check(image_digest(*session)==sha1(image),"the session image keeps its source's identity");
                check(image_digest(image)==sha1(image) && !is_patched(image),"the source is not marked as patched");
                const auto spoil=spoiler(catalog,p);
                check(spoil.find("The ending is reachable")!=std::string::npos,"the spoiler reaches the ending");
            }
        }
        std::cout<<"settings "<<s.text().substr(s.text().find('-')+1)<<": "<<seeds<<" seeds beatable\n";
        if(s.npc_checks) {
            const auto p=generate(catalog,s);
            check(p.hints.size()==4,"four hint people each name an item");
            for(const auto& h:p.hints) check(h.person!=h.target && !hint_text(catalog,p,h,false).empty() && !hint_text(catalog,p,h,true).empty(),"hint text");
            // The placement kept in a seed's folder reads back as it was.
            const auto kept=read_placement(catalog,write_placement(catalog,p));
            check(kept && *kept==p,"a placement reads back from its text");
            if(s.empty_chests==EmptyChests::vanilla) {
                // A placement kept before the empty chests were locations has no line for them.
                std::string older;
                std::istringstream lines(write_placement(catalog,p));
                for(std::string line;std::getline(lines,line);) {
                    bool empty=false;
                    for(const auto& l:catalog.locations()) empty|=l.empty_chest && line.starts_with("location "+std::to_string(l.id)+" ");
                    if(!empty) older+=line+"\n";
                }
                const auto read_back=read_placement(catalog,older);
                check(read_back && *read_back==p,"an older placement without the empty chests reads back as it was");
            }
            check(!read_placement(catalog,"psmodern-placement 1\nsettings 1-stock-0\nseeded 1\n"),"a placement missing locations is refused");
            check(!read_placement(catalog,"not a placement"),"other text is refused");
            // Eppi (its shop, its elder, the chest he opens in Camineet's small
            // dungeon): the Compass or the Land Rover.
            unsigned eppi=0;
            for(const auto& l:catalog.locations())
                if(l.name=="Eppi's elder" || (l.floor==2 && l.cell==0x17 && l.kind!=LocationKind::shop_slot) ||
                   (l.kind==LocationKind::shop_slot && l.shop==14)) {
                    ++eppi;
                    check(l.requirement.met(ItemSet{item::compass}) && l.requirement.met(ItemSet{item::land_rover}) &&
                          !l.requirement.met(ItemSet{}),"Eppi with the Compass or the Land Rover: "+l.name);
                }
            check(eppi>=3,"the elder, the chest he opens and Eppi's shop are all checked ("+std::to_string(eppi)+")");
            // Every entrance has a place, and a dungeon location is named by the
            // place of every entrance that reaches it: floors shared by small
            // dungeons (Iala and Naula, Camineet's warehouse and the passageway
            // to Dr. Mad's house) keep their places apart.
            for(std::size_t e=0;e<catalog.entrances().size();++e) check(!catalog.entrance_name(e).empty(),"entrance "+std::to_string(e)+" has a place");
            if(shops==ShopMode::off && !money && extra==2) {   // once per cartridge
                // The automap's REVEALED shows the dungeon the party stands in.
                // Following the stairs and pitfalls from each entrance, every
                // open cell belongs to one place; revealing from any of a
                // place's floors never shows another place's open cell, even
                // where they share a floor (Iala and Naula, the warehouse and
                // the passageway, Medusa's tower and Baya Malay).
                namespace d=game::dungeon;
                const game::DungeonTables tables(image);
                auto open=[](std::uint8_t v) { return !(d::kind(v)==d::CellKind::wall || (d::exit_bit(v) && !d::object_cell(v))); };
                std::map<std::pair<unsigned,unsigned>,std::string> owner;
                std::vector<std::pair<std::string,std::map<unsigned,unsigned>>> starts;   // a place, and one cell on each of its floors
                for(std::size_t e=0;e<catalog.entrances().size();++e) {
                    const auto place=catalog.entrance_name(e);
                    std::map<unsigned,unsigned> first;
                    std::vector<std::pair<unsigned,unsigned>> todo{{catalog.entrances()[e].floor,catalog.entrances()[e].cell}};
                    std::set<std::pair<unsigned,unsigned>> started;
                    while(!todo.empty()) {
                        const auto [floor,cell]=todo.back(); todo.pop_back();
                        if(floor>=d::floor_count || !started.insert({floor,cell}).second) continue;
                        first.emplace(floor,cell);
                        const auto layout=tables.layout(floor);
                        const auto shown=game::dungeon_cells(tables,static_cast<std::uint8_t>(floor),layout,static_cast<std::uint8_t>(cell));
                        for(unsigned c=0;c<d::cells_per_floor;++c) {
                            if(!shown.test(c) || !open(layout[c])) continue;
                            const auto [at,fresh]=owner.emplace(std::pair{floor,c},place);
                            check(fresh || at->second==place,"floor "+std::to_string(floor)+": "+place+" and "+at->second+" reveal the same cell");
                            const auto v=layout[c];
                            if(d::kind(v)==d::CellKind::stairs_up && !d::exit_bit(v)) todo.push_back({floor+1,c});
                            if(d::kind(v)==d::CellKind::stairs_down && !d::exit_bit(v) && floor>0) todo.push_back({floor-1,c});
                            if(d::object_cell(v) && !tables.object_at(static_cast<std::uint8_t>(floor),static_cast<std::uint8_t>(c)) && floor>0)
                                todo.push_back({floor-1,c});
                        }
                    }
                    starts.emplace_back(place,first);
                }
                std::size_t views=0;
                for(const auto& [place,first]:starts) for(const auto& [floor,cell]:first) {
                    const auto layout=tables.layout(floor);
                    const auto shown=game::dungeon_cells(tables,static_cast<std::uint8_t>(floor),layout,static_cast<std::uint8_t>(cell));
                    ++views;
                    for(unsigned c=0;c<d::cells_per_floor;++c)
                        if(shown.test(c) && open(layout[c])) {
                            const auto it=owner.find({floor,c});
                            check(it!=owner.end() && it->second==place,"floor "+std::to_string(floor)+": "+place+" reveals another place's cell");
                        }
                }
                std::cout<<"revealed maps: "<<owner.size()<<" open cells, "<<views<<" revealed floors, each showing one place\n";
            }
            for(const auto& l:catalog.locations())
                for(const auto e:l.entrances) check(catalog.entrance_name(e)==l.region_en,l.region_en+", "+l.name+": every entrance reaching it agrees");
            const std::map<std::string,std::string> sample{{"floor 1 chest at 17h","Camineet's Warehouse"},{"floor 1 money chest at 3Ah","Passageway to Dr. Mad's House"},
                                                           {"floor B3 fight reward at C7h","Iala Cave"},{"floor B1 chest at 77h","Naula Cave"},{"Cake seller","Naula Cave"},
                                                           {"floor 7 fight reward at 67h","Medusa's Tower"},{"floor 9 chest at 11h","Baya Malay"}};
            // Places are named like proper nouns, without a leading article.
            for(const auto& l:catalog.locations())
                check(!l.region_en.starts_with("the ") && !l.region_en.starts_with("a ") && !l.region_pt.starts_with("uma ") &&
                      !l.region_pt.starts_with("um "),l.region_en+": a place name without an article");
            // ...and capitalized: every word but "to" and "on".
            for(const auto& l:catalog.locations()) {
                std::istringstream words(l.region_en);
                for(std::string w;words>>w;)
                    check(w=="to" || w=="on" || std::isupper(static_cast<unsigned char>(w[0])),l.region_en+": every word capitalized");
            }
            for(const auto& [name,place]:sample) {
                bool found=false;
                for(const auto& l:catalog.locations()) if(l.name==name && l.region_en==place) found=true;
                check(found,name+" is in "+place);
            }
            // Each hint person's telling message, read from their code, and
            // the hint repeating every time it plays.
            const std::map<std::string,std::uint16_t> tellings{{"Uzo's villager",0x013E},{"Casba's villager",0x0174},
                                                              {"Sopia's leader",0x01F4},{"Eppi's elder",0x0058}};
            for(const auto& l:catalog.locations())
                if(l.kind==LocationKind::npc)
                    check(l.hint ? tellings.at(l.name)==l.hint_message : l.hint_message==0,"the telling message of "+l.name);
            struct FakeRam : Ram {
                std::array<std::uint8_t,0x10000> bytes{};
                std::uint8_t peek(std::uint16_t a) const override { return bytes[a]; }
                void poke(std::uint16_t a,std::uint8_t v) override { bytes[a]=v; }
            } ram;
            Session session(catalog,p,image);
            check(!session.heard(0x013C) && session.service(ram,false,0).hints.empty(),"another message tells nothing");
            for(const auto& l:catalog.locations())
                if(l.kind==LocationKind::npc && l.name=="Suelo") {
                    // NPC checks on: Suelo's content arrives at the next service.
                    if(!p.settings.npc_checks) break;
                    const auto i=static_cast<std::size_t>(&l-&catalog.locations()[0]);
                    if(!p.contents[i].item) break;
                    FakeRam game;
                    for(unsigned k=0;k<14;++k) game.poke(static_cast<std::uint16_t>(party::chest_found+k),image[party::chest_found+k]);
                    game.poke(l.flag,l.flag_when_zero ? 0 : 1);
                    Session fresh(catalog,p,image);
                    const auto r=fresh.service(game,false,0);
                    check(r.calls.empty() && game.peek(party::inventory_count)==1 && game.peek(party::inventory)==p.contents[i].item,
                          "an NPC's item goes into the bag without calling the game");
                    check(game.peek(party::sound_request)==image[party::chest_found+10],"with the chest's pickup sound");
                    check(r.notices.size()==1 && r.notices[0]=="Received "+catalog.item_name(p.contents[i].item),"and a note naming it");
                    ++npc_deliveries_checked;
                }
            {
                // A shop does not sell a second copy of an item the game never
                // lets go (bit 2 of 01:7FAB), and in a seed what the logic counts;
                // a second Laconian Pot is sold.
                FakeRam bag;
                auto hold=[&](std::initializer_list<ItemId> items) {
                    bag.bytes={}; unsigned k=0;
                    for(const auto id:items) bag.poke(static_cast<std::uint16_t>(party::inventory+k++),id);
                    bag.poke(party::inventory_count,static_cast<std::uint8_t>(k));
                };
                hold({});
                check(!session.refused_purchase(bag,item::land_rover,false),"a first Land Rover is sold");
                hold({0x24,item::land_rover});
                const auto refused=session.refused_purchase(bag,item::land_rover,false);
                check(refused && *refused=="You already have "+catalog.item_name(item::land_rover)+".","a second Land Rover is refused, named");
                check(session.refused_purchase(bag,item::land_rover,true)->rfind("Você já tem ",0)==0,"in Portuguese too");
                // In a seed what the logic counts is kept too (the Passport, the
                // Cake, the Gas Shield, the Laconian Sword...).
                for(const auto kept:{item::dungeon_key,item::road_pass,item::compass,item::mirror_shield,item::miracle_key,
                                     item::passport,item::cake,item::gas_shield,item::laconian_sword}) {
                    hold({kept}); check(session.refused_purchase(bag,kept,false).has_value(),catalog.item_name(kept)+" is never sold twice");
                }
                for(const auto free:{item::flash,ItemId{0x24},ItemId{0x25}}) {
                    hold({free,free}); check(!session.refused_purchase(bag,free,false),catalog.item_name(free)+" can be thrown away: sold again");
                }
                // Where a spot is already done for good (the flute's spot
                // searched, Laerma's torch taken), a carried item is given anyway; anywhere
                // else, or not carried, the game asks as it always does.
                {
                    auto q=p;
                    for(std::size_t i=0;i<catalog.locations().size();++i)
                        if(catalog.locations()[i].kind==LocationKind::search || catalog.locations()[i].kind==LocationKind::gift) q.shuffled[i]=true;
                    const Session given(catalog,q,image);
                    hold({0x25});
                    bag.poke(party::area,7);
                    check(given.give_anyway(bag,0x28B7,0x25),"the flute's spot gives a carried item");
                    check(!given.give_anyway(bag,0x28B7,0x24),"an item not carried: the game asks as always");
                    bag.poke(party::area,1);
                    check(!given.give_anyway(bag,0x28B7,0x25),"the shield's spot asks as always");
                    check(given.give_anyway(bag,0x2585,0x25),"Laerma's tree gives a carried item");
                    check(!given.give_anyway(bag,0x554E,0x25) && !given.give_anyway(bag,0x5153,0x25),"Hapsby's spot and the cake seller ask as always");
                    hold({item::laconian_pot});
                    check(given.give_anyway(bag,0x2585,item::laconian_pot),"a second Laconian Pot comes from the tree");
                    const Session plain(catalog,original_placement(catalog),image);
                    check(!plain.give_anyway(bag,0x2585,item::laconian_pot),"no seed: the cartridge's own rules");
                }
                // A gift the game pays out gets a note naming it; none for the
                // companion placeholder (its join has its own) or a full bag.
                hold({});
                check(session.received(bag,0x26,false)=="Received "+catalog.item_name(0x26),"a gift is named in a note");
                check(session.received(bag,0x26,true)->rfind("Recebeu ",0)==0,"in Portuguese too");
                check(!session.received(bag,item::companion_token,false),"the companion placeholder gets no note");
                bag.poke(party::inventory_count,24);
                check(!session.received(bag,0x26,false),"a full bag: no note, the game adds nothing");
                hold({item::laconian_pot});
                check(!session.refused_purchase(bag,item::laconian_pot,false),"a second Laconian Pot is sold");
                hold({item::laconian_pot,item::laconian_pot});
                check(session.refused_purchase(bag,item::laconian_pot,false).has_value(),"a third is not");
                // Every item the game will not let go has the mark the drop routine
                // tests, and in a seed so does what the logic counts.
                for(ItemId id=item::first;id<=item::last;++id) {
                    hold({id});
                    const bool kept=(image[0x7FAB+id]!=0xFF && (image[0x7FAB+id]&0x04)) || catalog.kept_in_seeds(id);
                    check(session.refused_purchase(bag,id,false).has_value()==(kept && id!=item::laconian_pot),
                          "item "+std::to_string(id)+" follows the cartridge's mark");
                }
            }
            for(int visit=0;visit<2;++visit) {
                check(session.heard(0x013E),"Uzo's villager's telling is heard");
                const auto told=session.service(ram,false,0).hints;
                check(told.size()==1 && told[0].rfind("Hint: ",0)==0,"the hint is told on every visit");
                check(session.service(ram,false,0).hints.empty(),"and only once per visit");
            }
            {
                // A party with a gap (Odin's event ran as the original's on a
                // seed made before 2026-12-04): Odin's record is cleared and
                // Myau joins in his place.
                FakeRam gap; gap.bytes[0xC604]=1;                    // (Eppi's elder not spoken to)
                const auto& joins=catalog.joins();
                gap.bytes[joins[1].record]=1; gap.bytes[joins[1].record+party::level]=4;
                gap.bytes[party::size]=2;
                Session mended(catalog,p,image);
                const auto r=mended.service(gap,false,0);
                check(r.calls.size()==1 && r.calls[0].routine==party::join_routine && r.calls[0].iy==joins[0].record,"Myau joins in Odin's place");
                check(gap.bytes[joins[1].record+party::level]==0 && gap.bytes[joins[1].record]==0,"Odin's record is cleared");
                check(gap.bytes[party::size]==joins[0].party_size && gap.bytes[save_tail::companions]==1,"the party counts one companion");
                gap.bytes[joins[0].record+party::level]=1;            // the join routine's work
                check(mended.service(gap,false,0).calls.empty() && gap.bytes[party::size]==joins[0].party_size,"then the party is left alone");
                // A dead Myau keeps his level and is no gap.
                FakeRam dead; dead.bytes[0xC604]=1;
                dead.bytes[joins[0].record+party::level]=3; dead.bytes[joins[1].record]=1; dead.bytes[joins[1].record+party::level]=2;
                dead.bytes[party::size]=2; dead.bytes[save_tail::companions]=2;
                Session alive(catalog,p,image);
                check(alive.service(dead,false,0).calls.empty() && dead.bytes[party::size]==2 && dead.bytes[joins[1].record+party::level]==2,
                      "a party in order is left alone");
            }
            {
                // Eppi's elder: the original clears his chest's flag on a yes
                // only when the bag has no Dungeon Key; the host makes the yes
                // reveal it once, whatever the bag holds, and never again.
                for(const auto& l:catalog.locations())
                    if(l.kind==LocationKind::npc) check(l.question_message==(l.name=="Eppi's elder" ? 0x0056 : 0),"the question message of "+l.name);
                FakeRam eppi; eppi.bytes[0xC604]=1;
                Session talk(catalog,p,image);
                talk.heard(0x0056,eppi);                       // the question; a yes with the Dungeon Key in the bag
                talk.heard(0x0058,eppi);                       // leaves the flag alone, and the telling follows
                check(eppi.bytes[0xC604]==0,"the elder's yes reveals the chest even with the Dungeon Key");
                bool received=false;
                for(int k=0;k<8;++k) for(const auto& n:talk.service(eppi,false,0).notices)       // an item, money or a companion
                    received|=n.rfind("Received ",0)==0 || n.find(" joins the party")!=std::string::npos;
                check(received,"and the elder's content is given");
                eppi.bytes[0xC604]=1;                          // the chest is opened
                talk.heard(0x0056,eppi);
                eppi.bytes[0xC604]=0;                          // a yes without the key: the original clears the flag again
                talk.heard(0x0058,eppi);
                check(eppi.bytes[0xC604]==1,"a later talk does not bring the chest back");
                eppi.bytes[0xC604]=0;                          // a no answer tells something else: nothing is touched
                talk.heard(0x0056,eppi); talk.heard(0x0060,eppi);
                check(eppi.bytes[0xC604]==0,"a no leaves the flag as the game left it");
            }
            auto off=s; off.npc_checks=false;
            Session quiet(catalog,generate(catalog,off),image);
            check(!quiet.heard(0x013E),"no hints without NPC checks");
        }
        if(s.companions) {
            const auto p=generate(catalog,s);
            int companions=0;
            for(const auto& c:p.contents) companions+=c.companion;
            check(companions==3,"three Progressive Companions in a seed");
            const auto patched=patch(image,catalog,p);
            check(std::string(patched.begin()+catalog.token_name(),patched.begin()+catalog.token_name()+4)=="ALLY","the placeholder is named");
        }
        {
            // A seed retargets the joins and the party-size reads to the
            // session's scratch record and markers.
            const auto p=generate(catalog,s);
            check(p.seeded,"a generated placement is a seed's");
            const auto patched=patch(image,catalog,p);
            for(std::size_t n=0;n<catalog.joins().size();++n) {
                const auto& j=catalog.joins()[n];
                check((patched[j.record_operand]|(patched[j.record_operand+1]<<8))==save_tail::scratch_record,"a join writes the scratch record");
                check((patched[j.party_operand]|(patched[j.party_operand+1]<<8))==save_tail::join_marker+n,"a join sets its marker");
            }
            for(const auto& [at,marker]:catalog.party_reads())
                check((patched[at]|(patched[at+1]<<8))==marker,"a party-size read asks its join's marker");
        }
        {
            // Scion's secret is listed under the name of what it gives.
            const auto p=generate(catalog,s);
            const auto patched=patch(image,catalog,p);
            check(catalog.secret_gift().has_value(),"the secret's gift is known");
            const auto& c=p.contents[*catalog.secret_gift()];
            const ItemId shown=c.companion ? item::companion_token : c.item;
            const auto name=[&](const Memory::Rom& rom,ItemId id) {
                return std::string(rom.begin()+catalog.item_name_entry(id),rom.begin()+catalog.item_name_entry(id)+8);
            };
            check(name(patched,item::secrets)==name(patched,shown),"the secret is listed as "+catalog.item_name(shown));
            // Its row costs 1 meseta with cheap key items when it gives a key item.
            unsigned rows=0;
            for(const bool cheap:{false,true}) {
                auto q=p; q.settings.cheap_key_items=cheap;
                q.contents[*catalog.secret_gift()]={item::road_pass,0,false};
                const auto r=patch(image,catalog,q);
                for(const auto& l:catalog.locations())
                    if(l.kind==LocationKind::shop_slot && l.original_item==item::secrets) {
                        const unsigned price=r[l.price]|(r[l.price+1]<<8), original=image[l.price]|(image[l.price+1]<<8);
                        check(price==(cheap ? 1u : original),"the secret's row costs 1 only with cheap key items");
                        ++rows;
                    }
            }
            check(rows==2,"the secret's row is found");
            check(catalog.item_name(item::secrets)!=catalog.item_name(shown),"the original lists another name ("+catalog.item_name(item::secrets)+")");
            const auto original=patch(image,catalog,original_placement(catalog));
            check(name(original,item::secrets)==name(Memory::Rom(image.begin(),image.end()),item::secrets),"the original placement keeps its name");
        }
    }
}
}


int main(int argc, char** argv) {
    try {
        requirement_algebra();hovercraft_gates();
        settings_text();
        if(argc==3) {
            // Both cartridges: a seed patches each with the same placement
            // (the session's language images), so their catalogs must agree
            // location by location, and one placement must fit both.
            const auto us=read_rom_image(argv[1]), br=read_rom_image(argv[2]);
            const Catalog a(us), b(br);
            check(a.locations().size()==b.locations().size(),"both cartridges have the same locations");
            for(std::size_t i=0;i<a.locations().size();++i) {
                const auto& x=a.locations()[i]; const auto& y=b.locations()[i];
                check(x.id==y.id && x.kind==y.kind && x.original_item==y.original_item && x.original_money==y.original_money &&
                      x.requirement.options()==y.requirement.options() && x.missable==y.missable && x.fixed==y.fixed &&
                      x.hint_message==y.hint_message && x.flag==y.flag,"location "+x.name+" agrees on both cartridges");
            }
            check(a.goal().options()==b.goal().options() && a.secret_gift()==b.secret_gift(),"the goal and the secret agree");
            for(rando::ItemId id=item::first;id<=item::last;++id)
                check(a.shop_price(id)==b.shop_price(id),"item "+std::to_string(id)+" has one price on both");
            Settings s; s.seed=4242; s.companions=true; s.npc_checks=true; s.cheap_key_items=true;
            const auto p=generate(a,s);
            check(generate(b,s)==p,"the same seed gives the same placement on both");
            check(beatable(b,p),"and it is beatable on the Brazilian cartridge");
            std::cout<<"both cartridges agree on "<<a.locations().size()<<" locations\n";
        } else if(argc>1) {
            const auto image=read_rom_image(argv[1]);
            with_cartridge(image);
        }
        std::cout<<"NPC deliveries checked: "<<npc_deliveries_checked<<"\nrando tests passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
