// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "hw/cpu.h"
#include "hw/memory.h"
#include <bitset>
#include <array>
#include <compare>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace psmodern {
class Machine;

struct RoutineEntry {
    unsigned bank;
    std::uint16_t address;
    auto operator<=>(const RoutineEntry&) const = default;
};
// Reasons a segment refuses a call at its entry: the state is one its body
// does not render, and the run stops with UnhandledState naming the segment
// and the reason (there is no processor core to run the original instead).
// For an exact segment (see RegisteredRoutine::exact) irq, nmi, ei_delay and
// interrupt_delay never apply, and frame means only that the estimated bound
// does not fit in one frame: the uncertain path of a state guard (or a sprite
// slice on the wrong port). guard: the segment's explicit entry guard
// (RegisteredRoutine::guard) does not hold (milestone 14 review R2). The
// names keep the transition's word "fallback" for the census columns.
enum class RoutineFallback : unsigned { irq, nmi, frame, ei_delay, interrupt_delay,
    halted, unmapped_stack, mapper_write, guard, count };
inline constexpr std::array<std::string_view,static_cast<unsigned>(RoutineFallback::count)>
    routine_fallback_names{"irq","nmi","frame","ei_delay","interrupt_delay","halted","unmapped_stack","mapper_write","guard"};
// The engine met a state no rendered code handles: an address where no
// segment begins, a segment refusing its entry state (RoutineFallback), or an
// interrupt response other than IM 1. Nothing runs in its place: the program
// stops the game with this message (app FrameDriver).
class UnhandledState : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// The instruction a rendered final (or other renderer of milestone 14) renders,
// declared for the test-side opcode check (review H4): the byte at the
// instruction's address, after the `prefix` byte when it is not 0, must equal
// `value` under `mask`. The program itself never evaluates a pattern: only a
// check installed by the tests (Machine::set_opcode_check) reads it.
struct OpcodePattern {
    std::uint8_t prefix, value, mask;
    static constexpr OpcodePattern exactly(std::uint8_t value) { return {0,value,0xff}; }
    static constexpr OpcodePattern prefixed(std::uint8_t prefix, std::uint8_t value) { return {prefix,value,0xff}; }
};
// A state a body cannot render, met inside the body (an explicit in-body guard,
// review R2): the live run stops with this error naming the segment and the
// guard. The estimating run of the same body usually meets the state first;
// the segment then refuses its entry (reason frame).
class GuardFailure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
// cpp_calls counts the calls the body ran; fallback_calls the calls refused at
// the entry (each stopped the run), by reason in reasons. irq/nmi_deliveries
// count interrupts accepted at an instruction boundary inside this segment's
// body, abandoned the calls left by a Reset at depth, unused_sync the calls of
// a segment not declared exact whose body registered a register sync.
struct RoutineCounters {
    std::uint64_t cpp_calls=0, fallback_calls=0;
    std::array<std::uint64_t,static_cast<unsigned>(RoutineFallback::count)> reasons{};
    std::uint64_t irq_deliveries=0, nmi_deliveries=0, abandoned=0, unused_sync=0;
    std::uint64_t fallback(RoutineFallback reason) const { return reasons.at(static_cast<unsigned>(reason)); }
};

