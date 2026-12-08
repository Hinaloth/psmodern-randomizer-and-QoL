// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include "app/bindings.h"
#include "app/crt_filter.h"
#include "app/host.h"
#include "app/options_menu.h"
#ifndef __ANDROID__
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace psmodern::app {
void sdl_check(bool success,const char* operation);
void message(const std::string& text,SDL_Window* window=nullptr);
class Controller {
public:
    ~Controller();
    void refresh();
    bool owns(SDL_JoystickID instance) const;
    // The active bindings travel with the controller, which every sampler
    // already receives. Defaults until set.
    void set_bindings(const Bindings& bindings) { bindings_=bindings; }
    const Bindings& bindings() const { return bindings_; }
    // The window's Alt+Enter state travels the same way, so that
    // sample_menu_input sees a Return that Alt+Enter consumed. The owner feeds
    // it the Return events and passes it to the other samplers.
    EnterKey& enter() { return enter_; }
    const EnterKey& enter() const { return enter_; }
    // Held pad inputs (the triggers as latched below), the left stick and
    // whether a controller is open; nothing held when none is attached. The
    // keyboard part of the snapshot is left alone.
    void snapshot(InputSnapshot& into) const;
    bool held(PadInput input) const;
    // One pad input's change carried by this event, from the owned controller
    // only: a button down or up, or a trigger press or release. Each trigger
    // has one latch, shared with held(): pressed above trigger_threshold,
    // released only below trigger_release_threshold, so a trigger reports one
    // press however it trembles. Call once per event. Opening a controller
    // seeds the latch from its current axes, so a trigger already held when
    // it opens (start-up, hot-plug, the game after the start screen) is held
    // but reports no press until it is released and pressed again.
    struct PadChange { PadInput input; bool down; };
    std::optional<PadChange> translate(const SDL_Event& event);
    bool connected() const;
private:
    SDL_GameController* controller_=nullptr;
    Bindings bindings_=Bindings::defaults();
    EnterKey enter_;
    std::array<bool,2> trigger_down_{};
};
// The key's non-repeat press (true) or release (false) in this window, if
// this event is one.
std::optional<bool> key_change(const SDL_Event& event,SDL_Window* window,Key key);
// Raw snapshot for the Controls screen's fixed navigation and capture: every
// scancode while the window has keyboard focus, Return cleared while an Alt
// key is held or Enter is consumed by Alt+Enter, then the controller.
InputSnapshot sample_controls_input(SDL_Window* window,const Controller& controller,const EnterKey& enter);
// Console input through the controller's bindings (frame_input). Return,
// whatever action it is bound to, counts as held only while no Alt key is
// held and Alt+Enter has not consumed it (0.2.0's rule for Pause).
FrameInput sample_input(SDL_Window* window,const Controller& controller,const EnterKey& enter);
// Host menu input through the bindings (menu_input); by default arrows /
// d-pad, Z / A accept, X / B cancel, Esc / Y toggle (Options), M / X map.
// Return counts as in sample_input, through controller.enter().
MenuInput sample_menu_input(SDL_Window* window,const Controller& controller);
// The game window and what draws the picture into it. The texture is one
// 344x192 canvas (milestone 10). With the narrow canvas (the start screen,
// and every game while the wide canvas is off) only its first 256 columns
// are uploaded and shown, as 0.4.0 showed its 256x192 texture; with the wide
// canvas the 256-column centre is uploaded at x 44. Desktop presentation
// can crop the outside of the bands to fit the output.
struct CrtOutput {
    CrtFilter filter;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::vector<std::uint32_t> last_canvas;
    std::vector<std::uint32_t> cropped_canvas;
    std::vector<SDL_Vertex> stripes;
    SDL_Rect destination{};
    int canvas_width=0,plane_width=0,plane_height=0;
    bool atlas=false,geometry_failed=false;
};
struct Display {
    std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window{nullptr,SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer{nullptr,SDL_DestroyRenderer};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> fill_texture{nullptr,SDL_DestroyTexture};
    std::unique_ptr<CrtOutput> crt;
    bool crt_enabled=false,crt_warned=false;
    int fill_multiple=0; // Also remembers a failed allocation until the size changes.
    int fill_columns=0;
    bool fill_warned=false;
    WidescreenMode widescreen_mode=WidescreenMode::off; // changed through apply_canvas
    bool wide_canvas() const { return uses_wide_canvas(widescreen_mode); }
    std::vector<std::uint32_t> bands;    // upload_bands' 344x192 work canvas
};
// A resizable 768x576 window with a vsync renderer when available, narrow
// canvas.
Display open_display(const std::string& title);
// Where the caller uploads the 256x192 centre (picture and overlays, 256
// pixels a row): x 0 with the narrow canvas, x 44 with the wide one.
SDL_Rect centre_rect(const Display& display);
void capture_crt_centre(Display& display,std::span<const std::uint32_t> pixels);
void set_crt(Display& display,bool enabled);
// With the wide canvas, uploads the side bands: the wide picture's, or black
// (a pillarbox) when it is null. Nothing with the narrow canvas.
void upload_bands(Display& display,const WidePicture* wide);
// Sets the canvas for the session. A change of width resizes a normal window
// to the new canvas at its current integer scale (canvas_window: output
// pixels converted to window units, lowered to fit the usable bounds of the
// window's display); a maximized, fullscreen or minimized window keeps its
// size and only the viewport changes. The applied mode is stored even when
// its canvas has the same width.
void apply_canvas(Display& display,WidescreenMode mode);
void recreate_picture_texture(Display& display);
bool reset_picture_textures(Display& display,Uint32 event_type);
// Checks renderer support and prepares the intermediate for a FILL rectangle.
// Android uses the result to choose the matching picture and control layout.
bool prepare_fill(Display& display,WindowRect rect,int columns=wide_width);
struct PictureTarget { WindowRect rect; bool fill; };
// Presents the uploaded canvas and then any output-space overlay. An explicit
// target supplies both the rectangle and the effective filter from its layout.
void present(Display& display,const PictureTarget* target=nullptr,const std::function<void()>& overlay={});
// Alt+Enter: borderless desktop fullscreen on and off.
void toggle_fullscreen(SDL_Window* window);
// Start screen input (start_input), fixed whatever the bindings: arrows,
// d-pad and left stick move; Z, Enter without Alt, controller A or Start
// accept; Esc is cancel (quit). Return is filtered as in sample_input.
MenuInput sample_start_input(SDL_Window* window,const Controller& controller,const EnterKey& enter);
class Audio {
public:
    explicit Audio(std::function<void(const std::string&)> warning={});
    ~Audio();
    void removed(SDL_AudioDeviceID device);
    void submit(std::span<const std::int16_t> samples,double now, std::uint64_t frame=0,
                std::string_view activity="startup",unsigned speed=1,unsigned sample_cycles=Psg::sample_cycles);
    void reset();
    void pause(bool paused);
    void report() const;
    // Samples queued successfully since the device was created, as report() logs them.
    struct Counters { std::uint64_t submitted=0,nonzero=0,fm_submitted=0,fm_nonzero=0; };
    Counters counters() const { return {submitted_,nonzero_,fm_submitted_,fm_nonzero_}; }
private:
    std::function<void(const std::string&)> warning_;
    void open(double now);
    void close();
    SDL_AudioDeviceID device_=0;
    int hz_=48000;
    std::unique_ptr<Resampler> resampler_;
    double retry_at_=0;
    bool warned_=false;
    bool paused_=false;
    unsigned underruns_=0, resets_=0;
    std::uint64_t submitted_=0, nonzero_=0, fm_submitted_=0, fm_nonzero_=0;
    double queue_min_=1, queue_max_=0;
};
}
