// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/crt_filter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <functional>
#include <system_error>
#include <mutex>
#include <new>
#include <stdexcept>
#include <thread>
#include <vector>

namespace psmodern::app {
namespace {

// Every pass works on independent rows. Keep the workers hot across frames;
// the calling thread renders its own slice and waits before the texture unlocks.
class RowWorkers {
public:
    RowWorkers() {
        const auto count=std::clamp(std::thread::hardware_concurrency(),1u,8u);
        threads_.reserve(count-1);
        for (unsigned i=1;i<count;++i) {
            try { threads_.emplace_back([this,i]{worker(i);}); }
            catch (const std::system_error&) { break; }
            catch (const std::bad_alloc&) { break; }
        }
    }
    ~RowWorkers() {
        { std::lock_guard lock(mutex_); stopping_=true; }
        start_.notify_all();
        for (auto& thread:threads_) thread.join();
    }
    template<class F> void run(int rows,F fn) {
        if (threads_.empty()) {
            fn(0,rows);
            return;
        }
        {
            std::lock_guard lock(mutex_);
            rows_=rows;
            task_=std::move(fn);
            owed_=threads_.size();
            ++generation_;
        }
        start_.notify_all();
        slice(0);
        std::unique_lock lock(mutex_);
        done_.wait(lock,[this]{return !owed_;});
        task_={};
    }
private:
    void slice(unsigned i) {
        const int count=int(threads_.size())+1;
        task_(rows_*int(i)/count,rows_*int(i+1)/count);
    }
    void worker(unsigned index) {
        unsigned seen=0;
        std::unique_lock lock(mutex_);
        for (;;) {
            start_.wait(lock,[&]{return stopping_ || generation_!=seen;});
            if (stopping_) return;
            seen=generation_;
            lock.unlock();
            slice(index);
            lock.lock();
            if (!--owed_) done_.notify_one();
        }
    }
    std::mutex mutex_;
    std::condition_variable start_,done_;
    std::function<void(int,int)> task_;
    std::vector<std::thread> threads_;
    int rows_=0;
    std::size_t owed_=0;
    unsigned generation_=0;
    bool stopping_=false;
};

constexpr int one=16384, gain_unit=4096, phases=256;
struct alignas(16) Light { float v[4]{}; };
void accumulate(Light& dst,const Light& source,float weight) {
    for (unsigned c=0;c<4;++c) dst.v[c]+=source.v[c]*weight;
}
struct Beam {
    std::uint16_t light[3];
    std::uint8_t width[3];
};
struct LinearTap { int a,b;unsigned fraction; };
LinearTap interpolation(double position,int size) {
    const int base=int(std::floor(position));
    return {std::clamp(base,0,size-1),std::clamp(base+1,0,size-1),
            unsigned(std::lround((position-base)*256))};
}
struct Column {
    std::array<int,6> source;
    std::array<std::array<float,3>,6> weight;
    LinearTap glow;
};
struct Scanline { std::array<int,3> source; int phase; LinearTap glow; };
using WidthTable=std::array<std::uint16_t,256>;
using BeamGain=std::array<WidthTable,3>;
using GlowPixel=std::array<std::uint16_t,3>;

// Integrated beam energy spreads through the glass. These low-frequency terms
// can be sampled at twice the cartridge resolution; the grille and the sharp
// part of the beam are evaluated separately at every physical output pixel.
struct Blur {
    int radius;
    std::array<std::array<float,13>,2> horizontal{},vertical{};
    Blur(int extent,double hx,double vy):radius(extent) {
        auto fill=[&](auto& kernel,double sigma) {
            for (int phase=0;phase<2;++phase) {
                const double centre=phase*.5-.25;
                double total=0;
                for (int k=-radius;k<=radius;++k) {
                    const double d=(k-centre)/sigma;
                    total+=kernel[phase][k+radius]=float(std::exp(-.5*d*d));
                }
                for (auto& weight:kernel[phase]) weight/=float(total);
            }
        };
        fill(horizontal,hx);fill(vertical,vy);
    }
};
constexpr int halo_pad=6;

struct Tables {
    std::array<float,256> linear{};
    std::array<std::uint8_t,one+1> beam_width{};
    std::array<std::uint8_t,4*one> display{};
    Tables() {
        for (unsigned i=0;i<linear.size();++i) linear[i]=float(one*std::pow(i/255.,2.25));
        for (int i=0;i<=one;++i) beam_width[i]=std::uint8_t(std::lround(255*std::sqrt(double(i)/one)));
        for (unsigned i=0;i<display.size();++i) {
            double light=double(i)/one;
            if (light>.82) light=.82+.18*(1-std::exp(-(light-.82)/.18));
            display[i]=std::uint8_t(std::lround(255*std::pow(light,1/2.25)));
        }
    }
};
const Tables& tables() { static const Tables t; return t; }

} // namespace

struct CrtFilter::Impl {
    RowWorkers workers;
    int sw=0,sh=0,w=0,h=0,physical_w=0,physical_h=0;
    std::vector<Column> columns;
    std::vector<Scanline> lines;
    std::array<BeamGain,phases+1> gain;
    std::array<std::array<int,3>,3> grille{};
    std::vector<Light> source,near_x,far_x;
    std::vector<Beam> beams;
    std::vector<GlowPixel> glow;
    const Blur near_blur{3,std::hypot(.47,.62),std::hypot(.29,.62)};
    const Blur far_blur{6,std::hypot(.47,1.65),std::hypot(.29,1.65)};