// The kinds of a segment's last instruction, which its body renders like any
// other (milestone 14): returned, a returning instruction; core_final, any
// other last instruction (the name is the transition's, when the core ran
// it); copy_repeat, the last transfer of an LDIR slice; output_repeat, the
// last write of an OTIR slice.
enum class RoutineExit : unsigned { returned, core_final, copy_repeat, output_repeat };
// One bounded section of a forward block copy. A zero count represents 65536.
constexpr unsigned copy_iterations(std::uint16_t count) {
    return count && count<16 ? count : 16;
}
constexpr unsigned copy_duration(std::uint16_t remaining,unsigned count) {
    return count*21-(remaining==count ? 5 : 0);
}
inline constexpr unsigned max_inherited_stack=8;
inline constexpr std::uint16_t max_exit_after=16384;
// Interrupt-mask changes can terminate an ordinary segment (EI or DI as the
// declared last instruction).
enum class InterruptMask : std::uint8_t { none, disable=0xF3, enable=0xFB };
enum class SeedTarget : std::uint8_t { work_ram, cartridge_ram, sprite_shadow_zero };
struct SegmentExit {
    RoutineExit kind;
    std::uint16_t address;
    // SP before the final instruction minus the entry SP, in bytes (even).
    // Negative: words the segment pushed and holds across its final
    // instruction; positive: inherited words it popped.
    std::int8_t stack=0;
    // core_final only: the final instruction is JP cc,nn, JR cc,e or DJNZ,
    // and nothing else.
    bool conditional=false;
    // core_final only: taken at the first arrival with at least this many
    // cycles elapsed since entry (a loop exit); 0 is the first arrival.
    std::uint16_t after=0;
    InterruptMask interrupt_mask=InterruptMask::none;
    // The last instruction is LD (FFFC),A, selecting cartridge RAM.
    bool cartridge_control=false;
    std::optional<std::uint16_t> wram_seed{};
    SeedTarget seed_target=SeedTarget::work_ram;
    // LD (HL),1 publishes a save in a consecutive range of cartridge flags.
    struct FlagRange {
        std::uint16_t first,last;
        bool operator==(const FlagRange&) const = default;
    };
    std::optional<FlagRange> cartridge_flags{};
    // The reset code's LD SP,nn, and RETN.
    bool reset_stack=false;
    bool return_from_nmi=false;
    // The last instruction may finish in the next frame: dialogue LD BC,nn,
    // or an opted-in scene LDIR slice (Machine::block_copy_frame_cycles).
    bool native_frame_tail=false;
    // Exact slot-2 bank store before masking interrupts for the dialogue upload.
    bool window_bank_store=false;
    // Number of consecutive OUTI instructions ending in this last write.
    unsigned sprite_outputs=0;
    struct MapperImmediate {
        std::uint16_t address;
        std::uint8_t value;
        bool operator==(const MapperImmediate&) const = default;
    };
    std::optional<MapperImmediate> mapper_immediate{};
    // An exit is identified by kind and address; the other fields are its
    // properties. same_declaration compares every field.
    bool operator==(const SegmentExit& other) const { return kind==other.kind && address==other.address; }
    bool same_declaration(const SegmentExit& other) const {
        return *this==other && stack==other.stack && conditional==other.conditional && after==other.after &&
               interrupt_mask==other.interrupt_mask && cartridge_control==other.cartridge_control &&
               wram_seed==other.wram_seed && seed_target==other.seed_target && cartridge_flags==other.cartridge_flags &&
               reset_stack==other.reset_stack && return_from_nmi==other.return_from_nmi &&
               native_frame_tail==other.native_frame_tail && window_bank_store==other.window_bank_store &&
               sprite_outputs==other.sprite_outputs &&
               mapper_immediate==other.mapper_immediate;
    }
};
// A segment of the rewritten routine `unit`. An empty exit list (only from the
// three-argument add) cannot end a call: every body names a declared exit.
// single_instruction: the segment is exactly its final instruction at the
// entry (no instruction boundary inside it).
inline constexpr unsigned max_scratch_stack=16;
struct SegmentSpec {
    RoutineEntry unit;
    std::vector<SegmentExit> exits;
    bool slot2_mapper=false;
    unsigned scratch_stack=0;
    bool single_instruction=false;
    // Bytes above the entry SP that belong to the unit (pushed by an earlier
    // segment): even, at most max_inherited_stack except the fixed IRQ return. Dispatch refuses the call
    // when any of them is unmapped or on the mapper registers.
    unsigned inherited_stack=0;
    // The host observes this entry before admission. After a redirect the
    // segment at the destination runs, with no second hook call.
    bool observe_entry=false;
};

struct RegisteredRoutine;
// Thrown through suspended bodies when an interrupt handler running at depth
// reaches the reset code (00:0000 or 00:0084, whose next instruction loads
// SP): the interrupted bodies are never resumed. Deliberately not derived
// from std::exception, so that no `catch (const std::exception&)` swallows
// it; only the top-level Machine::step catches it.
struct RoutineAbandoned {};

// A capability for one call of a segment's body (defined in machine/machine.h
// where Machine is complete so hot bus operations inline without
// cross-header undefined-inline declarations).
class RoutineContext;

// An explicit entry guard (milestone 14 review R2): the machine states the
// body renders exactly. A state outside them stops the run (UnhandledState,
// reason guard, counted) with a message naming the segment and `name`. The
// predicate must only read the machine.
struct EntryGuard {
    std::string_view name;
    std::function<bool(const Machine&)> holds;
};

