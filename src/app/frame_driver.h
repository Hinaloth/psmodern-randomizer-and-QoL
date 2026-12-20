// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/option_flags.h"
#include "rando/generator.h"
#include "rando/session.h"
#include <deque>
#include <map>
#include "game/observed.h"
#include "app/save_store.h"
#include <filesystem>
#include "machine/machine.h"
#include "app/tempo_audio.h"
#include "app/fm_audio.h"
#include "app/session_roms.h"
#include "game/automap.h"
#include "game/dungeon_tables.h"
#include "app/wide_view.h"
#include "app/clean_background.h"
#include "app/retro_text.h"
#include "app/translation_text.h"
#include "app/retro_windows.h"
#include <array>
#include <vector>

namespace psmodern::app {
// What psmodern.exe was asked to do: play (a ROM path was given), show the
// start screen (no arguments) or print the version (--version alone).
enum class AppMode { play, launcher, version };
// The command line of psmodern.exe, already validated. rom and the other
// fields are meaningful only in play mode.
struct AppArguments {
    AppMode mode=AppMode::play;
    std::filesystem::path rom;
    std::optional<std::filesystem::path> record_path;
    game::Options options;
    game::OptionOverrides overrides;
    // Randomizer: --randomizer <seed>[-<shops>-<money chests>] plays a seed.
    std::optional<rando::Settings> randomizer;
};
// A ROM file read completely and identified.
struct LoadedRom {
    RomVersion version;
    std::shared_ptr<Memory::Rom> rom;
};
// Identifies the file, reads it and checks that the bytes read are still the
// identified dump; throws std::runtime_error otherwise.
LoadedRom load_rom(const std::filesystem::path& path);
// The usage message that refusals carry.
std::string app_usage();
// argv[0] is the program name; paths are read as UTF-8. Throws std::runtime_error with a usage or
// refusal message; nothing is opened or run before this returns.
AppArguments parse_app_arguments(int argc,const char* const* argv);

struct FrameOutput {
    std::vector<PsgWrite> writes;
    PsgSamples samples;
    std::optional<std::string> save_error;
    std::optional<PsgSamples> playback;
    std::optional<std::string> audio_error;
    unsigned playback_sample_cycles=Psg::sample_cycles;
};
using game::host_observed_instructions;
// Check observed entry opt-ins and reject exits that would hide an observation.
void guard_observed_instructions(const RoutineRegistry& registry);
// The game's whole registry (review R3 L1): the guard above, and every watched
// address begins an observed segment, since the host's hook runs only there.
void require_observed_entries(const RoutineRegistry& registry);

// What the host's hold of the native field menu is for.
enum class HostMenu { options, map };
// One automap event of the hook, in order, for tests that compare runs (for
// example routines on against routines off).
struct MapEvent {
    enum class Kind { sample, stage, replace, reset, leave } kind;   // leave: logged when it forgets a previous sample
    std::uint64_t cycles=0;                       // machine cycles at the observed instruction (0 for a power cycle)
    std::uint8_t floor=0, cell=0, facing=0;       // sample
    std::string digest{};                         // stage and replace (game block SHA-256)
    bool found=false;                             // replace: a record existed for the digest
    bool operator==(const MapEvent&) const = default;
};

class FrameDriver {
public:
    // original_only: recording mode (the original game, no options, no host
    // menus).
    FrameDriver(std::shared_ptr<const Memory::Rom> rom,SaveStore store,
                game::OptionOverrides overrides={},bool original_only=false,
                std::shared_ptr<const Memory::Rom> sound_rom={});
    // One frame. Everything the frame hands over (picture, sound, the
    // widescreen capture, the save, the end of a menu request) is taken at
    // the frame end (Machine's frame observer); the machine itself can stop
    // up to one segment later. An error of the engine (code with no C++
    // body, a state a body does not handle) propagates: the game stops
    // (stopped()), and run and power_cycle refuse from then on.
    FrameOutput run(const FrameInput& next_input,bool last_in_batch=true);
    std::optional<std::string> power_cycle();
    // An explicit flush (exit, power cycle) also retries a failed automap
    // write at once; the per-frame flush in run() follows its backoff. After
    // a stop it writes only the cartridge RAM of the last frame end not yet
    // written (none: nothing), never the state of the stopped frame.
    std::optional<std::string> flush();
    // The engine's error that stopped the game, if one did.
    const std::optional<std::string>& stopped() const { return stopped_; }
    Machine& machine() { return *machine_; }
    const SaveStore& store() const { return store_; }
    RoutineRegistry& routines() { return routines_; }
    const game::Options& effective_options() const { return effective_; }
    const game::Options& chosen_options() const { return chosen_; }
    const game::Options& configured_options() const { return store_.preferences(); }
    bool options_pending() const { return chosen_!=effective_; }
    // Recording mode (or the test-only driver without routines).
    bool options_restricted() const { return original_only_; }
    std::optional<std::string> choose_options(const game::Options& options);
    std::optional<std::string> choose_options(const game::Options& options,AutomapMode automap);
    // Also stores the profile's widescreen mode (like the
    // automap, never a routine option and never pending); on a failed write the
    // stored switch is kept.
    std::optional<std::string> choose_options(const game::Options& options,AutomapMode automap,WidescreenMode widescreen);
    std::optional<std::string> choose_options(const game::Options& options,AutomapMode automap,WidescreenMode widescreen,
                                              InterfaceMode interface_preference);
    InterfaceMode interface_preference() const { return store_.interface_preference(); }
    InterfaceMode effective_interface() const { return effective_interface_; }
    // The Enhanced interface's dialogue text as the driver follows it.
    const retro::TextPage& retro_text() const { return retro_text_.view(); }
    const retro::WindowState& retro_windows() const { return retro_windows_; }
    // The stored switch, off in a restricted session (recording).
    WidescreenMode widescreen_option() const { return options_restricted() ? WidescreenMode::off : store_.widescreen_preference(); }
    // Host-owned, verified images. Prepare may throw BEFORE language.txt is
    // saved. Commit only queues the last successfully saved choice; the
    // native Options return installs it before the caller's next instruction.
    void configure_languages(const SessionRoms& session);
    bool fm_available() const { return bool(fm_audio_); }
    bool fm_selected() const { return fm_available() && prefer_fm_; }
    void choose_fm(bool selected) { prefer_fm_=!original_only_ && selected; }
    // Prepare also allocates what the first Enhanced activation at the
    // return needs (milestone 23 review), so nothing can fail after Save.
    void prepare_language(LanguagePreference preference);
    void commit_language() noexcept;
    // Test seam: how the clean background is allocated (default make_unique).
    using CleanAllocator=std::function<std::unique_ptr<CleanBackground>(const Console&)>;
    void set_clean_allocator(CleanAllocator allocator) { clean_allocator_=std::move(allocator); }
    // The configuration language of the running choice (language_mapping.h).
    Language active_language() const { return language_; }
    // The in-play language of the Enhanced interface's own text.
    PlayLanguage play_language() const { return play_; }
    // The imported script that runs, if any.
    std::optional<ScriptId> active_script() const { return script_; }
    bool language_pending() const { return pending_language_.has_value(); }
    std::uint64_t language_changes() const { return language_changes_; }
    // The host may request the native field menu during its proven wait or the map update it calls.
    // The map is admitted only at the dungeon wait (00:0F48, mode 0Bh), with
    // the Automap option on and a tracker running.
    bool request_menu(HostMenu purpose=HostMenu::options);
    HostMenu menu_purpose() const { return menu_purpose_; }
    // Automap. Tracking runs for an identified image with routines on and not
    // recording, even with the option off; the option only gates the screen.
    std::optional<game::MapView> side_map() const;
    bool automap_tracking() const { return bool(tracker_); }
    bool automap_enabled() const { return automap_ && tracker_; }
    AutomapMode automap_option() const { return automap_; }
    // The automap's REVEALED value: the map shows each floor whole. Requested
    // before choose_options, stored with the automap switch.
    bool revealed_map_option() const { return store_.revealed_map_preference(); }
    void request_revealed_map(bool revealed) { store_.request_revealed_map(revealed); }
    bool door_keys_option() const { return store_.door_keys_preference(); }
    void request_door_keys(bool on) { store_.request_door_keys(on); }
    bool remember_cursor_option() const { return store_.remember_cursor_preference(); }
    void request_remember_cursor(bool on) { store_.request_remember_cursor(on); }
    bool hover_button_option() const { return store_.hover_button_preference(); }
    void request_hover_button(bool on) { store_.request_hover_button(on); }
    bool fake_walls_option() const { return store_.fake_walls_preference(); }
    void request_fake_walls(bool on) { store_.request_fake_walls(on); }
    bool pitfalls_option() const { return store_.pitfalls_preference(); }
    void request_pitfalls(bool on) { store_.request_pitfalls(on); }
    const game::Exploration* exploration() const { return tracker_ ? &tracker_->exploration() : nullptr; }
    const game::DungeonTables* dungeon_tables() const { return tables_.get(); }
    // The view built once when a map hold began, until the next one.
    const std::optional<game::MapView>& map_view() const { return map_view_; }
    void log_map_events(std::vector<MapEvent>* log) { map_log_=log; }
    // Test instrumentation (milestone 14): called at each frame's frame
    // observer, the first instruction boundary at or after the frame end,
    // after this frame's sound was taken. It must not change the machine.
    using FrameProbe=std::function<void(const Machine&)>;
    void set_frame_probe(FrameProbe probe) { frame_probe_=std::move(probe); }
    void close_menu() { if (menu_active_) menu_closing_=true; }
    bool menu_active() const { return menu_active_; }
    bool menu_closing() const { return menu_closing_; }
    void speed(unsigned value);
    // Widescreen (milestone 10), applied at once and never seen by the
    // machine or the routine options. Off: nothing is copied. Refused (stays
    // off) in recording mode.
    void set_widescreen(bool on);
    bool widescreen() const { return bool(wide_); }
    // The 344-wide picture for the frame just run, or nullptr when it is
    // not widened (pillarbox). Valid until the next run, power cycle or
    // set_widescreen; a host menu keeps its own copy, as with the picture.
    const WidePicture* wide_picture() const { return wide_ ? wide_->picture(machine_->picture()) : nullptr; }
    // Paint the last fully paired enhanced frame. False leaves the host's
    // existing Original/widescreen composition in place.
    bool render_retro(std::span<std::uint32_t> pixels,const WidePicture* wide=nullptr);
    void set_clean_background(bool on);
    const CleanFrame* clean_frame() const { return clean_ ? clean_->shown() : nullptr; }
    const WideView* wide_view() const { return wide_.get(); }
    // Randomizer: a seed's session. At the free-exploration wait it gives
    // what events and placeholder items bring (items through the chest's own
    // steps, money, companions through the join routine 00:16F1) and queues
    // short notices, shown once the game's own windows are done.
    void set_randomizer(std::shared_ptr<rando::Session> session) { rando_=std::move(session); }
    bool randomized() const { return bool(rando_); }
    // The notice to show over the picture now, if any. A hint stays until a
    // fresh press of button 1 or 2, which the game does not receive.
    const std::optional<std::string>& rando_notice() const { return rando_current_; }
    bool rando_notice_waits() const { return rando_current_ && rando_sticky_; }
private:
    std::shared_ptr<rando::Session> rando_;
    bool rando_call_=false;
    Z80 rando_caller_{};
    std::uint16_t rando_return_=0;
    std::array<std::uint8_t,2> rando_stack_{};
    std::array<std::uint8_t,2> rando_pads_{};     // $C204/$C205 when the session's calls began
    std::uint8_t rando_bank_=0;
    std::deque<rando::HostCall> rando_calls_;      // still to call after the current one
    struct RandoNotice { std::string text; bool sticky=false; };
    std::deque<RandoNotice> rando_notices_;
    // Remember cursor: each menu's last choice (C26B), by the address its
    // cursor loop returns to, and for spells and battle commands the member;
    // the menu whose loop is running; the item list opening (00:34EB).
    std::map<std::uint32_t,std::uint8_t> cursor_memory_;
    std::optional<std::uint32_t> cursor_key_;
    bool item_list_opening_=false;
    // Hover button: a search of the game's run from the world map's button,
    // with what it changes put back if it finds nothing.
    struct HoverTrip { std::uint16_t sp; bool boarding; std::uint16_t af,bc,de,hl; std::uint8_t slot2,tile; };
    std::optional<HoverTrip> hover_trip_;
    std::optional<std::string> rando_current_;
    bool rando_sticky_=false;                    // the current notice waits for a button (every one, since 2026-12-06)
    bool rando_buttons_held_=false, rando_swallow_=false;
    std::uint64_t rando_frames_=0,rando_notice_from_=0,rando_notice_until_=0;
    struct RetroUiState {
        retro::WindowState windows;
        retro::TextPage text;
        PlayLanguage language=PlayLanguage::english;
        bool native=false;
        const TranslationVariant* translation=nullptr;
        bool translator_card=false,opening_caption=false;
    };
    std::vector<std::uint32_t> retro_layer_;
    bool opening_=false,opening_caption_=false,credits_=false,credits_ending_=false;
    unsigned credit_frames_=0;
    const TranslationVariant* current_translation() const;
    retro::RetroTextSession retro_text_;
    retro::WindowState retro_windows_;
    RetroUiState retro_next_,retro_shown_;
    bool native_retro_scene() const;
    void clear_retro_windows(bool battle_ended=false);
    void reset_retro();
    std::optional<std::uint16_t> observe_enhanced_entry(std::uint16_t pc);
    std::uint16_t enter_rando_routine(std::uint16_t routine);
    void activate(const game::Options& options);
    void track(std::uint16_t pc);
    void log(MapEvent event) { if(map_log_)map_log_->push_back(std::move(event)); }
    std::shared_ptr<const Memory::Rom> rom_;
    std::array<std::shared_ptr<const Memory::Rom>,2> language_roms_;
    std::array<std::optional<Machine::RomReplacement>,2> replacements_;
    RomVersion source_version_=RomVersion::us_rev_a;
    Language language_=Language::english;
    PlayLanguage play_=PlayLanguage::english;
    std::optional<ScriptId> script_;
    bool japanese_=false;
    InterfaceMode effective_interface_=InterfaceMode::original;
    struct LanguageTarget {
        Language cartridge;
        std::optional<ScriptId> script;
        bool japanese=false;
        bool operator==(const LanguageTarget&) const=default;
    };
    Language cartridge_language_=Language::english;
    std::shared_ptr<const TranslationPack> translation_pack_;
    std::shared_ptr<const JapaneseLanguage> japanese_data_;
    // [cartridge][script]: every installed script, prepared at configuration.
    std::array<std::array<std::unique_ptr<TranslationText>,script_count>,2> translation_sources_;
    void install_language(LanguageTarget target);
    std::optional<LanguageTarget> prepared_language_,pending_language_;
    std::uint64_t language_changes_=0;
    bool languages_configured_=false;
    SaveStore store_;
    std::unique_ptr<Machine> machine_;
    RoutineRegistry routines_;
    game::Options chosen_,effective_;
    bool original_only_=false;
    game::MapView current_map() const;
    std::optional<std::uint8_t> walk_floor_;
    AutomapMode automap_{};
    std::unique_ptr<game::DungeonTables> tables_;
    std::unique_ptr<game::ExplorationTracker> tracker_;
    std::optional<game::MapView> map_view_;
    FrameProbe frame_probe_;
    std::vector<MapEvent>* map_log_=nullptr;
    HostMenu menu_purpose_=HostMenu::options,requested_purpose_=HostMenu::options;
    std::optional<std::uint16_t> exploration_wait_,menu_request_;
    std::uint16_t exploration_sp_=0;
    bool walking_update_=false;
    bool menu_active_=false,menu_closing_=false,menu_cancel_seen_=false;
    Z80 menu_caller_{};
    std::uint16_t menu_return_=0;
    std::array<std::uint8_t,6> menu_saved_{};
    std::unique_ptr<TempoAudio> tempo_audio_;
    std::shared_ptr<const Memory::Rom> sound_rom_;
    std::unique_ptr<FmAudio> fm_audio_;
    bool prefer_fm_=false,tempo_consumed_tick_=false;
    std::optional<std::string> fm_error_;
    void reset_fm();
    unsigned speed_=1;
    bool audio_failed_=false;
    std::optional<std::uint8_t> sound_request_;
    std::unique_ptr<WideView> wide_;
    std::unique_ptr<CleanBackground> clean_;
    bool clean_enabled_=false;
    // Allocated by Prepare or an interface Apply inside an Options hold and
    // adopted by the first activation at the return; never attached before.
    std::unique_ptr<CleanBackground> prepared_clean_;
    CleanAllocator clean_allocator_;
    std::unique_ptr<CleanBackground> allocate_clean() const;
    void prepare_clean(bool needed);
    // The image the wide view reads (it follows rom_ at the next frame end).
    const Memory::Rom* wide_rom_=nullptr;
    // The last frame end's memory while its cartridge RAM is not yet written.
    std::optional<Memory> unwritten_;
    // An observation after the frame latch belongs to the next snapshot.
    std::optional<std::pair<unsigned,SaveTime>> observed_save_;
    void latch_save_time();
    std::optional<std::string> stopped_;
};
// The Options Language row and its tests: prepare everything the switch
// needs, save language.txt, then queue the switch. Throws (nothing saved, no
// switch queued) when preparation or the write fails; returns the write's
// durability warning otherwise.
std::optional<std::string> save_language_choice(FrameDriver& driver,LanguageFile& file,LanguagePreference preference);
// What a session that ended returns to the system (milestone 14): 1 when the
// engine stopped the game or the last save failed, 0 otherwise.
inline int session_status(bool save_failed,bool stopped) { return save_failed || stopped ? 1 : 0; }
}