    void configure(int source_width,int source_height,int width,int height,int output_width,int output_height) {
        if (sw==source_width && sh==source_height && w==width && h==height && physical_w==output_width && physical_h==output_height) return;
        sw=0; // An allocation failure invalidates the preceding geometry too.
        const double sx=double(width)/source_width,sy=double(height)/source_height;
        columns.resize(width);lines.resize(height);
        source.resize(std::size_t(source_width+2*halo_pad)*source_height);
        near_x.resize(std::size_t(2*source_width)*source_height);far_x.resize(near_x.size());
        beams.resize(std::size_t(width)*source_height);
        glow.resize(std::size_t(width)*2*source_height);
        for (int x=0;x<width;++x) {
            auto& col=columns[x];
            const double pos=(x+.5)/sx-.5;
            col.glow=interpolation(2*(pos+.5)-.5,2*source_width);
            // Use the same six neighbours for all guns. The very small offsets
            // describe their convergence, rather than moving the whole image.
            const int base=int(std::floor(pos));
            double sums[3]{};
            for (int k=0;k<6;++k) {
                const int sample=base+k-2;
                col.source[k]=std::clamp(sample,0,source_width-1);
                for (int c=0;c<3;++c) {
                    const double d=(pos+.028*(1-c)-sample)/.47;
                    sums[c]+=col.weight[k][c]=float(std::exp(-.5*d*d));
                }
            }
            for (auto& weight:col.weight) for (int c=0;c<3;++c) weight[c]/=float(sums[c]);
        }
        for (int y=0;y<height;++y) {
            auto& line=lines[y];
            const double pos=(y+.5)/sy-.5;
            const int nearest=int(std::floor(pos+.5));
            for (int k=0;k<3;++k) line.source[k]=std::clamp(nearest+k-1,0,source_height-1);
            line.phase=std::clamp(int(std::lround((pos-nearest+.5)*phases)),0,phases);
            line.glow=interpolation(2*(pos+.5)-.5,2*source_height);
        }
        const double half=.25*source_height/output_height;
        for (int p=0;p<=phases;++p) for (int k=0;k<3;++k) for (int i=0;i<256;++i) {
            const double dy=double(p)/phases-.5-(k-1);
            const double sigma=.191+.156*i/255.;
            const double a=(dy-half)/sigma,b=(dy+half)/sigma;
            gain[p][k][i]=std::uint16_t(std::lround(gain_unit*(std::exp(-.5*a*a)+std::exp(-.5*b*b))/(2*2.50662827*sigma)));
        }
        constexpr double mask[3][3]={{1.48,.78,.74},{.75,1.46,.79},{.77,.76,1.47}};
        const double strength=std::clamp(double(output_width)/source_width-1.,0.,1.);
        for (int p=0;p<3;++p) for (int c=0;c<3;++c)
            grille[p][c]=int(std::lround(gain_unit*.926*(1+strength*(mask[p][c]-1))));
        sw=source_width;sh=source_height;
        w=width;h=height;
        physical_w=output_width;physical_h=output_height;
    }

