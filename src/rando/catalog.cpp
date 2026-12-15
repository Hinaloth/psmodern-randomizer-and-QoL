// SPDX-License-Identifier: GPL-3.0-or-later
#include "rando/catalog.h"
#include "rando/logic.h"
#include "game/dungeon.h"
#include "game/dungeon_tables.h"
#include <array>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

namespace psmodern::rando {
namespace {
namespace d=game::dungeon;
using namespace item;
constexpr std::size_t image_bytes=512*1024;

// Banks 0 and 1 sit at their own addresses in the image; bank 3 tables are
// read through the third memory slot.
constexpr std::size_t bank3(std::uint16_t address) { return 3*0x4000u+(address&0x3FFFu); }
constexpr std::size_t shop_table=bank3(0xB70D);       // 10-byte stock lists, indexed by the scene byte & 1Fh
constexpr unsigned shop_records=30;
constexpr std::size_t sale_prices=bank3(0xB82F);      // a word per item, indexed by item & 3Fh (00:2CCF)
constexpr std::size_t item_name_operand=0x3577;       // `ld de,nn` of the item-name line (00:3576)
constexpr std::size_t item_properties=0x7FAB;         // 01:7FAB, a byte per item: who equips it (upper nibble), where
constexpr std::size_t area_records=0x0DF1;            // 14-byte area records (00:0BD1); +12 the entrance list
constexpr unsigned area_count=11, area_record_bytes=14;
constexpr std::uint8_t entrance_dungeon=0x0A, entrance_scene=0x0C;
constexpr std::uint8_t ld_a_n=0x3E;
constexpr std::uint8_t medusa=0x43;                    // the fixed fight that needs the mirror shield
constexpr std::uint16_t unsellable_price=500;

std::uint16_t word(std::span<const std::uint8_t> image, std::size_t at) {
    return static_cast<std::uint16_t>(image[at]|(image[at+1]<<8));
}
std::string hex2(unsigned v) { char b[8]; std::snprintf(b,sizeof b,"%02Xh",v&0xFF); return b; }

// An `ld a,n` whose operand is the item a gift hands out or checks.
void expect_item_load(std::span<const std::uint8_t> image, std::size_t site, ItemId item, const std::string& what) {
    if(image[site]!=ld_a_n || image[site+1]!=item)
        throw std::invalid_argument("The image does not hold the expected item instruction for "+what+".");
}

// Plain names for hints and the spoiler log, English and Portuguese.
struct Place { const char* en; const char* pt; };
// Each dungeon entrance's place: the maintainer's logic sheet (after the
// Phantasy Star Cave), the US cartridge's spelling (TAJIM). Places that share
// floors (Iala and Naula; Camineet's warehouse and the passageway to Dr.
// Mad's house; Medusa's tower and Baya Malay) are told apart by entrance.
std::optional<Place> entrance_place(unsigned area, unsigned floor, unsigned cell) {
    struct Entry { unsigned area, floor, cell; Place place; };
    static const Entry entries[]{
        {0,0,0x15,{"Passage to Gothic","passagem para Gothic"}},
        {0,0,0x5A,{"Passage to Gothic","passagem para Gothic"}},
        {5,0,0x2E,{"Passage to Gothic","passagem para Gothic"}},
        {0,0,0xDC,{"Odin's Cave","caverna de Odin"}},
        {0,1,0xD2,{"Dr. Luveno's Hideout","esconderijo do Dr. Luveno"}},
        {4,2,0x5E,{"Camineet's Warehouse","armazém de Camineet"}},
        {5,2,0x12,{"Passageway to Dr. Mad's House","passagem para a casa do Dr. Mad"}},
        {5,2,0xDE,{"Passageway to Dr. Mad's House","passagem para a casa do Dr. Mad"}},
        {0,4,0xD8,{"Medusa's Tower","torre da Medusa"}},
        {0,11,0xB9,{"Baya Malay","Baya Malay"}},
        {0,19,0xDE,{"Iala Cave","caverna Iala"}},
        {0,19,0x13,{"Naula Cave","caverna Naula"}},
        {0,20,0xCB,{"Passageway to Baya Malay","passagem para Baya Malay"}},
        {0,20,0x21,{"Passageway to Baya Malay","passagem para Baya Malay"}},
        {5,21,0xD8,{"Dr. Mad's House","casa do Dr. Mad"}},
        {6,21,0xD1,{"Drasgow's Dungeon","masmorra de Drasgow"}},
        {0,22,0x21,{"Passageway to Abion","passagem para Abion"}},
        {0,22,0xDE,{"Passageway to Abion","passagem para Abion"}},
        {0,23,0xD7,{"Lost Island Tower","torre da Ilha Perdida"}},
        {1,30,0x69,{"Maharu Cave","caverna Maharu"}},
        {7,33,0x61,{"Passageway to Paseo's Palace","passagem para o palácio de Paseo"}},
        {7,33,0xD4,{"Passageway to Paseo's Palace","passagem para o palácio de Paseo"}},
        {1,36,0xD9,{"Tajim's Cave","caverna de Tajim"}},
        {1,39,0xD3,{"Casba Cave","caverna de Casba"}},
        {7,39,0xDC,{"Casba Cave","caverna de Casba"}},
        {8,40,0x23,{"Passageway to Skure","passagem para Skure"}},
        {9,40,0x6B,{"Passageway to Skure","passagem para Skure"}},
        {8,40,0xDD,{"Passageway to Twintown","passagem para Twintown"}},
        {9,40,0x87,{"Passageway to Twintown","passagem para Twintown"}},
        {2,42,0xDD,{"Fort Guaron","forte Guaron"}},
        {2,43,0xD1,{"Corona Tower","torre Corona"}},
        {2,47,0xD2,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,47,0xDD,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,48,0x2E,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,48,0x79,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,48,0x87,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,48,0xED,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,49,0x1C,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,49,0xE2,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,50,0x59,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,50,0xDB,{"Passageway on Dezoris","passagem em Dezoris"}},
        {2,52,0xD3,{"Laconian Shield Dungeon","Masmorra do Escudo Lacônico"}},
        {2,58,0xDD,{"AeroPrism Cave","Caverna do AeroPrisma"}},
        {10,57,0xD6,{"Air Castle","Castelo Aéreo"}},
    };
    for(const auto& e:entries) if(e.area==area && e.floor==floor && e.cell==cell) return e.place;
    return std::nullopt;
}

}
std::size_t Catalog::sale_price_entry(ItemId id) { return sale_prices+2u*(id&0x3Fu); }
std::size_t Catalog::property_entry(ItemId id) { return item_properties+id; }
namespace {
const char* shop_town(unsigned shop);
const char* shop_town_pt(unsigned shop) { return shop==10 ? "espaçoporto de Palma" : shop_town(shop); }
const char* shop_town(unsigned shop) {
    if(shop<=3) return "Camineet";
    if(shop<=6) return "Parolit";
    if(shop<=8) return "Scion";
    if(shop==10) return "Palma's Spaceport";
    if(shop<=12) return "Paseo";
    if(shop==14) return "Eppi";
    if(shop==15) return "Gothic";
    if(shop==16) return "Loar";
    if(shop<=19) return "Abion";
    if(shop<=21) return "Uzo";
    if(shop<=23) return "Casba";
    if(shop<=26) return "Skure";
    return "Twintown";
}

struct AreaRecords { unsigned area; std::size_t first, end; };
// Each area's entrance list runs from its pointer to the next area's list (the
// lists share one terminator, so the scan would otherwise run into the next).
std::vector<AreaRecords> area_lists(std::span<const std::uint8_t> image) {
    std::vector<std::pair<std::size_t,unsigned>> starts;
    for(unsigned a=0;a<area_count;++a)
        starts.emplace_back(bank3(word(image,area_records+a*area_record_bytes+12)),a);
    std::vector<AreaRecords> out;
    for(const auto& [start,area]:starts) {
        std::size_t end=start;
        std::size_t limit=SIZE_MAX;
        for(const auto& [other,_]:starts) if(other>start && other<limit) limit=other;
        while(image[end]!=0xFF && end<limit) end+=6;
        out.push_back({area,start,end});
    }
    return out;
}
}

Catalog::Catalog(std::span<const std::uint8_t> image) {
    if(image.size()<image_bytes) throw std::invalid_argument("The randomizer needs a 512 KiB image.");
    const game::DungeonTables tables(image);

    // Item names and prices.
    const auto names=word(image,item_name_operand);
    std::map<ItemId,std::uint16_t> shop_prices;
    for(unsigned s=0;s<shop_records;++s) {
        const auto at=shop_table+s*10;
        for(unsigned k=0;k<=image[at] && k<3;++k) {
            const ItemId id=image[at+1+3*k];
            if(ItemSet::valid(id)) shop_prices.emplace(id,word(image,at+2+3*k));
        }
    }
    for(ItemId id=first;id<=last;++id) {
        std::string n;
        for(unsigned c=0;c<8;++c) { const char ch=static_cast<char>(image[names+id*8u+c]); n+=(ch>=' ' && ch<0x7F && ch!='e') ? ch : ' '; }
        while(!n.empty() && n.back()==' ') n.pop_back();
        names_[id]=n;
        const auto sale=word(image,sale_prices+2u*(id&0x3F));
        if(const auto p=shop_prices.find(id);p!=shop_prices.end()) prices_[id]=p->second;
        else prices_[id]=sale ? static_cast<std::uint16_t>(std::min(0xFFFF,sale*2)) : unsellable_price;
    }

    // The dungeon entrances of every area, and what each needs.
    std::vector<DungeonEntrance> entrances;
    std::set<unsigned> shops_seen;
    for(const auto& list:area_lists(image)) {
        for(auto at=list.first;at<list.end;at+=6) {
            if(image[at+2]==entrance_dungeon)
                entrances.push_back({image[at+3],image[at+4],gate::entrance(list.area,image[at+3],image[at+4]),list.area,image[at],image[at+1]});
            else if(image[at+2]==entrance_scene && image[at+3]>=0x16 && image[at+3]<=0x1B)
                shops_seen.insert(image[at+4]&0x1Fu);
        }
    }
    const DungeonReach reach(tables,entrances);
    entrances_=entrances;
    // Where a dungeon location is: the place of the first entrance reaching it.
    auto dungeon_place=[&](const std::vector<std::size_t>& from, unsigned floor) {
        if(!from.empty()) {
            const auto& e=entrances[from.front()];
            if(const auto p=entrance_place(e.area,e.floor,e.cell)) return *p;
        }
        throw std::logic_error("No named entrance reaches a dungeon location on floor "+std::to_string(floor)+".");
    };
    // A floor as the map window labels it (docs/how-it-works/dungeons.md).
    auto floor_text=[&](unsigned floor) {
        const int level=tables.floor_level(floor);
        return "floor "+(level<0 ? "B"+std::to_string(-level) : std::to_string(level));
    };

    // Chests and fixed-fight rewards: the object records, keeping only the first
    // record of a cell (the scan stops there, 01:6963).
    const auto objects=bank3(d::objects_table.address);
    std::set<std::pair<unsigned,unsigned>> cells;
    for(unsigned index=0;image[objects+index*7]!=d::table_end;++index) {
        const auto at=objects+index*7;
        const std::uint8_t floor=image[at], cell=image[at+1], type=image[at+4], a=image[at+5], b=image[at+6];
        if(!cells.insert({floor,cell}).second) continue;
        const auto value=tables.layout(floor)[cell];
        if(!d::object_cell(value)) continue;                    // the check never reads it
        Location l;
        l.id=static_cast<std::uint16_t>(0x1000+index);
        l.floor=floor; l.cell=cell; l.record=at;
        l.requirement=reach.object(floor,cell);
        l.entrances=reach.reaching(floor,cell);
        // Two chests appear only after an event (the logic sheet): the one in
        // Odin's cave once he is cured (00:2482 clears its flag), the one in
        // Camineet's small dungeon once Eppi's elder has spoken.
        if(floor==0 && cell==0x36) l.requirement=l.requirement&ItemSet{alsulin};
        if(floor==2 && cell==0x17) l.requirement=l.requirement&gate::eppi();
        const auto where=dungeon_place(l.entrances,floor);
        l.region_en=where.en; l.region_pt=where.pt;
        const std::string spot=" at "+hex2(cell);
        if(type==d::item_chest && a!=0) {
            l.kind=LocationKind::item_chest; l.original_item=a; l.item_operands={at+5}; l.name=floor_text(floor)+" chest"+spot;
        } else if(type==d::item_chest) {
            l.kind=LocationKind::item_chest; l.empty_chest=true; l.item_operands={at+5};
            l.name=floor_text(floor)+(b ? " trapped chest" : " empty chest")+spot;
        } else if(type==d::money_chest) {
            l.kind=LocationKind::money_chest; l.original_money=static_cast<std::uint16_t>(a|(b<<8)); l.name=floor_text(floor)+" money chest"+spot;
        } else if(type==d::fixed_fight && a!=0 && b!=0) {
            l.kind=LocationKind::fight_reward; l.original_item=b; l.item_operands={at+6}; l.name=floor_text(floor)+" fight reward"+spot;
            if(a==medusa) l.requirement=l.requirement&ItemSet{mirror_shield};
        } else continue;
        if(!l.requirement.possible()) continue;                // no entrance reaches it
        locations_.push_back(std::move(l));
    }

    // Story gifts. Each lists every `ld a,n` of its handler that names the item
    // it gives, so a check for the item already carried follows the new item.
    struct Gift { const char* name; ItemId item; std::vector<std::uint16_t> sites; Requirement requirement; bool missable=false;
                  Place place{"",""}; std::vector<std::uint16_t> checks{}; bool spent_first=false; };
    // Each check is a `call 282E` (the party carries the item?) that comes
    // before the give; the location keeps its return address.
    auto carry_checks=[&](const Gift& g, Location& l) {
        for(const auto call:g.checks) {
            if(call+2u>=image.size() || image[call]!=0xCD || image[call+1]!=0x2E || image[call+2]!=0x28)
                throw std::invalid_argument(std::string("The image has no carry check for ")+g.name+".");
            l.carry_checks.push_back(static_cast<std::uint16_t>(call+3u));
        }
        l.spent_first=g.spent_first;
    };
    auto exit_at=[&](std::uint8_t floor,std::uint8_t cell,const char* what) {
        const auto e=tables.exit_at(floor,cell);
        if(!e || e->kind!=0xFF) throw std::invalid_argument(std::string("The image has no scene exit for ")+what+".");
        return reach.exit(floor,cell);
    };
    auto event_at=[&](std::uint8_t floor,std::uint8_t cell,const char* what) {
        const auto o=tables.object_at(floor,cell);
        if(!o || o->type!=d::event) throw std::invalid_argument(std::string("The image has no event for ")+what+".");
        return reach.object(floor,cell);
    };
    const std::vector<Gift> gifts{
        {"Nekise's gift",laconian_pot,{0x4908,0x4910},Requirement::always(),false,{"Camineet","Camineet"}},
        {"the secret",road_pass,{0x2C6C},Requirement::always(),false,{"Scion's Second-Hand Shop","loja de usados de Scion"},{0x2C71}},
        // The office sells no Passport once Luveno's ship is the party's
        // (maintainer's play-test, 2026-12-14).
        {"Passport office",passport,{0x4B37},Requirement::all({road_pass}),true,{"Palma's Spaceport","espaçoporto de Palma"},{0x4B3C}},
        {"Myau's trade",alsulin,{0x4C5F},Requirement::all(gate::motavia_near|ItemSet{laconian_pot}),false,{"Paseo","Paseo"}},
        // The Governor skips the gift once the party has four members (01:4C9F),
        // which a letter found elsewhere makes possible.
        {"Governor's letter",letter,{0x4CA6,0x4CC0,0x4CC9},Requirement::all(gate::motavia_near|ItemSet{cake}),true,{"Paseo","Paseo"},{0x4CA8}},
        {"Gas shield seller",gas_shield,{0x4FCC},exit_at(21,0x3E,"the gas shield"),false,{"Drasgow","Drasgow"},{0x4FD1}},
        {"Cake seller",cake,{0x514B},exit_at(16,0x65,"the cake"),false,{"Naula Cave","caverna Naula"},{0x5150}},
        {"Damor's crystal",crystal,{0x532B},exit_at(15,0xC5,"the crystal"),false,{"Baya Malay","Baya Malay"},{0x5330}},
        {"Torch trade",torch,{0x541C},exit_at(46,0x3D,"the torch")&ItemSet{amber_eye},false,{"Corona Tower","Torre Corona"}},
        {"Tajim's reward",frad_mantle,{0x543C,0x54C8},event_at(34,0x24,"Tajima")&gate::noah,false,{"Tajim's Cave","caverna de Tajim"},{0x5441}},
        {"Dr. Mad's reward",laconian_pot,{0x4A29,0x4A36},event_at(21,0xC8,"Dr. Mad")&gate::myau,false,{"Abion","Abion"},{0x4A2B}},
        {"Hapsby",hapsby,{0x5546},Requirement::all(gate::palma_east|ItemSet{polymaterial}),false,{"Bortevo","Bortevo"},{0x554B}},
        // Bortevo's hovercraft: Casba's villager tells of it (sheet), Hapsby repairs it (01:556C).
        {"Hovercraft",hovercraft,{0x5576},Requirement::all(gate::spaceship|ItemSet{hapsby}),false,{"Bortevo","Bortevo"},{0x557B}},
        // The Laerma tree on Dezoris: the Ice Digger's passage, the torch, and a
        // Laconian Pot besides the one Myau's trade took (sheet). The tree takes
        // the torch (00:2571) before it asks whether the party carries the nuts.
        {"Laerma nuts",nuts,{0x257D},Requirement::all(gate::spaceship|ItemSet{ice_digger,torch,second_laconian_pot}),false,{"Dezoris","Dezoris"},{0x2582},true},
    };
    for(std::size_t n=0;n<gifts.size();++n) {
        const auto& g=gifts[n];
        Location l;
        l.id=static_cast<std::uint16_t>(0x2000+n); l.kind=LocationKind::gift; l.name=g.name;
        l.original_item=g.item; l.requirement=g.requirement; l.missable=g.missable;
        l.region_en=g.place.en; l.region_pt=g.place.pt;
        for(const auto site:g.sites) { expect_item_load(image,site,g.item,g.name); l.item_operands.push_back(site+1u); }
        carry_checks(g,l);
        if(g.sites.front()==0x2C6C) secret_gift_=locations_.size();
        // The gifts given inside a dungeon: where.
        static const std::map<std::string,std::pair<std::uint8_t,std::uint8_t>> inside{
            {"Gas shield seller",{21,0x3E}},{"Cake seller",{16,0x65}},{"Damor's crystal",{15,0xC5}},
            {"Torch trade",{46,0x3D}},{"Tajim's reward",{34,0x24}},{"Dr. Mad's reward",{21,0xC8}}};
        if(const auto at=inside.find(g.name); at!=inside.end()) {
            l.floor=at->second.first; l.cell=at->second.second;
            l.entrances=reach.reaching(l.floor,l.cell);
            const auto where=dungeon_place(l.entrances,l.floor);
            l.region_en=where.en; l.region_pt=where.pt;
        }
        locations_.push_back(std::move(l));
    }
    // The two buried items (search, 00:2839): the flute in location 7 once the
    // villager has told of it, the shield in location 1 once Sopia's leader has.
    // Both reach the shared tail's carry check (00:28B4); each asks for its
    // location number (C309) with a `cp n` (00:2873, 00:2894).
    const std::vector<Gift> searches{
        {"Buried flute",flute,{0x2890},Requirement::all(gate::spaceship),false,{"Gothic","Gothic"},{0x28B4}},          // Uzo's villager, then Gothic
        {"Buried shield",mirror_shield,{0x28AC},Requirement::all(gate::spaceship|ItemSet{gas_shield,hovercraft}),false,{"Motavia","Motavia"},{0x28B4}},  // Sopia, the lake's island
    };
    const std::array<std::uint16_t,2> search_areas{0x2873,0x2894};
    for(std::size_t n=0;n<searches.size();++n) {
        const auto& g=searches[n];
        Location l;
        l.id=static_cast<std::uint16_t>(0x2100+n); l.kind=LocationKind::search; l.name=g.name;
        l.original_item=g.item; l.requirement=g.requirement;
        l.region_en=g.place.en; l.region_pt=g.place.pt;
        carry_checks(g,l);
        for(const auto site:g.sites) {
            expect_item_load(image,site,g.item,g.name);
            l.item_operands.push_back(site+1u);
            // `ld a,FFh; ld (nn),a` just before: the story byte is spent first.
            l.spent_first=l.spent_first || (site>=5 && image[site-5]==ld_a_n && image[site-4]==0xFF && image[site-3]==0x32);
        }
        if(image[search_areas[n]]!=0xFE) throw std::invalid_argument(std::string("The image has no location test for ")+g.name+".");
        l.area=image[search_areas[n]+1];
        locations_.push_back(std::move(l));
    }

    // Shops: every stock list a town scene opens. A shop is named by what it
    // sold first (the Phantasy Star Cave's kinds): food (Cola, Burger), an
    // armory (anything equipped: the upper nibble of 01:7FAB), vehicles, or
    // a second-hand shop.
    auto equipment=[&](ItemId id) { const auto p=image[item_properties+id]; return p!=0xFF && (p>>4)!=0; };
    for(const auto s:shops_seen) {
        const auto at=shop_table+s*10;
        const auto town=gate::shop(s);
        bool food=false, arms=false, vehicles=true;
        for(unsigned k=0;k<=image[at] && k<3;++k) {
            const ItemId id=image[at+1+3*k];
            food|=id==0x24 || id==0x25;                    // COLA, BURGER
            arms|=equipment(id);
            vehicles&=id>=land_rover && id<=ice_digger;
        }
        const std::string kind_en=food ? "Food Shop" : arms ? "Armory" : vehicles ? "Vehicle Shop" : "Second-Hand Shop";
        const std::string kind_pt=food ? "lanchonete" : arms ? "armaria" : vehicles ? "loja de veículos" : "loja de usados";
        for(unsigned k=0;k<=image[at] && k<3;++k) {
            const ItemId id=image[at+1+3*k];
            if(!ItemSet::valid(id)) continue;
            Location l;
            l.id=static_cast<std::uint16_t>(0x3000+s*4+k); l.kind=LocationKind::shop_slot;
            l.name="item "+std::to_string(k+1);
            l.shop=static_cast<std::uint8_t>(s); l.slot=static_cast<std::uint8_t>(k);
            l.original_item=id; l.requirement=town;
            l.item_operands={at+1+3*k}; l.price=at+2+3*k;
            l.fixed=(id==flash || id==secrets);        // light stays on sale; the third secret is a gift
            l.region_en=std::string(shop_town(s))+"'s "+kind_en; l.region_pt=kind_pt+" de "+shop_town_pt(s);
            locations_.push_back(std::move(l));
        }
    }

    // People whose first talk sets a story byte (maintainer's play-test and
    // 01:48E6, 01:4F2B, 01:4F68, 01:509D, 01:4BAx). They give nothing in the
    // original; with NPC checks on, each holds one filler item and the four
    // who tell of something also give a hint.
    // hint_site: the telling branch's `ld hl,message; jp 575A` (01:4F2E,
    // 01:4F6B, 01:50A0, 01:4BB7), which every talk with that answer runs;
    // Sopia's leader charges her fee again each time, as in the original.
    // question_site: a `ld hl,message; call 575A` that starts the talk, for an
    // event the host decides itself (01:4B9D, Eppi's elder: the original
    // clears his chest's flag on a yes only without the Dungeon Key in the
    // bag, 01:4BAB-4BB5, which a seed where that chest holds something else
    // cannot rely on).
    struct Talk { const char* name; std::uint16_t flag; bool when_zero; ItemId item; std::uint16_t money; std::uint16_t hint_site;
                  Requirement requirement; Place place; std::uint16_t question_site=0; };
    const std::vector<Talk> talks{
        {"Suelo",0xC501,false,0x25,0,0,Requirement::always(),{"Camineet","Camineet"}},
        {"Uzo's villager",0xC507,false,0,200,0x4F2E,Requirement::all(gate::spaceship),{"Uzo","Uzo"}},
        {"Casba's villager",0xC508,false,0x29,0,0x4F6B,Requirement::all(gate::spaceship),{"Casba","Casba"}},
        {"Sopia's leader",0xC509,false,0,300,0x50A0,Requirement::all(gate::spaceship|ItemSet{gas_shield}),{"Sopia","Sopia"}},
        {"Eppi's elder",0xC604,true,0x28,0,0x4BB7,gate::eppi(),{"Eppi","Eppi"},0x4B9D},
    };
    for(std::size_t n=0;n<talks.size();++n) {
        const auto& t=talks[n];
        Location l;
        l.id=static_cast<std::uint16_t>(0x2200+n); l.kind=LocationKind::npc; l.name=t.name;
        l.original_item=t.item; l.original_money=t.money; l.requirement=t.requirement;
        l.flag=t.flag; l.flag_when_zero=t.when_zero; l.hint=t.hint_site!=0;
        if(l.hint) {
            const auto at=t.hint_site;
            if(image[at]!=0x21 || image[at+3]!=0xC3 || image[at+4]!=0x5A || image[at+5]!=0x57)
                throw std::invalid_argument(std::string("The image does not hold the expected code for ")+t.name+"'s telling.");
            l.hint_message=static_cast<std::uint16_t>(image[at+1]|(image[at+2]<<8));
        }
        if(const auto at=t.question_site) {
            if(image[at]!=0x21 || image[at+3]!=0xCD || image[at+4]!=0x5A || image[at+5]!=0x57)
                throw std::invalid_argument(std::string("The image does not hold the expected code for ")+t.name+"'s question.");
            l.question_message=static_cast<std::uint16_t>(image[at+1]|(image[at+2]<<8));
        }
        l.region_en=t.place.en; l.region_pt=t.place.pt;
        locations_.push_back(std::move(l));
    }
    // The three joins (01:4C53 Myau's trade, 00:246D Odin's cure, 01:519A
    // Noah's recruitment). A seed points their record at a scratch area and
    // their party-size store at a marker, and the session joins companions in
    // order (rando/session.h): out of order, the original stores would count
    // records that were never enabled.
    struct Join { const char* name; std::uint16_t site, record_operand, party_operand; std::uint16_t record; std::uint8_t size;
                  std::vector<std::uint16_t> gear; Requirement requirement; Place place; };
    auto expect=[&](std::size_t at,std::initializer_list<std::uint8_t> bytes,const char* what) {
        std::size_t i=0;
        for(const auto b:bytes) if(image[at+i++]!=b) throw std::invalid_argument(std::string("The image does not hold the expected code for ")+what+".");
    };
    const std::vector<Join> join_sites{
        {"Myau joins",0x4C53,0x4C55,0x4C5D,0xC410,1,{},Requirement::all(gate::motavia_near|ItemSet{laconian_pot}),{"Paseo","Paseo"}},
        {"Odin joins",0x246D,0x246F,0x247F,0xC420,2,{0x2474,0x2478},Requirement::all({alsulin}),{"Odin's Cave","caverna de Odin"}},
        {"Noah joins",0x519A,0x519C,0x51AC,0xC430,3,{0x51A1,0x51A5},
         exit_at(29,0x78,"Noah's recruitment")&ItemSet{road_pass,passport,letter},{"Maharu Cave","Caverna Maharu"}},
    };
    for(std::size_t n=0;n<join_sites.size();++n) {
        const auto& j=join_sites[n];
        expect(j.site,{0xFD,0x21,static_cast<std::uint8_t>(j.record),static_cast<std::uint8_t>(j.record>>8)},j.name);
        expect(j.party_operand-3,{0x3E,j.size,0x32,0xF0,0xC4},j.name);
        JoinSite site{j.record_operand,j.party_operand,j.record,j.size,{}};
        for(std::size_t g=0;g<j.gear.size();++g) {
            expect(j.gear[g]-3,{0xFD,0x36,static_cast<std::uint8_t>(0x0A+g)},j.name);
            site.gear.push_back({static_cast<std::uint8_t>(0x0A+g),j.gear[g]});
        }
        joins_.push_back(site);
        Location l;
        l.id=static_cast<std::uint16_t>(0x2300+n); l.kind=LocationKind::join; l.name=j.name;
        l.requirement=j.requirement; l.flag=static_cast<std::uint16_t>(save_tail::join_marker+n);
        l.region_en=j.place.en; l.region_pt=j.place.pt;
        locations_.push_back(std::move(l));
    }
    // Events that ask whether a companion has joined read the party size; a
    // seed makes them read their own join's marker instead.
    for(const auto& [at,marker]:std::vector<std::pair<std::uint16_t,std::uint16_t>>{
            {0x4C0D,save_tail::join_marker+0},{0x4C9F,save_tail::join_marker+2},
            {0x515F,save_tail::join_marker+2},{0x516F,save_tail::join_marker+2}}) {
        expect(at,{0x3A,0xF0,0xC4},"a party-size check");
        party_reads_.push_back({at+1u,marker});
    }
    // The placeholder's name entry and the byte that ends a name.
    token_name_=names+companion_token*8u;
    item_names_=names;
    for(unsigned c=0;c<8;++c) if(image[token_name_+c]>='a' && image[token_name_+c]<='z') { name_end_=image[token_name_+c]; break; }

    // The ending: Baya Malay, the Air Castle and Lassic, then Dark Force. The
    // sheet marks the Laconian arms and the mirror shield as required.
    goal_=Requirement::all(gate::spaceship|gate::myau|gate::noah|gate::odin|ItemSet{
        hovercraft,mirror_shield,prism,nuts,second_laconian_pot,torch,amber_eye,ice_digger,crystal,miracle_key,
        laconian_sword,laconian_axe,laconian_shield});
    for(const auto& o:goal_.options()) progression_=progression_|o;
    for(const auto& l:locations_) for(const auto& o:l.requirement.options()) progression_=progression_|o;
}

std::uint16_t Catalog::shop_price(ItemId id) const { return ItemSet::valid(id) ? prices_[id] : 0; }
std::string Catalog::item_name(ItemId id) const {
    if(id==second_laconian_pot) return "LAC. POT x2";
    if(id>=companion_1 && id<=companion_3) return "COMPANION "+std::to_string(id-companion_1+1);
    return ItemSet::valid(id) ? names_[id] : std::string("?");
}
std::string Catalog::entrance_name(std::size_t entrance) const {
    const auto& e=entrances_.at(entrance);
    const auto p=entrance_place(e.area,e.floor,e.cell);
    return p ? p->en : std::string();
}
}
