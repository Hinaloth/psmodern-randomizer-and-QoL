// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/crt_filter.h"
#include "app/crt_preference.h"
#include "app/save_store.h"
#include "temporary_cleanup.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace psmodern::app;
namespace {
void require(bool ok,const char* message) { if (!ok) throw std::runtime_error(message); }
struct Sample { int x,y; std::array<int,3> rgb; };

void optics() {
    std::vector<std::uint32_t> source(9*7,0xff000000);
    for (int y=1;y<=5;++y) for (int x=2;x<=6;++x)
        source[y*9+x]=0xff000000u | ((x%3)*85<<16) | (((x+y)%3)*85<<8) | ((x+y)%2 ? 255 : 85);
    source[3*9+4]=0xffffffff;
    CrtFilter filter;
    // Independently evaluated with the approved linear-light motion reference.
    // The black corners receive light from the glass; the bright centre shows
    // the three grille phases. Exercise both fractional and whole scaling.
    auto check=[&](int w,int h,std::initializer_list<Sample> samples) {
        const int stride=w+3;
        std::vector<std::uint32_t> out(stride*h,0xdeadbeef);
        filter.render(source,9,7,w,h,out.data(),stride);
        for (const auto& sample:samples) for (int c=0;c<3;++c) {
            const int actual=(out[sample.y*stride+sample.x]>>(16-8*c))&255;
            if (std::abs(actual-sample.rgb[c])>4)
                throw std::runtime_error("CRT optical reference mismatch at "+std::to_string(sample.x)+","+
                    std::to_string(sample.y)+": expected "+std::to_string(sample.rgb[c])+" got "+std::to_string(actual));
        }
        for (int y=0;y<h;++y) for (int x=w;x<stride;++x)
            require(out[y*stride+x]==0xdeadbeef,"CRT wrote outside the SDL pitch.");
    };
    check(31,23,{{0,0,{6,4,9}},{4,4,{45,11,60}},{7,7,{132,92,91}},{11,10,{81,89,183}},
                 {14,11,{211,208,253}},{15,11,{254,224,219}},{16,11,{215,254,216}},
                 {17,11,{199,200,241}},{25,18,{12,94,113}},{30,22,{4,5,9}}});
    check(36,28,{{4,4,{22,9,29}},{7,7,{80,24,111}},{17,14,{215,213,253}},
                 {18,14,{254,219,212}},{19,14,{205,252,204}},{30,23,{10,31,49}}});
    std::fill(source.begin(),source.end(),0xff000000);
    std::vector<std::uint32_t> black(31*23);
    filter.render(source,9,7,31,23,black.data(),31);
    require(std::all_of(black.begin(),black.end(),[](auto p){return p==0xff000000;}),"Black was raised or a previous frame leaked.");
}
void physical_grille() {
    constexpr int sw=12,sh=9,w=131,h=97,pw=4*sw,ph=5*sh;
    std::vector<std::uint32_t> src(sw*sh);
    for (int y=0;y<sh;++y) for (int x=0;x<sw;++x)
        src[y*sw+x]=0xff000000u|((x%3)*85<<16)|(((x+y)%3)*85<<8)|(y%3)*85;
    CrtFilter filter;
    std::vector<std::uint32_t> direct(w*h),atlas(pw*(ph+2)*3);
    filter.render(src,sw,sh,w,h,direct.data(),w);
    filter.render_grille(src,sw,sh,w,h,pw,ph,atlas.data(),pw);
    double error=0;
    for (int p=0;p<3;++p) {
        const auto* base=atlas.data()+p*(ph+2)*pw;
        require(std::equal(base,base+pw,base+pw) && std::equal(base+ph*pw,base+(ph+1)*pw,base+(ph+1)*pw),
                "Adjacent phosphor planes can bleed into a guard row.");
    }
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
        const double u=(x+.5)*pw/w-.5,v=(y+.5)*ph/h-.5;
        const int ix=int(std::floor(u)),iy=int(std::floor(v));
        const auto* plane=atlas.data()+(x%3)*(ph+2)*pw+pw;
        for (int shift:{0,8,16}) {
            double value=0;
            for (int dy=0;dy<2;++dy) for (int dx=0;dx<2;++dx) {
                const double a=dx ? u-ix : 1-(u-ix),b=dy ? v-iy : 1-(v-iy);
                const auto sample=plane[(iy+dy)*pw+std::clamp(ix+dx,0,pw-1)];
                value+=a*b*((sample>>shift)&255);
            }
            error+=std::abs(value-double((direct[y*w+x]>>shift)&255));
        }
    }
    require(error/(3*w*h)<2,"GPU interpolation lost the physical grille phase or beam shape.");
    std::vector<std::uint32_t> checks(24*24);
    for (int y=0;y<24;++y) for (int x=0;x<24;++x)
        checks[y*24+x]=(x+y)%2 ? 0xffffffff : 0xff000000;
    std::array<std::uint32_t,36> small{};
    filter.render(checks,24,24,6,6,small.data(),6);
    for (auto pixel:small) {
        const auto level=pixel&255;
        require(level>175 && level<195 && (pixel&0xffffff)==level*0x010101,
                "Subpixel checkerboard should resolve to neutral grey.");
    }
}
void storage() {
    const auto folder=std::filesystem::temp_directory_path()/("psmodern-crt-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(std::filesystem::create_directory(folder),"Expected a fresh CRT test folder.");
    struct Cleanup { std::filesystem::path path; ~Cleanup(){psmodern::test::remove_temporary_folder(path);} } cleanup{folder};
    require(!load_crt_preference(folder) && std::filesystem::is_empty(folder),"Missing CRT preference should default off without writing.");
    save_crt_preference(folder,true);require(load_crt_preference(folder),"CRT selection did not survive reload.");
    const auto path=folder/"crt.txt";
    atomic_text(path,"psmodern-crt 1\r\non\r\n");require(load_crt_preference(folder),"CRLF preference failed.");
    for (const std::string& bad:std::array<std::string,3>{"psmodern-crt 2\non\n","psmodern-crt 1\non\njunk",std::string(80,'x')}) {
        atomic_text(path,bad);require(!load_crt_preference(folder),"Bad CRT preference did not fall back to off.");
        require(read_text_file(path,128,"test")==bad,"Corrupt preference was overwritten during load.");
    }
    save_crt_preference(folder,false);require(!load_crt_preference(folder),"Turning CRT off did not persist.");
}
}
int main() try { optics();physical_grille();storage();return 0; }
catch (const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
