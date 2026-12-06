// SPDX-License-Identifier: GPL-3.0-or-later
// Milestone 23 fit sweep: every text the Enhanced interface can draw for an
// imported script, measured where the program draws it.
//
// The sweep never re-derives a window's geometry. It drives the production
// renderers (retro::render for the in-play windows and the dialogue,
// render_opening_caption, render_credits_card, render_translation_screen,
// the Language screen and Options) with prepared game values, records every
// text, box and divider call through retro::set_draw_observer, and measures
// the ink each text really leaves. Dialogue is paged by retro::paginate with
// retro::dialogue_layout, as RetroTextSession pages it.
//
// Rules, in pixels of the 256x192 picture:
// - A text's ink stays inside the window that holds its anchor, one clear
//   pixel inside the window's two-pixel frame.
// - Two texts on one row of a window keep at least 3 pixels between their
//   extents (the milestone 21 spell-panel rule); a row is a cap line, and
//   cap lines less than half a glyph apart share one.
// - Any other two texts of a window (rows above each other, the selection
//   marks, the continuation mark) never share or touch a pixel.
// - A text leaves one clear row against a divider of its window.
// - No dialogue page holds more lines than the window draws.
// An overflow is reported, not fixed (milestone 23 part D): every finding of
// the real data must be listed in overflows_awaiting_decision below, and
// every entry there must still be found.
//
// Without arguments the sweep runs on a fixture script written for the test
// and a blank ROM image with a few tables (CI). With the real ZIP and a ROM
// it sweeps all eight scripts; a missing input skips (77). An optional third
// argument names a folder: overflow/ receives the frames of the findings,
// tightest/ the closest fit of each category, and sweep-<ROM>.log the log.
#include "app/frame_driver.h"
#include "app/language_mapping.h"
#include "app/language_screen.h"
#include "app/launcher_language.h"
#include "app/localization.h"
#include "app/options_menu.h"
#include "app/retro_cartridge.h"
#include "app/retro_font.h"
#include "app/retro_helpers.h"
#include "app/retro_play_text.h"
#include "app/retro_screen.h"
#include "app/retro_text.h"
#include "app/retro_windows.h"
#include "app/translation_archive.h"
#include "app/translation_credits.h"
#include "app/translation_pack.h"
#include "app/translation_text.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace psmodern;
using namespace psmodern::app;
namespace r=psmodern::app::retro;

namespace {
void check(bool ok,const std::string& why) { if (!ok) throw std::runtime_error(why); }
constexpr int W=r::width,H=r::height;
using Image=std::vector<std::uint32_t>;

// ---------------------------------------------------------------------------
// Known findings of the real data. Each is an overflow the sweep measured and
// reported; none is fixed here (brief, item 1).
struct KnownFinding {
    const char* script;   // upstream folder name
    const char* rom;      // "US", "BR" or "*" for both
    const char* key;      // the sweep's key: state, text anchor and rule
    int measured, allowed;
    const char* reason;
};
constexpr const char* awaiting="awaiting the maintainer's decision";
// Measured 2026-12-06 with the pinned v2.6.1 archive; identical on the US
// and Brazilian cartridges. Keys name list positions only (monster index,
// spell group and row, text anchor), never the text. Groups 0 to 2 are the
// battle spells of Alisa, Myau and Lutz, 3 to 5 their field spells.
// The 77 composed rows of part D were settled by the fit decisions of
// 2026-12-06 (enemy name window, battle spell list, recipient heading). A new
// finding is listed here, not fixed silently.
const std::vector<KnownFinding> overflows_awaiting_decision={
};

// ---------------------------------------------------------------------------
// Recording the production draw calls.
struct Call {
    r::DrawKind kind;
    int x,y,w,h;
    std::string text;
    std::uint32_t color;
    int anchor;
    r::Align align;
};
struct Recorder final : r::DrawObserver {
    std::vector<Call> calls;
    void drawn(const r::DrawCall& c) override {
        calls.push_back({c.kind,c.x,c.y,c.w,c.h,std::string(c.text),c.color,c.anchor,c.align});
    }
};
class Observe {
public:
    explicit Observe(Recorder& recorder):previous_(r::set_draw_observer(&recorder)) { recorder.calls.clear(); }
    ~Observe() { r::set_draw_observer(previous_); }
    Observe(const Observe&)=delete;
    Observe& operator=(const Observe&)=delete;
private:
    r::DrawObserver* previous_;
};

struct Rect {
    int left=W,top=H,right=-1,bottom=-1; // inclusive
    bool operator==(const Rect&) const=default;
    bool contains(int x,int y) const { return x>=left && x<=right && y>=top && y<=bottom; }
    void add(int x,int y) { left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y); }
};
Rect rect_of(const Call& c) { return {c.x,c.y,c.x+c.w-1,c.y+c.h-1}; }

// Every pixel a text call inks, drawn again alone by the production text()
// where the picture's edges cannot clip it: at the scratch's top left, and
// for a text wider than the picture once more against its right edge, then
// moved back to the call's place. Points may lie outside the picture.
std::vector<std::pair<int,int>> whole_ink(const Call& c) {
    static Image scratch(W*H,0);
    std::vector<std::pair<int,int>> points;
    const auto take=[&](int x0) {
        r::text(scratch,x0,2,c.text,0xffffffff,r::Align::left);
        for (int y=0;y<r::glyph_height;++y) for (int x=0;x<W;++x) {
            auto& p=scratch[y*W+x];
            if (p) { points.emplace_back(c.x+x-x0,c.y-2+y);p=0; }
        }
    };
    take(0);
    if (c.w>W) {
        take(W-c.w);
        std::sort(points.begin(),points.end());
        points.erase(std::unique(points.begin(),points.end()),points.end());
    }
    return points;
}
bool is_mark(const std::string& s) { return s=="▸" || s=="·" || s=="▼"; }
bool has_letters(const std::string& s) { return s.find_first_not_of(' ')!=std::string::npos; }

// clipped: ink the picture's edges cut off; panel: a window outside the
// picture; missing: a text with letters and no ink, or a required text not
// drawn or not wholly visible in the final picture; moved: a window that
// changes place while a state it depends on is still on the screen.
// stray: ink in the final picture outside every window drawn.
enum class Fault { right,left,top,bottom,no_window,collision,touch,divider,dropped,covered,clipped,panel,missing,moved,stray };
const char* fault_name(Fault f) {
    constexpr const char* names[]{"right","left","top","bottom","no-window","collision","touch","divider","dropped","covered",
                                  "clipped","panel","missing","moved","stray"};
    return names[static_cast<int>(f)];
}
// Past the rule by this much: larger is worse.
int excess(Fault f,int measured,int allowed) {
    switch (f) {
    case Fault::right: case Fault::bottom: case Fault::dropped: case Fault::covered:
    case Fault::clipped: case Fault::panel: case Fault::missing: case Fault::moved: case Fault::stray: return measured-allowed;
    case Fault::left: case Fault::top: case Fault::collision: case Fault::touch: case Fault::divider: return allowed-measured;
    case Fault::no_window: return 1;
    }
    return 0;
}
struct Violation {
    Fault fault;
    int text,other=-1; // call indexes; text is -1 for a required text never drawn
    int measured,allowed;
    Rect mark;
    int required=-1;   // index into the required texts
};
struct Checked {
    std::vector<Violation> faults;
    unsigned texts=0;
    std::vector<int> live;
    std::vector<int> container;
    // The least room left: after a left-aligned text before its window's
    // limit, or between two texts of a row beyond the 3 pixels they keep.
    int tightest=1000;
};

