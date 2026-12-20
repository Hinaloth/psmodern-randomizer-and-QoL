// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_driver.h"
#include "rando/patch.h"
#include "app/host.h"
#include "app/retro_screen.h"
#include "app/translation_credits.h"
#include "app/retro_font.h"
#include "app/retro_field_motion.h"
#include "game/routines.h"
#include "game/retro_events.h"
#include "rom/sha1.h"
#include "app/automap_store.h"
#include <stdexcept>
#include <algorithm>
#include <ctime>

namespace psmodern::app {
namespace {
// Arguments arrive as UTF-8 (utf8_arguments on Windows); say so explicitly
// rather than rely on the library's narrow-string conversion.
std::filesystem::path utf8_path(std::string_view text) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()),text.size()));
}
}
std::string app_usage() {
    return "Usage: psmodern.exe | psmodern.exe --version | psmodern.exe <rom-path> [--record <new-file>] "+game::OptionFlags::usage()+
        " [--randomizer <seed>[-stock|-off][-0|-1]]"+
        "\nRun without arguments for the start screen. Provide an uncompressed US Rev-A or Brazilian .sms file. Omitted rate flags use saved settings; new saved games default to the original game.";
}
LoadedRom load_rom(const std::filesystem::path& path) {
    auto rom=read_rom_image(path);
    const auto version=identify_digest(sha1(rom));   // the player's file, never a patched copy
    return {version,std::make_shared<Memory::Rom>(std::move(rom))};
}
namespace {
// A seed alone takes the default settings (shuffled shop stock, money chests
// left alone); the full form is the one a seed's save folder is named by.
rando::Settings parse_randomizer(std::string_view text) {
    const std::string value(text);
    if(!value.empty() && value.size()<=20 && value.find_first_not_of("0123456789")==std::string::npos) {
        rando::Settings s; s.seed=std::stoull(value); return s;
    }
    if(const auto s=rando::Settings::parse(value)) return *s;
    throw std::runtime_error("--randomizer takes a seed number, or <seed>-<stock|off>-<0|1>, got \""+value+"\".");
}
}
AppArguments parse_app_arguments(int argc,const char* const* argv) {
    const auto usage=app_usage();
    AppArguments result;
    if (argc<2) { result.mode=AppMode::launcher; return result; }
    if (std::string_view(argv[1])=="--version") {
        if (argc!=2) throw std::runtime_error(usage);
        result.mode=AppMode::version; return result;
    }
    result.rom=utf8_path(argv[1]);
    game::OptionFlags flags;
    for (int i=2;i<argc;++i) {
        const std::string_view arg=argv[i];
        if (flags.take(argc,argv,i)) continue;
        // Milestone 14: --no-routines (the game on the Z80 core) is gone; the
        // program has no Z80 to run it on.
        if (arg=="--record" && !result.record_path && i+1<argc) result.record_path=utf8_path(argv[++i]);
        else if (arg=="--randomizer" && !result.randomizer && i+1<argc) result.randomizer=parse_randomizer(argv[++i]);
        else throw std::runtime_error(usage);
    }
    if (result.record_path) flags.refuse_with("--record","recordings always play the original game");
    if (result.record_path && result.randomizer)
        throw std::runtime_error("--randomizer cannot be combined with --record: recordings always play the original game.");
    result.options=flags.options;
    result.overrides=flags.overrides();
    return result;
}
// Randomizer: the randomizer session reads and writes the game's RAM.
struct MachineRam : rando::Ram {
    Machine& m;
    explicit MachineRam(Machine& machine):m(machine) {}
    std::uint8_t peek(std::uint16_t a) const override { return m.peek(a); }
    void poke(std::uint16_t a,std::uint8_t v) override { m.memory().write(a,v); }
};
void guard_observed_instructions(const RoutineRegistry& registry) {
    auto name=[](RoutineEntry entry) {
        static constexpr char hex[]="0123456789ABCDEF";
        std::string text{hex[(entry.bank>>4)&15],hex[entry.bank&15],':'};
        for(int shift=12;shift>=0;shift-=4)text+=hex[(entry.address>>shift)&15];
        return text;
    };
    for(const auto watched:host_observed_instructions) {
        if(const auto* r=registry.find(watched); r && !r->spec.observe_entry)
            throw std::logic_error("Host-observed instruction "+name(watched)+" requires observation before admitting its registered entry.");
        for(const auto& [entry,routine]:registry.entries())
            for(const auto& exit:routine.spec.exits)
                if(exit.address==watched.address && !(entry==watched && routine.spec.observe_entry && routine.spec.single_instruction))
                    throw std::logic_error("Host-observed instruction "+name(watched)+" is a declared exit of "+name(entry)+".");
    }
}
void require_observed_entries(const RoutineRegistry& registry) {
    guard_observed_instructions(registry);
    for(const auto watched:host_observed_instructions) {
        const auto* r=registry.find(watched);
        if(!r || !r->spec.observe_entry) {
            static constexpr char hex[]="0123456789ABCDEF";
            std::string text{hex[(watched.bank>>4)&15],hex[watched.bank&15],':'};
            for(int shift=12;shift>=0;shift-=4)text+=hex[(watched.address>>shift)&15];
            throw std::logic_error("Host-observed instruction "+text+" requires an observed segment beginning there.");
        }
    }
}
FrameDriver::FrameDriver(std::shared_ptr<const Memory::Rom> rom,SaveStore store,game::OptionOverrides overrides,bool original_only,
                         std::shared_ptr<const Memory::Rom> sound_rom)
    :rom_(std::move(rom)),store_(std::move(store)),machine_(std::make_unique<Machine>(rom_,store_.load())),original_only_(original_only) {
    chosen_=overrides.apply(store_.load_preferences(machine_->memory().cartridge_ram()));
    game::validate(chosen_);
    effective_interface_=resolve_interface(store_.interface_preference(),script_,original_only_,japanese_);
    set_clean_background(effective_interface_==InterfaceMode::enhanced);
    if(options_restricted())chosen_={};
    activate(chosen_);
    // The automap: tables from the player's identified ROM; never in recording
    // mode (or a test driver without routines), which neither tracks nor reads the file.
    bool identified=false;
    try {
        source_version_=identify_digest(rando::image_digest(*rom_));
        language_=native_language(source_version_);
        play_=app::play_language(language_);
        identified=true;
    } catch(const std::exception&) {}
    if(identified && !options_restricted()) {
        tables_=std::make_unique<game::DungeonTables>(std::span<const std::uint8_t>(*rom_));
        tracker_=std::make_unique<game::ExplorationTracker>(*tables_);
        store_.load_automap();
        automap_=store_.automap_preference();
    }
    if(!options_restricted()) {
        sound_rom_=std::move(sound_rom);
        reset_fm();
    }
}
void FrameDriver::activate(const game::Options& options) {
    RoutineRegistry next;
    // An identified ROM registers the game: then every watched address must
    // begin its own observed segment (review R3 L1); an unidentified image
    // registers nothing.
    if(game::register_routines(next,rando::image_digest(*rom_),options)) require_observed_entries(next);
    else guard_observed_instructions(next);
    routines_=std::move(next);effective_=options;
}
namespace {
bool same_catalogue(const RoutineRegistry& a,const RoutineRegistry& b) {
    if(a.entries().size()!=b.entries().size())return false;
    for(const auto& [entry,routine]:a.entries()) {
        const auto* other=b.find(entry);if(!other)return false;
        const auto& x=routine.spec;const auto& y=other->spec;
        if(x.unit!=y.unit || x.slot2_mapper!=y.slot2_mapper || x.scratch_stack!=y.scratch_stack ||
           x.single_instruction!=y.single_instruction ||
           x.inherited_stack!=y.inherited_stack || x.observe_entry!=y.observe_entry ||
           x.exits.size()!=y.exits.size() || !std::equal(x.exits.begin(),x.exits.end(),y.exits.begin(),
               [](const auto& first,const auto& second){return first.same_declaration(second);}))return false;
    }
    return true;
}
}
void FrameDriver::configure_languages(const SessionRoms& session) {
    if(languages_configured_)throw std::logic_error("Session languages are already configured");
    if(!session.image(session.active) || session.image(session.active)!=rom_)
        throw std::invalid_argument("Session active ROM does not match the running machine");
    if(options_restricted() && session.active!=native_language(session.source_version))
        throw std::invalid_argument("Restricted sessions require the startup ROM");
    // Validate every image and catalogue before publishing any availability.
    std::array<std::optional<Machine::RomReplacement>,2> prepared;
    for(unsigned i=0;i<2;++i)if(session.images[i]) {
        const auto digest=rando::image_digest(*session.images[i]);
        if(identify_digest(digest)!=(i ? RomVersion::brazilian : RomVersion::us_rev_a))
            throw std::invalid_argument("Language image is in the wrong session slot");
        RoutineRegistry target;game::register_routines(target,digest,effective_);guard_observed_instructions(target);
        if(!same_catalogue(routines_,target))throw std::logic_error("Language routine catalogues differ");
        prepared[i]=Machine::prepare_rom_replacement(session.images[i]);
    }
    replacements_=std::move(prepared);language_roms_=session.images;
    source_version_=session.source_version;
    translation_pack_=options_restricted() ? nullptr : session.pack;
    if (!options_restricted() && session.japanese_available()) japanese_data_=session.japanese;
    // Every installed script is prepared here, before any choice is saved,
    // so a later switch cannot fail on its preparation.
    if (translation_pack_) for (unsigned i=0;i<2;++i) if (session.images[i])
        for (const auto id:all_scripts) if (const auto* variant=translation_pack_->script(id))
            translation_sources_[i][std::size_t(id)]=std::make_unique<TranslationText>(*variant,*session.images[i]);
    std::optional<ScriptId> script;
    if (translation_pack_ && session.script_active()) script=choice_script(session.preference);
    install_language({session.active,script,japanese_data_ && session.japanese_active()});
    languages_configured_=true;
}
void FrameDriver::install_language(LanguageTarget target) {
    cartridge_language_=target.cartridge;
    script_=target.script;
    japanese_=target.japanese;
    const auto choice=japanese_ ? LanguagePreference::japanese :
        script_ ? script_choice(*script_) : LanguagePreference::native;
    language_=screen_language(choice,target.cartridge);
    play_=app::play_language(choice,target.cartridge);
    const auto i=target.cartridge==Language::english ? 0u : 1u;
    const auto* source=japanese_ ? &japanese_data_->source :
        script_ ? translation_sources_[i][std::size_t(*script_)].get() : nullptr;
    retro_text_=retro::RetroTextSession(source);
    reset_retro();
    effective_interface_=resolve_interface(store_.interface_preference(),script_,original_only_,japanese_);
    set_clean_background(effective_interface_==InterfaceMode::enhanced);
}
void FrameDriver::reset_fm() {
    fm_audio_.reset();fm_error_.reset();
    if(!sound_rom_)return;
    try { fm_audio_=std::make_unique<FmAudio>(sound_rom_); }
    catch(const std::exception& e) { fm_error_=std::string("FM unavailable until power cycle: ")+e.what(); }
}
void FrameDriver::prepare_language(LanguagePreference preference) {
    prepared_language_.reset();
    if(!languages_configured_ || options_restricted() || !menu_active_ || menu_closing_ || menu_purpose_!=HostMenu::options)
        throw std::logic_error("Language can change only inside an ordinary Options hold");
    (void)format_language(preference); // refuse unknown enum values
    if (preference==LanguagePreference::japanese) {
        if (!japanese_data_ || !replacements_[0]) throw std::runtime_error("Japanese needs the US Rev-A and Japanese ROMs.");
        prepare_clean(true);
        prepared_language_=LanguageTarget{Language::english,{},true};
        return;
    }
    if (const auto script=choice_script(preference)) {
        const auto i=cartridge_language_==Language::english ? 0u : 1u;
        if (!translation_pack_ || !translation_pack_->available(*script) || !translation_sources_[i][std::size_t(*script)])
            throw std::runtime_error("The selected script is not installed.");
        prepare_clean(resolve_interface(store_.interface_preference(),script,original_only_)==InterfaceMode::enhanced);
        prepared_language_=LanguageTarget{cartridge_language_,script};
        return;
    }
    const auto target=resolve_language(preference,source_version_);
    const auto index=target==Language::english ? 0u : 1u;
    if(!replacements_[index])throw std::runtime_error("The selected language ROM is unavailable");
    RoutineRegistry candidate;game::register_routines(candidate,rando::image_digest(*language_roms_[index]),effective_);
    guard_observed_instructions(candidate);
    if(!same_catalogue(routines_,candidate))throw std::logic_error("Language routine catalogues differ");
    prepared_language_=LanguageTarget{target,std::nullopt};
}
std::unique_ptr<CleanBackground> FrameDriver::allocate_clean() const {
    auto clean=clean_allocator_ ? clean_allocator_(*machine_) : std::make_unique<CleanBackground>(*machine_);
    if (!clean) throw std::bad_alloc();
    return clean;
}
// Only inside an Options hold, for a choice that turns Enhanced on: a
// cartridge choice with Enhanced off allocates nothing (original mode).
void FrameDriver::prepare_clean(bool needed) {
    if (needed && !clean_enabled_ && !prepared_clean_) prepared_clean_=allocate_clean();
}
std::optional<std::string> save_language_choice(FrameDriver& driver,LanguageFile& file,LanguagePreference preference) {
    driver.prepare_language(preference);
    auto warning=file.save(preference);
    driver.commit_language();
    return warning;
}
void FrameDriver::commit_language() noexcept {
    if(prepared_language_) {
        pending_language_=*prepared_language_==LanguageTarget{cartridge_language_,script_,japanese_} ?
            std::nullopt : prepared_language_;
        prepared_language_.reset();
    }
}
game::MapView FrameDriver::current_map() const {
    namespace dungeon=game::dungeon;
    const auto floor=machine_->peek(dungeon::floor);
    game::DungeonLayout layout{};
    for(unsigned i=0;i<layout.size();++i)layout[i]=machine_->peek(static_cast<std::uint16_t>(dungeon::layout+i));
    std::array<std::uint8_t,dungeon::game_block_bytes> block{};
    for(unsigned i=0;i<block.size();++i)block[i]=machine_->peek(static_cast<std::uint16_t>(dungeon::game_block+i));
    return game::build_view(*tables_,tracker_->exploration().floors[floor],floor,layout,
        machine_->peek(dungeon::position),static_cast<std::uint8_t>(machine_->peek(dungeon::facing)&3),block,
        store_.revealed_map_preference(),store_.fake_walls_preference(),store_.pitfalls_preference());
}

