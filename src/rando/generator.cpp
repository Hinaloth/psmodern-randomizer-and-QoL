// SPDX-License-Identifier: GPL-3.0-or-later
#include "rando/generator.h"
#include "rando/logic.h"
#include <algorithm>
#include <map>
#include <sstream>
#include <stdexcept>

namespace psmodern::rando {
namespace {
// xoshiro256** seeded through splitmix64: fixed arithmetic, the same numbers
// on every compiler and platform.
class Random {
public:
    explicit Random(std::uint64_t seed) {
        for(auto& s:state_) {
            seed+=0x9E3779B97F4A7C15ull;
            std::uint64_t z=seed;
            z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;
            z=(z^(z>>27))*0x94D049BB133111EBull;
            s=z^(z>>31);
        }
    }
    std::uint64_t next() {
        const auto result=rotl(state_[1]*5,7)*9;
        const auto t=state_[1]<<17;
        state_[2]^=state_[0]; state_[3]^=state_[1]; state_[1]^=state_[2]; state_[0]^=state_[3];
        state_[2]^=t; state_[3]=rotl(state_[3],45);
        return result;
    }
    // A uniform number below n (n > 0), by rejection.
    std::size_t below(std::size_t n) {
        const std::uint64_t bound=n, limit=~std::uint64_t{0}-(~std::uint64_t{0}%bound);
        for(;;) { const auto v=next(); if(v<limit) return static_cast<std::size_t>(v%bound); }
    }
    template<class T> void shuffle(std::vector<T>& v) {
        for(std::size_t i=v.size();i>1;--i) std::swap(v[i-1],v[below(i)]);
    }
private:
    static std::uint64_t rotl(std::uint64_t x,int k) { return (x<<k)|(x>>(64-k)); }
    std::uint64_t state_[4]{};
};

bool active(const Location& l, const Settings& s) {
    if(l.empty_chest) return s.empty_chests!=EmptyChests::vanilla;
    switch(l.kind) {
    case LocationKind::item_chest: case LocationKind::fight_reward:
    case LocationKind::gift: case LocationKind::search: return true;
    case LocationKind::money_chest: return s.money_chests;
    case LocationKind::shop_slot: return s.shops==ShopMode::stock && !l.fixed;
    case LocationKind::npc: return s.npc_checks;
    case LocationKind::join: return s.companions;
    }
    return false;
}
bool chest(const Location& l) { return l.kind==LocationKind::item_chest || l.kind==LocationKind::money_chest; }
// The session delivers npc and join contents, so they take money and
// companions too. A companion goes only where it is given once: a chest, a
// fight, or a delivered event (a shop or a gift could give it again).
bool delivered(const Location& l) { return l.kind==LocationKind::npc || l.kind==LocationKind::join; }
bool nothing(const Content& c) { return !c.item && !c.money && !c.companion && !c.xp; }
bool accepts(const Location& l, const Content& c) {
    if(c.item==item::land_rover && paseo_side(l)) return false;
    // XP: a chest, whose done flag tells the session it has been opened.
    if(c.xp) return chest(l) && l.record!=0;
    if(c.companion) return chest(l) || l.kind==LocationKind::fight_reward || delivered(l);
    if(nothing(c)) return l.kind==LocationKind::item_chest;   // an empty chest's nothing, only in an item chest
    return c.item!=0 || chest(l) || delivered(l);
}
Content original(const Location& l) { return original_content(l); }
void collect(ItemSet& have, const Content& c) {
    if(c.companion) have.collect_companion();
    else if(c.item) have.collect(c.item);
}

// Whether the party can use a location. A purchase counts only once the whole
// party is together (maintainer, 2026-12-04): more members meet more enemies
// at once, which is where the money comes from. With cheap key items a key
// item costs 1 meseta, and a shop needs nothing more than its way in.
bool usable(const Location& l, const Settings& settings, ItemSet have) {
    if(!l.requirement.met(have)) return false;
    return l.kind!=LocationKind::shop_slot || settings.cheap_key_items || have.contains(gate::myau|gate::odin|gate::noah);
}

// The items the party can collect with `assumed` in hand, sweeping every
// location whose content is decided until nothing new is reached.
ItemSet sweep(const Catalog& catalog, const Settings& settings, const std::vector<Content>& contents, const std::vector<bool>& decided,
              ItemSet assumed) {
    const auto& locations=catalog.locations();
    std::vector<bool> taken(locations.size(),false);
    ItemSet have=assumed;
    for(bool grew=true;grew;) {
        grew=false;
        for(std::size_t i=0;i<locations.size();++i) {
            if(taken[i] || !decided[i] || !usable(locations[i],settings,have)) continue;
            taken[i]=true;
            const auto before=have; collect(have,contents[i]); if(!(have==before)) grew=true;
        }
    }
    return have;
}
}

bool paseo_side(const Location& l) {
    return l.region_en=="Paseo" || l.region_en.starts_with("Paseo's ") ||
           l.region_en=="Passageway to Paseo's Palace" || l.region_en=="Maharu Cave";
}

Content original_content(const Location& l) {
    if(l.kind==LocationKind::join) return {0,0,true};
    const bool money=l.kind==LocationKind::money_chest || (l.kind==LocationKind::npc && l.original_item==0);
    return {l.original_item,money ? l.original_money : std::uint16_t{0},false};
}

std::string Settings::text() const {
    auto t=std::to_string(seed)+"-"+(shops==ShopMode::stock ? "stock" : "off")+"-"+(money_chests ? "1" : "0");
    const bool empty=empty_chests!=EmptyChests::vanilla;
    if(companions || npc_checks || cheap_key_items || empty) t+=std::string("-")+(companions ? "1" : "0")+"-"+(npc_checks ? "1" : "0");
    if(cheap_key_items || empty) t+=cheap_key_items ? "-1" : "-0";
    if(xp_items) {
        if(!(companions || npc_checks || cheap_key_items || empty)) t+="-0-0";
        if(!(cheap_key_items || empty)) t+="-0";
        t+=empty_chests==EmptyChests::shuffled ? "-shuffled" : empty_chests==EmptyChests::filled ? "-filled" : "-vanilla";
        return t+(xp_max ? "-xpmax" : "-xp");
    }
    if(empty) t+=empty_chests==EmptyChests::shuffled ? "-shuffled" : "-filled";
    return t;
}
std::optional<Settings> Settings::parse(const std::string& text) {
    std::vector<std::string> parts;
    for(std::size_t at=0;;) {
        const auto dash=text.find('-',at);
        parts.push_back(text.substr(at,dash==std::string::npos ? std::string::npos : dash-at));
        if(dash==std::string::npos) break;
        at=dash+1;
    }
    if(parts.size()==8) {                                  // "...-<empty>-xp" or "-xpmax"
        if((parts[7]!="xp" && parts[7]!="xpmax") || (parts[6]!="vanilla" && parts[6]!="shuffled" && parts[6]!="filled")) return std::nullopt;
        const bool max=parts[7]=="xpmax";
        parts.pop_back();
        if(parts[6]=="vanilla") parts[6]="";
        auto s=parse_fields(parts);
        if(!s) return std::nullopt;
        s->xp_items=true;
        s->xp_max=max;
        return s;
    }
    if(parts.size()==7 && parts[6].empty()) return std::nullopt;
    return parse_fields(parts);
}
std::optional<Settings> Settings::parse_fields(const std::vector<std::string>& parts) {
    if(parts.size()!=3 && parts.size()!=5 && parts.size()!=6 && parts.size()!=7) return std::nullopt;
    const auto& number=parts[0];
    if(number.empty() || number.size()>20 || number.find_first_not_of("0123456789")!=std::string::npos) return std::nullopt;
    Settings s;
    try { s.seed=std::stoull(number); } catch(...) { return std::nullopt; }
    if(parts[1]=="stock") s.shops=ShopMode::stock; else if(parts[1]=="off") s.shops=ShopMode::off; else return std::nullopt;
    auto flag=[](const std::string& v,bool& out) { if(v=="1") out=true; else if(v=="0") out=false; else return false; return true; };
    if(!flag(parts[2],s.money_chests)) return std::nullopt;
    if(parts.size()>=5 && (!flag(parts[3],s.companions) || !flag(parts[4],s.npc_checks))) return std::nullopt;
    const bool full=parts.size()==7 && parts[6].empty();   // the XP form: every field written
    if(parts.size()==5 && !(s.companions || s.npc_checks)) return std::nullopt;
    if(parts.size()==6 && parts[5]!="1") return std::nullopt;
    if(parts.size()>=6 && !flag(parts[5],s.cheap_key_items)) return std::nullopt;
    if(parts.size()==7 && !full) {
        if(parts[6]=="shuffled") s.empty_chests=EmptyChests::shuffled;
        else if(parts[6]=="filled") s.empty_chests=EmptyChests::filled;
        else return std::nullopt;
    }
    return s;
}

Placement original_placement(const Catalog& catalog) {
    Placement p;
    p.seeded=false;
    for(const auto& l:catalog.locations()) { p.contents.push_back(original(l)); p.shuffled.push_back(false); }
    return p;
}

bool beatable(const Catalog& catalog, const Placement& placement) {
    const std::vector<bool> all(catalog.locations().size(),true);
    return catalog.goal().met(sweep(catalog,placement.settings,placement.contents,all,{}));
}

Placement generate(const Catalog& catalog, const Settings& settings) {
    const auto& locations=catalog.locations();
    for(unsigned attempt=0;attempt<200;++attempt) {
        Random random(settings.seed^(0xA5A5A5A5DEADBEEFull*(attempt+1)));
        Placement p=original_placement(catalog);
        p.settings=settings;
        p.seeded=true;                                  // a seed retargets the joins (see patch)
        std::vector<bool> decided(locations.size(),true);
        std::vector<Content> pool;
        for(std::size_t i=0;i<locations.size();++i) if(active(locations[i],settings)) {
            auto c=original(locations[i]);
            // Filled: what the original leaves empty holds an everyday item.
            if(locations[i].empty_chest && settings.empty_chests==EmptyChests::filled) {
                static constexpr ItemId extra[]{0x24,0x24,0x24,0x25,0x25,0x25,item::flash,item::flash,0x28,0x29};  // COLA, BURGER, FLASH, ESCAPER, TRANSER
                c={extra[random.below(std::size(extra))],0,false};
            }
            pool.push_back(c);
            decided[i]=false; p.shuffled[i]=true; p.contents[i]={};
        }
        // What the logic counts is kept in a seed (unsellable, undroppable), so
        // a second copy would hold a bag slot for good: a spare (the Passport
        // of Paseo's Second-Hand Shop) becomes a Burger. The Laconian Pot keeps
        // its two (maintainer, 2026-12-15).
        {
            ItemSet once;
            for(auto& c:pool) {
                if(c.companion || !catalog.kept_in_seeds(c.item) || c.item==item::laconian_pot) continue;
                if(once.has(c.item)) c={item::burger,0,false};
                else once.collect(c.item);
            }
        }
        // One copy of each progression item goes first; the rest is filler.
        // (Two of the Laconian Pot: the logic counts a second one.)
        std::vector<Content> progression, filler;
        ItemSet seen;
        for(const auto& c:pool) {
            const bool needed=c.companion || (c.item && catalog.progression().has(c.item) &&
                (!seen.has(c.item) || (c.item==item::laconian_pot && !seen.has(item::second_laconian_pot))));
            if(needed) { if(!c.companion) seen.collect(c.item); progression.push_back(c); }
            else filler.push_back(c);
        }
        random.shuffle(progression);
        bool failed=false;
        // Assumed fill: each item goes where the party could reach with every
        // progression item not yet placed.
        while(!progression.empty() && !failed) {
            const auto c=progression.back(); progression.pop_back();
            ItemSet assumed;
            for(const auto& r:progression) collect(assumed,r);
            const auto have=sweep(catalog,settings,p.contents,decided,assumed);
            std::vector<std::size_t> spots;
            for(std::size_t i=0;i<locations.size();++i)
                if(!decided[i] && !locations[i].missable && accepts(locations[i],c) && usable(locations[i],settings,have)) spots.push_back(i);
            if(spots.empty()) { failed=true; break; }
            const auto at=spots[random.below(spots.size())];
            p.contents[at]=c; decided[at]=true;
        }
        if(failed) continue;
        // XP as Item: bundles take the place of everyday filler (drinks,
        // food, Flash, Escaper, Transer and small money), chosen at random.
        if(settings.xp_items) {
            // Max: four more of 10,000 (65,900 in all).
            const std::vector<std::pair<std::uint16_t,unsigned>> bundles{{10000,settings.xp_max ? 5u : 1u},{5000,2},{1000,3},{500,5},{50,8}};
            std::vector<std::size_t> everyday;
            for(std::size_t k=0;k<filler.size();++k) {
                const auto& c=filler[k];
                const bool spare=(c.item==0x24 || c.item==0x25 || c.item==item::flash || c.item==0x28 || c.item==0x29) ||
                                 (!c.item && !c.companion && c.money && c.money<=100);
                if(spare) everyday.push_back(k);
            }
            random.shuffle(everyday);
            std::size_t next=0;
            for(const auto& [amount,count]:bundles)
                for(unsigned n=0;n<count;++n) {
                    if(next<everyday.size()) filler[everyday[next++]]={0,0,false,amount};
                    else filler.push_back({0,0,false,amount});
                }
        }
        // XP and money first, into chests; then everything else anywhere left.
        random.shuffle(filler);
        std::stable_partition(filler.begin(),filler.end(),[](const Content& c){ return c.xp!=0; });
        std::stable_partition(filler.begin()+static_cast<std::ptrdiff_t>(std::count_if(filler.begin(),filler.end(),[](const Content& c){ return c.xp!=0; })),
                              filler.end(),[](const Content& c){ return c.item==0 && !c.companion && !c.xp; });
        for(const auto& c:filler) {
            std::vector<std::size_t> spots;
            for(std::size_t i=0;i<locations.size();++i) if(!decided[i] && accepts(locations[i],c)) spots.push_back(i);
            if(spots.empty()) { failed=true; break; }
            const auto at=spots[random.below(spots.size())];
            p.contents[at]=c; decided[at]=true;
        }
        if(failed || !beatable(catalog,p)) continue;
        // Hints: each hint person names where one item the ending needs went
        // (a key item or a companion), never one at the person itself.
        if(settings.npc_checks) {
            std::vector<std::size_t> targets;
            for(std::size_t i=0;i<locations.size();++i) {
                const auto& c=p.contents[i];
                if(!p.shuffled[i] || locations[i].fixed) continue;
                if(c.companion || (c.item && catalog.progression().has(c.item))) targets.push_back(i);
            }
            random.shuffle(targets);
            for(std::size_t i=0;i<locations.size();++i) {
                if(!locations[i].hint) continue;
                for(auto t=targets.begin();t!=targets.end();++t)
                    if(*t!=i) { p.hints.push_back({i,*t}); targets.erase(t); break; }
            }
        }
        return p;
    }
    throw std::runtime_error("No beatable placement was found for seed "+settings.text()+".");
}

std::string spoiler(const Catalog& catalog, const Placement& placement) {
    const auto& locations=catalog.locations();
    std::ostringstream out;
    out<<"PSModern randomizer seed "<<placement.settings.text()<<"\n";
    out<<"Shops: "<<(placement.settings.shops==ShopMode::stock ? "shuffled stock" : "original")
       <<". Money chests: "<<(placement.settings.money_chests ? "shuffled" : "original")
       <<". Progressive companions: "<<(placement.settings.companions ? "on" : "off")
       <<". NPC checks: "<<(placement.settings.npc_checks ? "on" : "off")
       <<". Cheap key items: "<<(placement.settings.cheap_key_items ? "on" : "off")
       <<". Empty chests: "<<(placement.settings.empty_chests==EmptyChests::vanilla ? "vanilla" :
                              placement.settings.empty_chests==EmptyChests::shuffled ? "shuffled" : "filled")
       <<". XP as Item: "<<(!placement.settings.xp_items ? "off" : placement.settings.xp_max ? "max" : "on")<<".\n";
    std::vector<bool> taken(locations.size(),false);
    ItemSet have;
    for(unsigned sphere=0;;++sphere) {
        std::vector<std::size_t> now;
        for(std::size_t i=0;i<locations.size();++i) if(!taken[i] && usable(locations[i],placement.settings,have)) now.push_back(i);
        if(now.empty()) break;
        out<<"\nSphere "<<sphere<<"\n";
        // Each place's lines together, in the order the places first come.
        std::vector<std::size_t> ordered;
        for(const auto i:now)
            if(std::find(ordered.begin(),ordered.end(),i)==ordered.end())
                for(const auto j:now) if(locations[j].region_en==locations[i].region_en) ordered.push_back(j);
        for(const auto i:ordered) {
            taken[i]=true;
            const auto& c=placement.contents[i];
            collect(have,c);
            if(!placement.shuffled[i]) continue;
            out<<"  "<<locations[i].region_en<<", "<<locations[i].name<<": ";
            if(c.companion) out<<"Progressive Companion"; else if(c.item) out<<catalog.item_name(c.item);
            else if(c.xp) out<<c.xp<<" XP";
            else if(c.money) out<<c.money<<" meseta"; else out<<"(empty)";
            out<<"\n";
        }
    }
    out<<"\nThe ending is "<<(catalog.goal().met(have) ? "reachable" : "NOT reachable")<<".\n";
    if(!placement.hints.empty()) {
        out<<"\nHints\n";
        for(const auto& h:placement.hints) out<<"  "<<locations[h.person].name<<": "<<hint_text(catalog,placement,h,false)<<"\n";
    }
    return out.str();
}

std::string hint_text(const Catalog& catalog, const Placement& placement, const Hint& hint, bool portuguese) {
    const auto& c=placement.contents[hint.target];
    const auto& where=catalog.locations()[hint.target];
    const std::string what=c.companion ? (portuguese ? "Um companheiro" : "A companion") : catalog.item_name(c.item);
    return what+(portuguese ? " está em " : " is in ")+(portuguese ? where.region_pt : where.region_en)+".";
}

std::string write_placement(const Catalog& catalog, const Placement& placement) {
    const auto& locations=catalog.locations();
    std::ostringstream out;
    out<<"psmodern-placement 1\n"<<"settings "<<placement.settings.text()<<"\n"<<"seeded "<<(placement.seeded ? 1 : 0)<<"\n";
    for(std::size_t i=0;i<locations.size();++i) {
        const auto& c=placement.contents[i];
        out<<"location "<<locations[i].id<<' '<<unsigned(c.item)<<' '<<c.money<<' '<<(c.companion ? 1 : 0)<<' '
           <<(placement.shuffled[i] ? 1 : 0);
        if(c.xp) out<<' '<<c.xp;                                // XP as Item only: older files stay as they were
        out<<"\n";
    }
    for(const auto& h:placement.hints) out<<"hint "<<locations[h.person].id<<' '<<locations[h.target].id<<"\n";
    return out.str();
}

std::optional<Placement> read_placement(const Catalog& catalog, const std::string& text) {
    const auto& locations=catalog.locations();
    std::map<unsigned,std::size_t> index;
    for(std::size_t i=0;i<locations.size();++i) index[locations[i].id]=i;
    std::istringstream in(text);
    std::string line;
    if(!std::getline(in,line) || line!="psmodern-placement 1") return std::nullopt;
    Placement p;
    p.contents.resize(locations.size()); p.shuffled.resize(locations.size());
    std::vector<bool> seen(locations.size());
    bool settings=false, seeded=false;
    while(std::getline(in,line)) {
        if(line.empty()) continue;
        std::istringstream words(line);
        std::string kind; words>>kind;
        if(kind=="settings") {
            std::string value; words>>value;
            const auto parsed=Settings::parse(value);
            if(!parsed) return std::nullopt;
            p.settings=*parsed; settings=true;
        } else if(kind=="seeded") {
            int value=-1; words>>value;
            if(value!=0 && value!=1) return std::nullopt;
            p.seeded=value==1; seeded=true;
        } else if(kind=="location") {
            unsigned id=0,item=0,money=0,companion=2,shuffled=2,xp=0;
            if(!(words>>id>>item>>money>>companion>>shuffled) || item>0xFF || money>0xFFFF || companion>1 || shuffled>1) return std::nullopt;
            if(!(words>>xp)) xp=0;                                       // XP as Item: a sixth number
            if(xp>0xFFFF) return std::nullopt;
            const auto at=index.find(id);
            if(at==index.end() || seen[at->second]) return std::nullopt;
            seen[at->second]=true;
            p.contents[at->second]={static_cast<ItemId>(item),static_cast<std::uint16_t>(money),companion==1,static_cast<std::uint16_t>(xp)};
            p.shuffled[at->second]=shuffled==1;
        } else if(kind=="hint") {
            unsigned person=0,target=0;
            if(!(words>>person>>target)) return std::nullopt;
            const auto a=index.find(person), b=index.find(target);
            if(a==index.end() || b==index.end()) return std::nullopt;
            p.hints.push_back({a->second,b->second});
        } else return std::nullopt;
    }
    if(!settings || !seeded) return std::nullopt;
    // A placement written before the empty chests became locations does not
    // name them: they stay as the original has them.
    for(std::size_t i=0;i<locations.size();++i) {
        if(seen[i]) continue;
        if(!locations[i].empty_chest) return std::nullopt;
        p.contents[i]=original_content(locations[i]); p.shuffled[i]=false;
    }
    return p;
}
}