// Measures one frame's recorded calls. `last_window_only` keeps the texts of
// the last window drawn (the dialogue), so other windows on that frame are
// measured by their own states instead.
// `cover`: a text of the windows that reach the right part of the row (the
// enemy name and HP windows) keeps all its ink: another window drawn over
// that ink is a fault. A window over the frame alone is not (release 1.6.1
// shows the English item list against the name's first letter), nor a real
// repaint of its own window: a box at the same corner (the name window
// grows a row for the count) followed by the same text drawn inside it.
// `required`: texts that must be drawn and wholly visible in `pixels`, the
// final picture after every window and band was composited; any text call
// of that string with all its ink in its own colour satisfies one.
Checked check_frame(const std::vector<Call>& calls,bool last_window_only=false,bool cover=false,
                    const std::vector<std::string>& required={},const Image* pixels=nullptr) {
    Checked out;
    const int n=static_cast<int>(calls.size());
    std::vector<std::vector<int>> inks(n);
    out.container.assign(n,-1);
    int last_box=-1;
    for (int i=0;i<n;++i) if (calls[i].kind==r::DrawKind::box) last_box=i;
    // Every window stays inside the picture.
    for (int i=0;i<n;++i) {
        if (calls[i].kind!=r::DrawKind::box) continue;
        const auto b=rect_of(calls[i]);
        const int outside=std::max({0,-b.left,-b.top,b.right-(W-1),b.bottom-(H-1)});
        if (outside || calls[i].w<=0 || calls[i].h<=0) out.faults.push_back({Fault::panel,i,-1,outside,0,b});
    }
    const auto repaints=[&](int i,int j) {
        // Box j repaints the window holding text i, and redraws the text.
        const auto& own=calls[out.container[i]];
        if (calls[j].x!=own.x || calls[j].y!=own.y) return false;
        for (int k=j+1;k<n;++k)
            if (calls[k].kind==r::DrawKind::text && calls[k].text==calls[i].text && rect_of(calls[j]).contains(calls[k].anchor,calls[k].y))
                return true;
        return false;
    };
    std::vector<Rect> bounds(n),full(n);
    for (int i=0;i<n;++i) {
        const auto& c=calls[i];
        if (c.kind!=r::DrawKind::text) continue;
        const auto points=whole_ink(c);
        // The text's whole ink, measured against its own window even where
        // a later window covers part of it or the picture's edge cuts it.
        Rect whole;
        std::vector<int> ink;
        for (const auto& [x,y]:points) {
            whole.add(x,y);
            if (x>=0 && x<W && y>=0 && y<H) ink.push_back(y*W+x);
        }
        if (points.empty() && has_letters(c.text)) out.faults.push_back({Fault::missing,i,-1,1,0,rect_of(c)});
        if (ink.size()!=points.size())
            out.faults.push_back({Fault::clipped,i,-1,static_cast<int>(points.size()-ink.size()),0,whole});
        const int ax=c.align==r::Align::right ? c.anchor-1 : c.anchor;
        for (int j=i-1;j>=0;--j)
            if (calls[j].kind==r::DrawKind::box && rect_of(calls[j]).contains(ax,c.y)) { out.container[i]=j;break; }
        std::size_t hidden=0;
        if (cover && out.container[i]>=0 && rect_of(calls[out.container[i]]).right>=190 && !is_mark(c.text)) {
            auto rest=ink;
            for (int j=i+1;j<n;++j) {
                if (calls[j].kind!=r::DrawKind::box || repaints(i,j)) continue;
                const auto b=rect_of(calls[j]);
                std::erase_if(rest,[&](int p) { return b.contains(p%W,p/W); });
            }
            hidden=ink.size()-rest.size();
        }
        // A later window covers what it overlaps.
        for (int j=i+1;j<n;++j) {
            if (calls[j].kind!=r::DrawKind::box) continue;
            const auto b=rect_of(calls[j]);
            std::erase_if(ink,[&](int p) { return b.contains(p%W,p/W); });
        }
        if (hidden) out.faults.push_back({Fault::covered,i,-1,static_cast<int>(hidden),0,whole});
        if (ink.empty()) { out.container[i]=-1;continue; }
        if (last_window_only && out.container[i]!=last_box) continue;
        Rect box;
        for (int p:ink) box.add(p%W,p/W);
        bounds[i]=box;
        full[i]=whole;
        inks[i]=std::move(ink);
        out.live.push_back(i);
    }
    out.texts=static_cast<unsigned>(out.live.size());
    for (int i:out.live) {
        const auto& ink=full[i];
        if (out.container[i]<0) { out.faults.push_back({Fault::no_window,i,-1,0,0,ink});continue; }
        const auto b=rect_of(calls[out.container[i]]);
        // The frame is two pixels wide; one clear pixel inside it.
        const Rect inner{b.left+3,b.top+3,b.right-3,b.bottom-3};
        // A right-aligned value keeps its window's constant margin; the room
        // that varies is after a left-aligned or centred text.
        if (calls[i].align!=r::Align::right && !is_mark(calls[i].text))
            out.tightest=std::min(out.tightest,inner.right-ink.right);
        if (ink.right>inner.right) out.faults.push_back({Fault::right,i,-1,ink.right,inner.right,ink});
        if (ink.left<inner.left) out.faults.push_back({Fault::left,i,-1,ink.left,inner.left,ink});
        if (ink.bottom>inner.bottom) out.faults.push_back({Fault::bottom,i,-1,ink.bottom,inner.bottom,ink});
        if (ink.top<inner.top) out.faults.push_back({Fault::top,i,-1,ink.top,inner.top,ink});
    }
    // Texts on one row of a window.
    const auto same_row=[&](int a,int b) {
        return !is_mark(calls[a].text) && !is_mark(calls[b].text) && std::abs(calls[a].y-calls[b].y)<r::glyph_height/2;
    };
    for (std::size_t x=0;x<out.live.size();++x) for (std::size_t y=x+1;y<out.live.size();++y) {
        const int a=out.live[x],b=out.live[y];
        if (out.container[a]<0 || out.container[a]!=out.container[b] || !same_row(a,b)) continue;
        const auto& ca=calls[a];const auto& cb=calls[b];
        const int gap=cb.x>=ca.x ? cb.x-(ca.x+ca.w) : ca.x-(cb.x+cb.w);
        out.tightest=std::min(out.tightest,gap-3);
        if (gap<3) {
            Rect mark=bounds[a];
            mark.add(bounds[b].left,bounds[b].top);mark.add(bounds[b].right,bounds[b].bottom);
            out.faults.push_back({Fault::collision,b,a,gap,3,mark});
        }
    }
    // Any other two texts: no shared or touching pixel.
    static std::vector<int> owner(W*H,-1);
    std::map<std::pair<int,int>,int> touching;
    for (int i:out.live) {
        for (int p:inks[i]) {
            const int px=p%W,py=p/W;
            const auto meet=[&](int q,int measure) {
                const int o=owner[q];
                if (o<0 || o==i || out.container[o]!=out.container[i] || out.container[i]<0) return;
                auto [it,fresh]=touching.emplace(std::pair{o,i},measure);
                if (!fresh) it->second=std::min(it->second,measure);
            };
            meet(p,-1);
            if (px>0) meet(p-1,0);
            if (px+1<W) meet(p+1,0);
            if (py>0) meet(p-W,0);
            if (py+1<H) meet(p+W,0);
        }
        for (int p:inks[i]) owner[p]=i;
    }
    for (int i:out.live) for (int p:inks[i]) owner[p]=-1;
    for (const auto& [pair,measure]:touching) {
        if (same_row(pair.first,pair.second)) continue;
        Rect mark=bounds[pair.first];
        mark.add(bounds[pair.second].left,bounds[pair.second].top);mark.add(bounds[pair.second].right,bounds[pair.second].bottom);
        out.faults.push_back({Fault::touch,pair.second,pair.first,measure,1,mark});
    }
    // Required texts: drawn, and every pixel of their ink in their colour in
    // the final picture.
    for (std::size_t q=0;q<required.size();++q) {
        if (!has_letters(required[q])) continue;
        int lost=1000000,best=-1;
        for (int i=0;i<n;++i) {
            if (calls[i].kind!=r::DrawKind::text || calls[i].text!=required[q]) continue;
            int missing=0;
            for (const auto& [x,y]:whole_ink(calls[i]))
                missing+=x<0 || x>=W || y<0 || y>=H || (pixels && (*pixels)[y*W+x]!=calls[i].color);
            if (missing<lost) { lost=missing;best=i; }
        }
        if (best<0) out.faults.push_back({Fault::missing,-1,-1,1,0,{},static_cast<int>(q)});
        else if (lost) out.faults.push_back({Fault::missing,best,-1,lost,0,rect_of(calls[best]),static_cast<int>(q)});
    }
    // Dividers of the same window.
    for (int d=0;d<n;++d) {
        const auto& line=calls[d];
        if (line.kind!=r::DrawKind::divider) continue;
        int holder=-1;
        for (int j=d-1;j>=0;--j)
            if (calls[j].kind==r::DrawKind::box && rect_of(calls[j]).contains(line.x,line.y)) { holder=j;break; }
        for (int i:out.live) {
            if (out.container[i]!=holder || holder<0) continue;
            int nearest=1000;
            for (int p:inks[i]) {
                const int px=p%W,py=p/W;
                if (px>=line.x && px<line.x+line.w) nearest=std::min(nearest,std::abs(py-line.y)-1);
            }
            if (nearest<1) out.faults.push_back({Fault::divider,i,-1,nearest,1,bounds[i]});
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Findings, tallies and frames.
struct Finding {
    std::string script,key;
    Fault fault;
    int measured,allowed;
    std::string detail;
    Image frame;
    Rect mark;
    unsigned seen=1;
    std::vector<std::string> also;
};
struct Tally { unsigned states=0,rows=0; };

struct Sweep {
    std::string rom="fixture";
    std::string script;
    std::map<std::string,Finding> findings; // by identity
    std::vector<std::string> order;
    std::map<std::string,std::map<std::string,Tally>> tally;
    std::map<std::string,std::set<std::string>> drawn; // by script: every text drawn outside dialogue
    bool collect=true;
    struct Tightest { int margin=1000; std::string key; Image frame; };
    std::map<std::string,std::map<std::string,Tightest>> tightest; // by script and category

    void record(const std::string& category,const std::string& key,Fault fault,int measured,int allowed,
                const std::string& identity,const Image& pixels,Rect mark,const std::string& detail) {
        const auto id=script+"|"+identity;
        auto it=findings.find(id);
        if (it==findings.end()) {
            findings.emplace(id,Finding{script,key,fault,measured,allowed,detail,pixels,mark,1,{}});
            order.push_back(id);
            return;
        }
        auto& f=it->second;
        ++f.seen;
        if (f.also.size()<6 && f.key!=key) f.also.push_back(key);
        if (excess(fault,measured,allowed)>excess(f.fault,f.measured,f.allowed)) {
            f.key=key;f.measured=measured;f.allowed=allowed;f.detail=detail;f.frame=pixels;f.mark=mark;
        }
        (void)category;
    }
    void examine(const std::string& category,const std::string& key,const std::vector<Call>& calls,
                 const Image& pixels,bool last_window_only=false,const std::string& detail={},bool cover=false,
                 const std::vector<std::string>& required={}) {
        const auto result=check_frame(calls,last_window_only,cover,required,&pixels);
        auto& t=tally[script][category];
        ++t.states;
        t.rows+=result.texts;
        if (collect) for (int i:result.live) drawn[script].insert(calls[i].text);
        auto& tight=tightest[script][category];
        if (result.tightest<tight.margin) tight={result.tightest,key,pixels};
        for (const auto& v:result.faults) {
            // Keys name places, never the text: a required text never drawn
            // by its position in the state's list.
            std::string at,text;
            if (v.text<0) { at="required#"+std::to_string(v.required);text=required.at(v.required); }
            else {
                const auto& c=calls[v.text];
                at=(c.kind==r::DrawKind::box ? "box@"+std::to_string(c.x) : "text@"+std::to_string(c.anchor))+","+std::to_string(c.y);
                text=c.text;
            }
            const auto full=key+" "+at+" "+fault_name(v.fault);
            std::ostringstream identity;
            identity<<category<<"|"<<fault_name(v.fault)<<"|"<<at<<"|"<<std::hash<std::string>{}(text);
            if (v.other>=0) identity<<"|"<<calls[v.other].anchor<<","<<calls[v.other].y<<"|"<<std::hash<std::string>{}(calls[v.other].text);
            record(category,full,v.fault,v.measured,v.allowed,identity.str(),pixels,v.mark,detail);
        }
    }
};

void write_ppm(const std::filesystem::path& path,const Image& pixels,int scale=1) {
    std::ofstream file(path,std::ios::binary);
    file<<"P6\n"<<W*scale<<" "<<H*scale<<"\n255\n";
    for (int y=0;y<H*scale;++y) for (int x=0;x<W*scale;++x) {
        const auto p=pixels[(y/scale)*W+x/scale];
        for (int s:{16,8,0}) file.put(static_cast<char>(p>>s));
    }
    check(bool(file),"cannot write a frame");
}
Image marked(Image pixels,Rect m) {
    constexpr std::uint32_t red=0xffff2020;
    const Rect o{std::max(0,m.left-2),std::max(0,m.top-2),std::min(W-1,m.right+2),std::min(H-1,m.bottom+2)};
    for (int x=o.left;x<=o.right;++x) { pixels[o.top*W+x]=red;pixels[o.bottom*W+x]=red; }
    for (int y=o.top;y<=o.bottom;++y) { pixels[y*W+o.left]=red;pixels[y*W+o.right]=red; }
    return pixels;
}
std::string file_safe(std::string s) {
    for (auto& c:s) if (!std::isalnum(static_cast<unsigned char>(c)) && c!='-') c='_';
    return s;
}

// ---------------------------------------------------------------------------
// The scene the in-play windows are drawn from: a ROM image, a work-RAM image,
// the window state and the dialogue page.
struct Scene {
    std::vector<std::uint8_t> rom;
    std::array<std::uint8_t,8192> ram{};
    const TranslationVariant* variant=nullptr;
    r::WindowState w;
    r::TextPage page;
    PlayLanguage language=PlayLanguage::english;
    // The native window rows play supplies (retro_field_motion): inactive
    // unless a state builds them.
    r::FieldMotion field;
    Image pixels=Image(W*H,r::black);
    Recorder recorder;

    std::uint8_t& at(unsigned address) { return ram.at(address-0xc000); }
    void put_word(unsigned address,unsigned value) { at(address)=value&255;at(address+1)=(value>>8)&255; }
    void open(r::Window window) { w.open.set(static_cast<unsigned>(window)); }
    r::Cartridge cart() const { return r::Cartridge(rom,ram,variant); }
    void clear() { ram.fill(0);w=r::WindowState{};page={};field=r::FieldMotion{}; }
    void draw() {
        std::fill(pixels.begin(),pixels.end(),r::black);
        const r::Cartridge data(rom,ram,variant);
        Observe observe(recorder);
        r::render(pixels,data,w,page,language,field);
    }
    // Field or battle, as WindowState::battle reads the cartridge.
    void battle(bool on) { at(0xc29d)=on ? 1 : 0;at(0xc202)=on ? 9 : 2; }
    // A party of four with every byte stat at `stat`; selection marks on.
    void party(unsigned stat=255,unsigned level=1) {
        at(0xc4f0)=3;
        for (unsigned i=0;i<4;++i) {
            const auto a=0xc400+16*i;
            for (unsigned j=0;j<16;++j) at(a+j)=0;
            at(a)=1;at(a+1)=stat;at(a+2)=stat;at(a+5)=level;at(a+6)=stat;at(a+7)=stat;at(a+8)=stat;at(a+9)=stat;
        }
        put_word(0xc4e0,65535);
        at(0xc268)=0xff;at(0xc26d)=8;
    }
};
// The ROM byte Cartridge::byte reads for this address and bank.
std::uint8_t& rom_at(std::vector<std::uint8_t>& rom,unsigned address,unsigned bank) {
    const auto index=address<0x8000 ? address : bank*0x4000+(address&0x3fff);
    return rom.at(index);
}

bool recipient_spell(unsigned id) { return id==0x01 || id==0x02 || id==0x0a || id==0x0f; }

std::vector<std::string> spell_rows(const TranslationVariant& v,unsigned group) {
    constexpr std::array keys{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                              "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"};
    const auto& rows=v.menus.at(keys.at(group));
    std::vector<std::string> names;
    for (unsigned i=0;i+1<rows.size() && !rows[i+1].empty();++i) names.push_back(rows[i+1]);
    return names;
}

// ---------------------------------------------------------------------------
// Dialogue: every record, for every value it takes, in the field, battle and
// portrait layouts, with the continuation mark on every page but the last.
//
// A number insertion is measured with 0, 1 and 2 (the plural cases) and with
// one value of every width a 16-bit number can take in the font, which
// includes the widest value of each digit count: only its width moves a wrap
// boundary or the word that reaches the continuation mark. The game bounds
// most of these numbers well below 65535; the sweep does not narrow them.
std::vector<unsigned> dialogue_numbers() {
    std::map<int,unsigned> by_width;
    std::map<std::size_t,std::pair<int,unsigned>> widest; // by digit count
    for (unsigned n=0;n<=65535;++n) {
        const auto text=std::to_string(n);
        const int width=r::text_width(text);
        by_width.emplace(width,n);
        auto& best=widest[text.size()];
        if (width>best.first) best={width,n};
    }
    std::set<unsigned> out{0,1,2};
    for (const auto& [width,n]:by_width) out.insert(n);
    for (const auto& [digits,best]:widest) out.insert(best.second);
    return {out.begin(),out.end()};
}
struct DialogueTally { unsigned records=0,variants=0,pages=0,unique=0,numbers=0; };
DialogueTally dialogue(Sweep& sweep,Scene& s,const TranslationVariant& v,std::ostream& log) {
    DialogueTally total;
    s.clear();
    s.party();
    s.variant=&v;
    // The lines a page may hold, as the renderer draws them: a page of eight
    // probe lines, counted.
    std::map<std::string,unsigned> capacity;
    const auto probe=[&](const std::string& layout) {
        s.page={std::vector<std::string>(8,"Iq"),false,layout=="portrait"};
        s.battle(layout=="battle");
        s.draw();
        unsigned drawn=0;
        for (const auto& c:s.recorder.calls) drawn+=c.kind==r::DrawKind::text && c.text=="Iq";
        capacity[layout]=drawn;
    };
    for (const char* layout:{"field","battle","portrait"}) probe(layout);
    check(capacity["field"]==r::dialogue_layout(false).lines && capacity["battle"]==r::dialogue_layout(true).lines &&
          capacity["portrait"]==r::dialogue_layout(false).lines,"dialogue window draws the lines a page holds");

    const auto numbers=dialogue_numbers();
    total.numbers=static_cast<unsigned>(numbers.size());
    // First the pages, as RetroTextSession pages them; `first` marks the
    // first page of an event, the one an appended event lowers.
    struct Case { std::string layout,key,detail; r::Lines lines; bool more,first; };
    std::vector<Case> cases;
    std::set<std::string> seen;
    std::map<std::string,std::string> retained; // by layout: the widest real last line
    const auto records=static_cast<unsigned>(v.records.size()+v.title.size());
    for (unsigned record=0;record<records;++record) {
        const auto& tokens=record<v.records.size() ? v.records[record] : v.title[record-v.records.size()];
        bool player=false,item=false,monster=false,count=false;
        for (const auto& t:tokens) {
            player|=t.op==TranslationOp::player || t.op==TranslationOp::pronoun;
            item|=t.op==TranslationOp::item;
            monster|=t.op==TranslationOp::monster;
            count|=t.op==TranslationOp::number;
        }
        std::vector<unsigned> players{0},items{0},monsters{0},values{0};
        if (player) players={0,1,2,3};
        if (item) { items.clear();for (unsigned i=0;i<v.items.size();++i) items.push_back(i); }
        if (monster) { monsters.clear();for (unsigned i=0;i<v.monsters.size();++i) monsters.push_back(i); }
        if (count) values=numbers;
        std::vector<int> calls{-1};
        if (ending_cut_words(v.script,record)) calls={1,0};
        ++total.records;
        for (const auto call:calls) for (const auto p:players) for (const auto i:items) for (const auto m:monsters) for (const auto k:values) {
            auto script=v.render(record,p,i,m,k);
            if (call>=0) split_ending(script,v.script,record,call==1);
            ++total.variants;
            const auto base="record "+std::to_string(record)+(call==1 ? " first call" : call==0 ? " second call" : "");
            for (const char* layout:{"field","battle","portrait"}) {
                const bool battle=std::string_view(layout)=="battle";
                const auto shape=r::dialogue_layout(battle);
                std::vector<r::Lines> pages;
                for (const auto& text:script.pages) {
                    auto part=r::paginate(text,shape.width,shape.lines);
                    if (part.empty()) part.emplace_back();
                    for (auto& page:part) pages.push_back(std::move(page));
                }
                for (std::size_t k2=0;k2<pages.size();++k2) {
                    const auto& lines=pages[k2];
                    const bool more=k2+1<pages.size();
                    ++total.pages;
                    if (std::string_view(layout)!="portrait" && !lines.empty() && has_letters(lines.back())) {
                        auto& widest=retained[layout];
                        if (r::text_width(lines.back())>r::text_width(widest)) widest=lines.back();
                    }
                    std::string identity=std::string(layout)+(more ? "+" : "-")+(k2==0 ? "f" : "");
                    for (const auto& line:lines) identity+="\n"+line;
                    if (!seen.insert(identity).second) continue;
                    std::ostringstream detail;
                    detail<<"layout "<<layout<<", player "<<p<<", item "<<i<<", monster "<<m<<", number "<<k
                          <<", page "<<k2<<" of "<<pages.size();
                    cases.push_back({layout,"dialogue "+std::string(layout)+" "+base,detail.str(),lines,more,k2==0});
                }
            }
        }
    }
    // Then each page, and each first page once more one row lower under the
    // real line an appended event keeps above it (RetroTextSession::begin:
    // the previous page's last line; the widest such line of the layout,
    // since the event that precedes an append is not fixed by the record).
    // A portrait page is never appended to.
    seen.clear();
    for (const auto& c:cases) {
        const bool battle=c.layout=="battle";
        const auto shape=r::dialogue_layout(battle);
        for (const bool lowered:{false,true}) {
            auto lines=c.lines;
            if (lowered) {
                if (!c.first || c.layout=="portrait" || lines.size()>=shape.lines || retained[c.layout].empty()) continue;
                lines.insert(lines.begin(),retained[c.layout]);
            }
            std::string identity=c.layout+(c.more ? "+" : "-");
            for (const auto& line:lines) identity+="\n"+line;
            if (!seen.insert(identity).second) continue;
            ++total.unique;
            s.page={lines,c.more,c.layout=="portrait"};
            s.battle(battle);
            s.draw();
            const auto detail=c.detail+(lowered ? ", under a retained line" : "");
            std::vector<std::string> required(lines.begin(),lines.begin()+std::min<std::size_t>(lines.size(),capacity[c.layout]));
            if (c.more) required.emplace_back("▼");
            sweep.examine("dialogue",c.key,s.recorder.calls,s.pixels,true,detail,false,required);
            if (lines.size()>capacity[c.layout])
                sweep.record("dialogue",c.key+" dropped",Fault::dropped,static_cast<int>(lines.size()),
                             static_cast<int>(capacity[c.layout]),"dropped|"+identity,s.pixels,{},detail);
        }
    }
    log<<"  dialogue: "<<total.records<<" records, "<<total.variants<<" resolved variants ("<<total.numbers
       <<" numbers per insertion), "<<total.pages<<" pages measured ("<<total.unique<<" distinct with the lowered ones), capacity field "
       <<capacity["field"]<<" battle "<<capacity["battle"]<<" portrait "<<capacity["portrait"]<<" lines\n";
    return total;
}

// ---------------------------------------------------------------------------
// The in-play windows: each composed row with every value the script supplies.
struct RomFacts {
    unsigned level_cap=0;
    unsigned widest_price=0;
};
RomFacts rom_facts(const std::vector<std::uint8_t>& rom) {
    std::array<std::uint8_t,8192> ram{};
    RomFacts facts;
    facts.level_cap=r::Cartridge(rom,ram).byte(0x2b90);
    std::string widest;
    for (unsigned shop=0;shop<32;++shop) {
        ram[0xc2db-0xc000]=shop;
        const r::Cartridge cart(rom,ram);
        for (unsigned row=0;row<cart.shop_count();++row) {
            const auto price=cart.shop_item(row).price;
            const auto text=std::to_string(price);
            if (r::text_width(text)>r::text_width(widest)) { widest=text;facts.widest_price=price; }
        }
    }
    return facts;
}

void windows(Sweep& sweep,Scene& s,const TranslationVariant& v,const RomFacts& facts) {
    const auto base_rom=s.rom;
    s.variant=&v;
    const auto key=[](std::initializer_list<std::string> parts) {
        std::string out;
        for (const auto& p:parts) out+=(out.empty() ? "" : " ")+p;
        return out;
    };
    const auto n=[](unsigned value) { return std::to_string(value); };
    const auto show=[&](const std::string& category,const std::string& k,const std::vector<std::string>& required={}) {
        s.draw();
        sweep.examine(category,k,s.recorder.calls,s.pixels,false,{},false,required);
    };
    const r::Cartridge plain(base_rom,s.ram,&v);
    // The texts a state must show whole, as the game supplies them.
    const auto members=[&] {
        std::vector<std::string> out;
        for (unsigned i=0;i<4;++i) out.push_back(s.cart().member_name(i));
        return out;
    };
    const auto menu_rows=[&](const char* menu,unsigned rows) {
        std::vector<std::string> out;
        for (unsigned i=0;i<rows;++i) out.push_back(v.menus.at(menu).at(1+i));
        return out;
    };
    const auto spell_names=[&](unsigned group,unsigned rows) {
        std::vector<std::string> out;
        for (unsigned i=0;i<rows;++i) out.push_back(s.cart().spell_name(group,i));
        return out;
    };

    // Party cards and the enemy window.
    s.clear();s.party();s.open(r::Window::party);
    show("party cards","party cards",members());
    for (unsigned monster=0;monster<v.monsters.size();++monster) for (unsigned count:{1u,8u}) {
        s.clear();s.party();s.battle(true);
        s.open(r::Window::enemy);
        s.at(0xc2e6)=monster;s.at(0xc2c7)=count;
        for (unsigned i=0;i<8;++i) { s.at(0xc440+16*i)=1;s.at(0xc441+16*i)=255; }
        show("enemy window",key({"enemy",n(monster),"x"+n(count)}),{s.cart().enemy_name()});
    }
    // Every monster at one and eight beside each battle window of the left
    // side: commands, each spell list, each recipient picker and the item
    // list of the script's widest names. The enemy windows keep all their ink.
    std::vector<unsigned> wide;
    for (unsigned id=1;id<v.items.size();++id) if (!v.items[id].name.empty()) wide.push_back(id);
    std::stable_sort(wide.begin(),wide.end(),[&](unsigned a,unsigned b) {
        return r::text_width(v.items[a].name)>r::text_width(v.items[b].name);
    });
    if (wide.size()>8) wide.resize(8);
    const auto overlap=[&](const std::string& k,const std::string& with) {
        s.draw();
        sweep.examine("overlap "+with,k,s.recorder.calls,s.pixels,false,{},true,{s.cart().enemy_name()});
    };
    for (unsigned monster=0;monster<v.monsters.size();++monster) for (unsigned count:{1u,8u}) {
        const auto enemy=[&] {
            s.clear();s.party();s.battle(true);
            s.open(r::Window::enemy);
            s.at(0xc2e6)=monster;s.at(0xc2c7)=count;
            for (unsigned i=0;i<8;++i) { s.at(0xc440+16*i)=1;s.at(0xc441+16*i)=255; }
        };
        const auto tag=key({"enemy",n(monster),"x"+n(count)});
        enemy();s.open(r::Window::commands);s.at(0xc26b)=1;
        overlap(tag+" with commands","commands");
        for (unsigned group=0;group<3;++group) {
            const auto rows=static_cast<unsigned>(std::min<std::size_t>(spell_rows(v,group).size(),5));
            if (!rows) continue;
            enemy();s.open(r::Window::magic);
            s.w.spell_group=group;s.w.spell_count=rows;s.at(0xc26b)=0;
            overlap(tag+" with battle magic group "+n(group),"magic");
            for (unsigned row=0;row<rows;++row) {
                if (!recipient_spell(plain.spell_id(group,row))) continue;
                enemy();s.open(r::Window::magic);s.open(r::Window::battle_member);
                s.w.spell_group=group;s.w.spell_count=rows;s.w.spell_row=row;s.w.spell_target=true;
                overlap(tag+" with recipient group "+n(group)+" row "+n(row),"recipient");
            }
        }
        enemy();s.open(r::Window::items);
        s.at(0xc4e2)=static_cast<std::uint8_t>(wide.size());
        for (unsigned i=0;i<wide.size();++i) s.at(0xc4c0+i)=static_cast<std::uint8_t>(wide[i]);
        s.at(0xc299)=0;s.at(0xc26b)=0;
        overlap(tag+" with widest items","items");
    }
    // Battle actor, battle commands and field commands.
    for (unsigned member=0;member<4;++member) {
        s.clear();s.party();s.battle(true);s.at(0xc267)=member;
        s.open(r::Window::actor);
        show("commands",key({"actor",n(member)}),{s.cart().member_name(member)});
        s.w=r::WindowState{};s.open(r::Window::commands);
        auto rows=menu_rows("BattleMenu",5);
        rows.push_back(s.cart().member_name(member));
        for (unsigned row=0;row<5;++row) { s.at(0xc26b)=row;show("commands",key({"battle commands actor",n(member),"row",n(row)}),rows); }
    }
    s.clear();s.party();s.open(r::Window::field);
    for (unsigned row=0;row<5;++row) { s.at(0xc26b)=row;show("commands",key({"field commands row",n(row)}),menu_rows("WorldMenu",5)); }

    // Spell windows: battle and field lists with their helps, the status
    // window's read-only list and the recipient picker's heading.
    for (unsigned group=0;group<6;++group) {
        const auto names=spell_rows(v,group);
        const auto count=static_cast<unsigned>(std::min<std::size_t>(names.size(),5));
        if (!count) continue;
        const bool battle=group<3;
        for (unsigned row=0;row<count;++row) {
            s.clear();s.party();s.battle(battle);
            s.open(r::Window::magic);
            s.w.spell_group=group;s.w.spell_count=count;s.at(0xc26b)=row;
            auto need=spell_names(group,count);
            need.emplace_back(r::spell_help(s.cart().spell_id(group,row),s.language,battle ? r::SpellScene::battle : r::SpellScene::field));
            show("spells",key({battle ? "battle magic" : "field magic","group",n(group),"cursor",n(row)}),need);
            // Only a spell that asks for a recipient opens the picker under
            // its name: the healing entries 00:1E27 and 00:1E2B, revival at
            // 00:20BF (how-it-works, party and battle) and the attack boost,
            // the four whose helps name "one ally" or "an ally".
            if (!recipient_spell(plain.spell_id(group,row))) continue;
            s.clear();s.party();s.battle(battle);
            s.open(r::Window::magic);
            s.open(battle ? r::Window::battle_member : r::Window::member);
            s.w.spell_group=group;s.w.spell_count=count;s.w.spell_row=row;s.w.spell_target=true;
            auto picker=members();
            picker.push_back(s.cart().spell_name(group,row));
            show("spells",key({"recipient",battle ? "battle" : "field","group",n(group),"row",n(row)}),picker);
        }
        s.clear();s.party();
        s.open(r::Window::status);s.open(r::Window::magic);
        s.w.spell_group=group;s.w.spell_count=count;
        show("spells",key({"status spells group",n(group)}),spell_names(group,count));
    }

    // Inventory pages of every item, in the field and in battle, with each
    // row's help or item card; the page hint on the row above the list.
    std::vector<unsigned> ids;
    for (unsigned id=1;id<v.items.size();++id) if (!v.items[id].name.empty()) ids.push_back(id);
    for (std::size_t chunk=0;chunk<ids.size();chunk+=24) {
        const auto size=static_cast<unsigned>(std::min<std::size_t>(24,ids.size()-chunk));
        for (const bool battle:{false,true}) for (unsigned first=0;first<size;first+=8) for (unsigned cursor=0;cursor<=8;++cursor) {
            s.clear();s.party();s.battle(battle);
            s.open(r::Window::items);
            s.at(0xc4e2)=24;
            for (unsigned i=0;i<24;++i) s.at(0xc4c0+i)=ids[chunk+i%size];
            s.at(0xc299)=first;s.at(0xc26b)=cursor;
            std::vector<std::string> need;
            for (unsigned i=0;i<8;++i) need.push_back(s.cart().item_name(s.at(0xc4c0+first+i)));
            // The selected row's help, or the page hint on the row above the list.
            need.push_back(cursor ? std::string(r::item_help(s.at(0xc4c0+first+cursor-1),s.language)) :
                                    std::string(r::play_text(r::PlayText::page_hint,s.language)));
            show("items",key({battle ? "battle items" : "field items","from",n(ids[chunk]),"first",n(first),"cursor",n(cursor)}),need);
        }
    }
    // Equipment comparisons, the actions window and the equipping prompt,
    // with the stat before at both ends of its byte, and already equipped.
    for (const auto id:ids) {
        const auto type=plain.compare(0,id);
        for (unsigned before:{0u,255u}) {
            s.clear();s.party(before,1);
            s.open(r::Window::items);s.open(r::Window::actions);
            s.at(0xc4e2)=1;s.at(0xc4c0)=id;s.w.item_row=0;s.at(0xc26b)=1;
            auto need=menu_rows("ItemActionMenu",3);
            need.push_back(s.cart().item_name(id));
            show("items",key({"item actions",n(id),"stat",n(before)}),need);
            if (!type.equipment && before) continue;
            for (unsigned member=0;member<4;++member) for (const bool worn:{false,true}) {
                if (worn && !type.equipment) continue;
                s.clear();s.party(before,1);
                s.open(r::Window::items);s.open(r::Window::member);
                s.w.equipping=true;s.w.item_row=0;
                s.at(0xc4e2)=1;s.at(0xc4c0)=id;s.at(0xc26b)=member;
                if (worn) for (unsigned m=0;m<4;++m) s.at(0xc400+16*m+10+type.slot)=id;
                show("items",key({"equip",n(id),"member",n(member),"stat",n(before),worn ? "worn" : "carried"}),members());
            }
        }
        if (type.equipment) {
            s.clear();s.party();
            s.open(r::Window::equipment);
            s.w.equipment_member=0;s.at(0xc400+10+type.slot)=id;
            show("equipment",key({"equipment window item",n(id)}),{s.cart().item_name(id)});
        }
    }

    // Shops: every item name at a row with the widest price the cartridge
    // holds, each row browsed with its item card, and the shop counter.
    {
        auto rom=base_rom;
        std::array<std::uint8_t,8192> ram{};
        const r::Cartridge reader(rom,ram);
        const auto table=reader.word(0x38f9);
        rom_at(rom,table,3)=2;
        for (std::size_t chunk=0;chunk<ids.size();chunk+=3) {
            for (unsigned row=0;row<3;++row) {
                const auto id=ids[(chunk+row)%ids.size()];
                rom_at(rom,table+1+3*row,3)=id;
                rom_at(rom,table+2+3*row,3)=facts.widest_price&255;
                rom_at(rom,table+3+3*row,3)=facts.widest_price>>8;
            }
            std::swap(s.rom,rom);
            for (unsigned cursor=0;cursor<3;++cursor) {
                s.clear();s.party();
                s.open(r::Window::shop);s.open(r::Window::money);
                s.w.shop_browse=true;s.at(0xc2db)=0;s.at(0xc4e2)=24;s.at(0xc26b)=cursor;
                std::vector<std::string> need;
                for (unsigned row=0;row<3;++row) need.push_back(s.cart().item_name(ids[(chunk+row)%ids.size()]));
                show("shop",key({"shop from item",n(ids[chunk]),"cursor",n(cursor)}),need);
            }
            std::swap(s.rom,rom);
        }
    }
    // Choices.
    for (const auto window:{r::Window::buy_sell,r::Window::choice,r::Window::question}) {
        s.clear();s.party();s.open(window);
        const auto* menu=window==r::Window::buy_sell ? "ToolShopMenu" : window==r::Window::choice ? "HapsbyTravelMenu" : "ChoiceMenu";
        const auto need=menu_rows(menu,window==r::Window::choice ? 3 : 2);
        for (unsigned row=0;row<3;++row) { s.at(0xc26b)=row;show("choices",key({"choices",n(static_cast<unsigned>(window)),"row",n(row)}),need); }
    }
    // Member pickers.
    s.clear();s.party();s.open(r::Window::member);
    show("pickers","member picker field",members());
    s.clear();s.party();s.battle(true);s.open(r::Window::battle_member);
    show("pickers","member picker battle",members());

    // Status: each member at every level the cartridge reaches, the widest
    // values a byte or word holds, and at the cap with the experience full.
    const auto cap=std::max(1u,facts.level_cap);
    for (unsigned member=0;member<4;++member) for (unsigned level=1;level<=cap;++level) for (const bool full:{false,true}) {
        if (full && level!=cap) continue;
        s.clear();s.party(255,level);
        s.open(r::Window::status);s.w.status_member=member;
        s.put_word(0xc403+16*member,full ? 65535 : 0);
        show("status",key({"status member",n(member),"level",n(level),full ? "full" : "empty"}),{s.cart().member_name(member)});
    }

    // Every help line in its place: each spell's help in battle and field
    // through a ROM image whose first spell slot holds it.
    for (unsigned id=1;id<32;++id) {
        if (r::spell_help(static_cast<std::uint8_t>(id),s.language,r::SpellScene::battle).empty() &&
            r::spell_help(static_cast<std::uint8_t>(id),s.language,r::SpellScene::field).empty()) continue;
        auto rom=base_rom;
        std::array<std::uint8_t,8192> ram{};
        const r::Cartridge reader(rom,ram);
        rom_at(rom,reader.word(0x1a2c),0)=id;
        rom_at(rom,reader.word(0x1da3),0)=id;
        std::swap(s.rom,rom);
        for (const bool battle:{true,false}) {
            s.clear();s.party();s.battle(battle);
            s.open(r::Window::magic);
            s.w.spell_group=battle ? 0 : 3;s.w.spell_count=1;
            show("helps",key({"spell help",n(id),battle ? "battle" : "field"}),
                 {std::string(r::spell_help(static_cast<std::uint8_t>(id),s.language,battle ? r::SpellScene::battle : r::SpellScene::field))});
        }
        std::swap(s.rom,rom);
    }
}

// ---------------------------------------------------------------------------
// Windows in motion, through the production path: WindowState::observe fed
// with the native row writes play reports (MenuMotion: the window's opening
// rows, its restoring rows and the inventory's page redraw), and FieldMotion
// masks of the enemy windows' native rows as play photographs them. The
// renderer composites each band as in play; the checks then read the final
// picture as well as the recorded calls.
//
// The writes are a stand-in for the cartridge's own: one row per step at the
// destination and with the width or printer the ROM's operands name, so the
// row order is the native top-to-bottom order of a window's writer.
class Native {
public:
    explicit Native(Scene& scene):s_(scene),m_(std::make_shared<const Memory::Rom>(scene.rom)) {}
    // A routine entry play reports, with the scene's work RAM.
    void at(unsigned pc,unsigned a=0,unsigned b=0) {
        for (unsigned address=0xc000;address<0xe000;++address)
            m_.memory().write(static_cast<std::uint16_t>(address),s_.at(address));
        m_.cpu().af.uint8_values.at_1=static_cast<std::uint8_t>(a);
        m_.cpu().bc.uint8_values.at_1=static_cast<std::uint8_t>(b);
        m_.cpu().sp.uint16_value=stack;
        s_.w.observe(m_,pc);
    }
    // Row `row` of the rectangle whose destination operand is `destination`,
    // copied by 0x3a79 with the byte count of `dimensions` on the stack.
    void rectangle(unsigned destination,unsigned dimensions,unsigned row) {
        s_.at(stack)=static_cast<std::uint8_t>(s_.cart().byte(dimensions));
        point(destination,row);
        at(0x3a79);
    }
    // Row `row` of the inventory, printed by its name printer.
    void inventory_row(unsigned row) {
        s_.put_word(stack,0x3559);
        point(0x3525,row);
        at(0x35b6);
    }
    unsigned rows(unsigned dimensions) const { return s_.cart().byte(dimensions+1); }
private:
    static constexpr unsigned stack=0xdf00;
    Scene& s_;
    Machine m_;
    void point(unsigned destination,unsigned row) {
        m_.cpu().de.uint16_value=static_cast<std::uint16_t>((s_.cart().word(destination)&0x3fff)+64*(row+1));
    }
};

// The boxes of the windows on the right of the battle row (the enemy name
// and HP windows): their places, in drawing order.
std::vector<Rect> right_windows(const std::vector<Call>& calls) {
    std::vector<Rect> out;
    for (const auto& c:calls) if (c.kind==r::DrawKind::box && rect_of(c).right>=190 && c.y<120) out.push_back(rect_of(c));
    return out;
}
// Ink of the final picture outside every window drawn.
unsigned stray_ink(const std::vector<Call>& calls,const Image& pixels,Rect& mark) {
    std::vector<Rect> boxes;
    for (const auto& c:calls) if (c.kind==r::DrawKind::box) boxes.push_back(rect_of(c));
    unsigned count=0;
    for (int y=0;y<H;++y) for (int x=0;x<W;++x) {
        if (pixels[y*W+x]==r::black) continue;
        if (std::any_of(boxes.begin(),boxes.end(),[&](const Rect& b) { return b.contains(x,y); })) continue;
        ++count;mark.add(x,y);
    }
    return count;
}

struct MotionTally { unsigned sequences=0,steps=0; };
void motion(Sweep& sweep,Scene& s,const TranslationVariant& v,MotionTally& tally) {
    s.variant=&v;
    Native native(s);
    const r::Cartridge plain(s.rom,s.ram,&v);
    const auto n=[](unsigned value) { return std::to_string(value); };
    // One step: draw, measure the calls, the final picture's stray ink, the
    // required texts, and the right windows' place against `held`.
    const auto step=[&](const std::string& category,const std::string& key,const std::vector<std::string>& required,
                        const std::vector<Rect>* held) {
        s.draw();
        ++tally.steps;
        sweep.examine(category,key,s.recorder.calls,s.pixels,false,{},true,required);
        Rect mark;
        if (const auto stray=stray_ink(s.recorder.calls,s.pixels,mark))
            sweep.record(category,key+" stray",Fault::stray,static_cast<int>(stray),0,category+"|stray",s.pixels,mark,{});
        const auto places=right_windows(s.recorder.calls);
        if (held && places!=*held) {
            int moved=0;
            for (std::size_t i=0;i<std::min(places.size(),held->size());++i)
                moved=std::max({moved,std::abs(places[i].left-(*held)[i].left),std::abs(places[i].top-(*held)[i].top)});
            if (places.size()!=held->size()) moved=std::max(moved,1);
            sweep.record(category,key+" moved",Fault::moved,moved,0,category+"|moved",s.pixels,{},{});
        }
        return places;
    };
    const auto fight=[&](unsigned monster,unsigned count) {
        s.clear();s.party();s.battle(true);
        s.open(r::Window::enemy);
        s.at(0xc2e6)=monster;s.at(0xc2c7)=count;
        for (unsigned i=0;i<8;++i) { s.at(0xc440+16*i)=1;s.at(0xc441+16*i)=255; }
    };
    // The monster with the shortest name (of those with a name): the enemy
    // windows then move only for the window on their left.
    unsigned shortest=0,longest=0;
    for (unsigned m=0;m<v.monsters.size();++m) {
        if (!has_letters(v.monsters[m].name)) continue;
        const int width=r::text_width(v.monsters[m].name);
        if (!has_letters(v.monsters[shortest].name) || width<r::text_width(v.monsters[shortest].name)) shortest=m;
        if (width>r::text_width(v.monsters[longest].name)) longest=m;
    }

    // 1. Inventory page turns (review D, finding 1): the widest name on the
    // last row of the first page, the narrowest names elsewhere; opened row
    // by row, turned to the second page and back, in battle beside the
    // enemy windows and in the field.
    std::vector<unsigned> ids;
    for (unsigned id=1;id<v.items.size();++id) if (!v.items[id].name.empty()) ids.push_back(id);
    std::stable_sort(ids.begin(),ids.end(),[&](unsigned a,unsigned b) {
        return r::text_width(plain.item_name(a))<r::text_width(plain.item_name(b));
    });
    if (ids.size()>=16) {
        std::vector<unsigned> list(ids.begin(),ids.begin()+15);
        list.insert(list.begin()+7,ids.back());
        for (const bool battle:{true,false}) for (const unsigned count:{1u,8u}) {
            if (!battle && count==8) continue;
            const auto tag=std::string(battle ? "battle" : "field")+" page turn enemy "+n(shortest)+" x"+n(count);
            if (battle) fight(shortest,count);
            else { s.clear();s.party(); }
            s.at(0xc4e2)=16;
            for (unsigned i=0;i<16;++i) s.at(0xc4c0+i)=static_cast<std::uint8_t>(list[i]);
            s.at(0xc299)=0;s.at(0xc26b)=0;
            ++tally.sequences;
            native.at(0x3521);
            native.at(0x352d);
            const auto total=s.w.motion(r::Window::items)->total;
            const auto page_names=[&] {
                std::vector<std::string> out;
                for (unsigned i=0;i<8;++i) out.push_back(s.cart().item_name(s.at(0xc4c0+s.at(0xc299)+i)));
                if (battle) out.push_back(s.cart().enemy_name());
                return out;
            };
            std::vector<Rect> opened;
            for (unsigned row=0;row<total;++row) {
                native.inventory_row(row);
                opened=step("motion items",tag+" opening row "+n(row),row+1==total ? page_names() : std::vector<std::string>{},nullptr);
            }
            for (const unsigned to:{8u,0u}) {
                // While any outgoing name is on the screen the right windows
                // keep one place; turning from the wide page they keep the
                // place they had before the turn.
                const auto before=opened;
                s.at(0xc299)=static_cast<std::uint8_t>(to);
                native.at(0x352d);
                check(s.w.inventory_redraw()!=nullptr,"the page turn starts a native redraw");
                std::optional<std::vector<Rect>> held;
                if (to==8) held=before;
                for (unsigned row=0;s.w.inventory_redraw();++row) {
                    check(row<32,"the page redraw ends");
                    native.inventory_row(row);
                    const bool done=!s.w.inventory_redraw();
                    opened=step("motion items",tag+" turn to "+n(to)+" row "+n(row),done ? page_names() : std::vector<std::string>{},
                                battle && !done && held ? &*held : nullptr);
                    if (!held) held=opened;
                }
            }
        }
    }

    // 2. The enemy windows' own rows, opening and restoring, in the layout
    // the translation patch uses (beside the widest item page, and for the
    // longest name alone) and in release 1.6.1's.
    std::vector<unsigned> wide=ids;
    std::reverse(wide.begin(),wide.end());
    if (wide.size()>8) wide.resize(8);
    struct Band { unsigned monster,count; bool items; };
    for (const auto& band:{Band{shortest,8,true},Band{shortest,1,true},Band{longest,8,false},Band{shortest,8,false}}) {
        const auto tag="enemy rows "+n(band.monster)+" x"+n(band.count)+(band.items ? " beside widest items" : "");
        const unsigned stat_rows=band.count+2;
        const auto setup=[&] {
            fight(band.monster,band.count);
            if (band.items) {
                s.open(r::Window::items);
                s.at(0xc4e2)=static_cast<std::uint8_t>(wide.size());
                for (unsigned i=0;i<wide.size();++i) s.at(0xc4c0+i)=static_cast<std::uint8_t>(wide[i]);
            }
            s.field.active=true;
            for (unsigned i=0;i<8;++i) s.field.enemy_hp[i]=255;
        };
        ++tally.sequences;
        for (unsigned k=1;k<=4;++k) {
            setup();s.field.enemy_rows=(1u<<k)-1;
            step("motion enemy",tag+" name rows "+n(k),k==4 ? std::vector<std::string>{s.cart().enemy_name()} : std::vector<std::string>{},nullptr);
        }
        for (unsigned k=1;k<=stat_rows;++k) {
            setup();s.field.enemy_rows=15;s.field.enemy_stat_rows=(1u<<k)-1;
            step("motion enemy",tag+" opening HP rows "+n(k),{s.cart().enemy_name()},nullptr);
        }
        for (unsigned k=1;k<stat_rows;++k) {
            setup();s.field.enemy_rows=15;s.field.enemy_stat_rows=((1u<<stat_rows)-1)&~((1u<<k)-1);
            step("motion enemy",tag+" restoring HP rows "+n(k),{s.cart().enemy_name()},nullptr);
        }
    }

    // 3. The spell lists and the recipient picker, row by row: the list
    // opens, each recipient picker opens and is restored over it (battle) or
    // beside it (field), then the list is restored. In battle the enemy
    // windows stay beside them and keep one place while the list is shown.
    for (unsigned group=0;group<6;++group) {
        const auto rows=static_cast<unsigned>(std::min<std::size_t>(spell_rows(v,group).size(),5));
        if (!rows) continue;
        const bool battle=group<3;
        // The picker's open and close entries, destination and dimensions.
        const std::array<unsigned,4> pick=battle ? std::array<unsigned,4>{0x3682,0x36cc,0x368b,0x368e} :
                                                   std::array<unsigned,4>{0x3665,0x36bb,0x366e,0x3671};
        const auto tag=std::string(battle ? "battle" : "field")+" magic group "+n(group)+(battle ? " enemy "+n(shortest) : "");
        if (battle) fight(shortest,8);
        else { s.clear();s.party(); }
        s.open(r::Window::magic);
        s.at(0xc26b)=0;
        ++tally.sequences;
        native.at(0x3478,group,rows);
        const auto enemy=[&] { return battle ? std::vector<std::string>{s.cart().enemy_name()} : std::vector<std::string>{}; };
        const auto names=[&] {
            auto out=enemy();
            for (unsigned i=0;i<rows;++i) out.push_back(s.cart().spell_name(group,i));
            return out;
        };
        const unsigned list_rows=native.rows(0x3481);
        std::optional<std::vector<Rect>> held;
        const auto list_step=[&](const std::string& key,const std::vector<std::string>& required) {
            const bool shown=s.w.show(r::Window::magic);
            const auto places=step("motion magic",key,required,battle && shown && held ? &*held : nullptr);
            if (shown && !held) held=places;
        };
        for (unsigned row=0;row<list_rows;++row) {
            native.rectangle(0x347e,0x3481,row);
            list_step(tag+" opening row "+n(row),row+1==list_rows ? names() : std::vector<std::string>{});
        }
        for (unsigned spell=0;spell<rows;++spell) {
            if (!recipient_spell(plain.spell_id(group,spell))) continue;
            s.at(0xc26b)=static_cast<std::uint8_t>(spell);
            native.at(pick[0]);
            s.at(0xc26b)=0;
            const auto* opened=s.w.motion(battle ? r::Window::battle_member : r::Window::member);
            check(opened!=nullptr,"the recipient picker opens its native rows");
            const unsigned picker_rows=opened->total;
            const auto picker=[&] {
                auto out=enemy();
                out.push_back(s.cart().spell_name(group,spell));
                for (unsigned i=0;i<4;++i) out.push_back(s.cart().member_name(i));
                return out;
            };
            for (unsigned row=0;row<picker_rows;++row) {
                native.rectangle(pick[2],pick[3],row);
                list_step(tag+" recipient "+n(spell)+" opening row "+n(row),row+1==picker_rows ? picker() : std::vector<std::string>{});
            }
            native.at(pick[1]);
            for (unsigned row=0;row<picker_rows;++row) {
                native.rectangle(pick[2],pick[3],row);
                list_step(tag+" recipient "+n(spell)+" restoring row "+n(row),enemy());
            }
        }
        native.at(0x34c9);
        for (unsigned row=0;row<list_rows;++row) {
            native.rectangle(0x347e,0x3481,row);
            list_step(tag+" restoring row "+n(row),{});
        }
    }
}

// The opening caption's lines as the script supplies them: its heading,
// then the location rows joined and wrapped to the caption's measure.
std::vector<std::string> caption_lines(const TranslationVariant& v) {
    const auto& caption=v.menus.at("OpeningCinema");
    std::vector<std::string> lines{caption.at(1)};
    std::string location;
    for (unsigned row=2;row+1<caption.size();++row) {
        if (caption[row].find_first_not_of('-')==std::string::npos) continue;
        location+=(location.empty() ? "" : " ")+caption[row];
    }
    for (auto& line:r::wrap(location,146)) lines.push_back(line);
    return lines;
}
// The launcher's status lines (launcher_language.cpp): every error, the
// download and its cancelling, a damaged pack, no pack, and each count of
// installed scripts a pack can give.
std::vector<std::string> launcher_statuses(Language language) {
    const auto english=std::make_shared<TranslationPack>();
    auto full=std::make_shared<TranslationPack>();
    for (auto& added:full->added) added.emplace();
    std::vector<std::string> out;
    for (const auto error:{TranslationError::network,TranslationError::source,TranslationError::storage,TranslationError::browser})
        out.push_back(translation_status(language,{},error,false,false));
    out.push_back(translation_status(language,{},TranslationError::none,true,false));
    out.push_back(translation_status(language,{},TranslationError::none,true,true));
    out.push_back(translation_status(language,{english,"damaged"},TranslationError::none,false,false));
    out.push_back(translation_status(language,{},TranslationError::none,false,false));
    out.push_back(translation_status(language,{english,{}},TranslationError::none,false,false));
    out.push_back(translation_status(language,{full,{}},TranslationError::none,false,false));
    return out;
}
// The surfaces outside play: the opening caption, the credits card and the
// launcher block in both languages with each action selected and each status.
void surfaces(Sweep& sweep,const TranslationVariant& v) {
    Image pixels(W*H,r::black);
    Recorder recorder;
    {
        Observe observe(recorder);
        r::render_opening_caption(pixels,v);
    }
    sweep.examine("caption","opening caption",recorder.calls,pixels,false,{},false,caption_lines(v));
    const auto language=language_choice(script_choice(v.script)).screens.value_or(Language::english);
    {
        Observe observe(recorder);
        render_credits_card(pixels,v.script,language);
    }
    sweep.examine("credits","credits card",recorder.calls,pixels);
    for (const auto screens:{Language::english,Language::portuguese}) {
        const auto statuses=launcher_statuses(screens);
        for (unsigned selected=0;selected<4;++selected) for (std::size_t status=0;status<statuses.size();++status) {
            {
                Observe observe(recorder);
                render_translation_screen(pixels,screens,v.script,selected,statuses[status]);
            }
            sweep.examine("launcher",std::string("launcher ")+(screens==Language::english ? "en" : "pt")+" action "+
                          std::to_string(selected)+" status "+std::to_string(status),recorder.calls,pixels,false,{},false,
                          {statuses[status]});
        }
    }
}

// `text` is drawn as `drawn` or as a whole part of it: the entry starts the
// drawn text or follows a space, and ends it or comes before a space (an
// entry with its own leading or trailing space carries that boundary).
// A label found only inside a longer word does not count.
bool in_place(const std::string& drawn,std::string_view text) {
    for (auto at=drawn.find(text);at!=std::string::npos;at=drawn.find(text,at+1)) {
        const auto end=at+text.size();
        const bool starts=at==0 || text.front()==' ' || drawn[at-1]==' ';
        const bool ends=end==drawn.size() || text.back()==' ' || drawn[end]==' ';
        if (starts && ends) return true;
    }
    return false;
}
// Every PlayText of the language was drawn, visible, somewhere in its place.
void coverage(const Sweep& sweep,const std::string& script,PlayLanguage language,std::ostream& log) {
    const auto& drawn=sweep.drawn.at(script);
    std::vector<std::string> missing;
    for (const auto& entry:r::play_text_entries()) {
        const auto text=r::play_text(entry.id,language);
        if (text.empty()) continue;
        const bool found=std::any_of(drawn.begin(),drawn.end(),[&](const std::string& s) { return in_place(s,text); });
        if (!found) missing.emplace_back(entry.key);
    }
    log<<"  host text in place: "<<(r::play_text_count-missing.size())<<" of "<<r::play_text_count<<" entries drawn\n";
    for (const auto& m:missing) log<<"    not reached: "<<m<<"\n";
    check(missing.empty(),script+": a PlayText entry was never drawn in its place");
}

// ---------------------------------------------------------------------------
// The Language screen and the Options values window (cartridge font).
struct ScreenTally { unsigned states=0,rows=0; std::vector<std::string> faults; };
// The cartridge-font label is drawn whole at its anchor in one of `colors`:
// every pixel of a separate rendering of it is in the frame (language_tests'
// assertion).
bool shows(const Image& pixels,const RomFont& font,int x,int y,std::string_view text,
           std::initializer_list<std::uint32_t> colors) {
    for (const auto color:colors) {
        Image expected(W*H,0);
        font.text(expected,x,y,text,color);
        bool drawn=false,same=true;
        for (std::size_t i=0;i<expected.size() && same;++i)
            if (expected[i]) { drawn=true;same=pixels[i]==expected[i]; }
        if (drawn && same) return true;
    }
    return false;
}
ScreenTally screens(const std::vector<std::uint8_t>& rom,const std::filesystem::path& frames) {
    ScreenTally tally;
    const RomFont font(rom);
    const auto save_frame=[&](const std::string& name,const Image& pixels) {
        if (frames.empty()) return;
        std::filesystem::create_directories(frames);
        write_ppm(frames/(name+".ppm"),pixels);
    };
    for (const auto language:{Language::english,Language::portuguese}) {
        for (const auto& choice:language_choices) {
            if (!choice.script) continue;
            LanguageScreen screen;
            screen.open(choice.preference,true,true,language,ScriptSet::all());
            Image pixels(W*H,0);
            screen.render(pixels,font,language);
            ++tally.states;
            // A row's label must end a blank tile before the saved-choice
            // mark at x=216 (LanguageScreen::render); the draft row carries
            // the mark. Every label and the mark are drawn whole in place.
            const auto top=screen.first_visible();
            for (unsigned i=0;i<LanguageScreen::visible_rows && top+i<screen.rows();++i) {
                const unsigned row=top+i;
                const int y=LanguageScreen::first_row_y+LanguageScreen::row_step*int(i);
                std::string_view label;
                if (row==screen.save_row()) label=ui_text(UiText::save,language);
                else if (row==screen.cancel_row()) label=ui_text(UiText::cancel,language);
                else label=language_label(screen.choice(row),language);
                if (!shows(pixels,font,32,y,label,{menu_style::white,menu_style::yellow,menu_style::grey})) {
                    tally.faults.push_back("language screen row "+std::to_string(row)+" label not drawn whole");
                    save_frame("screens-language-missing-row-"+std::to_string(row),pixels);
                }
                if (row<screen.save_row() && screen.choice(row)==screen.draft() &&
                    !shows(pixels,font,216,y,"-",{menu_style::yellow,menu_style::grey})) {
                    tally.faults.push_back("language screen row "+std::to_string(row)+" saved-choice mark not drawn");
                    save_frame("screens-language-missing-mark-"+std::to_string(row),pixels);
                }
                int right=-1;
                // Up to the mark's tile: a label reaching it leaves ink before it.
                for (int yy=y;yy<y+8;++yy) for (int x=24;x<216;++x) {
                    const auto p=pixels[yy*W+x];
                    if (p==menu_style::white || p==menu_style::yellow || p==menu_style::grey) right=std::max(right,x);
                }
                ++tally.rows;
                if (right>207) {
                    tally.faults.push_back("language screen row "+std::to_string(row)+" right "+std::to_string(right)+" allowed 207");
                    if (!frames.empty()) {
                        std::filesystem::create_directories(frames);
                        write_ppm(frames/("screens-language-row-"+std::to_string(row)+".ppm"),pixels);
                    }
                }
            }
        }
        for (const auto& choice:language_choices) {
            OptionsMenu menu;
            menu.open({25,400},false,true,WidescreenMode::off);
            menu.set_language(choice.preference,{true,true,true},ScriptSet::all());
            menu.update({},0);
            for (unsigned i=0;i<options_layout::language_row;++i) { menu.update({.down=true},1+2.0*i);menu.update({},2+2.0*i); }
            check(menu.selected()==options_layout::language_row,"Options reaches the Language row");
            Image pixels(W*H,0);
            menu.render(pixels,font,language);
            ++tally.states;
            // The row's label (white) and its grey value keep a blank tile apart.
            const int y=8*options_layout::line_row(options_layout::language_row-menu.first_visible());
            int label_right=-1,value_left=W;
            const int inside=8*(options_layout::list.column+1),outside=8*(options_layout::list.column+options_layout::list.width-1);
            for (int yy=y;yy<y+8;++yy) for (int x=inside;x<outside;++x) {
                const auto p=pixels[yy*W+x];
                if (p==menu_style::white) label_right=std::max(label_right,x);
                if (p==menu_style::grey) value_left=std::min(value_left,x);
            }
            ++tally.rows;
            if (value_left<W && value_left-label_right-1<8)
                tally.faults.push_back("options language row gap "+std::to_string(value_left-label_right-1)+" allowed 8");
            // Each value inside the values window, off its border tiles.
            const auto window=menu.values_window(language);
            check(window.has_value(),"Language values window");
            // The row's label and its inline value, drawn whole at their anchors.
            const auto inline_value=menu.inline_value(options_layout::language_row,language);
            if (!shows(pixels,font,16,y,ui_text(UiText::language,language),{menu_style::white}) ||
                !shows(pixels,font,8*(window->column-int(inline_value.size())),y,inline_value,{menu_style::grey})) {
                tally.faults.push_back("options language row label or inline value not drawn whole");
                save_frame("screens-options-inline-"+std::string(language_choice(choice.preference).file_token),pixels);
            }
            // Each visible popup row, drawn whole right-aligned in the window.
            const auto values=menu.choices(options_layout::language_row,language);
            const auto first=menu.first_choice(options_layout::language_row,language);
            const auto current=menu.current(options_layout::language_row);
            const auto shown=std::min<std::size_t>(values.size(),options_layout::values_visible);
            for (std::size_t line=0;line<shown;++line) {
                const auto& label=values[first+line];
                const bool ok=shows(pixels,font,8*(window->column+window->width-1-int(label.size())),8*(window->row+1+2*int(line)),label,
                                    first+line==current ? std::initializer_list<std::uint32_t>{menu_style::yellow} :
                                                          std::initializer_list<std::uint32_t>{menu_style::grey,menu_style::dim});
                if (!ok) {
                    tally.faults.push_back("options popup row "+std::to_string(first+line)+" not drawn whole");
                    save_frame("screens-options-popup-"+std::to_string(first+line),pixels);
                }
            }
            const int left=8*(window->column+1),right=8*(window->column+window->width-1)-1;
            const int top=8*window->row+8,bottom=8*(window->row+window->height-1)-1;
            for (int yy=top;yy<=bottom;++yy) for (int x=8*window->column;x<8*(window->column+window->width);++x) {
                const auto p=pixels[yy*W+x];
                if (p!=menu_style::yellow && p!=menu_style::grey && p!=menu_style::dim) continue;
                if (x<left || x>right) tally.faults.push_back("options values window ink at "+std::to_string(x)+","+std::to_string(yy));
            }
            tally.rows+=static_cast<unsigned>(shown);
        }
    }
    return tally;
}

// ---------------------------------------------------------------------------
// Fixture: invented words, a blank ROM image with just the tables the windows
// read, and pages built at the edge of the dialogue window.
TranslationName fixture_name(std::string text) {
    TranslationName name;
    name.name=text;
    name.parts={{0,std::move(text)}};
    return name;
}
TranslationVariant fixture_variant() {
    TranslationVariant v;
    // Not one of the English scripts, whose battle list keeps release
    // 1.6.1's page turn (retro_screen.cpp, battle_items_width).
    v.script=ScriptId::fr;
    for (unsigned i=0;i<65;++i) v.items.push_back(fixture_name(i ? "Widget "+std::to_string(i) : ""));
    // One long name, wider than the battle list's 92 pixels with its margins,
    // so the list grows and the page turn changes its width.
    v.items[64]=fixture_name("Widget Extraordinaire");
    for (const char* p:{"Ana","Bob","Cyd","Dee"}) v.players.push_back(fixture_name(p));
    for (unsigned i=0;i<75;++i) v.monsters.push_back(fixture_name("Gloop "+std::to_string(i)));
    const std::vector<std::string> menu{"HEAD","Poke","Prod","Peek","Pack","Park"};
    for (const char* k:{"BattleMenu","WorldMenu","ItemActionMenu","ToolShopMenu","HapsbyTravelMenu","ChoiceMenu"}) v.menus[k]=menu;
    for (const char* k:{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                        "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"})
        v.menus[k]={"","Zip","Zap","Zop","Zup","Zep"};
    v.menus["OpeningCinema"]={"","Long ago","on a small moon","----"};
    using T=TranslationToken;using O=TranslationOp;
    v.records.push_back({T{O::text,"Hello, "},T{O::player,""},T{O::text,". You found "},T{O::number,""},
                         T{O::text," coin"},T{O::plural,""},T{O::text,"."},T{O::wait,""}});
    v.records.push_back({T{O::text,"The "},T{O::monster,""},T{O::text," drops a "},T{O::item,""},
                         T{O::text,". A long sentence keeps going so that it wraps over more than one line of the window."},
                         T{O::more,""},T{O::text,"Second page."},T{O::line,""},T{O::text,"Its second line."},T{O::end,""}});
    v.records.push_back({});
    v.plural="s";
    v.pronouns[0]={"she"};v.pronouns[1]={"he"};
    return v;
}
std::vector<std::uint8_t> fixture_rom() {
    std::vector<std::uint8_t> rom(512*1024,0);
    const auto word=[&](unsigned a,unsigned value) { rom[a]=value&255;rom[a+1]=(value>>8)&255; };
    word(0x1a2c,0x7000);word(0x1da3,0x7010);word(0x1b88,0x7020);
    for (unsigned g=0;g<3;++g) for (unsigned i=0;i<5;++i) { rom[0x7000+5*g+i]=1+5*g+i;rom[0x7010+5*g+i]=4+5*g+i; }
    for (unsigned s=0;s<32;++s) rom[0x7020+s]=10+3*s;
    word(0x26d1,0x7100);
    for (unsigned id=1;id<64;++id) rom[0x7100+id]=id<16 ? 0xf0 : id<24 ? 0xf1 : id<32 ? 0xf2 : 0;
    for (unsigned id=0;id<64;++id) rom[0x183a+id]=id;
    word(0x38f9,0x7200);
    rom[0x7200]=2;
    for (unsigned row=0;row<3;++row) { rom[0x7201+3*row]=1+row;word(0x7202+3*row,1000*(row+1)); }
    rom[0x2b90]=30;
    // Invented native window operands for the motion states: destination,
    // byte width and row count of the battle spell list, the recipient
    // picker and the inventory (distinct widths, so each write has one owner).
    word(0x347e,0x7884);rom[0x3481]=24;rom[0x3482]=13;
    word(0x368b,0x7888);rom[0x368e]=22;rom[0x368f]=9;
    word(0x366e,0x78a8);rom[0x3671]=18;rom[0x3672]=9;
    word(0x3525,0x7846);rom[0x3528]=20;rom[0x3529]=21;
    const std::array<unsigned,4> operands{0x2b5d,0x2b68,0x2b74,0x2b80};
    for (unsigned m=0;m<4;++m) {
        word(operands[m],0x7400+0x100*m);
        for (unsigned level=0;level<31;++level) {
            const auto row=0x7400+0x100*m+8*level;
            rom[row+1]=5+level;rom[row+2]=3+level;word(row+4,100*level+level);
        }
    }
    return rom;
}

// The fixture's edge pages: the widest line each layout wraps to, in every
// row, under the continuation mark. `slack` widens them for the mutation run.
constexpr int fixture_slack=0;
struct EdgePage { bool battle; r::TextPage page; };
std::vector<EdgePage> edge_pages() {
    std::vector<EdgePage> pages;
    for (const bool battle:{false,true}) {
        const auto shape=r::dialogue_layout(battle);
        std::string line;
        while (r::text_width(line+"m")<=shape.width+fixture_slack) line+="m";
        for (unsigned rows=1;rows<=shape.lines;++rows)
            pages.push_back({battle,{std::vector<std::string>(rows,line),true,false}});
    }
    return pages;
}

// The checker finds what it is meant to find.
void self_test() {
    const auto rom=fixture_rom();
    Scene s;
    s.rom=rom;
    s.party();
    // A line wider than the field window, a page with a line too many, and
    // a field page whose third line runs under the continuation mark.
    std::string wide;
    while (r::text_width(wide)<=250) wide+="m";
    s.page={{wide},false,false};
    s.draw();
    auto result=check_frame(s.recorder.calls,true);
    check(std::any_of(result.faults.begin(),result.faults.end(),[](const Violation& v) { return v.fault==Fault::right; }),
          "self test: a line past the window's right edge");
    std::string under;
    while (r::text_width(under+"g")<=r::dialogue_layout(false).width) under+="g";
    s.page={{"a","b",under},true,false};
    s.draw();
    result=check_frame(s.recorder.calls,true);
    const bool mark_touch=std::any_of(result.faults.begin(),result.faults.end(),[](const Violation& v) { return v.fault==Fault::touch; });
    // Two right-aligned values pushed into a label.
    Image pixels(W*H,r::black);
    Recorder recorder;
    {
        Observe observe(recorder);
        r::box(pixels,4,4,80,22);
        r::text(pixels,10,10,"Label text");
        r::text(pixels,60,10,"123",r::white,r::Align::right);
    }
    result=check_frame(recorder.calls);
    check(std::any_of(result.faults.begin(),result.faults.end(),[](const Violation& v) { return v.fault==Fault::collision; }),
          "self test: two texts on one row closer than 3 pixels");
    {
        Observe observe(recorder);
        r::box(pixels,4,4,80,40);
        r::text(pixels,10,10,"Top");
        r::divider(pixels,9,16,60);
    }
    result=check_frame(recorder.calls);
    check(std::any_of(result.faults.begin(),result.faults.end(),[](const Violation& v) { return v.fault==Fault::divider; }),
          "self test: a text on a divider");
    const auto has=[&](Fault f) {
        return std::any_of(result.faults.begin(),result.faults.end(),[&](const Violation& v) { return v.fault==f; });
    };
    const auto count=[&](Fault f) {
        return std::count_if(result.faults.begin(),result.faults.end(),[&](const Violation& v) { return v.fault==f; });
    };
    // A caption whose second line fell below the picture, and a required
    // line never drawn: findings, not skips (review D, finding 2).
    std::fill(pixels.begin(),pixels.end(),r::black);
    {
        Observe observe(recorder);
        r::box(pixels,24,16,160,44);
        r::text(pixels,32,22,"Heading",r::gold);
        r::text(pixels,32,200,"Fallen line");
    }
    result=check_frame(recorder.calls,false,false,{"Heading","Fallen line","Never drawn"},&pixels);
    check(has(Fault::clipped) && count(Fault::missing)==2,"self test: a caption line below the picture and one never drawn");
    // A window repainted at the same corner, taller, without its label: the
    // label is covered and no longer visible.
    std::fill(pixels.begin(),pixels.end(),r::black);
    {
        Observe observe(recorder);
        r::box(pixels,100,4,94,22);
        r::text(pixels,107,11,"Gloop");
        r::box(pixels,100,4,94,31);
    }
    result=check_frame(recorder.calls,false,true,{"Gloop"},&pixels);
    check(has(Fault::covered) && has(Fault::missing),"self test: a same-corner repaint that erases a label");
    // A real repaint of the same window that draws its label again is not.
    std::fill(pixels.begin(),pixels.end(),r::black);
    {
        Observe observe(recorder);
        r::box(pixels,100,4,94,22);
        r::text(pixels,107,11,"Gloop");
        r::box(pixels,100,4,94,22);
        r::text(pixels,107,11,"Gloop");
    }
    result=check_frame(recorder.calls,false,true,{"Gloop"},&pixels);
    check(result.faults.empty(),"self test: a real repaint of a window and its label");
    // A window past the picture's right edge.
    std::fill(pixels.begin(),pixels.end(),r::black);
    {
        Observe observe(recorder);
        r::box(pixels,240,4,30,22);
    }
    result=check_frame(recorder.calls);
    check(has(Fault::panel),"self test: a window outside the picture");
    std::cout<<"self test: right edge, collision, divider, clipped and missing caption lines, a same-corner repaint "
               "and a window outside the picture caught; field third line under the mark "
             <<(mark_touch ? "touches it" : "clears it")<<"\n";
}

// ---------------------------------------------------------------------------
void report_tallies(const Sweep& sweep,std::ostream& log) {
    for (const auto& [script,categories]:sweep.tally) {
        log<<"script "<<script<<" ("<<sweep.rom<<")\n";
        for (const auto& [category,t]:categories)
            log<<"  "<<category<<": "<<t.states<<" states, "<<t.rows<<" texts measured\n";
    }
}
std::vector<const Finding*> list_findings(const Sweep& sweep,std::ostream& log) {
    std::vector<const Finding*> list;
    for (const auto& id:sweep.order) list.push_back(&sweep.findings.at(id));
    log<<list.size()<<" findings\n";
    for (const auto* f:list)
        log<<"FINDING "<<f->script<<" | "<<f->key<<" | measured "<<f->measured<<" allowed "<<f->allowed
           <<" | seen "<<f->seen<<" | "<<f->detail<<"\n";
    return list;
}
// The frame of each category that leaves the least room at a text's right
// edge, per script: evidence of the fits as well as of the overflows.
void write_tightest(const Sweep& sweep,const std::filesystem::path& folder,std::ostream& log) {
    log<<"tightest fit per category (pixels of room left; negative is a finding)\n";
    for (const auto& [script,categories]:sweep.tightest) for (const auto& [category,t]:categories) {
        log<<"  "<<script<<" "<<category<<": "<<t.margin<<" ("<<t.key<<")\n";
        if (folder.empty() || t.frame.empty()) continue;
        std::filesystem::create_directories(folder);
        write_ppm(folder/(script+"-"+sweep.rom+"-"+file_safe(category)+".ppm"),t.frame);
    }
}
void write_frames(const std::vector<const Finding*>& list,const std::filesystem::path& folder,const std::string& rom) {
    if (folder.empty()) return;
    std::filesystem::create_directories(folder);
    std::ofstream index(folder/("findings-"+rom+".tsv"),std::ios::binary);
    index<<"script\trom\tkey\tmeasured\tallowed\tseen\tdetail\tframe\talso\n";
    unsigned n=0;
    for (const auto* f:list) {
        const auto name=f->script+"-"+rom+"-"+std::to_string(++n)+"-"+file_safe(f->key).substr(0,80);
        write_ppm(folder/(name+".ppm"),f->frame);
        write_ppm(folder/(name+"-marked.ppm"),marked(f->frame,f->mark));
        index<<f->script<<"\t"<<rom<<"\t"<<f->key<<"\t"<<f->measured<<"\t"<<f->allowed<<"\t"<<f->seen<<"\t"<<f->detail<<"\t"<<name;
        for (const auto& a:f->also) index<<"\t"<<a;
        index<<"\n";
    }
}

int fixture() {
    self_test();
    const auto variant=fixture_variant();
    Sweep sweep;
    Scene s;
    s.rom=fixture_rom();
    const auto facts=rom_facts(s.rom);
    std::ostringstream log;
    for (unsigned language=0;language<play_language_count;++language) {
        sweep.script="fixture-"+std::to_string(language);
        s.language=static_cast<PlayLanguage>(language);
        log<<"script "<<sweep.script<<"\n";
        dialogue(sweep,s,variant,log);
        windows(sweep,s,variant,facts);
        MotionTally moving;
        motion(sweep,s,variant,moving);
        log<<"  motion: "<<moving.sequences<<" sequences, "<<moving.steps<<" steps\n";
        surfaces(sweep,variant);
        coverage(sweep,sweep.script,s.language,log);
    }
    // The edge pages of each layout must fit as they are.
    sweep.script="fixture-edges";
    s.variant=&variant;
    for (const auto& [battle,page]:edge_pages()) {
        s.clear();s.party();
        s.battle(battle);
        s.page=page;
        s.draw();
        sweep.examine("edges",std::string(battle ? "battle" : "field")+" edge page "+std::to_string(page.lines.size())+" lines",
                      s.recorder.calls,s.pixels,true);
    }
    report_tallies(sweep,log);
    const auto list=list_findings(sweep,log);
    std::cout<<log.str();
    check(list.empty(),"the fixture must fit: "+std::to_string(list.size())+" findings");
    return 0;
}

int real(const std::filesystem::path& zip,const std::filesystem::path& rom_path,const std::filesystem::path& frames) {
    if (!frames.empty()) std::filesystem::create_directories(frames);
    const auto pack=parse_translation(read_translation_archive(zip));
    const auto loaded=load_rom(rom_path);
    const std::string rom_name=loaded.version==RomVersion::us_rev_a ? "US" : "BR";
    Sweep sweep;
    sweep.rom=rom_name;
    Scene s;
    s.rom.assign(loaded.rom->begin(),loaded.rom->end());
    const auto facts=rom_facts(s.rom);
    std::ostringstream log;
    log<<"ROM "<<rom_name<<": level cap "<<facts.level_cap<<", widest shop price "<<facts.widest_price<<"\n";
    for (const auto id:all_scripts) {
        const auto* variant=pack.script(id);
        check(variant!=nullptr,"script missing from the archive");
        sweep.script=std::string(script_name(id));
        s.language=*language_choice(script_choice(id)).play;
        log<<"script "<<sweep.script<<"\n";
        sweep.collect=false;
        dialogue(sweep,s,*variant,log);
        sweep.collect=true;
        windows(sweep,s,*variant,facts);
        MotionTally moving;
        motion(sweep,s,*variant,moving);
        log<<"  motion: "<<moving.sequences<<" sequences, "<<moving.steps<<" steps\n";
        surfaces(sweep,*variant);
        coverage(sweep,sweep.script,s.language,log);
        std::cerr<<"swept "<<sweep.script<<"\n";
    }
    const auto screen=screens(s.rom,frames.empty() ? frames : frames/"overflow");
    log<<"screens: Language and Options, "<<screen.states<<" states, "<<screen.rows<<" rows measured, "
       <<screen.faults.size()<<" faults\n";
    for (const auto& f:screen.faults) log<<"  "<<f<<"\n";
    report_tallies(sweep,log);
    write_tightest(sweep,frames.empty() ? frames : frames/"tightest",log);
    const auto list=list_findings(sweep,log);
    write_frames(list,frames.empty() ? frames : frames/"overflow",rom_name);
    std::cout<<log.str();
    if (!frames.empty()) {
        std::ofstream file(frames/("sweep-"+rom_name+".log"),std::ios::binary);
        file<<log.str();
    }
    // Every finding is listed as awaiting the maintainer's decision, and
    // every listed finding is still found, with the same measure.
    unsigned unlisted=0;
    std::vector<bool> matched(overflows_awaiting_decision.size(),false);
    for (const auto* f:list) {
        bool listed=false;
        for (std::size_t i=0;i<overflows_awaiting_decision.size();++i) {
            const auto& k=overflows_awaiting_decision[i];
            if ((std::string(k.rom)=="*" || k.rom==rom_name) && k.script==f->script && k.key==f->key &&
                k.measured==f->measured && k.allowed==f->allowed) { listed=true;matched[i]=true; }
        }
        if (!listed) { ++unlisted;std::cout<<"UNLISTED "<<f->script<<" | "<<f->key<<" | "<<f->measured<<" | "<<f->allowed<<"\n"; }
    }
    unsigned stale=0;
    for (std::size_t i=0;i<overflows_awaiting_decision.size();++i) {
        const auto& k=overflows_awaiting_decision[i];
        if ((std::string(k.rom)=="*" || k.rom==rom_name) && !matched[i]) { ++stale;std::cout<<"STALE "<<k.script<<" | "<<k.key<<"\n"; }
    }
    check(screen.faults.empty(),"Language or Options label out of its place");
    check(!unlisted,std::to_string(unlisted)+" findings not in overflows_awaiting_decision");
    check(!stale,std::to_string(stale)+" listed findings no longer found");
    std::cout<<list.size()<<" findings, all listed as "<<awaiting<<"\n";
    return 0;
}
} // namespace

int main(int argc,char** argv) {
    try {
        if (argc==1) return fixture();
        if (argc!=3 && argc!=4) { std::cerr<<"usage: psmodern_fit_sweep_tests [zip rom [frames-folder]]\n";return 2; }
        // Absent local inputs skip, as the translation tests do.
        for (int i=1;i<3;++i) if (!*argv[i] || !std::filesystem::exists(argv[i])) return 77;
        return real(argv[1],argv[2],argc==4 ? std::filesystem::path(argv[3]) : std::filesystem::path{});
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