std::optional<game::MapView> FrameDriver::side_map() const {
    namespace dungeon=game::dungeon;
    if(automap_.value!=AutomapMode::side || !tracker_ || !walk_floor_ || menu_active_ ||
       machine_->peek(dungeon::game_mode)!=dungeon::dungeon_mode ||
       *walk_floor_>=dungeon::floor_count || machine_->peek(dungeon::floor)!=*walk_floor_ || machine_->peek(0xc212))return {};
    return current_map();
}

// Passive: reads the machine with peek at native instructions of bank 0 and
// never writes machine state.
void FrameDriver::track(std::uint16_t pc) {
    namespace dungeon=game::dungeon;
    auto block=[&] {
        std::array<std::uint8_t,dungeon::game_block_bytes> bytes{};
        for(unsigned i=0;i<bytes.size();++i)bytes[i]=machine_->peek(static_cast<std::uint16_t>(dungeon::game_block+i));
        return bytes;
    };
    // Keep the panel through the animation waits between samples. A
    // native window or a scene dispatch ends that walk until a fresh sample.
    if(walk_floor_ && (pc==0x0085 || pc==0x1be1 || game::retro_window_entry(pc) ||
       (pc==0x00af && machine_->peek(dungeon::game_mode)!=dungeon::dungeon_mode)))
        walk_floor_.reset();
    if(pc==dungeon::sample.address) {
        // 00:0F48 lies in the dungeon pass (00:0F3C), which the main loop
        // dispatches on the mode's low five bits; only a mode of exactly 0Bh
        // is a dungeon walk (tested with mode 2Bh in automap_session).
        if(machine_->peek(dungeon::game_mode)!=dungeon::dungeon_mode)return;
        game::DungeonSample sample{machine_->peek(dungeon::floor),machine_->peek(dungeon::position),
            static_cast<std::uint8_t>(machine_->peek(dungeon::facing)&3),{}};
        for(unsigned i=0;i<sample.layout.size();++i)sample.layout[i]=machine_->peek(static_cast<std::uint16_t>(dungeon::layout+i));
        tracker_->observe(sample);
        walk_floor_=sample.floor;
        log({MapEvent::Kind::sample,machine_->cycles(),sample.floor,sample.cell,sample.facing});
    } else if(pc==dungeon::after_save.address) {
        // 00:1D2B just wrote the used flag through HL. Hash the actual
        // slot, including when it is identical to another saved game.
        const auto flag=machine_->cpu().hl.uint16_value;
        if(flag>=0x8201 && flag<=0x8205) {
            const unsigned slot=flag-0x8200;
            observed_save_.emplace(slot,SaveTime{saved_block_digest(machine_->memory().cartridge_ram(),slot),std::time(nullptr)});
        }
        auto digest=automap_digest(block());
        store_.stage_automap(digest,tracker_->exploration());
        log({MapEvent::Kind::stage,machine_->cycles(),0,0,0,std::move(digest)});
    } else if(pc==dungeon::after_load.address) {
        auto digest=automap_digest(block());
        const auto* saved=store_.automap_record(digest);
        if(saved)tracker_->replace(*saved); else tracker_->reset();
        log({MapEvent::Kind::replace,machine_->cycles(),0,0,0,std::move(digest),saved!=nullptr});
    } else if(pc==dungeon::after_new_game.address) {
        tracker_->reset();
        log({MapEvent::Kind::reset,machine_->cycles()});
    } else if(pc==dungeon::pass_end.address) {
        // Between two walking passes the mode stays 0Bh (0Ah on a reload);
        // anything else means the party left the dungeon.
        const auto mode=machine_->peek(dungeon::game_mode);
        if(mode!=dungeon::dungeon_mode && mode!=dungeon::dungeon_load_mode && tracker_->leave())
            log({MapEvent::Kind::leave,machine_->cycles()});
    }
}
std::optional<std::string> FrameDriver::choose_options(const game::Options& options) {
    if(options_restricted())return "Settings cannot change while recording.";
    if(auto error=store_.choose(options,machine_->memory().cartridge_ram()))return error;
    chosen_=options;return {};
}
std::optional<std::string> FrameDriver::choose_options(const game::Options& options,AutomapMode automap,WidescreenMode widescreen) {
    return choose_options(options,automap,widescreen,store_.interface_preference());
}
std::optional<std::string> FrameDriver::choose_options(const game::Options& options,AutomapMode automap,WidescreenMode widescreen,
                                                      InterfaceMode interface_preference) {
    if(options_restricted())return "Settings cannot change while recording.";
    // Enhanced chosen in an Options hold: its storage exists before the save.
    if(menu_active_)try { prepare_clean(interface_preference==InterfaceMode::enhanced); }
    catch(const std::exception& e) { return std::string("Cannot prepare the Enhanced interface: ")+e.what(); }
    if(auto error=store_.choose(options,automap,widescreen,interface_preference,machine_->memory().cartridge_ram()))return error;
    chosen_=options;automap_=automap;return {};
}
std::optional<std::string> FrameDriver::choose_options(const game::Options& options,AutomapMode automap) {
    if(options_restricted())return "Settings cannot change while recording.";
    if(auto error=store_.choose(options,automap,machine_->memory().cartridge_ram()))return error;
    chosen_=options;automap_=automap;return {};
}
bool FrameDriver::request_menu(HostMenu purpose) {
    // One request per frame: a second (Options and the map pressed together)
    // never replaces the first.
    if (original_only_ || menu_active_ || menu_request_ || machine_->peek(0xc212) ||
        machine_->peek(0xc204) || machine_->peek(0xc205)) return false;
    auto wait=exploration_wait_;
    if (!wait && walking_update_ && machine_->cpu().sp.uint16_value<=exploration_sp_) {
        // A four-member party often ends the frame inside the post-wait
        // object draw. The call must still be on this walking pass's stack.
        const auto caller=machine_->peek(exploration_sp_) | (machine_->peek(exploration_sp_+1)<<8);
        if (caller==0x0b17 || caller==0x0b1a) wait=0x0b14;
    }
    if (!wait) return false;
    if (purpose==HostMenu::map && (!automap_enabled() || *wait!=game::dungeon::sample.address ||
        machine_->peek(game::dungeon::floor)>=game::dungeon::floor_count)) return false;
    if (machine_->peek(0xc202)!=(*wait==0x0b14 ? 9 : 11)) return false;
    if (*wait==0x0b14 && machine_->peek(0xc265)) return false;
    menu_request_=wait;requested_purpose_=purpose;
    return true;
}
void FrameDriver::speed(unsigned value) {
    if(value!=1 && value!=2 && value!=4)throw std::invalid_argument("Invalid speed.");
    speed_=original_only_ ? 1 : value;
    if(tempo_audio_)tempo_audio_->speed(speed_);
    if(fm_audio_)fm_audio_->speed(speed_,machine_->cycles());
}
void FrameDriver::set_clean_background(bool on) {
    on=on && !options_restricted();
    if (on==clean_enabled_) return;
    if (on) {
        // Storage prepared before a Save starts afresh, as a new one would.
        if (!clean_ && prepared_clean_) { clean_=std::move(prepared_clean_);clean_->reset(*machine_); }
        else if (!clean_) clean_=allocate_clean();
        else clean_->reseed(*machine_);
    }
    clean_enabled_=on;
    machine_->set_video_observer(on ? clean_.get() : nullptr);
    // Keep the already published picture until the next frame observer.
}
void FrameDriver::set_widescreen(bool on) {
    if(on && !options_restricted()) { if(!wide_) { wide_=std::make_unique<WideView>(rom_);wide_rom_=rom_.get(); } }
    else wide_.reset();
}
const TranslationVariant* FrameDriver::current_translation() const {
    if (japanese_) return &japanese_data_->text;
    if (!translation_pack_ || !script_) return nullptr;
    return translation_pack_->script(*script_);
}
bool FrameDriver::native_retro_scene() const {
    const auto mode=machine_->peek(0xc202)&31;
    return (mode<=3 && !opening_) || mode==16 || mode==17 || credits_;
}
bool FrameDriver::render_retro(std::span<std::uint32_t> pixels,const WidePicture* wide) {
    const auto* frame=clean_frame();
    if (!frame) return false;
    const retro::ScopedJapaneseFont japanese_font(retro_shown_.language==PlayLanguage::japanese ? &japanese_data_->font : nullptr);
    if (retro_shown_.translator_card && retro_shown_.translation) {
        // The credits of the script shown, in its configuration language.
        const auto script=retro_shown_.translation->script;
        render_credits_card(pixels,script,language_choice(script_choice(script)).screens.value_or(Language::english));
        return true;
    }
    if (retro_shown_.native) {
        centre_pixels(pixels,frame->native,nullptr);
        return true;
    }
    centre_pixels(pixels,frame->background,nullptr);
    // The scrolling VDP masks its leftmost tile column. WideView reconstructs
    // it alongside the outside bands. Keep those eight pixels on a wide map.
    const bool caption=retro_shown_.opening_caption && retro_shown_.translation;
    const bool japanese_caption=caption && retro_shown_.language==PlayLanguage::japanese;
    if (caption && !japanese_caption)
        retro::render_opening_caption(pixels,*retro_shown_.translation);
    if (wide) for (int y=0;y<192;++y) for (int x=0;x<8;++x)
        pixels[y*256+x]=rgb((*wide)[y*wide_width+wide_centre_x+x]);
    const retro::Cartridge data(*frame->state.rom,frame->state.ram,retro_shown_.translation);
    const retro::FieldMotion field(data,frame->window_table,retro_shown_.windows.battle(data));
    if (!japanese_caption && !field.visible() && !retro_shown_.windows.paced_dialogue() && !retro_shown_.windows.open.any() &&
        !retro_shown_.windows.field_rows && !retro_shown_.windows.question_rows.visible() &&
        !retro_shown_.windows.stock_rows.visible() && !retro_shown_.windows.money_rows.visible() &&
        !retro_shown_.windows.menu_motion_visible() && retro_shown_.text.lines.empty()) return true;
    retro_layer_.assign(pixels.size(),0);
    if (japanese_caption) retro::render_opening_caption(retro_layer_,*retro_shown_.translation);
    if (retro_shown_.windows.question_rows.visible() || retro_shown_.windows.stock_rows.visible() ||
        retro_shown_.windows.show(retro::Window::saves))
        retro_shown_.windows.capture_window_arrows(data,frame->window_table);
    retro::render(retro_layer_,data,retro_shown_.windows,retro_shown_.text,retro_shown_.language,field);
    for (std::size_t i=0;i<pixels.size();++i) {
        const auto color=retro_layer_[i];
        if (!color) continue;
        // Black and white follow the same two palette entries as the ROM
        // font. Interpolate the helper colours between them at scan time.
        const auto palette=frame->palette[i];
        if (palette==(63u<<6)) { pixels[i]=color; continue; }
        const auto ink=rgb(palette>>6), paper=rgb(palette&63);
        std::uint32_t result=0xff000000;
        for (unsigned shift:{0u,8u,16u}) {
            const int lo=(paper>>shift)&255, hi=(ink>>shift)&255;
            const int shade=(color>>shift)&255;
            result|=static_cast<std::uint32_t>((lo*(255-shade)+hi*shade+127)/255)<<shift;
        }
        pixels[i]=result;
    }
    return true;
}
void FrameDriver::clear_retro_windows(bool battle_ended) {
    retro_text_.clear_dialogue();
    retro_windows_={};
    retro_windows_.set_battle_ended(battle_ended);
}
// The Enhanced interface follows the game's windows and text from the
// entries of their routines (bank 0).
std::optional<std::uint16_t> FrameDriver::observe_enhanced_entry(std::uint16_t pc) {
    if (pc==0x00af) {
        retro_windows_.field_rows.reset();
        const auto mode=machine_->peek(0xc202)&31;
        // Scene-load, title and name-entry dispatches rebuild the screen
        // without always closing earlier windows or dialogues. No
        // battle spans a load: an encounter byte still set here is
        // left from a finished fight (the dungeon keeps it until the
        // field menu opens) or announces one whose windows open later.
        if (mode<=2 || mode==4 || mode==8 || mode==10 || mode==12 || mode==14 || mode==16 || mode>=18)
            clear_retro_windows(machine_->peek(0xc29d)!=0);
    }
    if (pc==0x05f4) opening_=true;
    if (pc==0x00af && machine_->peek(0xc202)!=3) opening_=false;
    if (pc==0x0085) reset_retro();
    if (pc==0x3d36 || pc==0x3d47 || pc==0x3d4e) clear_retro_windows(true);
    if (!native_retro_scene()) {
        if (pc==0x36ef) {
            retro_windows_.clear_dialogue();
            retro_text_.clear_dialogue();
        }
        if (game::retro_window_entry(pc)) {
            retro_windows_.observe(*machine_,pc);
            if (tracker_ && (pc==0x39a5 || pc==0x39b1))
                retro_windows_.save_times=store_.slot_save_times(machine_->memory().cartridge_ram());
        }
        const retro::ScopedJapaneseFont japanese_font(japanese_ ? &japanese_data_->font : nullptr);
        if (auto resume=retro_text_.observe(*machine_,pc,retro_windows_)) return resume;
    }
    return std::nullopt;
}