    void horizontal(int y,const std::uint32_t* pixels) {
        const auto& t=tables();
        Light* row=source.data()+y*(sw+2*halo_pad)+halo_pad;
        for (int x=0;x<sw;++x) {
            auto p=pixels[x];
            row[x]={{t.linear[(p>>16)&255],t.linear[(p>>8)&255],t.linear[p&255],0}};
        }
        std::fill_n(row-halo_pad,halo_pad,row[0]);std::fill_n(row+sw,halo_pad,row[sw-1]);
        for (int x=0;x<w;++x) {
            const auto& col=columns[x];
            float signal[3]{};
            for (int k=0;k<6;++k) for (int c=0;c<3;++c)
                signal[c]+=row[col.source[k]].v[c]*col.weight[k][c];
            const float luma=.213f*signal[0]+.715f*signal[1]+.072f*signal[2];
            auto& beam=beams[y*w+x];
            for (int c=0;c<3;++c) {
                beam.light[c]=std::uint16_t(signal[c]+.5f);
                beam.width[c]=t.beam_width[std::clamp(int(.62f*signal[c]+.38f*luma+.5f),0,one)];
            }
        }
        auto filter=[&](const Blur& kernel,std::vector<Light>& target) {
            auto* out=target.data()+y*2*sw;
            for (int x=0;x<2*sw;++x) {
                Light sum;
                const auto* start=row+x/2-kernel.radius;
                const auto& weights=kernel.horizontal[x%2];
                for (int k=0;k<=2*kernel.radius;++k) accumulate(sum,start[k],weights[k]);
                out[x]=sum;
            }
        };
        filter(near_blur,near_x);filter(far_blur,far_x);
    }

    void spread(int y,Light* row) {
        const int size=2*sw;
        std::fill_n(row,size,Light{});
        auto add=[&](const Blur& kernel,const std::vector<Light>& input,float portion) {
            for (int k=-kernel.radius;k<=kernel.radius;++k) {
                const auto* in=input.data()+std::clamp(y/2+k,0,sh-1)*size;
                const float weight=portion*kernel.vertical[y%2][k+kernel.radius];
                for (int x=0;x<size;++x) accumulate(row[x],in[x],weight);
            }
        };
        add(near_blur,near_x,.054f);add(far_blur,far_x,.020f);
        for (int x=0;x<w;++x) {
            const auto& p=columns[x].glow;
            const float frac=p.fraction/256.f;
            auto& result=glow[y*w+x];
            for (int c=0;c<3;++c)
                result[c]=std::uint16_t(row[p.a].v[c]+(row[p.b].v[c]-row[p.a].v[c])*frac+.5f);
        }
    }

    // On small Android safe areas a display pixel can cover several game
    // pixels. Integrate its entire footprint so a moving thin line never
    // disappears between samples. The phosphor grille is unresolved here.
    void small_scan(int y,std::uint32_t* out) const {
        const double y0=double(y)*sh/h,y1=double(y+1)*sh/h;
        const auto& vertical=lines[y].glow;
        const auto* top=glow.data()+vertical.a*w;
        const auto* bottom=glow.data()+vertical.b*w;
        const auto& encode=tables().display;
        for (int x=0;x<w;++x) {
            const double x0=double(x)*sw/w,x1=double(x+1)*sw/w;
            Light energy;
            for (int iy=int(y0);iy<int(std::ceil(y1));++iy) {
                const double covered_y=std::min(y1,double(iy+1))-std::max(y0,double(iy));
                const auto* row=source.data()+iy*(sw+2*halo_pad)+halo_pad;
                for (int ix=int(x0);ix<int(std::ceil(x1));++ix) {
                    const double covered_x=std::min(x1,double(ix+1))-std::max(x0,double(ix));
                    accumulate(energy,row[ix],float(covered_x*covered_y));
                }
            }
            const double factor=.926/((x1-x0)*(y1-y0));
            std::uint32_t pixel=0xff;
            for (int c=0;c<3;++c) {
                const int spill=(top[x][c]*(256-vertical.fraction)+bottom[x][c]*vertical.fraction+128)/256;
                pixel=(pixel<<8)|encode[int(energy.v[c]*factor+.5)+spill];
            }
            out[x]=pixel;
        }
    }

