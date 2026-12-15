// SPDX-License-Identifier: GPL-3.0-or-later
// psmodern_rando: prints a seed's spoiler log, or the catalog with each
// location's requirement, for the player's own image. It writes no image.
#include "rando/generator.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <algorithm>
#include <iostream>
#include <string>

using namespace psmodern;
namespace {
std::string requirement_text(const rando::Catalog& c, const rando::Requirement& r) {
    if(!r.possible()) return "never";
    std::string out;
    for(const auto& o:r.options()) {
        if(!out.empty()) out+=" | ";
        std::string part;
        for(rando::ItemId id=rando::item::first;id<=rando::item::second_laconian_pot;++id)
            if(o.has(id)) part+=(part.empty() ? "" : "+")+c.item_name(id);
        out+=part.empty() ? "-" : part;
    }
    return out;
}
}

int main(int argc, char** argv) {
    try {
        if(argc<2) {
            std::cerr<<"usage: psmodern_rando <rom> [--seed N] [--shops stock|off] [--money-chests] [--companions] [--npc-checks] [--cheap-key-items] [--empty-chests vanilla|shuffled|filled] [--xp-items] [--xp-max] [--catalog] [--entrances]\n";
            return 2;
        }
        rando::Settings settings;
        bool list=false, entrances=false;
        for(int i=2;i<argc;++i) {
            const std::string a=argv[i];
            if(a=="--seed" && i+1<argc) settings.seed=std::stoull(argv[++i]);
            else if(a=="--shops" && i+1<argc) { const std::string m=argv[++i]; settings.shops=m=="off" ? rando::ShopMode::off : rando::ShopMode::stock; }
            else if(a=="--money-chests") settings.money_chests=true;
            else if(a=="--companions") settings.companions=true;
            else if(a=="--npc-checks") settings.npc_checks=true;
            else if(a=="--cheap-key-items") settings.cheap_key_items=true;
            else if(a=="--xp-items") settings.xp_items=true;
            else if(a=="--xp-max") settings.xp_items=settings.xp_max=true;
            else if(a=="--empty-chests" && i+1<argc) {
                const std::string mode=argv[++i];
                if(mode=="vanilla") settings.empty_chests=rando::EmptyChests::vanilla;
                else if(mode=="shuffled") settings.empty_chests=rando::EmptyChests::shuffled;
                else if(mode=="filled") settings.empty_chests=rando::EmptyChests::filled;
                else { std::cerr<<"--empty-chests: vanilla, shuffled or filled\n"; return 2; }
            }
            else if(a=="--entrances") entrances=true;
            else if(a=="--catalog") list=true;
            else throw std::runtime_error("Unknown argument "+a);
        }
        const auto image=read_rom_image(argv[1]);
        (void)identify_digest(sha1(image));
        const rando::Catalog catalog(image);
        if(entrances) {
            // Each entrance (area, map position, floor, cell) and what it reaches.
            const auto& all=catalog.entrances();
            for(std::size_t e=0;e<all.size();++e) {
                const auto& x=all[e];
                std::cout<<"entrance "<<e<<": area "<<x.area<<" at "<<unsigned(x.from_x)<<","<<unsigned(x.from_y)
                         <<" to floor "<<unsigned(x.floor)<<" cell "<<std::hex<<unsigned(x.cell)<<std::dec<<"\n";
                for(const auto& l:catalog.locations())
                    if(std::find(l.entrances.begin(),l.entrances.end(),e)!=l.entrances.end()) {
                        std::cout<<"    "<<l.name<<" ["<<(l.original_item ? catalog.item_name(l.original_item) : std::to_string(l.original_money)+" meseta")<<"]\n";
                    }
            }
            return 0;
        }
        if(list) {
            for(const auto& l:catalog.locations())
                std::cout<<std::hex<<l.id<<std::dec<<"  "<<l.name<<"  ["<<(l.original_item ? catalog.item_name(l.original_item) : std::to_string(l.original_money)+" meseta")
                         <<"]  needs "<<requirement_text(catalog,l.requirement)<<"\n";
            std::cout<<"goal needs "<<requirement_text(catalog,catalog.goal())<<"\n";
            return 0;
        }
        std::cout<<rando::spoiler(catalog,rando::generate(catalog,settings));
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
