// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "machine/machine.h"
#include "app/wide_picture.h"
#include <optional>
#include <span>
#include <string_view>

namespace psmodern::app {
// Packed SDL_PIXELFORMAT_ARGB8888, independent of the host byte order.
constexpr std::uint32_t rgb(std::uint8_t cram) {
    return 0xff000000u | ((cram & 3u)*85u << 16) |
           (((cram >> 2)&3u)*85u << 8) | ((cram >> 4)&3u)*85u;
}
// The original picture (Vdp::Picture) and the canvas the host shows it on
// (milestone 10): 344 x 192 with the wide canvas, the original 256 x 192
// otherwise. The 256-column centre sits at canvas_centre_x of the canvas.
inline constexpr int picture_width=256, picture_height=192;
constexpr int canvas_width(bool wide) { return wide ? wide_width : picture_width; }
constexpr int canvas_centre_x(bool wide) { return wide ? wide_centre_x : 0; }
// Desktop widescreen columns at the largest whole-number scale that fits
// at least wide_min_columns.
int wide_columns(int width,int height);
struct Viewport { int x,y,width,height,scale; bool operator==(const Viewport&) const = default; };
// A canvas_width x 192 canvas in a width x height output (both in output
// pixels): nearest-neighbour integer scale, at least 1, centred with black
// bars.
Viewport viewport(int width,int height,int canvas_width);
// The 256 x 192 centre in packed colours, before any overlay: the wide
// picture's x 44-299 when one is given (its x 0-7 drawn from the map), the
// VDP picture otherwise.
void centre_pixels(std::span<std::uint32_t> centre,const Vdp::Picture& picture,const WidePicture* wide);
// The side bands (x 0-43 and 300-343) of a 344 x 192 canvas: the wide
// picture's when one is given, black (a pillarbox) otherwise. The centre
// columns are left alone.
void band_pixels(std::span<std::uint32_t> canvas,const WidePicture* wide);
// Window geometry in window units (SDL's window coordinates; equal to output
// pixels unless the display scales, HiDPI).
struct WindowRect { int x=0,y=0,width=0,height=0; bool operator==(const WindowRect&) const = default; };
// Largest columns x 192 fit in output pixels, with the spare pixel at right
// or bottom. Android uses the entire wide canvas.
WindowRect fill_viewport(WindowRect area,int columns=wide_width);
struct WindowBorders { int top=0,left=0,bottom=0,right=0; };
struct CanvasWindow { WindowRect rect; int scale=1; bool operator==(const CanvasWindow&) const = default; };
// The normal window that shows a canvas_width x 192 canvas at `scale`,
// measured in output pixels and converted to window units by the window's
// output/window ratio (rounded up, so the output is never a pixel short of
// the scale). The scale is lowered until the window and its borders fit the
// usable display bounds (1 at least, whether or not it fits); without bounds
// it is kept. The new window keeps the old one's centre, moved inside the
// usable bounds when it would cross them.
CanvasWindow canvas_window(const WindowRect& window,int output_width,int output_height,int canvas_width,int scale,
                           const std::optional<WindowRect>& usable,const WindowBorders& borders={});
struct Buttons {
    Pad pad{};
    bool pause=false, reset=false;
};
using Keys=std::array<bool,8>; // Up, Down, Left, Right, Z, X, Enter, Backspace.
Buttons keyboard(const Keys& keys);
constexpr int stick_dead_zone=8000; // SDL's signed 16-bit axis range; about 24.4%.
Buttons controller(Buttons digital,int x,int y);
FrameInput combine(const Buttons& keyboard,const Buttons& controller);

class EnterKey {
public:
    bool event(bool down,bool alt,bool repeat) {
        if (!down) {consumed_=false;return false;}
        if (!repeat && alt) {consumed_=true;return true;}
        return false;
    }
    bool pause(bool down) const {return down && !consumed_;}
private:
    bool consumed_=false;
};

class Resampler {
public:
    explicit Resampler(int device_hz);
    // Input periods are integrated, including fractional endpoints. State
    // persists across frames; rate changes begin at the next output period.
    std::vector<std::int16_t> process(std::span<const std::int16_t> input,double adjustment=1,unsigned speed=1,
                                      unsigned sample_cycles=Psg::sample_cycles);
    static double bounded_adjustment(double adjustment);
private:
    double nominal_, width_, remaining_, sum_=0;
    bool started_=false;
};
double rate_adjustment(double queued_seconds);
inline constexpr double frame_seconds=59736.0/3579545.0;
// Leave enough queued for a blocking Windows fullscreen transition. Above
// the high water mark the producer waits for the device to take a slice.
inline constexpr double audio_target_seconds=0.150;
inline constexpr double audio_high_water_seconds=audio_target_seconds+2*frame_seconds;
struct AudioQueuePolicy {
    static unsigned wait_ms(double queued) {
        return queued>audio_high_water_seconds ? 8 : 0;
    }
    static bool underrun(double queued) { return queued==0; }
};

// A release must be observed in the focused context before a source arms.
class SpeedShortcut {
public:
    bool update(bool focused,bool keyboard,bool shoulder,bool allowed);
    bool keyboard_event(bool down,bool focused,bool allowed);
    bool shoulder_event(bool down,bool focused,bool allowed);
    void controller_changed() { shoulder_armed_=false; shoulder_previous_=false; }
    void focus_lost() { keyboard_armed_=shoulder_armed_=keyboard_previous_=shoulder_previous_=false; }
private:
    bool keyboard_armed_=false,shoulder_armed_=false;
    bool keyboard_previous_=false,shoulder_previous_=false;
};

class SpeedIndicator {
public:
    void press(unsigned speed,double now);
    void hide() { label_={}; }
    std::string_view label(double now) const;
private:
    std::string_view label_;
    double expires_=0;
};

// Issue 7 (maintainer decision 2026-11-26): at 2x and 4x the clock keeps step
// with the screen. A deadline within this fraction of a frame of the pass time
// does not change the count, and the clock moves by up to this relative slew
// to keep the pass away from deadlines. 0.2% because audio follows the game
// frames: rate_adjustment settles the mean queue at audio_target_seconds-
// frame_seconds/2 + 10 s * rate error, 161.7 ms at +0.2%. Audio::submit
// measures before each frame of a picture, so at 4x the last measurement is
// 6.3 ms above the mean, and half a 512-sample device buffer adds 5.3 ms: a
// peak of 173.3 ms, 10 ms below the 183.4 ms high water where it starts to
// wait (at +0.3% the peak would be 0.1 ms below it). Lock range 59.80-60.04 Hz.
inline constexpr double fast_forward_margin=0.25, fast_forward_slew=0.002;
// All time is supplied by the caller, so tests need no wall clock or SDL.
class FrameClock {
public:
    explicit FrameClock(double now):deadline_(now) {}
    unsigned due(double now);
    // Resume with one frame due and no wall time accumulated during suspension.
    void rebase(double now) { deadline_=now; last_=previous_=0; }
    void speed(unsigned value,double now);
    unsigned speed() const { return speed_; }
    double deadline() const { return deadline_; }
    double discarded_seconds() const { return discarded_; }
private:
    double deadline_, discarded_=0;
    unsigned speed_=1, last_=0, previous_=0; // counts of the last two calls
};
}