    template<bool planes>
    void scan(int y,std::uint32_t* out,std::size_t plane_stride) const {
        const auto& line=lines[y];
        const auto& coeff=gain[line.phase];
        const auto* first=beams.data()+line.source[0]*w;
        const auto* mid=beams.data()+line.source[1]*w;
        const auto* last=beams.data()+line.source[2]*w;
        const auto* top=glow.data()+line.glow.a*w;
        const auto* bottom=glow.data()+line.glow.b*w;
        const auto& encode=tables().display;
        for (int x=0,phase=0;x<w;++x) {
            int raster[3],spill[3];
            for (int c=0;c<3;++c) {
                raster[c]=(first[x].light[c]*coeff[0][first[x].width[c]]+
                           mid[x].light[c]*coeff[1][mid[x].width[c]]+
                           last[x].light[c]*coeff[2][last[x].width[c]]+gain_unit/2)/gain_unit;
                spill[c]=(top[x][c]*(256-line.glow.fraction)+bottom[x][c]*line.glow.fraction+128)/256;
            }
            auto pixel=[&](int mask) {
                std::uint32_t result=0xff;
                for (int c=0;c<3;++c)
                    result=(result<<8)|encode[(raster[c]*grille[mask][c]+gain_unit/2)/gain_unit+spill[c]];
                return result;
            };
            if constexpr (planes) {
                for (int p=0;p<3;++p) out[p*plane_stride+x]=pixel(p);
            } else {
                out[x]=pixel(phase);
                if (++phase==3) phase=0;
            }
        }
    }

    template<bool planes>
    void render(std::span<const std::uint32_t> canvas,int source_width,int source_height,
                int width,int height,int output_width,int output_height,std::uint32_t* out,int stride) {
        if (source_width<=0 || source_width>344 || source_height<=0 || source_height>192 ||
            width<=0 || height<=0 || width>32768 || height>32768 || output_width<=0 || output_height<=0 ||
            stride<width || !out || canvas.size()!=std::size_t(source_width)*source_height)
            throw std::invalid_argument("Invalid CRT canvas or output dimensions.");
        configure(source_width,source_height,width,height,output_width,output_height);
        workers.run(sh,[&](int begin,int end) {
            for (int y=begin;y<end;++y) horizontal(y,canvas.data()+y*sw);
        });
        workers.run(2*sh,[&](int begin,int end) {
            std::array<Light,2*344> row;
            for (int y=begin;y<end;++y) spread(y,row.data());
        });
        const std::size_t plane_stride=std::size_t(h+2)*stride;
        workers.run(h,[&](int begin,int end) {
            for (int y=begin;y<end;++y) {
                auto* row=out+std::size_t(y+int(planes))*stride;
                if (!planes && (output_width<sw || output_height<sh)) small_scan(y,row);
                else scan<planes>(y,row,plane_stride);
            }
        });
        if constexpr (planes) for (int p=0;p<3;++p) {
            auto* plane=out+p*plane_stride;
            std::copy_n(plane+stride,w,plane);
            std::copy_n(plane+std::size_t(h)*stride,w,plane+std::size_t(h+1)*stride);
        }
    }
};

CrtFilter::CrtFilter():impl_(std::make_unique<Impl>()) {}
CrtFilter::~CrtFilter()=default;
void CrtFilter::render(std::span<const std::uint32_t> canvas,int source_width,int source_height,
                       int width,int height,std::uint32_t* out,int stride) {
    impl_->render<false>(canvas,source_width,source_height,width,height,width,height,out,stride);
}
void CrtFilter::render_grille(std::span<const std::uint32_t> canvas,int source_width,int source_height,
                              int output_width,int output_height,int plane_width,int plane_height,
                              std::uint32_t* out,int stride) {
    impl_->render<true>(canvas,source_width,source_height,plane_width,plane_height,output_width,output_height,out,stride);
}
}
