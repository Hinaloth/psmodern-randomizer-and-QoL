// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/automap_screen.h"
#include "app/retro_font.h"
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace psmodern::app {
namespace {
using Color=std::uint32_t;
constexpr Color navy=0xff081829,ink=0xffc1e6fc,cyan=0xff50e4f6,line=0xff235371,
    gold=0xffffd54a,blue=0xff52e5fa,pink=0xffff8cb5;
// fake: a fake wall not yet walked through (the Fake walls switch, randomizer branch).
enum Symbol { party,chest,empty,up,down,exit_gate,door,locked,magic,pit,fake,none };
struct Mark {
    std::string_view en,pt,large,medium,small;
    Color color=ink;
};
// Approved masks in legend order. Each row is stored left to right.
constexpr Mark marks[]{
    {"You","Você","...yy......YY.....yYYY....YYYY...yYYYYY..YYYsYY.YYs..sYY........",
     "..y...yYY..YYY.YYsYYY...Y",".yy..YY.YYYYY..Y",gold},
    {"Chest","Baú",".yyyyyy.yoooooosYoooooosbbbbbbbbYobWWbosYooYYoossbbbbbbs........",
     ".YYY.ooooobbWbbooYoobbbbb","YYYYoWWobYYboooo"},
    {"Empty","Baú vazio",".LLLLLL.lkkkkkklllllllll........lDDDDDDllkkkkkkl.llllll.........",
     ".lll.l...lllllll...llllll","lllll..ll..lllll"},
    {"Up","Subir","..C......CCC....CCCCC.WW..C...Wc..C.WWW.....Wcc...WWW...WWWcc...",
     ".C..WCCC.W.C.WW.CW..WWW..",".CC.C..C....CCCC",blue},
    {"Down","Descer",".....P.......P..WW.PPPPPpW..PPP..WWW.P...ppW.......WWW.....ppWWW",
     "...P.W..P.W.PPPWW.P..WWW.","PPPP....P..P.PP.",pink},
    {"Exit","Saída","..GGGG...GggggG.GgDDDDgGGDDDGDDGGDDDDGDGGDGGGGGGGDDDDGDGGDDDGDDG",
     ".GGG.G...GG.G.GG...GG...G",".GG.G..GG..GG..G"},
    {"Door","Porta","..BBBB...BoobbB..BoobbB..BoobbB..BooYbB..BoobbB..BoobbB..BBBBBB.",
     ".BBB..BoB..BYB..BoB..BBB.",".BB..Bo..BY..BB."},
    {"Locked","Trancada","..LLLL...LWkkWL..LWkkWL..LLLLLL..LWDDWL..LLDDLL..LLkDLL..llllll.",
     ".LLL..L.L.LLWLLLLDLLlllll",".LL.L..LLLLLLDLL"},
    {"Magic","Mágica","...V......VWV....VVWVV..VWVVVWV.vVWVWVv..vVWVv....vVv......v....",
     "..V...VWV.VVWVV.vVv...v..",".VV.VWWVvVVv.vv."},
    {"Pit","Buraco","..........llll...lDDDDl.lDDDDDDllDDDDDDl.LDDDDL...LLLL..........",
     ".lll.lDDDllDDDllDDDl.LLL.",".ll.lDDllDDl.LL."},
    // Drawn as hatching over the wall (Radar::icon), not from masks.
    {"Fake wall","Falsa",std::string_view("................................................................"),
     std::string_view("........................."),std::string_view("................")}
};
static_assert([] {
    for(auto m:marks)if(m.large.size()!=64 || m.medium.size()!=25 || m.small.size()!=16)return false;
    return true;
}());

Color pigment(char code) {
    constexpr std::string_view keys="WYyskLlobCcPpGgVvDB";
    constexpr Color palette[]{0xfffffbff,gold,0xfffff6a3,0xffd79032,0xff171322,0xffc5bdd4,0xff887d9e,
        0xffffa047,0xff9f502b,blue,0xff2890c0,pink,0xffbe548a,0xff66efb0,0xff2a9f81,0xffd99aff,
        0xff8b51da,0xff080611,0xffd59d6b};
    return palette[keys.find(code)];
}

Symbol symbol(game::MapCell cell) {
    using Kind=game::MapKind;
    if(cell.exit)return exit_gate;
    switch(cell.kind) {
    case Kind::chest:return chest;
    case Kind::opened_chest:return empty;
    case Kind::stairs_up:return up;
    case Kind::stairs_down:return down;
    case Kind::door:return door;
    case Kind::locked_door:return locked;
    case Kind::magic_door:return magic;
    case Kind::pitfall:return pit;
    case Kind::fake_wall:return fake;
    default:return none;
    }
}

struct Radar {
    std::span<Color> pixels;
    const game::MapView& view;
    bool pt;
    std::array<bool,none> seen{};

    void rect(int x,int y,int w,int h,Color color) {
        for(int j=0;j<h;++j)std::fill_n(pixels.data()+(y+j)*256+x,w,color);
    }
    void corners(int x,int y,int w,int h,int n,Color color) {
        for(int i:{0,1})for(int j:{0,1}) {
            rect(x+i*(w-n),y+j*(h-1),n,1,color);
            rect(x+i*(w-1),y+j*(h-n),1,n,color);
        }
    }
    void icon(Symbol id,int x,int y,int size=8,int facing=-16) {
        if(id==fake) {
            // A fake wall: the wall's colour hatched with the passage's light.
            rect(x,y,size,size,0xff142d45);
            const int period=size==8 ? 4 : 3;
            for(int j=0;j<size;++j)for(int i=0;i<size;++i)
                if((i+j)%period==period-1)pixels[(y+j)*256+x+i]=0xff3ab0c9;
            return;
        }
        const auto& m=marks[id];
        const auto mask=size==8 ? m.large : size==5 ? m.medium : m.small;
        for(int j=0;j<size;++j)for(int i=0;i<size;++i) {
            int u=i,v=j;
            if(facing==1){u=j;v=size-1-i;}
            if(facing==16){u=size-1-i;v=size-1-j;}
            if(facing==-1){u=size-1-j;v=i;}
            const char c=mask[v*size+u];
            if(c!='.')pixels[(y+j)*256+x+i]=pigment(c);
        }
    }
    void grid(int left,int top,int size) {
        using Kind=game::MapKind;
        auto terrain=[&](int x,int y) {
            if(x<0 || y<0 || x>=16 || y>=16)return Kind::unknown;
            const auto cell=view.cells[y*16+x];
            return cell.exit ? Kind::floor : cell.kind;
        };
        for(int n=0;n<256;++n) {
            const int i=n%16,j=n/16,x=left+i*size,y=top+j*size;
            const auto kind=terrain(i,j);
            const auto id=n==view.party_cell ? party : symbol(view.cells[n]);
            if(id!=none) {
                seen[id]=true;
                rect(x,y,size,size,id==party ? 0xff0a2733 : 0xff062038);
                icon(id,x,y,size,id==party ? view.party_ahead : -16);
            } else if(kind==Kind::unknown) {
                rect(x,y,size,size,0xff06111e);
                rect(x,y,1,1,0xff163650);
            } else if(kind==Kind::wall) {
                rect(x,y,size,size,0xff142d45);
                if(terrain(i-1,j)==Kind::unknown)rect(x,y,1,size,0xff285272);
                if(terrain(i,j-1)==Kind::unknown)rect(x,y,size,1,0xff285272);
            } else {
                rect(x,y,size,size,0xff104866);
                // Only an observed wall closes a passage. Leave the edge
                // open at the limit of sight without probing hidden cells.
                constexpr Color light=0xff3ab0c9;
                for(int d:{-1,1}) {
                    if(terrain(i+d,j)==Kind::wall)rect(x+(d>0 ? size-1 : 0),y,1,size,light);
                    if(terrain(i,j+d)==Kind::wall)rect(x,y+(d>0 ? size-1 : 0),size,1,light);
                }
                if(size>4)rect(x+size/2,y+size/2,1,1,0xff247099);
            }
        }
        const int i=view.party_cell%16,j=view.party_cell/16;
        for(int dx:{-1,1})for(int dy:{-1,1}) {
            if(i+dx<0 || i+dx>=16 || j+dy<0 || j+dy>=16 ||
               symbol(view.cells[(j+dy)*16+i+dx])!=none)continue;
            const int x=left+i*size+(dx<0 ? -2 : size+1),y=top+j*size+(dy<0 ? -2 : size+1);
            rect(x,y,1,1,gold);rect(x-dx,y,1,1,gold);rect(x,y-dy,1,1,gold);
        }
    }
    void row(Symbol id,int x,int y,int gap,int limit) {
        icon(id,x,y);
        auto label=pt ? marks[id].pt : marks[id].en;
        if(pt && retro::text_width(label)>limit) {
            if(id==empty)label="Vazio";
            if(id==locked)label="Tranc.";
        }
        retro::text(pixels,x+gap,y,label,marks[id].color);
    }
    void compass(int x,int y,int gap) {
        const auto a=view.party_ahead;
        icon(party,x,y,8,a);
        retro::text(pixels,x+gap,y,pt ? (a==-16?"Norte":a==16?"Sul":a==1?"Leste":"Oeste") :
            (a==-16?"North":a==16?"South":a==1?"East":"West"),gold);
    }
    std::string hint(std::string_view key,bool panel,int limit) const {
        const std::string action=panel ? (pt?"Ampliar":"Expand") : (pt?"Fechar":"Close");
        const auto label=std::string(key)+"   "+action;
        return key.empty() || retro::text_width(label)>limit ? action : label;
    }
};
}

std::string floor_label_text(int level,Language language) {
    if(!level)return {};
    return std::string(language==Language::portuguese ? "Andar " : "Floor ")+
        (level<0 ? "B" : "")+std::to_string(level<0 ? -level : level);
}

void render_automap(std::span<Color> pixels,const RomFont&,const game::MapView& view,Language language,std::string_view key) {
    if(pixels.size()!=256*192)throw std::invalid_argument("Invalid map picture");
    Radar r{pixels,view,language==Language::portuguese};
    r.rect(6,6,244,180,navy);
    r.rect(6,6,244,1,line);r.rect(6,185,244,1,line);
    r.rect(6,6,1,180,line);r.rect(249,6,1,180,line);
    r.corners(6,6,244,180,10,cyan);
    r.rect(16,14,3,9,cyan);
    retro::text(pixels,25,15,r.pt?"Mapa da masmorra":"Dungeon map",cyan);
    retro::text(pixels,237,15,floor_label_text(view.floor_level,language),ink,retro::Align::right);
    r.rect(16,27,223,1,line);r.rect(16,27,42,1,cyan);
    r.grid(18,34,8);r.corners(16,32,132,132,6,cyan);
    r.rect(154,33,1,130,line);
    // With the Fake walls switch the legend gains an eleventh row, the rows a
    // pixel closer.
    const int rows=view.fake_walls ? none : fake,step=view.fake_walls ? 12 : 13;
    for(int i=0;i<rows;++i) {
        const int y=34+i*step+(i>=3?3:0)+(i>=6?3:0);
        if(i==3 || i==6)r.rect(164,y-5,65,1,line);
        r.row(Symbol(i),165,y,14,64);
    }
    r.rect(16,168,224,1,line);
    r.compass(17,173,15);
    retro::text(pixels,238,173,r.hint(key,false,120),cyan,retro::Align::right);
}

void render_side_map(std::span<Color> canvas,std::span<const Color> picture,const game::MapView& view,
                     int columns,Language language,std::string_view key) {
    if(canvas.size()!=wide_width*192 || picture.size()!=256*192 || columns<wide_min_columns || columns>wide_width)
        throw std::invalid_argument("Invalid side map picture");
    // The proportional font draws on a 256-wide surface.
    const int width=columns-256,mid=width/2,size=width>=84 ? 5 : 4;
    thread_local std::vector<Color> panel(256*192);
    for(int y=0;y<192;++y)std::fill_n(panel.data()+y*256,width,navy);
    Radar r{panel,view,language==Language::portuguese};
    r.rect(0,0,1,192,line);r.rect(5,21,width-10,1,line);r.rect(5,21,width/4,1,cyan);
    retro::text(panel,mid,9,floor_label_text(view.floor_level,language),cyan,retro::Align::center);
    if(size==5)r.corners(mid-42,25,84,84,5,cyan);
    r.grid(mid-8*size,67-8*size,size);
    r.rect(7,113,width-14,1,line);
    r.compass(mid-25,120,13);
    int y=135;
    for(auto id:{up,down,exit_gate,chest,empty,door,locked,magic,pit,fake}) {
        if(!r.seen[id])continue;
        r.row(id,mid-25,y,13,width-mid+10);
        y+=15;
        if(y>150)break;
    }
    r.rect(7,164,width-14,1,line);
    retro::text(panel,mid,174,r.hint(key,true,width-2),ink,retro::Align::center);
    for(int j=0;j<192;++j) {
        auto* start=canvas.data()+j*wide_width+(wide_width-columns)/2;
        std::copy_n(picture.data()+j*256,256,start);
        std::copy_n(panel.data()+j*256,width,start+256);
    }
}
MenuAction MapScreen::update(const MenuInput& input) {
    if(!visible_)return MenuAction::none;
    if(!input.focused) { armed_=false;previous_=input;return MenuAction::none; }
    if(!armed_) { if(!input.any())armed_=true;previous_=input;return MenuAction::none; }
    const bool close=(input.map && !previous_.map)||(input.toggle && !previous_.toggle)||(input.cancel && !previous_.cancel);
    previous_=input;
    return close ? MenuAction::close : MenuAction::none;
}
}