struct RegisteredRoutine {
    using Bound = std::function<std::uint64_t(const Machine&)>;
    using Body = std::function<void(RoutineContext&)>;
    Bound bound;
    Body body;
    SegmentSpec spec;
    RoutineCounters counters;
    // An exact body registers a RoutineContext::RegisterSync for its whole
    // run, so interrupts and frame ends are taken at its instruction
    // boundaries; its admission ignores the irq, nmi, frame (except an
    // uncertain bound) and ei_delay windows. Single-instruction segments
    // are exact too: they have no boundary inside.
    bool exact=false;
    // The exit the last completed call took (test instrumentation).
    std::optional<SegmentExit> last_exit;
    // Calls that ended at each declared exit (RoutineContext::finish), by
    // index in spec.exits.
    std::vector<std::uint64_t> rendered{};
    // The explicit entry guard, if the segment has one.
    std::optional<EntryGuard> guard{};
    // The source file that registered the segment (tooling: conversion
    // sheets, ownership, the per-file census). Not part of the behaviour.
    std::string_view origin{};
    // Direct function pointer when body is stateless (avoids std::function).
    void (*fast_body)(RoutineContext&)=nullptr;
    bool can_dispatch_leaf() const {
        return exact && !guard && unchanged_direct_body() &&
            (spec.exits.empty() || (!spec.exits.front().sprite_outputs &&
                spec.exits.front().kind!=RoutineExit::copy_repeat));
    }
    bool unchanged_direct_body() const {
        const auto fn=body.target<void(*)(RoutineContext&)>();
        return fn && *fn==fast_body;
    }
};

// Machine-wide census of one registry's runs (milestone 14): how the engine
// meets interrupts and frame ends.
struct TransitionCensus {
    // Interrupts accepted at a top-level boundary, at a boundary of a nested
    // handler between segments, or inside a body (also per segment).
    std::uint64_t top_irq=0, top_nmi=0, nested_irq=0, nested_nmi=0, body_irq=0, body_nmi=0;
    std::uint64_t abandoned=0, frames=0;
    // Steps the test scaffolding ran (Machine::set_scaffold_step): always 0
    // in the program, which has none.
    std::uint64_t scaffold_steps=0;
    // Longest top-level step (nested handlers included) and the largest
    // distance by which run_frame returned after its frame target.
    std::uint64_t max_step=0, max_overshoot=0;
    RoutineEntry max_step_entry{}, max_overshoot_entry{};
};

