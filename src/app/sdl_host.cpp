// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/sdl_host.h"
#include "hw/fm.h"
#ifdef __ANDROID__
#include "app/android_controls.h"
#endif
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace psmodern::app {
void sdl_check(bool ok,const char* what) {
    if (!ok) throw std::runtime_error(std::string(what)+": "+SDL_GetError());
}
void message(const std::string& text,SDL_Window* window) {
    std::cerr<<text<<'\n';
    if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"PSModern",text.c_str(),window)!=0)
        std::cerr<<"Cannot show error dialog: "<<SDL_GetError()<<'\n';
}
// The pure bindings model (bindings.h) names SDL's values without SDL.
static_assert(key_slots==SDL_NUM_SCANCODES);
static_assert(int(PadInput::a)==SDL_CONTROLLER_BUTTON_A && int(PadInput::b)==SDL_CONTROLLER_BUTTON_B &&
    int(PadInput::x)==SDL_CONTROLLER_BUTTON_X && int(PadInput::y)==SDL_CONTROLLER_BUTTON_Y &&
    int(PadInput::back)==SDL_CONTROLLER_BUTTON_BACK && int(PadInput::guide)==SDL_CONTROLLER_BUTTON_GUIDE &&
    int(PadInput::start)==SDL_CONTROLLER_BUTTON_START && int(PadInput::left_stick)==SDL_CONTROLLER_BUTTON_LEFTSTICK &&
    int(PadInput::right_stick)==SDL_CONTROLLER_BUTTON_RIGHTSTICK && int(PadInput::left_shoulder)==SDL_CONTROLLER_BUTTON_LEFTSHOULDER &&
    int(PadInput::right_shoulder)==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER && int(PadInput::dpad_up)==SDL_CONTROLLER_BUTTON_DPAD_UP &&
    int(PadInput::dpad_down)==SDL_CONTROLLER_BUTTON_DPAD_DOWN && int(PadInput::dpad_left)==SDL_CONTROLLER_BUTTON_DPAD_LEFT &&
    int(PadInput::dpad_right)==SDL_CONTROLLER_BUTTON_DPAD_RIGHT && int(PadInput::misc1)==SDL_CONTROLLER_BUTTON_MISC1 &&
    int(PadInput::paddle1)==SDL_CONTROLLER_BUTTON_PADDLE1 && int(PadInput::paddle2)==SDL_CONTROLLER_BUTTON_PADDLE2 &&
    int(PadInput::paddle3)==SDL_CONTROLLER_BUTTON_PADDLE3 && int(PadInput::paddle4)==SDL_CONTROLLER_BUTTON_PADDLE4 &&
    int(PadInput::touchpad)==SDL_CONTROLLER_BUTTON_TOUCHPAD && pad_button_count==SDL_CONTROLLER_BUTTON_MAX);