// Randomizer: the session's calls (a companion's join, 00:16F1) start a
// bank-0 routine by redirecting the PC, and the machine does not show a
// redirected entry to the hook. The Enhanced interface is shown it here, as
// if the game had called it.
std::uint16_t FrameDriver::enter_rando_routine(std::uint16_t routine) {
    if (effective_interface()==InterfaceMode::enhanced && !machine_->depth())
        if (auto resume=observe_enhanced_entry(routine)) return *resume;
    return routine;
}

void FrameDriver::reset_retro() {
    opening_=opening_caption_=credits_=credits_ending_=false;credit_frames_=0;
    retro_text_.reset();
    retro_windows_={};
    retro_next_={};
}
FrameOutput FrameDriver::run(const FrameInput& input,bool last_in_batch) {
    FrameInput rando_input=input;
    if(rando_) {
        ++rando_frames_;
        const bool buttons=input.pads[0].one || input.pads[0].two;
        if(rando_current_) {
            // A note (a hint too) stays up until a press that starts after it
            // has been up half a second, which the game does not see, or for
            // 30 seconds; then the next one comes, if any (maintainer, 2026-12-06).
            if(buttons && !rando_buttons_held_ && rando_frames_>=rando_notice_from_+30) { rando_current_.reset(); rando_swallow_=true; }
            else if(rando_frames_>=rando_notice_until_) rando_current_.reset();
        }
        rando_buttons_held_=buttons;
        if(rando_swallow_) {
            if(buttons) { rando_input.pads[0].one=rando_input.pads[0].two=false; }
            else rando_swallow_=false;
        }
        if(!rando_current_ && !rando_call_ && !rando_notices_.empty()) {
            auto next=std::move(rando_notices_.front()); rando_notices_.pop_front();
            rando_current_=std::move(next.text); rando_sticky_=true; rando_notice_from_=rando_frames_;
            rando_notice_until_=rando_frames_+30*60;
        }
    }
    if(stopped_)throw std::logic_error("The game stopped; the session cannot continue.");
    std::optional<std::string> audio_error=std::move(fm_error_);
    fm_error_.reset();
    auto fm_failure=[&](const std::exception& error) {
        fm_audio_.reset();
        audio_error=std::string("FM unavailable until power cycle; using PSG: ")+error.what();
    };
    auto audio_failure=[&](const std::exception& error) {
        tempo_audio_.reset();audio_failed_=true;
        audio_error=std::string("Normal-tempo audio unavailable; accelerated audio is muted until power cycle: ")+error.what();
    };
    // Milestone 14: a hook can run inside a nested interrupt delivery (the
    // sound update at 0C:8043 runs in every interrupt, some of them inside a
    // segment). There it must be passive: Machine refuses a changed register,
    // PC, stack, ROM or registry; this refuses the rest (pads, RAM and the
    // host's menu state). The hooks that change the game watch main-program
    // addresses, which never run at depth.
    auto top_level=[&](const char* what) {
        if(machine_->depth())
            throw std::logic_error(std::string("The host's ")+what+" was reached inside a nested interrupt delivery.");
    };
    Machine::Hook hook=[&](std::uint16_t pc,Memory::Mapping mapping)->std::optional<std::uint16_t> {
        if (pc==0x0055 && mapping==Memory::Mapping{Memory::Kind::rom,0}) [[likely]] {
            auto& memory=machine_->memory();
            const auto sp=machine_->cpu().sp.uint16_value;
            if (memory.mapping(sp).kind==Memory::Kind::ram &&
                memory.mapping(static_cast<std::uint16_t>(sp+1)).kind==Memory::Kind::ram) {
                const auto ret=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
                // The first drop wait (01:6640) precedes the floor change.
                // Stop showing the old floor as soon as the fall begins.
                if(ret==0x6643)walk_floor_.reset();
                walking_update_=false;
                if (menu_request_ && ret!=*menu_request_) menu_request_.reset();
                if(ret==0x0b14 || ret==0x0f48) { exploration_wait_=ret;exploration_sp_=sp; }
                else exploration_wait_.reset();
            }
            // Remember cursor: while the remembered menu's selection is on,
            // its choice is kept.
            if (cursor_key_ && !machine_->depth() && machine_->peek(0xc268)==0xff)
                cursor_memory_[*cursor_key_]=machine_->peek(0xc26b);
            return {};
        }
        // Remember cursor (an option): the cursor loop (00:2D51) sets the
        // choice (C26B) to the first line before its first wait; the item
        // list's loop (00:2DA5) takes the one its opening (00:34EB) set. For
        // the menus below, the host puts back the choice they were left on
        // (at most the last line, C26E): for 00:2D51 it does the loop's
        // start itself and resumes at its wait (00:2D60); for the item list
        // it sets the choice, on the list's opening only (not after a page
        // turn, 00:2E37). Shops, the hospital and church, yes or no, save
        // slots and the title keep the original first line.
        if ((pc==0x2d51 || pc==0x2da5 || pc==0x34eb) && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() &&
            store_.remember_cursor_preference()) {
            if (pc==0x34eb) item_list_opening_=true;
            else {
                const auto sp=machine_->cpu().sp.uint16_value;
                const auto back=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
                const auto by=[&](std::uint16_t member) { return (std::uint32_t{back}<<8)|machine_->peek(member); };
                std::optional<std::uint32_t> key;
                switch (back) {
                case 0x1c02:                                    // the field menu's commands
                case 0x21e7:                                    // an item's action
                case 0x1ca4: case 0x1d50: case 0x2346: case 0x26f1:              // a member, on the map
                case 0x1ab5: case 0x1ae2: case 0x1e32: case 0x20c7:              // a member or target (00:3682)
                    key=std::uint32_t{back}<<8; break;
                case 0x1d93: key=by(0xc2c2); break;             // spells, by the member casting
                case 0x10a9: case 0x1a1c: key=by(0xc267); break; // battle commands and spells, by the member acting
                case 0x350f: if (pc==0x2da5 && item_list_opening_) key=std::uint32_t{back}<<8; break;   // the items
                }
                if (pc==0x2da5) item_list_opening_=false;
                cursor_key_=key;
                if (key) if (const auto kept=cursor_memory_.find(*key); kept!=cursor_memory_.end()) {
                    top_level("menu cursor");
                    auto& memory=machine_->memory();
                    const auto choice=std::min<std::uint8_t>(kept->second,machine_->peek(0xc26e));
                    memory.write(0xc26b,choice);
                    if (pc==0x2d51) {
                        memory.write(0xc268,0xff); memory.write(0xc26c,0); memory.write(0xc26d,0);
                        auto& cpu=machine_->cpu();
                        cpu.hl.uint16_value=0; cpu.af.uint8_values.at_1=0; cpu.af.uint8_values.at_0=0x44;   // as its xor a leaves them
                        return std::uint16_t{0x2d60};
                    }
                }
            }
        }
        // Hover button (an option): on a world map (area below 4), buttons 1
        // and 2 reach the field menu through 00:3BC2's dispatch, which returns
        // to 00:3BC5. On foot (C29E not zero, as the item asks) with the
        // Hovercraft in the bag, the game's boarding search (01:76C1) runs
        // first, but only its two tries on the side the party faces; aboard,
        // its getting-out search (01:7732) the same way. Its ret comes back here: found, the transport byte is set
        // as the item sets it (00:2307, 00:21AD) and the menu's ret to 3BC5 is
        // made; not found, what the search changed is put back and the menu
        // opens as before.
        if (pc==0x1be1 && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() &&
            (hover_trip_ || store_.hover_button_preference())) {
            auto& memory=machine_->memory();
            auto& cpu=machine_->cpu();
            const auto sp=cpu.sp.uint16_value;
            const auto back=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
            if (hover_trip_ && hover_trip_->sp==sp) {
                top_level("hover button");
                const auto trip=*hover_trip_;
                hover_trip_.reset();
                if (!cpu.af.uint8_values.at_1) {
                    memory.write(0xc30e,trip.boarding ? 8 : 0);
                    memory.write(0xc2d8,0xff);
                    cpu.sp.uint16_value=static_cast<std::uint16_t>(sp+2);
                    return back;
                }
                memory.write(0xffff,trip.slot2);
                memory.write(0xc2e5,trip.tile);
                cpu.af.uint16_value=trip.af; cpu.bc.uint16_value=trip.bc; cpu.de.uint16_value=trip.de; cpu.hl.uint16_value=trip.hl;
            } else if (!hover_trip_ && back==0x3bc5 && memory.mapping(0x3bc5)==Memory::Mapping{Memory::Kind::rom,0} &&
                       memory.mapping(0x76c4)==Memory::Mapping{Memory::Kind::rom,1} &&
                       machine_->peek(0xc202)==0x0d && machine_->peek(0xc308)<4) {
                // The side faced, 0 up, 1 right, 2 down, 3 left, as getting
                // out counts it: from the frame byte the button kept in C2D7,
                // the Hovercraft's 4-7 (01:5A70), on foot a walker's standing
                // pose (the tables at 01:5A13, 5A27, 5A3B: Alis and Odin, Myau,
                // Noah).
                const auto vehicle=machine_->peek(0xc30e);
                const auto frame=machine_->peek(0xc2d7);
                int facing=-1;
                if (vehicle==8) facing=frame&3;
                else switch (frame) {
                case 0x01: case 0x05: facing=0; break;
                case 0x0c: case 0x0b: case 0x0f: facing=1; break;
                case 0x00: facing=2; break;
                case 0x09: case 0x08: case 0x0e: facing=3; break;
                }
                bool hovercraft=false;
                const unsigned count=std::min<unsigned>(machine_->peek(0xc4e2),24);
                for (unsigned k=0;k<count;++k) hovercraft|=machine_->peek(static_cast<std::uint16_t>(0xc4c0+k))==0x22;
                std::optional<std::uint16_t> search;
                std::uint8_t start=0;
                if (facing<0) {}
                else if (vehicle==8) { search=0x773e; start=static_cast<std::uint8_t>(facing*6); }
                else if (vehicle==0 && hovercraft && machine_->peek(0xc29e)) { search=0x76c4; start=static_cast<std::uint8_t>(facing*12); }
                if (search) {
                    top_level("hover button");
                    hover_trip_=HoverTrip{sp,vehicle==0,cpu.af.uint16_value,cpu.bc.uint16_value,cpu.de.uint16_value,cpu.hl.uint16_value,
                                          machine_->peek(0xffff),machine_->peek(0xc2e5)};
                    cpu.bc.uint16_value=static_cast<std::uint16_t>(0x0200|start);
                    const auto top=static_cast<std::uint16_t>(sp-2);
                    memory.write(top,0xe1); memory.write(static_cast<std::uint16_t>(top+1),0x1b);
                    cpu.sp.uint16_value=top;
                    return *search;
                }
            }
        }
        // Door keys (an option): in a dungeon, buttons 1 and 2 open a plain
        // door ahead and open the field menu on anything else (01:6802; the
        // menu's call returns to 01:681A, a ret). When the door ahead is a
        // closed locked door and the bag holds the Dungeon Key or the Miracle
        // Key, or a closed magic door and it holds the Miracle Key, the menu
        // is replaced by the door's opening (01:681B) with the value the key
        // would have given it (C = 3 locked, 4 magic; 00:2511, 00:269E); its
        // ret reaches 01:681A as the menu's would have.
        if (pc==0x1be1 && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() && store_.door_keys_preference()) {
            auto& memory=machine_->memory();
            const auto sp=machine_->cpu().sp.uint16_value;
            const auto back=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
            if (back==0x681a && memory.mapping(0x681a)==Memory::Mapping{Memory::Kind::rom,1}) {
                const auto facing=static_cast<unsigned>(machine_->peek(game::dungeon::facing)&3);
                const auto step=static_cast<std::int8_t>(machine_->peek(static_cast<std::uint16_t>(0x6c06+facing*16+game::dungeon::ahead)));
                const auto cell=static_cast<std::uint8_t>(machine_->peek(game::dungeon::position)+step);
                const auto value=machine_->peek(static_cast<std::uint16_t>(game::dungeon::layout+cell));
                bool dungeon_key=false, miracle_key=false;
                const unsigned count=std::min<unsigned>(machine_->peek(0xc4e2),24);
                for (unsigned k=0;k<count;++k) {
                    const auto item=machine_->peek(static_cast<std::uint16_t>(0xc4c0+k));
                    dungeon_key|=item==0x2d; miracle_key|=item==0x3e;
                }
                const unsigned kind=value&0x07;
                std::uint8_t opening=0;
                if (!(value&0x80) && kind==5 && (dungeon_key || miracle_key)) opening=3;
                if (!(value&0x80) && kind==6 && miracle_key) opening=4;
                if (opening) {
                    top_level("door key");
                    auto& cpu=machine_->cpu();
                    cpu.bc.uint16_value=static_cast<std::uint16_t>((cpu.bc.uint16_value&0xff00)|opening);
                    return std::uint16_t{0x681b};
                }
            }
        }
        // Randomizer: a message starting through 01:575A may be a hint
        // person's telling, which repeats their hint.
        if (rando_ && pc==0x575a && mapping==Memory::Mapping{Memory::Kind::rom,1} && !machine_->depth())
        {
            MachineRam ram(*machine_);
            rando_->heard(machine_->cpu().hl.uint16_value,ram);
        }
        if (effective_interface()==InterfaceMode::enhanced && !machine_->depth() &&
            mapping==Memory::Mapping{Memory::Kind::rom,1}) {
            if (pc==0x525f && !(machine_->cpu().af.uint8_values.at_0&0x40)) retro_text_.trader_refusal();
            if (pc==0x436c) opening_caption_=true;
            // Keep the Japanese caption covering the native text until the
            // fade has finished and the next layout is ready to be drawn.
            if (pc==(japanese_ ? 0x46bf : 0x4380)) opening_caption_=false;
            if (pc==0x45dd) credits_=true;
            if (pc==0x4668) credits_ending_=credits_;
            if (pc==0x4676) {
                if (credits_ending_ && script_) credit_frames_=8*60;
                credits_=credits_ending_=false;
            }
            if (pc==0x467f || pc==0x6939) clear_retro_windows(pc==0x6939);
        }
        if (effective_interface()==InterfaceMode::enhanced && !machine_->depth() &&
            mapping==Memory::Mapping{Memory::Kind::rom,0})
            if (auto resume=observe_enhanced_entry(pc)) return resume;
        if(tracker_ && mapping==Memory::Mapping{Memory::Kind::rom,0})track(pc);
        if(fm_audio_)try {
            if(mapping==Memory::Mapping{Memory::Kind::rom,12}) {
                if(pc==0x8043)fm_audio_->begin_tick(machine_->cycles());
                if(pc==0x82ef) {
                    const auto external=sound_request_ && *sound_request_==machine_->peek(0xc004)
                        ? sound_request_ : std::nullopt;
                    fm_audio_->consume(machine_->cycles(),external);
                }
            } else if(mapping==Memory::Mapping{Memory::Kind::rom,0}) {
                if(pc==0x02ed) { fm_audio_->initialize(machine_->cycles());sound_request_.reset(); }
                if(pc==0x02f5)fm_audio_->silence(machine_->cycles());
            }
        } catch(const std::exception& error) {fm_failure(error);}
        if(!original_only_ && !audio_failed_)try {
            if(pc==0x8043 && mapping==Memory::Mapping{Memory::Kind::rom,12}) {
                if(tempo_audio_)tempo_audio_->update(machine_->cycles(),0x80);
                else if(speed_>1) {
                    tempo_audio_=std::make_unique<TempoAudio>(*machine_);tempo_audio_->speed(speed_);
                    tempo_consumed_tick_=true; // FM still observes the original dispatch.
                }
            } else if(tempo_audio_) {
                if(pc==0x82ef && mapping==Memory::Mapping{Memory::Kind::rom,12}) {
                    if(!tempo_consumed_tick_ && sound_request_ && *sound_request_==machine_->peek(0xc004))
                        tempo_audio_->request(machine_->cycles(),*sound_request_);
                    tempo_consumed_tick_=false;
                } else if(mapping==Memory::Mapping{Memory::Kind::rom,0}) {
                    if(pc==0x02ed) {tempo_audio_->initialize(machine_->cycles());sound_request_.reset();}
                    if(pc==0x02f5)tempo_audio_->silence(machine_->cycles());
                }
            }
        } catch(const std::exception& error) {audio_failure(error);}
        if(pc==0x82ef && mapping==Memory::Mapping{Memory::Kind::rom,12})sound_request_.reset();
        auto& cpu=machine_->cpu(); auto& memory=machine_->memory();
        const auto sp=cpu.sp.uint16_value;
        // This token describes the currently executing native field wait, not
        // merely a game mode. It remains valid while its frame IRQ is nested.
        if (pc==0x00af && mapping==Memory::Mapping{Memory::Kind::rom,0}) walking_update_=false;
        if (pc==0x0085 && mapping==Memory::Mapping{Memory::Kind::rom,0}) {
            exploration_wait_.reset();menu_request_.reset();walking_update_=false;
            if (clean_enabled_ && clean_->shown()) clean_->reseed(*machine_);
        }
        if (pc==0x0055 && mapping==Memory::Mapping{Memory::Kind::rom,0} &&
            memory.mapping(sp).kind==Memory::Kind::ram && memory.mapping(static_cast<std::uint16_t>(sp+1)).kind==Memory::Kind::ram) {
            const auto ret=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
            walking_update_=false;
            if (menu_request_ && ret!=*menu_request_) menu_request_.reset();
            if(ret==0x0b14 || ret==0x0f48) { exploration_wait_=ret;exploration_sp_=sp; }
            else exploration_wait_.reset();
        }
        const bool walking_return=exploration_wait_ && pc==*exploration_wait_ &&
            mapping==Memory::Mapping{Memory::Kind::rom,0} && sp==static_cast<std::uint16_t>(exploration_sp_+2);
        if (walking_return) {
            walking_update_=pc==0x0b14;
            exploration_wait_.reset();
        }
        if (menu_active_ && menu_closing_ && pc==0x2d93 && mapping==Memory::Mapping{Memory::Kind::rom,0} &&
            (machine_->peek(0xc205)&0x10)) {
            top_level("menu cancel");
            menu_cancel_seen_=true;
            machine_->set_pad(0,{});
        }
        if (rando_call_ && pc==rando_return_ && sp==rando_caller_.sp.uint16_value && mapping==Memory::Mapping{Memory::Kind::rom,0} &&
            !rando_calls_.empty()) {
            // A step returned and another follows: it is called from the same
            // wait.
            top_level("randomizer step");
            const auto call=rando_calls_.front(); rando_calls_.pop_front();
            for(const auto& [address,value]:call.pokes) memory.write(address,value);
            const auto lo=static_cast<std::uint16_t>(sp-2),hi=static_cast<std::uint16_t>(sp-1);
            memory.write(lo,pc&0xff);memory.write(hi,pc>>8);cpu.sp.uint16_value=lo;
            cpu.hl.uint16_value=call.hl; cpu.ix_iy[1].uint16_value=call.iy;
            return enter_rando_routine(call.routine);
        }
        if (rando_call_ && pc==rando_return_ && sp==rando_caller_.sp.uint16_value && mapping==Memory::Mapping{Memory::Kind::rom,0}) {
            // The last routine returned: the wait resumes as it was, with the
            // bank the routines changed (00:17BA selects bank 3, the text
            // selects bank 12) put back.
            top_level("randomizer return");
            cpu.af=rando_caller_.af;cpu.bc=rando_caller_.bc;cpu.de=rando_caller_.de;cpu.hl=rando_caller_.hl;
            cpu.af_=rando_caller_.af_;cpu.bc_=rando_caller_.bc_;cpu.de_=rando_caller_.de_;cpu.hl_=rando_caller_.hl_;
            cpu.ix_iy[0]=rando_caller_.ix_iy[0];cpu.ix_iy[1]=rando_caller_.ix_iy[1];cpu.memptr=rando_caller_.memptr;cpu.q=rando_caller_.q;
            memory.write(static_cast<std::uint16_t>(sp-2),rando_stack_[0]);memory.write(static_cast<std::uint16_t>(sp-1),rando_stack_[1]);
            memory.write(0xffff,rando_bank_);
            // A press during the session's call is the session's, not the
            // game's: the pad bytes go back to what they were, as after a
            // host menu, so it does not start a conversation.
            memory.write(0xc204,rando_pads_[0]);memory.write(0xc205,rando_pads_[1]);
            rando_call_=false;
        }
        // A gift or buried item asks 00:282E whether the party carries its item
        // before giving it. Where the spot is already done for good (the flute's
        // spot marked searched, Laerma's torch taken), the seed answers "not carried" so
        // the item comes anyway: the routine returns at once with Z clear and
        // HL, B as its search leaves them.
        if (rando_ && pc==rando::party::carry_check && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() &&
            !rando_call_ && !menu_active_) {
            const auto back=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
            const MachineRam ram(*machine_);
            if (rando_->give_anyway(ram,back,cpu.af.uint8_values.at_1)) {
                top_level("randomizer gives anyway");
                cpu.af.uint8_values.at_0=static_cast<std::uint8_t>(cpu.af.uint8_values.at_0&~0x40);
                cpu.hl.uint16_value=static_cast<std::uint16_t>(rando::party::inventory+rando::party::inventory_slots);
                cpu.bc.uint8_values.at_1=0;
                cpu.sp.uint16_value=static_cast<std::uint16_t>(sp+2);
                return back;
            }
        }
        // Randomizer: a story gift or a dungeon seller adds its item with
        // 00:279F after the person's own words, which name the original item.
        // In a seed a note names the item that arrives (C2C4, what 00:279F
        // stores); the game runs on untouched. A chest, a buried item and a
        // shop list already name the item in the game's own text.
        if (rando_ && pc==0x279f && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() && !rando_call_ && !menu_active_) {
            const auto back=static_cast<std::uint16_t>(machine_->peek(sp)|(machine_->peek(static_cast<std::uint16_t>(sp+1))<<8));
            if (back!=0x2948 && back!=0x28c2 && back!=0x2c22) {
                const MachineRam ram(*machine_);
                if (auto note=rando_->received(ram,machine_->peek(rando::party::current_item),language_==Language::portuguese))
                    rando_notices_.push_back({std::move(*note),false});
            }
        }
        // Randomizer: a shop will not sell an item the party already
        // carries and can never give up. The answer becomes button 1, leaving
        // the list (the shop's own goodbye, no money taken), and the
        // session's notice says why.
        if (rando_ && pc==rando::party::shop_choice && mapping==Memory::Mapping{Memory::Kind::rom,0} && !machine_->depth() &&
            !rando_call_ && !menu_active_ && !(cpu.bc.uint16_value&rando::party::leave_list)) {
            const MachineRam ram(*machine_);
            if (auto notice=rando_->refused_purchase(ram,machine_->peek(cpu.hl.uint16_value),language_==Language::portuguese)) {
                top_level("randomizer refused sale");
                cpu.bc.uint16_value=static_cast<std::uint16_t>(cpu.bc.uint16_value|rando::party::leave_list);
                rando_notices_.push_back({std::move(*notice),false});
            }
        }
        if (menu_active_ && pc==menu_return_ && sp==menu_caller_.sp.uint16_value && mapping==Memory::Mapping{Memory::Kind::rom,0}) {
            top_level("menu return");
            cpu.af=menu_caller_.af;cpu.bc=menu_caller_.bc;cpu.de=menu_caller_.de;cpu.hl=menu_caller_.hl;
            cpu.af_=menu_caller_.af_;cpu.bc_=menu_caller_.bc_;cpu.de_=menu_caller_.de_;cpu.hl_=menu_caller_.hl_;
            cpu.ix_iy[0]=menu_caller_.ix_iy[0];cpu.ix_iy[1]=menu_caller_.ix_iy[1];cpu.memptr=menu_caller_.memptr;cpu.q=menu_caller_.q;
            memory.write(0xc204,menu_saved_[0]);memory.write(0xc205,menu_saved_[1]);
            memory.write(0xc800,menu_saved_[2]);memory.write(0xc900,menu_saved_[3]);
            memory.write(static_cast<std::uint16_t>(sp-2),menu_saved_[4]);memory.write(static_cast<std::uint16_t>(sp-1),menu_saved_[5]);
            machine_->set_pad(0,{});
            menu_active_=menu_closing_=menu_cancel_seen_=false;
            // Publish the interface and the cartridge language at the same verified return.
            effective_interface_=resolve_interface(store_.interface_preference(),script_,original_only_,japanese_);
            if (clean_enabled_!=(effective_interface_==InterfaceMode::enhanced)) {
                reset_retro();
                set_clean_background(effective_interface_==InterfaceMode::enhanced);
            }
            if(pending_language_) {
                const auto index=pending_language_->cartridge==Language::english ? 0u : 1u;
                if (rom_!=language_roms_[index]) machine_->replace_rom(*replacements_[index]);
                rom_=language_roms_[index];
                install_language(*pending_language_);
                pending_language_.reset();++language_changes_;
                // The shared registration path is version independent and
                // reads through Machine. Keep its effective rates, counters
                // and verifier, as well as the audio/map/tracker instances.
            }
            prepared_clean_.reset(); // unused: the hold ended without needing it
        }
        if (menu_request_ && pc==*menu_request_ && walking_return) {
            top_level("menu request");
            menu_request_.reset();
            const auto lo=static_cast<std::uint16_t>(sp-2),hi=static_cast<std::uint16_t>(sp-1);
            bool stack_room=sp>=0xc080 && sp<=0xfffb;
            for(unsigned depth=1;stack_room && depth<=128;++depth)
                stack_room=memory.mapping(static_cast<std::uint16_t>(sp-depth)).kind==Memory::Kind::ram;
            // The map's floor is checked with the rest of the admission, before
            // anything is held (request_menu already refused floor 61 or more).
            if (stack_room && memory.mapping(lo).kind==Memory::Kind::ram && memory.mapping(hi).kind==Memory::Kind::ram &&
                lo<0xfffc && hi<0xfffc && sp==static_cast<std::uint16_t>(exploration_sp_+2) &&
                (requested_purpose_!=HostMenu::map || machine_->peek(game::dungeon::floor)<game::dungeon::floor_count) &&
                machine_->peek(0xc202)==(pc==0x0b14 ? 9 : 11) &&
                (pc!=0x0b14 || !machine_->peek(0xc265)) &&
                !machine_->peek(0xc212) && !machine_->peek(0xc204) && !machine_->peek(0xc205)) {
                walking_update_=false;
                menu_caller_=cpu;menu_return_=pc;
                menu_saved_={machine_->peek(0xc204),machine_->peek(0xc205),machine_->peek(0xc800),machine_->peek(0xc900),machine_->peek(lo),machine_->peek(hi)};
                if(requested_purpose_==HostMenu::map) {
                    // Built once from the state at the wait, before the native
                    // field menu runs (it changes nothing the view reads).
                    map_view_=current_map();
                }
                memory.write(lo,pc&0xff);memory.write(hi,pc>>8);cpu.sp.uint16_value=lo;
                menu_active_=true;menu_closing_=menu_cancel_seen_=false;menu_purpose_=requested_purpose_;
                return 0x1be1;
            }
        }
        // Randomizer: the seed's deliveries, at the same proven wait as a
        // host menu, never while one is requested or open.
        if (rando_ && walking_return && !rando_call_ && !menu_active_ && !menu_request_ &&
            sp==static_cast<std::uint16_t>(exploration_sp_+2) && machine_->peek(0xc202)==(pc==0x0b14 ? 9 : 11) &&
            (pc!=0x0b14 || !machine_->peek(0xc265)) && !machine_->peek(0xc212) && !machine_->peek(0xc204) && !machine_->peek(0xc205)) {
            MachineRam ram(*machine_);
            const auto lo=static_cast<std::uint16_t>(sp-2),hi=static_cast<std::uint16_t>(sp-1);
            bool stack_room=sp>=0xc080 && sp<=0xfffb;
            for(unsigned depth=1;stack_room && depth<=64;++depth)
                stack_room=memory.mapping(static_cast<std::uint16_t>(sp-depth)).kind==Memory::Kind::ram;
            if (stack_room) {
                // Companions are named as the game names them now.
                std::array<std::string,3> names;
                if(const auto* t=current_translation(); t && t->players.size()==4)
                    for(unsigned k=0;k<3;++k) names[k]=t->players[k+1].name;
                else for(unsigned k=0;k<3;++k) {
                    for(unsigned c=0;c<4;++c) {
                        const char ch=static_cast<char>(machine_->peek(static_cast<std::uint16_t>(0x31bf+4*k+c)));
                        if(ch>='A' && ch<='Z') names[k]+=c ? static_cast<char>(ch-'A'+'a') : ch;
                    }
                    if(names[k].empty()) names[k]=std::array{"Myau","Odin","Noah"}[k];
                }
                rando_->set_companion_names(std::move(names));
                {
                    std::string leader;
                    if(const auto* t=current_translation(); t && t->players.size()==4) leader=t->players[0].name;
                    else for(unsigned c=0;c<4;++c) {
                        const char ch=static_cast<char>(machine_->peek(static_cast<std::uint16_t>(0x31bb+c)));
                        if(ch>='A' && ch<='Z') leader+=c ? static_cast<char>(ch-'A'+'a') : ch;
                    }
                    rando_->set_leader_name(leader.empty() ? "Alis" : leader);
                }
                auto result=rando_->service(ram,language_==Language::portuguese,rando_frames_);
                for(auto& notice:result.notices) rando_notices_.push_back({std::move(notice),false});
                for(auto& hint:result.hints) rando_notices_.push_back({std::move(hint),true});
                if (!result.calls.empty()) {
                    top_level("randomizer call");
                    walking_update_=false;
                    rando_caller_=cpu;rando_return_=pc;rando_call_=true;
                    rando_stack_={machine_->peek(lo),machine_->peek(hi)};
                    rando_pads_={machine_->peek(0xc204),machine_->peek(0xc205)};
                    rando_bank_=memory.banks()[2];
                    rando_calls_.assign(result.calls.begin()+1,result.calls.end());
                    const auto& call=result.calls.front();
                    for(const auto& [address,value]:call.pokes) memory.write(address,value);
                    memory.write(lo,pc&0xff);memory.write(hi,pc>>8);cpu.sp.uint16_value=lo;
                    cpu.hl.uint16_value=call.hl; cpu.ix_iy[1].uint16_value=call.iy;
                    return enter_rando_routine(call.routine);
                }
            }
        }
        if(options_pending() && pc==0x00af && mapping==Memory::Mapping{Memory::Kind::rom,0}) { top_level("options activation");activate(chosen_); }
        return {};
    };
    auto supplied=effective_interface()==InterfaceMode::enhanced ? retro_text_.input(rando_input,machine_->peek(0xc212)!=0) : rando_input;
    if (credit_frames_) supplied={};
    if(menu_active_ || menu_request_) { supplied={}; if(menu_closing_ && !menu_cancel_seen_)supplied.pads[0].one=true; }
    Machine::WriteObserver sound_writes;
    if (fm_audio_ || (!original_only_ && !audio_failed_ && (tempo_audio_ || speed_>1))) {
        sound_writes=[&](std::uint16_t address,std::uint8_t value) {
            if((address&0x1fff)!=4 || machine_->memory().mapping(address).kind!=Memory::Kind::ram)return;
            // The writer's bank: inside a body the register file's PC is the
            // boundary PC (the instruction being rendered), written at every
            // instruction boundary of an exact body.
            const auto writer=machine_->memory().mapping(machine_->cpu().pc.uint16_value);
            // The driver's own fades and acknowledgements belong to its own clock.
            // Only external writes create a request to relay, even if the byte did
            // not change. A later internal write can consume/discard that request.
            if(writer==Memory::Mapping{Memory::Kind::rom,12})sound_request_.reset();
            else sound_request_=value;
        };
    }
    // Milestone 14: run_frame may return after the step that crosses the
    // frame end (a C++ segment, with any interrupt handled inside it). Every
    // hand-off of the frame is taken at the frame observer, the first
    // instruction boundary at or after the frame end, where the original's
    // frame ends (and where run_frame returned before milestone 14): what
    // the player hears and sees, the end of a menu request and the save.
    std::vector<PsgWrite> writes;
    PsgSamples samples{};
    std::optional<PsgSamples> playback;
    unsigned playback_period=Psg::sample_cycles;
    std::optional<Memory> saved;
    const Machine::FrameObserver at_frame=[&] {
        if (clean_enabled_) clean_->capture(*machine_);
        else clean_.reset();
        if(wide_) {
            // A language swap earlier in this frame: the view reads the new
            // image from this capture on (its reset drops the old anchor). A
            // swap after the frame end is the next frame's, as it was.
            if(rom_.get()!=wide_rom_) { wide_->replace_rom(rom_);wide_rom_=rom_.get(); }
            wide_->capture(*machine_);
        }
        if (effective_interface()==InterfaceMode::enhanced) {
            // Saving into an empty slot leaves the field Save command at
            // 00:1D41 for the naming screen (mode 10h) without closing the
            // slot window or the dialogue: the naming screen replaces the
            // whole picture. main's fix (8c72d50) forgets them when the
            // frame wait runs in that mode; until it does, they must not be
            // drawn over the naming screen either.
            if ((machine_->peek(0xc202)&31)==16) {
                retro_text_.reset();
                retro_windows_={};
            }
            retro_shown_=std::move(retro_next_);
            if (retro_shown_.windows.include_early_dialogue_row(retro_windows_,machine_->cycles())) {
                // The border can reach the beam before the next snapshot.
                // Use its final layout without exposing letters from a later scan.
                retro_shown_.text={};
                retro_shown_.text.lines.resize(retro_text_.view().lines.size());
            }
            retro_shown_.windows.include_early_menu_rows(retro_windows_,machine_->cycles());
            if (last_in_batch) retro_text_.presented(retro_shown_.text);
            retro_next_={retro_windows_,retro_text_.view(),play_,native_retro_scene(),current_translation(),credit_frames_!=0,opening_caption_};
            if (credit_frames_) --credit_frames_;
        }
        writes=machine_->take_psg_writes();
        samples=machine_->take_samples();
        if(tempo_audio_)try {playback=tempo_audio_->finish(machine_->cycles());}
            catch(const std::exception& error) {audio_failure(error);}
        if(fm_audio_)try {
            auto fm=fm_audio_->finish(machine_->cycles(),prefer_fm_);
            if(prefer_fm_) {
                playback=std::move(fm);
                playback_period=Fm::sample_cycles;
            }
        } catch(const std::exception& error) {fm_failure(error);}
        // An unsuccessful request never opens later: a wait reached after the
        // frame end belongs to the next frame.
        menu_request_.reset();
        // The save file holds the cartridge RAM as it is at the frame end; a
        // write after it is the next frame's. The dirty flag is the host's
        // bookkeeping (like the sound queues taken above), not game state.
        if(observed_save_ || machine_->memory().cartridge_ram_dirty() || store_.flush_pending()) {
            latch_save_time();
            saved=machine_->memory();machine_->memory().clear_cartridge_ram_dirty();
        }
        if(frame_probe_)frame_probe_(*machine_);
    };
    try { machine_->run_frame(supplied,routines_,hook,sound_writes,at_frame,true); }
    catch(const std::exception& error) {
        // Planning decision 6: an error of the engine stops the game. The
        // save keeps the cartridge RAM of the last frame end (this frame's,
        // if its frame observer was reached, else the last one not yet
        // written); what the stopped frame wrote after it is not saved.
        stopped_=error.what();
        if(saved)unwritten_=std::move(saved);
        throw;
    }
    if(!playback && speed_>1)playback=PsgSamples{};
    std::optional<std::string> save_error;
    if(saved) {
        save_error=store_.flush(*saved);
        // A frame-end image the store could not write yet (a failed write
        // waiting for its retry) is kept for a stop before the next one.
        if(saved->cartridge_ram_dirty() || store_.flush_pending() || store_.save_times_pending())
            unwritten_=std::move(saved);
        else unwritten_.reset();
    }
    return {std::move(writes),std::move(samples),std::move(save_error),std::move(playback),std::move(audio_error),playback_period};
}
void FrameDriver::latch_save_time() {
    if(!observed_save_)return;
    store_.stage_save_time(observed_save_->first,std::move(observed_save_->second));
    observed_save_.reset();
}
// The two exits save different points on purpose (review R3 L3). A normal
// exit (or a power cycle) saves the machine as it is: the last frame end plus
// what the segment crossing that frame end wrote after it, writes the original
// makes at the start of the next frame, never undone, so the save is a later
// consistent point of the same run. A stop saves the image of the last frame
// end instead, since the stopped frame did not complete.
std::optional<std::string> FrameDriver::flush() {
    if(!stopped_) {
        latch_save_time();
        return store_.flush(machine_->memory(),true);
    }
    return unwritten_ ? store_.flush(*unwritten_,true) : std::nullopt;
}
std::optional<std::string> FrameDriver::power_cycle() {
    if(stopped_)throw std::logic_error("The game stopped; the session cannot continue.");
    if(menu_active_ || menu_request_)return "Power cycle is unavailable while a host menu is open.";
    auto error=flush();
    if(store_.save_times_pending())unwritten_=machine_->memory();
    else unwritten_.reset();
    reset_retro();
    retro_shown_={};
    machine_=std::make_unique<Machine>(rom_,machine_->memory().cartridge_ram());
    walk_floor_.reset();walking_update_=false;exploration_wait_.reset();menu_request_.reset();menu_active_=menu_closing_=menu_cancel_seen_=false;
    tempo_audio_.reset();audio_failed_=tempo_consumed_tick_=false;sound_request_.reset();speed_=1;
    reset_fm();
    if(tracker_) { tracker_->reset();log({MapEvent::Kind::reset,0}); }
    if(wide_)wide_->reset();
    if(options_pending())activate(chosen_);
    effective_interface_=resolve_interface(store_.interface_preference(),script_,original_only_,japanese_);
    set_clean_background(effective_interface_==InterfaceMode::enhanced);
    if (clean_enabled_) {
        clean_->reset(*machine_);
        machine_->set_video_observer(clean_.get());
    } else clean_.reset();
    return error;
}
}
