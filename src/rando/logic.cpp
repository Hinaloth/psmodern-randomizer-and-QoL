// SPDX-License-Identifier: GPL-3.0-or-later
#include "rando/logic.h"
#include "game/dungeon.h"
#include <deque>
#include <stdexcept>
#include <string>

namespace psmodern::rando {
namespace gate {
namespace {
constexpr ItemSet operator+(ItemSet a,ItemSet b) { return a|b; }
Requirement need(ItemSet items) { return Requirement::all(items); }
}
// Areas 0 to 2 are the overworlds of Palma, Motavia and Dezoris; 4 to 10 hold
// the towns (the location table at 00:0DC1).
Requirement entrance(unsigned area, unsigned floor, unsigned cell) {
    switch(area) {
    case 0:                                                // Palma
        switch(floor) {
        case 0: return cell==0xDC ? Requirement::always() : need(palma_east);  // Odin's cave; the Gothic passage
        case 1: return need(palma_east);                                        // Dr. Luveno's hideout
        case 4: return need(palma_east);                                        // Medusa's tower
        // Baya Malay: Noah's and Myau's spells (sheet), the hovercraft over the
        // lava (walkthroughs).
        case 11: return need(palma_east+noah+myau+ItemSet{hovercraft});
        case 19: return Requirement::always();                                  // Iala and Naula caves (doors: the key)
        case 20: return need(palma_east+ItemSet{hovercraft});
        case 22: return need(palma_east);                                       // the passage to Abion
        case 23: return need(ItemSet{road_pass,hovercraft});                    // the lost island's tower
        }
        break;
    case 1:                                                // Motavia
        switch(floor) {
        case 30: return need(motavia_near);                                     // Maharu Cave
        case 36: case 39: return need(spaceship);                               // Tajim's Cave and Casba Cave
        }
        break;
    case 2:                                                // Dezoris
        switch(floor) {
        case 42: return need(spaceship+myau);                                   // Fort Guaron
        case 43: case 47: case 48: case 49: case 50: case 52: return need(spaceship);
        case 58: return need(spaceship+ItemSet{ice_digger});                    // AeroPrism Cave
        }
        break;
    case 4: if(floor==2) return Requirement::always(); break;                   // Camineet's small dungeon
    case 5: if(floor==0 || floor==2 || floor==21) return need(palma_east); break;  // Gothic and Abion's side
    case 6: if(floor==21) return need(ItemSet{road_pass,hovercraft}); break;   // Drasgow
    case 7: if(floor==33) return need(motavia_near);                            // the passage to Paseo's palace
            if(floor==39) return need(spaceship); break;                        // Casba
    case 8: case 9: if(floor==40) return need(spaceship); break;               // Skure
    case 10: if(floor==57) return need(spaceship+noah+myau+ItemSet{hovercraft,miracle_key}); break;
    }
    throw std::invalid_argument("The randomizer logic has no gate for the entrance of area "+std::to_string(area)+
                                " to floor "+std::to_string(floor)+".");
}
Requirement shop(unsigned index) {
    switch(index) {
    case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: return Requirement::always();   // Camineet, Parolit, Scion
    case 10: return need(ItemSet{road_pass});                                    // the spaceport
    case 14: return gate::eppi();                                                // Eppi
    case 15: case 16: case 17: case 18: case 19: return need(palma_east);       // Gothic, Loar, Abion
    case 11: case 12: return need(motavia_near);                                 // Paseo
    case 20: case 21: case 22: case 23:                                          // Uzo, Casba
    case 24: case 25: case 26: case 27: case 28: return need(spaceship);        // Skure, Twintown
    }
    throw std::invalid_argument("The randomizer logic has no gate for shop "+std::to_string(index)+".");
}
}

namespace {
namespace d=game::dungeon;
constexpr std::size_t node(unsigned floor, unsigned cell) { return floor*256+cell; }
}

DungeonReach::DungeonReach(const game::DungeonTables& tables, std::vector<DungeonEntrance> entrances)
    :tables_(tables),entrances_(std::move(entrances)) {
    std::vector<std::array<std::uint8_t,256>> layouts(d::floor_count);
    for(unsigned f=0;f<d::floor_count;++f) layouts[f]=tables.layout(f);
    auto neighbours=[](unsigned cell) {
        std::array<int,4> n{-1,-1,-1,-1};
        const unsigned row=cell/16, col=cell%16;
        if(row>0) n[0]=static_cast<int>(cell-16);
        if(row<15) n[1]=static_cast<int>(cell+16);
        if(col>0) n[2]=static_cast<int>(cell-1);
        if(col<15) n[3]=static_cast<int>(cell+1);
        return n;
    };
    reached_.resize(entrances_.size());
    for(std::size_t e=0;e<entrances_.size();++e) for(unsigned ability=0;ability<abilities;++ability) {
        auto& seen=reached_[e][ability];
        std::deque<std::size_t> queue;
        auto visit=[&](unsigned floor, unsigned cell) {
            const auto n=node(floor,cell);
            if(!seen[n]) { seen.set(n); queue.push_back(n); }
        };
        visit(entrances_[e].floor,entrances_[e].cell);
        while(!queue.empty()) {
            const auto at=queue.front(); queue.pop_front();
            const unsigned floor=static_cast<unsigned>(at/256), cell=static_cast<unsigned>(at%256);
            const auto value=layouts[floor][cell];
            // Arriving on stairs moves the party to the same cell of the next floor.
            if(!d::exit_bit(value)) {
                if(d::kind(value)==d::CellKind::stairs_up && floor+1<d::floor_count) visit(floor+1,cell);
                if(d::kind(value)==d::CellKind::stairs_down && floor>0) visit(floor-1,cell);
            }
            // A pitfall (an object cell without a record) drops to the floor below,
            // unless Myau's spell has disarmed it.
            if(d::object_cell(value) && !tables.object_at(static_cast<std::uint8_t>(floor),static_cast<std::uint8_t>(cell))) {
                if(floor>0) visit(floor-1,cell);
                if(!(ability&disarm)) continue;
            }
            for(const auto next:neighbours(cell)) {
                if(next<0) continue;
                const auto v=layouts[floor][static_cast<unsigned>(next)];
                if(d::exit_bit(v) && !d::object_cell(v)) continue;          // an exit: used, not walked through
                bool through=false;
                switch(d::kind(v)) {
                case d::CellKind::floor: case d::CellKind::door: case d::CellKind::fake_wall:
                case d::CellKind::stairs_up: case d::CellKind::stairs_down: through=true; break;
                case d::CellKind::locked_door: through=(ability&key)!=0; break;
                case d::CellKind::magic_door: through=(ability&magic_door)!=0; break;
                case d::CellKind::wall: break;
                }
                if(through) visit(floor,static_cast<unsigned>(next));
            }
        }
    }
}

Requirement DungeonReach::reached_next_to(std::uint8_t floor, std::uint8_t cell, unsigned needed) const {
    Requirement result=Requirement::never();
    const unsigned row=cell/16, col=cell%16;
    std::vector<unsigned> around;
    if(row>0) around.push_back(cell-16u);
    if(row<15) around.push_back(cell+16u);
    if(col>0) around.push_back(cell-1u);
    if(col<15) around.push_back(cell+1u);
    for(std::size_t e=0;e<entrances_.size();++e) for(unsigned ability=0;ability<abilities;++ability) {
        if((ability&needed)!=needed) continue;
        bool hit=false;
        for(const auto a:around) if(reached_[e][ability][node(floor,a)]) hit=true;
        if(!hit) continue;
        Requirement r=entrances_[e].requirement;
        if(ability&key) r=r&ItemSet{item::dungeon_key};
        if(ability&magic_door) r=r&gate::magic();
        if(ability&disarm) r=r&gate::myau;
        result=result|r;
    }
    return result;
}
Requirement DungeonReach::object(std::uint8_t floor, std::uint8_t cell) const { return reached_next_to(floor,cell,none); }
Requirement DungeonReach::exit(std::uint8_t floor, std::uint8_t cell) const {
    const auto v=tables_.layout(floor)[cell];
    unsigned needed=none;
    if(d::kind(v)==d::CellKind::locked_door) needed=key;
    if(d::kind(v)==d::CellKind::magic_door) needed=magic_door;
    return reached_next_to(floor,cell,needed);
}
std::vector<std::size_t> DungeonReach::reaching(std::uint8_t floor, std::uint8_t cell) const {
    std::vector<std::size_t> out;
    const unsigned row=cell/16, col=cell%16;
    std::vector<unsigned> around{cell};
    if(row>0) around.push_back(cell-16u);
    if(row<15) around.push_back(cell+16u);
    if(col>0) around.push_back(cell-1u);
    if(col<15) around.push_back(cell+1u);
    for(std::size_t e=0;e<entrances_.size();++e)
        for(const auto a:around) if(reached_[e][abilities-1][node(floor,a)]) { out.push_back(e); break; }
    return out;
}
}