namespace {
constexpr SDL_Scancode sdl_key_table[]={
    SDL_SCANCODE_A,SDL_SCANCODE_B,SDL_SCANCODE_C,SDL_SCANCODE_D,SDL_SCANCODE_E,SDL_SCANCODE_F,SDL_SCANCODE_G,SDL_SCANCODE_H,
    SDL_SCANCODE_I,SDL_SCANCODE_J,SDL_SCANCODE_K,SDL_SCANCODE_L,SDL_SCANCODE_M,SDL_SCANCODE_N,SDL_SCANCODE_O,SDL_SCANCODE_P,
    SDL_SCANCODE_Q,SDL_SCANCODE_R,SDL_SCANCODE_S,SDL_SCANCODE_T,SDL_SCANCODE_U,SDL_SCANCODE_V,SDL_SCANCODE_W,SDL_SCANCODE_X,
    SDL_SCANCODE_Y,SDL_SCANCODE_Z,SDL_SCANCODE_1,SDL_SCANCODE_2,SDL_SCANCODE_3,SDL_SCANCODE_4,SDL_SCANCODE_5,SDL_SCANCODE_6,
    SDL_SCANCODE_7,SDL_SCANCODE_8,SDL_SCANCODE_9,SDL_SCANCODE_0,SDL_SCANCODE_RETURN,SDL_SCANCODE_ESCAPE,SDL_SCANCODE_BACKSPACE,
    SDL_SCANCODE_TAB,SDL_SCANCODE_SPACE,SDL_SCANCODE_MINUS,SDL_SCANCODE_EQUALS,SDL_SCANCODE_LEFTBRACKET,SDL_SCANCODE_RIGHTBRACKET,
    SDL_SCANCODE_BACKSLASH,SDL_SCANCODE_SEMICOLON,SDL_SCANCODE_APOSTROPHE,SDL_SCANCODE_GRAVE,SDL_SCANCODE_COMMA,SDL_SCANCODE_PERIOD,
    SDL_SCANCODE_SLASH,SDL_SCANCODE_CAPSLOCK,SDL_SCANCODE_F1,SDL_SCANCODE_F2,SDL_SCANCODE_F3,SDL_SCANCODE_F4,SDL_SCANCODE_F5,
    SDL_SCANCODE_F6,SDL_SCANCODE_F7,SDL_SCANCODE_F8,SDL_SCANCODE_F9,SDL_SCANCODE_F10,SDL_SCANCODE_F11,SDL_SCANCODE_F12,
    SDL_SCANCODE_INSERT,SDL_SCANCODE_HOME,SDL_SCANCODE_PAGEUP,SDL_SCANCODE_DELETE,SDL_SCANCODE_END,SDL_SCANCODE_PAGEDOWN,
    SDL_SCANCODE_RIGHT,SDL_SCANCODE_LEFT,SDL_SCANCODE_DOWN,SDL_SCANCODE_UP,SDL_SCANCODE_KP_DIVIDE,SDL_SCANCODE_KP_MULTIPLY,
    SDL_SCANCODE_KP_MINUS,SDL_SCANCODE_KP_PLUS,SDL_SCANCODE_KP_ENTER,SDL_SCANCODE_KP_1,SDL_SCANCODE_KP_2,SDL_SCANCODE_KP_3,
    SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_5,SDL_SCANCODE_KP_6,SDL_SCANCODE_KP_7,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_9,SDL_SCANCODE_KP_0,
    SDL_SCANCODE_KP_PERIOD,SDL_SCANCODE_NONUSBACKSLASH,SDL_SCANCODE_INTERNATIONAL1,SDL_SCANCODE_LCTRL,SDL_SCANCODE_LSHIFT,
    SDL_SCANCODE_RCTRL,SDL_SCANCODE_RSHIFT};
constexpr bool key_table_matches_sdl() {
    if (std::size(sdl_key_table)!=key_table_size) return false;
    for (std::size_t i=0;i<key_table_size;++i) if (key_table[i].key!=sdl_key_table[i]) return false;
    return true;
}
static_assert(key_table_matches_sdl(),"every key-table entry is its SDL scancode");
constexpr SDL_GameControllerAxis trigger_axis[2]={SDL_CONTROLLER_AXIS_TRIGGERLEFT,SDL_CONTROLLER_AXIS_TRIGGERRIGHT};
}
Controller::~Controller() { if (controller_) SDL_GameControllerClose(controller_); }
void Controller::refresh() {
    if (controller_ && !SDL_GameControllerGetAttached(controller_)) {
        SDL_GameControllerClose(controller_); controller_=nullptr; trigger_down_={};
    }
    if (!controller_) {
        for (int i=0;i<SDL_NumJoysticks();++i) {
            if (SDL_IsGameController(i)) {
                controller_=SDL_GameControllerOpen(i); trigger_down_={};
                if (controller_) {
                    // SDL 2 rests the triggers of a freshly opened controller
                    // until its driver reports again: read the device once so
                    // the seed sees a trigger already held.
                    SDL_GameControllerUpdate();
                    for (std::size_t t=0;t<2;++t) trigger_down_[t]=SDL_GameControllerGetAxis(controller_,trigger_axis[t])>trigger_threshold;
                    break;
                }
                std::cerr<<"Cannot open controller: "<<SDL_GetError()<<'\n';
            }
        }
    }
}
bool Controller::owns(SDL_JoystickID instance) const {
    return controller_ && SDL_GameControllerGetAttached(controller_) &&
        SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_))==instance;
}
bool Controller::connected() const { return controller_ && SDL_GameControllerGetAttached(controller_); }
bool Controller::held(PadInput input) const {
    if (!connected() || input>=PadInput::count) return false;
    if (input<PadInput::left_trigger) return SDL_GameControllerGetButton(controller_,SDL_GameControllerButton(input))!=0;
    return trigger_down_[std::size_t(input)-pad_button_count];
}
void Controller::snapshot(InputSnapshot& into) const {
    into.pad.reset(); into.stick_x=into.stick_y=0; into.controller=connected();
    if (!into.controller) return;
    for (std::size_t i=0;i<pad_input_count;++i) into.pad[i]=held(PadInput(i));
    into.stick_x=SDL_GameControllerGetAxis(controller_,SDL_CONTROLLER_AXIS_LEFTX);
    into.stick_y=SDL_GameControllerGetAxis(controller_,SDL_CONTROLLER_AXIS_LEFTY);
}
std::optional<Controller::PadChange> Controller::translate(const SDL_Event& event) {
    if ((event.type==SDL_CONTROLLERBUTTONDOWN || event.type==SDL_CONTROLLERBUTTONUP) && owns(event.cbutton.which) &&
        event.cbutton.button<pad_button_count)
        return PadChange{PadInput(event.cbutton.button),event.type==SDL_CONTROLLERBUTTONDOWN};
    if (event.type==SDL_CONTROLLERAXISMOTION && owns(event.caxis.which)) {
        for (std::size_t i=0;i<2;++i) {
            if (event.caxis.axis!=trigger_axis[i]) continue;
            const bool down=trigger_down_[i] ? event.caxis.value>=trigger_release_threshold : event.caxis.value>trigger_threshold;
            if (down==trigger_down_[i]) return std::nullopt;
            trigger_down_[i]=down;
            return PadChange{PadInput(pad_button_count+i),down};
        }
    }
    return std::nullopt;
}
std::optional<bool> key_change(const SDL_Event& event,SDL_Window* window,Key key) {
    if ((event.type!=SDL_KEYDOWN && event.type!=SDL_KEYUP) || event.key.repeat || event.key.keysym.scancode!=key ||
        event.key.windowID!=SDL_GetWindowID(window)) return std::nullopt;
    return event.type==SDL_KEYDOWN;
}
namespace {
// One keyboard read, only while the window has keyboard focus: every key,
// then the Return rule (0.2.0's rule for Pause, now for whatever action
// Return is bound to): never while an Alt key is held and, given the
// EnterKey, never while Alt+Enter consumes it. Then the controller.
InputSnapshot held_input(SDL_Window* window,const Controller& controller,const EnterKey* enter) {
    InputSnapshot input;
#ifdef __ANDROID__
    input.focused=android_foreground();
#else
    input.focused=SDL_GetKeyboardFocus()==window;
#endif
    if (input.focused) {
        // SDL's keyboard state always holds SDL_NUM_SCANCODES entries.
        const auto* keys=SDL_GetKeyboardState(nullptr);
        for (std::size_t i=0;i<key_slots;++i) input.keys[i]=keys[i]!=0;
        if ((enter && !enter->pause(input.keys[SDL_SCANCODE_RETURN])) || input.keys[SDL_SCANCODE_LALT] || input.keys[SDL_SCANCODE_RALT])
            input.keys[SDL_SCANCODE_RETURN]=false;
    }
    controller.snapshot(input);
    return input;
}
}
InputSnapshot sample_controls_input(SDL_Window* window,const Controller& controller,const EnterKey& enter) {
    return held_input(window,controller,&enter);
}
MenuInput sample_menu_input(SDL_Window* window,const Controller& controller) {
    return menu_input(controller.bindings(),held_input(window,controller,&controller.enter()));
}
MenuInput sample_start_input(SDL_Window* window,const Controller& controller,const EnterKey& enter) {
    return start_input(held_input(window,controller,&enter));
}
Display open_display(const std::string& title) {
    Display display;
#ifdef __ANDROID__
    // Issue 8: SDL hides Android's status and navigation bars (sticky
    // immersive) only for a fullscreen window. Desktop fullscreen, because
    // SDL has no display mode switching on Android: exclusive fullscreen
    // looks up a closest mode that must equal the current one, and the style
    // is never applied when that lookup fails.
    constexpr Uint32 window_flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI|SDL_WINDOW_FULLSCREEN_DESKTOP;
#else
    constexpr Uint32 window_flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI;
#endif
    display.window.reset(SDL_CreateWindow(title.c_str(),SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,768,576,window_flags));
    sdl_check(bool(display.window),"Creating window");
    SDL_SetWindowMinimumSize(display.window.get(),256,192);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"0");
    auto& renderer=display.renderer;
    renderer.reset(SDL_CreateRenderer(display.window.get(),-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC));
    if (!renderer) renderer.reset(SDL_CreateRenderer(display.window.get(),-1,SDL_RENDERER_ACCELERATED));
    if (!renderer) renderer.reset(SDL_CreateRenderer(display.window.get(),-1,SDL_RENDERER_SOFTWARE));
    sdl_check(bool(renderer),"Creating renderer");
    SDL_RendererInfo renderer_info{};
    sdl_check(SDL_GetRendererInfo(renderer.get(),&renderer_info)==0,"Reading renderer information");
    SDL_DisplayMode mode{};
    const int display_index=SDL_GetWindowDisplayIndex(display.window.get());
    const bool have_display=display_index>=0 && SDL_GetCurrentDisplayMode(display_index,&mode)==0;
    std::cerr<<"Video: "<<renderer_info.name<<", vsync="
             <<bool(renderer_info.flags&SDL_RENDERER_PRESENTVSYNC)
             <<", display_hz="<<(have_display ? mode.refresh_rate : 0)<<'\n';
    recreate_picture_texture(display);
    return display;
}
void recreate_picture_texture(Display& display) {
    display.crt.reset();
    display.crt_warned=false;
    display.fill_texture.reset();
    display.fill_multiple=0;
    display.fill_columns=0;
    display.texture.reset(SDL_CreateTexture(display.renderer.get(),SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,wide_width,wide_height));
    sdl_check(bool(display.texture),"Creating picture texture");
    sdl_check(SDL_SetTextureScaleMode(display.texture.get(),SDL_ScaleModeNearest)==0,"Setting nearest-neighbour scaling");
    sdl_check(SDL_SetTextureBlendMode(display.texture.get(),SDL_BLENDMODE_NONE)==0,"Setting opaque picture copies");
}
bool reset_picture_textures(Display& display,Uint32 event_type) {
    if (event_type!=SDL_RENDER_TARGETS_RESET && event_type!=SDL_RENDER_DEVICE_RESET) return false;
    recreate_picture_texture(display);
    return true;
}
SDL_Rect centre_rect(const Display& display) {
    return {canvas_centre_x(display.wide_canvas()),0,picture_width,picture_height};
}
void set_crt(Display& display,bool enabled) {
    display.crt_enabled=enabled;
    if (!enabled) display.crt.reset();
    display.crt_warned=false;
}
void capture_crt_centre(Display& display,std::span<const std::uint32_t> pixels) {
    if (!display.crt_enabled) return;
    const auto rect=centre_rect(display);
    if (pixels.size()!=std::size_t(picture_width*picture_height))
        throw std::invalid_argument("Expected a complete 256 by 192 picture.");
    const int stride=canvas_width(display.wide_canvas());
    display.bands.resize(stride*picture_height);
    for (int y=0;y<picture_height;++y)
        std::copy_n(pixels.data()+y*picture_width,picture_width,display.bands.data()+y*stride+rect.x);
}
void upload_bands(Display& display,const WidePicture* wide) {
    if (!display.wide_canvas()) return;
    display.bands.resize(wide_width*wide_height);
    band_pixels(display.bands,wide);
    constexpr int right=wide_centre_x+picture_width;
    for (const SDL_Rect band:{SDL_Rect{0,0,wide_centre_x,wide_height},SDL_Rect{right,0,wide_width-right,wide_height}})
        sdl_check(SDL_UpdateTexture(display.texture.get(),&band,display.bands.data()+band.x,wide_width*sizeof(std::uint32_t))==0,
                  "Uploading the side bands");
}
void apply_canvas(Display& display,WidescreenMode mode) {
#ifndef __ANDROID__
    const bool was_wide=display.wide_canvas();
#endif
    display.widescreen_mode=mode;
#ifndef __ANDROID__
    const bool wide=display.wide_canvas();
    if (was_wide==wide) return;
    auto* window=display.window.get();
    int ow,oh; sdl_check(SDL_GetRendererOutputSize(display.renderer.get(),&ow,&oh)==0,"Reading output size");
    // The scale the picture had: a wide window shows wide_columns of the canvas.
    const int scale=viewport(ow,oh,was_wide ? wide_columns(ow,oh) : picture_width).scale;
    SDL_SetWindowMinimumSize(window,canvas_width(wide),picture_height);
    if (SDL_GetWindowFlags(window)&(SDL_WINDOW_FULLSCREEN|SDL_WINDOW_MAXIMIZED|SDL_WINDOW_MINIMIZED)) return;
    WindowRect current;
    SDL_GetWindowPosition(window,&current.x,&current.y);
    SDL_GetWindowSize(window,&current.width,&current.height);
    std::optional<WindowRect> usable;
    SDL_Rect bounds{};
    const int index=SDL_GetWindowDisplayIndex(window);
    if (index>=0 && SDL_GetDisplayUsableBounds(index,&bounds)==0) usable=WindowRect{bounds.x,bounds.y,bounds.w,bounds.h};
    WindowBorders borders;   // unknown borders (an error) count as none
    if (SDL_GetWindowBordersSize(window,&borders.top,&borders.left,&borders.bottom,&borders.right)!=0) borders={};
    const auto fitted=canvas_window(current,ow,oh,canvas_width(wide),scale,usable,borders);
    SDL_SetWindowSize(window,fitted.rect.width,fitted.rect.height);
    SDL_SetWindowPosition(window,fitted.rect.x,fitted.rect.y);
#endif
}
namespace {
bool needs_fill_texture(WindowRect rect,int columns) {
    return rect.width%columns!=0 || rect.height%wide_height!=0 || rect.width/columns!=rect.height/wide_height;
}
bool prepare_unfiltered_fill(Display& display,WindowRect rect,int columns) {
    if (rect.width<=0 || rect.height<=0) return true;
    auto* renderer=display.renderer.get();
    auto fallback=[&](const char* reason) {
        if (!display.fill_warned) {
            std::cerr<<"Widescreen FILL unavailable, using ON: "<<reason<<'\n';
            display.fill_warned=true;
        }
        return false;
    };
    if (!SDL_RenderTargetSupported(renderer)) return fallback("renderer has no target textures");
    if (!needs_fill_texture(rect,columns)) return true;
    const int multiple=std::max((rect.width-1)/columns,(rect.height-1)/wide_height)+1;
    if (multiple==display.fill_multiple && columns==display.fill_columns) return bool(display.fill_texture);

    display.fill_texture.reset();
    display.fill_multiple=multiple;
    display.fill_columns=columns;
    SDL_RendererInfo info{};
    if (SDL_GetRendererInfo(renderer,&info)!=0) return fallback(SDL_GetError());
    const auto width=std::int64_t(multiple)*columns,height=std::int64_t(multiple)*wide_height;
    if (width>std::numeric_limits<int>::max() || height>std::numeric_limits<int>::max() ||
        (info.max_texture_width>0 && width>info.max_texture_width) ||
        (info.max_texture_height>0 && height>info.max_texture_height))
        return fallback("intermediate exceeds the renderer's texture limits");
    decltype(display.fill_texture) texture{
        SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,
                          static_cast<int>(width),static_cast<int>(height)),SDL_DestroyTexture};
    if (!texture || SDL_SetTextureScaleMode(texture.get(),SDL_ScaleModeLinear)!=0 ||
        SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_NONE)!=0) return fallback(SDL_GetError());
    display.fill_texture=std::move(texture);
    return true;
}
}
bool prepare_fill(Display& display,WindowRect rect,int columns) {
    if (display.crt_enabled) return rect.width>0 && rect.height>0;
    return prepare_unfiltered_fill(display,rect,columns);
}
namespace {
void prepare_crt(CrtOutput& crt,SDL_Renderer* renderer,int canvas,const SDL_Rect& dest) {
    if (crt.canvas_width==canvas && crt.destination.w==dest.w && crt.destination.h==dest.h) return;
    crt.canvas_width=canvas;
    crt.destination={-1,-1,dest.w,dest.h};
    crt.last_canvas.clear();
    crt.stripes.clear();
    // The smooth light field needs only a few samples per source pixel. For
    // large displays the GPU interpolates three images of it, selecting the
    // appropriate phosphor for each physical column in one geometry draw.
    crt.plane_width=std::min(dest.w,canvas*4);
    crt.plane_height=std::min(dest.h,picture_height*5);
    const int atlas_height=3*(crt.plane_height+2);
    SDL_RendererInfo info{};
    crt.atlas=!crt.geometry_failed && SDL_GetRendererInfo(renderer,&info)==0 &&
        (info.flags&SDL_RENDERER_ACCELERATED) &&
        std::int64_t(dest.w)*dest.h>2LL*crt.plane_width*crt.plane_height &&
        (!info.max_texture_height || atlas_height<=info.max_texture_height);
    if (crt.atlas) {
        crt.texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,crt.plane_width,atlas_height));
        if (!crt.texture || SDL_SetTextureScaleMode(crt.texture.get(),SDL_ScaleModeLinear)!=0) crt.atlas=false;
    }
    if (!crt.atlas)
        crt.texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,dest.w,dest.h));
    sdl_check(bool(crt.texture),"Creating CRT texture");
    sdl_check(SDL_SetTextureBlendMode(crt.texture.get(),SDL_BLENDMODE_NONE)==0,"Setting opaque CRT texture");
}
void grille_geometry(CrtOutput& crt,const SDL_Rect& dest) {
    if (!crt.stripes.empty() && dest.x==crt.destination.x && dest.y==crt.destination.y) return;
    crt.destination=dest;
    crt.stripes.resize(std::size_t(dest.w)*6);
    const float atlas_height=float(3*(crt.plane_height+2));
    const SDL_Color white{255,255,255,255};
    for (int x=0;x<dest.w;++x) {
        const float u0=float(x)/dest.w,u1=float(x+1)/dest.w;
        const int top=(x%3)*(crt.plane_height+2)+1;
        const float v0=top/atlas_height,v1=(top+crt.plane_height)/atlas_height;
        const float left=float(dest.x+x),right=left+1,y0=float(dest.y),y1=y0+dest.h;
        const SDL_Vertex a{{left,y0},white,{u0,v0}},b{{right,y0},white,{u1,v0}};
        const SDL_Vertex c{{right,y1},white,{u1,v1}},d{{left,y1},white,{u0,v1}};
        auto* vertices=crt.stripes.data()+6*x;
        vertices[0]=a;vertices[1]=b;vertices[2]=c;vertices[3]=a;vertices[4]=c;vertices[5]=d;
    }
}
bool draw_crt(Display& display,const SDL_Rect& source,const SDL_Rect& dest) {
    const int stride=canvas_width(display.wide_canvas());
    if (display.bands.size()!=std::size_t(stride*picture_height)) return false;
    try {
        if (!display.crt) display.crt=std::make_unique<CrtOutput>();
        auto& crt=*display.crt;
        const int canvas=source.w;
        std::span<const std::uint32_t> pixels=display.bands;
        if (canvas!=stride) {
            crt.cropped_canvas.resize(canvas*picture_height);
            for (int y=0;y<picture_height;++y)
                std::copy_n(display.bands.data()+y*stride+source.x,canvas,crt.cropped_canvas.data()+y*canvas);
            pixels=crt.cropped_canvas;
        }
        auto* renderer=display.renderer.get();
        for (;;) {
            prepare_crt(crt,renderer,canvas,dest);
            if (!crt.texture) return false;
            if (!std::ranges::equal(crt.last_canvas,pixels)) {
                void* texture_pixels=nullptr;int pitch=0;
                sdl_check(SDL_LockTexture(crt.texture.get(),nullptr,&texture_pixels,&pitch)==0,"Locking CRT texture");
                try {
                    auto* out=static_cast<std::uint32_t*>(texture_pixels);
                    if (crt.atlas)
                        crt.filter.render_grille(pixels,canvas,picture_height,dest.w,dest.h,
                                                crt.plane_width,crt.plane_height,out,int(pitch/sizeof(*out)));
                    else crt.filter.render(pixels,canvas,picture_height,dest.w,dest.h,out,int(pitch/sizeof(*out)));
                } catch (...) { SDL_UnlockTexture(crt.texture.get());throw; }
                SDL_UnlockTexture(crt.texture.get());
                crt.last_canvas.assign(pixels.begin(),pixels.end());
            }
            if (!crt.atlas) {
                sdl_check(SDL_RenderCopy(renderer,crt.texture.get(),nullptr,&dest)==0,"Drawing CRT picture");
                return true;
            }
            grille_geometry(crt,dest);
            if (SDL_RenderGeometry(renderer,crt.texture.get(),crt.stripes.data(),int(crt.stripes.size()),nullptr,0)==0)
                return true;
            // A renderer without geometry can still present the direct path.
            crt.geometry_failed=true;crt.canvas_width=0;
        }
    } catch (const std::exception& error) {
        if (!display.crt_warned) { std::cerr<<"CRT display unavailable: "<<error.what()<<'\n';display.crt_warned=true; }
        return false;
    }
}
}
void present(Display& display,const PictureTarget* target,const std::function<void()>& overlay) {
    auto* renderer=display.renderer.get();
    int w,h; sdl_check(SDL_GetRendererOutputSize(renderer,&w,&h)==0,"Reading output size");
    const int canvas=canvas_width(display.wide_canvas());
    const int columns=!target && display.wide_canvas() ? wide_columns(w,h) : canvas;
    const auto v=viewport(w,h,columns);
    PictureTarget picture{{v.x,v.y,v.width,v.height},false};
    if (target) picture=*target;
    else if (display.widescreen_mode==WidescreenMode::fill) {
        const auto rect=fill_viewport({0,0,w,h},columns);
        if (prepare_fill(display,rect,columns)) picture={rect,true};
    }
    const auto& r=picture.rect;
    const SDL_Rect source{(canvas-columns)/2,0,columns,picture_height},dest{r.x,r.y,r.width,r.height};
    sdl_check(SDL_SetRenderDrawColor(renderer,0,0,0,255)==0,"Setting black bars");
    sdl_check(SDL_RenderClear(renderer)==0,"Clearing picture");
    if (r.width>0 && r.height>0 && !(display.crt_enabled && draw_crt(display,source,dest))) {
        auto* texture=display.texture.get();
        const SDL_Rect* crop=&source;
        const int fill_columns=target ? wide_width : columns;
        if (picture.fill && needs_fill_texture(r,fill_columns) &&
            (!display.crt_enabled || prepare_unfiltered_fill(display,r,fill_columns))) {
            auto* intermediate=display.fill_texture.get();
            const int bound=SDL_SetRenderTarget(renderer,intermediate);
            const int copied=bound==0 ? SDL_RenderCopy(renderer,texture,&source,nullptr) : -1;
            sdl_check(SDL_SetRenderTarget(renderer,nullptr)==0,"Restoring the window render target");
            sdl_check(copied==0,"Expanding the FILL picture");
            texture=intermediate;
            crop=nullptr;
        }
        sdl_check(SDL_RenderCopy(renderer,texture,crop,&dest)==0,"Drawing picture");
    }
    if (overlay) overlay();
    SDL_RenderPresent(renderer);
}
void toggle_fullscreen(SDL_Window* window) {
#ifdef __ANDROID__
    return;
#endif
    const bool fullscreen=SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN_DESKTOP;
    sdl_check(SDL_SetWindowFullscreen(window,fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP)==0,"Toggling fullscreen");
}
FrameInput sample_input(SDL_Window* window,const Controller& c,const EnterKey& enter) {
    SDL_PumpEvents(); // Exactly one snapshot for this emulated frame.
    return frame_input(c.bindings(),held_input(window,c,&enter));
}
Audio::Audio(std::function<void(const std::string&)> warning):warning_(std::move(warning)) {
    if(!warning_)warning_=[](const std::string& text){message(text);};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)!=0) {
        warning_(std::string("Audio unavailable; continuing silently: ")+SDL_GetError()); warned_=true;
    }
}
Audio::~Audio() { close(); }
void Audio::close() { if (device_) SDL_CloseAudioDevice(device_); device_=0; resampler_.reset(); }
void Audio::removed(SDL_AudioDeviceID device) {
    if (device_==device) { close(); std::cerr<<"Audio device removed; retrying default device.\n"; }
}
void Audio::open(double now) {
    if (now<retry_at_) return;
    retry_at_=now+1;
    SDL_AudioSpec wanted{},got{};
    wanted.freq=48000; wanted.format=AUDIO_S16SYS; wanted.channels=1; wanted.samples=512;
    if (!(SDL_WasInit(SDL_INIT_AUDIO)&SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
    device_=SDL_OpenAudioDevice(nullptr,0,&wanted,&got,SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!device_) {
        if (!warned_) { warning_(std::string("Audio unavailable; continuing silently and retrying: ")+SDL_GetError()); warned_=true; }
        return;
    }
    hz_=got.freq; resampler_=std::make_unique<Resampler>(hz_);
    std::cerr<<"Audio: "<<SDL_GetCurrentAudioDriver()<<", "<<hz_<<" Hz, mono S16, buffer "<<got.samples<<" samples.\n";
    warned_=false; reset();
}
void Audio::pause(bool paused) {
    if (paused_!=paused) { paused_=paused; reset(); }
}
void Audio::reset() {
    if (!device_) return;
    // A suppressed device must stay paused and empty, including during device
    // replacement and modal pauses. Resume only with a freshly primed queue.
    SDL_PauseAudioDevice(device_,1);
    SDL_ClearQueuedAudio(device_);
    resampler_=std::make_unique<Resampler>(hz_);
    if (paused_) return;
    std::vector<std::int16_t> silence(static_cast<std::size_t>(audio_target_seconds*hz_));
    if (SDL_QueueAudio(device_,silence.data(),static_cast<Uint32>(silence.size()*sizeof(std::int16_t)))!=0) {
        std::cerr<<"Cannot prime audio queue: "<<SDL_GetError()<<'\n'; close(); return;
    }
    SDL_PauseAudioDevice(device_,0);
}
void Audio::submit(std::span<const std::int16_t> input,double now,std::uint64_t frame,std::string_view activity,unsigned speed,unsigned sample_cycles) {
    if (!device_) open(now);
    if (!device_) return;
    if(paused_)return;
    if(input.empty())return;
    auto depth=[&] { return SDL_GetQueuedAudioSize(device_)/(2.0*hz_); };
    auto queued=depth();
    queue_min_=std::min(queue_min_,queued); queue_max_=std::max(queue_max_,queued);
    if (AudioQueuePolicy::underrun(queued)) {
        ++underruns_;
        std::cerr<<"audio_event=underrun frame="<<frame<<" host="<<activity<<" speed="<<speed<<" queued_ms=0\n";
    }
    // Keep every queued sample. On starvation submit this frame immediately.
    // A stalled/disconnected device must not block event processing forever.
    const auto wait_start=SDL_GetTicks64();
    while (const auto delay=AudioQueuePolicy::wait_ms(queued)) {
        SDL_Delay(delay);
        queued=depth();
        if (SDL_GetTicks64()-wait_start>=250 && AudioQueuePolicy::wait_ms(queued)) {
            std::cerr<<"audio_event=queue_reset frame="<<frame<<" host="<<activity<<" speed="<<speed
                     <<" queued_ms="<<queued*1000<<" reason=device-stopped-draining\n";
            ++resets_;close();return;
        }
    }
    auto output=resampler_->process(input,rate_adjustment(queued),1,sample_cycles);
    if (SDL_QueueAudio(device_,output.data(),static_cast<Uint32>(output.size()*sizeof(std::int16_t)))!=0) {
        std::cerr<<"Audio queue failed; retrying device: "<<SDL_GetError()<<'\n'; close();
    } else {
        const auto nonzero=std::count_if(output.begin(),output.end(),[](auto s) { return s!=0; });
        submitted_+=output.size();nonzero_+=nonzero;
        if(sample_cycles==Fm::sample_cycles) { fm_submitted_+=output.size();fm_nonzero_+=nonzero; }
    }
}
void Audio::report() const {
    std::cerr<<"audio_queue_ms="<<queue_min_*1000<<".."<<queue_max_*1000
             <<" underruns="<<underruns_<<" queue_resets="<<resets_
             <<" submitted="<<submitted_<<" nonzero="<<nonzero_
             <<" fm_submitted="<<fm_submitted_<<" fm_nonzero="<<fm_nonzero_<<'\n';
}
}