// Host-owned instrumentation: deliberately absent from Machine and its copies.
class RoutineRegistry {
public:
    RoutineRegistry()=default;
    RoutineRegistry(const RoutineRegistry& other);
    RoutineRegistry& operator=(const RoutineRegistry& other);
    RoutineRegistry(RoutineRegistry&& other);
    // A rebuild while a body is suspended (pinned) keeps the old entries alive
    // until the outermost dispatch ends.
    RoutineRegistry& operator=(RoutineRegistry&& other);
    // `where` records the registering source file (RegisteredRoutine::origin).
    void add(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body,
             std::source_location where=std::source_location::current());
    // A body that registers a RoutineContext::RegisterSync (the kits' run()).
    template<class F>
    void add_exact(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, F&& body,
                   std::source_location where=std::source_location::current()) {
        void (*fn)(RoutineContext&)=nullptr;
        if constexpr (std::is_convertible_v<std::decay_t<F>, void(*)(RoutineContext&)>)
            fn=static_cast<void(*)(RoutineContext&)>(body);
        add_exact_impl(entry,std::move(spec),std::move(bound),fn ? RegisteredRoutine::Body(fn) : RegisteredRoutine::Body(std::forward<F>(body)),where,0,fn);
    }
    // The same with a fixed cycle bound (e.g. single-instruction joining segments).
    template<class F>
    void add_exact(RoutineEntry entry, SegmentSpec spec, std::uint64_t fixed_bound, F&& body,
                   std::source_location where=std::source_location::current()) {
        void (*fn)(RoutineContext&)=nullptr;
        if constexpr (std::is_convertible_v<std::decay_t<F>, void(*)(RoutineContext&)>)
            fn=static_cast<void(*)(RoutineContext&)>(body);
        add_exact_fixed_impl(entry,std::move(spec),fixed_bound,fn ? RegisteredRoutine::Body(fn) : RegisteredRoutine::Body(std::forward<F>(body)),where,fn);
    }
    // The same with an explicit entry guard (see EntryGuard).
    template<class F>
    void add_exact(RoutineEntry entry, SegmentSpec spec, EntryGuard guard, RegisteredRoutine::Bound bound,
                   F&& body, std::source_location where=std::source_location::current()) {
        void (*fn)(RoutineContext&)=nullptr;
        if constexpr (std::is_convertible_v<std::decay_t<F>, void(*)(RoutineContext&)>)
            fn=static_cast<void(*)(RoutineContext&)>(body);
        add_exact_guarded_impl(entry,std::move(spec),std::move(guard),std::move(bound),fn ? RegisteredRoutine::Body(fn) : RegisteredRoutine::Body(std::forward<F>(body)),where,fn);
    }
    bool empty() const { return routines_.empty(); }
    RegisteredRoutine* find(RoutineEntry entry) {
        if (entry.bank>=32u || entry.address>=0xc000u) return nullptr;
        if (entry.bank==0 && entry.address<0x4000u)
            return bank0_ ? (*bank0_)[entry.address] : nullptr;
        return find_hashed(entry);
    }
    const RegisteredRoutine* find(RoutineEntry entry) const {
        if (entry.bank>=32u || entry.address>=0xc000u) return nullptr;
        if (entry.bank==0 && entry.address<0x4000u)
            return bank0_ ? (*bank0_)[entry.address] : nullptr;
        return find_hashed(entry);
    }
    struct IdlePollLoop {
        RoutineEntry first{}, last{};
        std::vector<RoutineEntry> entries{};
        // Game-provided predicate: returns true only when repeating the loop
        // performs identical side-effect-free iterations until the next
        // hardware event, supplying the cycle and opcode-fetch count per loop.
        bool (*can_skip)(const Machine&, std::uint64_t& iter_cycles, std::uint64_t& iter_fetches)=nullptr;
    };
    void set_idle_poll_loop(IdlePollLoop loop);
    const std::optional<IdlePollLoop>& idle_poll_loop() const { return idle_poll_loop_; }
    const auto& entries() const { return routines_; }
    bool may_observe(std::uint16_t pc) const { return observed_pcs_[pc]; }
    TransitionCensus& census() { return census_; }
    const TransitionCensus& census() const { return census_; }
    // Changes whenever the set of routines changes (add, assignment).
    std::uint64_t generation() const { return generation_; }
private:
    friend class Machine;
    RegisteredRoutine* find_bank0(std::uint16_t address) const {
        return (bank0_ && address<0x4000u) ? (*bank0_)[address] : nullptr;
    }
    struct HashSlot {
        std::uint32_t key=0xffffffffu;
        RegisteredRoutine* value=nullptr;
    };
    RegisteredRoutine* find_hashed(RoutineEntry entry) const {
        if (hash_.empty()) return nullptr;
        const std::uint32_t key=(static_cast<std::uint32_t>(entry.bank)<<16)|entry.address;
        const std::size_t mask=hash_.size()-1;
        std::size_t idx=((key*2654435761u)>>16)&mask;
        for (;;) {
            const auto k=hash_[idx].key;
            if (k==key) return hash_[idx].value;
            if (k==0xffffffffu) return nullptr;
            idx=(idx+1)&mask;
        }
    }
    void index_routine(RoutineEntry entry, RegisteredRoutine* routine);
    void rebuild_index();
    void add_exact_impl(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body,
                        std::source_location where, std::uint64_t fixed_bound, void (*fast_body)(RoutineContext&));
    void add_exact_fixed_impl(RoutineEntry entry, SegmentSpec spec, std::uint64_t fixed_bound, RegisteredRoutine::Body body,
                              std::source_location where, void (*fast_body)(RoutineContext&));
    void add_exact_guarded_impl(RoutineEntry entry, SegmentSpec spec, EntryGuard guard, RegisteredRoutine::Bound bound,
                                RegisteredRoutine::Body body, std::source_location where, void (*fast_body)(RoutineContext&));
    void insert(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body, bool exact,
                std::optional<EntryGuard> guard, std::source_location where, std::uint64_t fixed_bound=0,
                void (*fast_body)(RoutineContext&)=nullptr);
    void validate(RoutineEntry entry, const SegmentSpec& spec) const;
    void pin() { ++pinned_; }
    void unpin() { if (!--pinned_ && !retired_.empty()) [[unlikely]] retired_.clear(); }
    std::map<RoutineEntry,RegisteredRoutine> routines_;
    std::unique_ptr<std::array<RegisteredRoutine*,0x4000>> bank0_;
    std::vector<HashSlot> hash_;
    std::size_t hash_count_=0;
    std::bitset<65536> observed_pcs_;
    std::optional<IdlePollLoop> idle_poll_loop_;
    TransitionCensus census_;
    std::uint64_t generation_=0;
    unsigned pinned_=0;
    std::vector<std::map<RoutineEntry,RegisteredRoutine>> retired_;
};
}

// Keep RoutineContext usable by clients that include the registry header alone.
#include "machine/machine.h"
