// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "machine/console.h"
#include "machine/routines.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace psmodern {
// The engine: the console running the game's registered C++ segments. It has
// no processor core (milestone 14): every instruction is rendered by a
// segment's body, and interrupts are accepted in C++ at every instruction
// boundary: between segments and, for an exact segment, inside its body,
// where the handler runs by nested dispatch and the body resumes after it.
// A state no rendered code handles (an address with no segment, a segment
// refused at its entry, an interrupt response other than IM 1) stops the run
// with UnhandledState; nothing runs in its place.
class Machine : public Console {
public:
    using Hook = std::function<std::optional<std::uint16_t>(std::uint16_t, Memory::Mapping)>;
    // One instruction boundary as the engine reaches it: the PC of the next
    // instruction, the nesting depth of interrupt deliveries inside bodies,
    // whether it lies inside a body (or before its final instruction), and
    // whether the previous instruction was rendered by a body (its Q is then
    // not rendered yet: Part 0b of milestone 14 adds it).
    struct Boundary {
        std::uint16_t pc;
        unsigned depth;
        bool in_body;
        bool rendered;
    };
    // Test instrumentation: called at every instruction boundary where the
    // register file holds the whole state (top level, nested handlers, and
    // inside exact bodies), once per boundary. It must not change the machine.
    using BoundaryObserver = std::function<void(const Boundary&)>;
    // Called exactly once per run_frame, at the first instruction boundary at
    // or after the frame target, at any depth, with the registers synced: the
    // state the reference emulator is sampled in. It must not change the
    // machine (taking PSG writes or samples is allowed), copy it or run it.
    using FrameObserver = std::function<void()>;
    explicit Machine(std::shared_ptr<const Memory::Rom> rom, Memory::CartridgeRam ram = {})
        : Console(std::move(rom),ram) {}
    // A Machine is a value only at top level: copying one from inside a
    // nested delivery (an observer at depth) is refused.
    Machine(const Machine& other);
    Machine& operator=(const Machine& other);
    // One top-level step: an interrupt response, or one segment with every
    // handler delivered inside it.
    std::uint64_t step(const Hook& hook = {}, RoutineRegistry* routines = nullptr);
    std::uint64_t step(RoutineRegistry& routines, const Hook& hook = {}) { return step(hook,&routines); }
    // Runs steps until the first top-level boundary at or after the next
    // frame target and returns how far past the target it stopped.
    std::uint64_t run_frame(const FrameInput& next_input, RoutineRegistry* routines = nullptr, const Hook& hook = {},
                            const WriteObserver& writes = {}, const FrameObserver& frame = {}, bool idempotent_idle_hook = false);
    std::uint64_t run_frame(const FrameInput& input, RoutineRegistry& routines, const Hook& hook = {},
                            const WriteObserver& writes = {}, const FrameObserver& frame = {}, bool idempotent_idle_hook = false) {
        return run_frame(input,&routines,hook,writes,frame,idempotent_idle_hook);
    }
    enum class StopReason : std::uint8_t { reached_pc, left_bank, cycle_limit };
    StopReason run_until_pc(std::uint16_t stop_pc, RoutineRegistry& routines,
                            std::uint64_t max_cycles, unsigned expected_rom_bank);
    unsigned block_copy_cycles() const;
    unsigned block_copy_frame_cycles() const;
    unsigned video_register_output_cycles() const;
    // Instrumentation, never copied; the observer must outlive its use.
    void set_boundary_observer(const BoundaryObserver* observer) { boundary_observer_=observer; }
    using FastBoundaryFn = void (*)(void*, const Boundary&);
    void set_fast_boundary_observer(FastBoundaryFn fn, void* context, bool in_body=true, bool ignores_idle=false) {
        fast_boundary_=fn; fast_boundary_ctx_=context;
        fast_boundary_in_body_=in_body; fast_boundary_ignores_idle_=ignores_idle;
    }
    // Test-side opcode check of the renderers (review H4): called with the
    // address and declared pattern of every rendered instruction that declares
    // one (RoutineContext::expect_opcode). The program installs none, so it
    // never reads an opcode to decide anything. Never copied.
    using OpcodeCheck = std::function<void(const Machine&, std::uint16_t, OpcodePattern)>;
    void set_opcode_check(const OpcodeCheck* check) { opcode_check_=check; }
    const OpcodeCheck* opcode_check() const { return opcode_check_; }
    using FastOpcodeFn = void (*)(void*, const Machine&, std::uint16_t, OpcodePattern);
    struct FastOpcodeCache {
        const std::uint64_t* table=nullptr;
        std::size_t mask=0;
        const std::uint8_t* rom_data=nullptr;
        std::uint64_t* checks=nullptr;
    };
    void set_fast_opcode_check(FastOpcodeFn fn, void* context) { fast_opcode_=fn; fast_opcode_ctx_=context; }
    void set_fast_opcode_cache(const FastOpcodeCache* cache) { fast_opcode_cache_=cache; }
    bool has_opcode_check() const { return fast_opcode_!=nullptr || opcode_check_!=nullptr; }
    unsigned depth() const { return depth_; }
    // Test scaffolding (milestone 14). The program installs none and links no
    // processor core, so for it an address where no segment begins, a
    // interrupt response other than IM 1, or a prefix resumption
    // stops the run (UnhandledState). Only the test oracle provides a step
    // (oracle::native_step, the pinned core on the register file), which the
    // mechanism tests install for the parts of their authored programs they
    // do not render (callers, idle loops, handlers). Process-wide; every use
    // is counted in the registry's census (scaffold_steps), and the game's
    // probes and checkpoint runs require that count to stay zero.
    // With `with_registry` false the scaffolding serves only steps given no
    // registry (or an empty one): an original run with no rewritten code, as
    // the game's tests use for comparison, where the scaffolding then takes
    // the whole step, interrupt responses included (the engine's arbitration
    // is not used, so the reference matches oracle::NativeMachine); a step
    // with routines registered still stops at unrendered code.
    using ScaffoldStep = std::uint64_t (*)(Machine&);
    static void set_scaffold_step(ScaffoldStep step, bool with_registry) { scaffold_step_=step; scaffold_with_registry_=with_registry; }
    static ScaffoldStep scaffold_step() { return scaffold_step_; }
    static bool scaffold_with_registry() { return scaffold_with_registry_; }
private:
    friend class RoutineContext;
    bool run_routine(RoutineRegistry& routines, Memory::Mapping mapping, RegisteredRoutine* routine);
    // An instruction boundary inside a body (or before its final): observers,
    // then arbitration and nested delivery until no interrupt is due.
    void body_boundary(RoutineContext& context, std::uint16_t at, bool synced);
    void observe_boundary(std::uint16_t pc, bool in_body, bool rendered);
    bool body_address_observed(std::uint16_t address) const;
    bool accepts_in_cpp(Acceptance kind) const;
    std::uint64_t accept(Acceptance kind, bool late_nmi);
    // Runs the handler accepted at `at` by nested dispatch until it returns
    // there; throws RoutineAbandoned when it reaches the reset code.
    void deliver(Acceptance kind, bool late_nmi, std::uint16_t at);
    void record_step(RoutineRegistry* routines, std::uint64_t start, std::uint16_t pc, Memory::Mapping mapping);
    [[noreturn]] void unhandled(std::uint16_t pc, const std::string& what) const;
    std::uint64_t routine_window() const;
    // Transient engine state; none of it is copied.
    unsigned depth_=0;
    const Hook* active_hook_=nullptr;
    RoutineRegistry* active_routines_=nullptr;
    const BoundaryObserver* boundary_observer_=nullptr;
    FastBoundaryFn fast_boundary_=nullptr;
    void* fast_boundary_ctx_=nullptr;
    bool fast_boundary_in_body_=true;
    bool fast_boundary_ignores_idle_=false;
    const OpcodeCheck* opcode_check_=nullptr;
    FastOpcodeFn fast_opcode_=nullptr;
    void* fast_opcode_ctx_=nullptr;
    const FastOpcodeCache* fast_opcode_cache_=nullptr;
    const FrameObserver* frame_observer_=nullptr;
    std::uint64_t frame_target_=0;
    bool frame_observed_=true;
    std::uint64_t observed_cycle_=~std::uint64_t{0};
    static ScaffoldStep scaffold_step_;
    static bool scaffold_with_registry_;
    std::uint64_t scaffold(RoutineRegistry* routines, std::uint64_t start, std::uint16_t pc, bool unsampled_nmi,
                           const std::string& what, const Hook* hook=nullptr);
};

// A capability for one call of a segment's body. Bus operations must follow the
// original path's order. Port offsets are absolute offsets from this call's
// entry cycle, in the body's own time (see elapsed()).
class RoutineContext {
public:
    class RegisterSync {
    public:
        virtual void store(Z80& cpu) const = 0;
        virtual void load(const Z80& cpu) = 0;
        virtual std::uint8_t* q_register() { return nullptr; }
    protected:
        ~RegisterSync()=default;
    };
    class SyncScope {
    public:
        SyncScope(RoutineContext& context, RegisterSync& sync)
            : context_(context), previous_(context.sync_), previous_q_(context.q_) {
            context.sync_=&sync;
            context.q_=sync.q_register();
            if (!context.exact_) [[unlikely]] ++context.routine_.counters.unused_sync;
        }
        ~SyncScope() {
            context_.sync_=previous_;
            context_.q_=previous_q_;
        }
        SyncScope(const SyncScope&)=delete;
        SyncScope& operator=(const SyncScope&)=delete;
    private:
        RoutineContext& context_;
        RegisterSync* previous_;
        std::uint8_t* previous_q_;
    };
    RoutineContext(const RoutineContext&)=delete;
    RoutineContext& operator=(const RoutineContext&)=delete;
    Z80& cpu() { active(); return machine_.cpu_; }
    std::uint64_t elapsed() const { return machine_.cycles()-entry_-nested_cycles_; }
    void advance(std::uint64_t cycles) {
        bus();
        const auto el=elapsed();
        if (!delivered_) [[likely]] {
            if (el>bound_ || cycles>bound_-el) [[unlikely]] throw_bound_exceeded();
        } else if (cycles>runaway_cap() || el>runaway_cap()-cycles) [[unlikely]] {
            throw_bound_exceeded();
        }
        machine_.advance(cycles);
    }
    std::uint8_t read(std::uint16_t address) { bus(); return machine_.read(address); }
    void write(std::uint16_t address, std::uint8_t value) {
        bus();
        if (address<0xfffc) [[likely]] { machine_.write(address,value); return; }
        write_mapper(address,value);
    }
    std::uint8_t fetch_opcode(std::uint16_t address) {
        bus();
        if (spec_.single_instruction) [[unlikely]] return fetch_single(address);
        if (machine_.cycles()!=instruction_start_) {
            instruction_start_=machine_.cycles();
            if (exact_ && sync_ && !machine_.depth_ &&
                !machine_.boundary_observer_ &&
                !machine_.sampled_int_ &&
                !(machine_.cpu_.request & (Z80::request_nmi|Z80::request_int|Z80::request_reject_nmi)) &&
                (machine_.frame_observed_ || machine_.cycle_<machine_.frame_target_) &&
                (!checking_opcodes_ || !machine_.body_address_observed(address))) [[likely]] {
                machine_.cpu_.pc.uint16_value=address;
                if (machine_.fast_boundary_ && machine_.fast_boundary_in_body_) {
                    sync_->store(machine_.cpu_);
                    machine_.cpu_.int_line=0;
                    if (machine_.cycle_!=machine_.observed_cycle_) {
                        machine_.observed_cycle_=machine_.cycle_;
                        machine_.fast_boundary_(machine_.fast_boundary_ctx_,{address,0,true,true});
                    }
                }
            } else {
                machine_.body_boundary(*this,address,false);
            }
            if (has_remap_) [[unlikely]] code_stays_mapped(address);
            previous_q_=q_ ? *q_ : machine_.cpu_.q;
            if (q_) *q_=0; else machine_.cpu_.q=0;
            const auto value=machine_.read(address);
            machine_.cpu_.data.uint8_array[0]=value;
            instruction_fetches_=1;
            auto& r=machine_.cpu_.r;
            r=static_cast<std::uint8_t>((r&0x80)|((r+1)&0x7f));
            ++machine_.opcode_fetches_;
            return value;
        }
        if (!instruction_fetches_) {
            if (has_remap_) [[unlikely]] code_stays_mapped(address);
            previous_q_=q_ ? *q_ : machine_.cpu_.q;
        }
        if (q_) *q_=0; else machine_.cpu_.q=0;
        const auto value=machine_.read(address);
        auto& data=machine_.cpu_.data.uint8_array;
        if (instruction_fetches_<2) data[instruction_fetches_]=value;
        ++instruction_fetches_;
        auto& r=machine_.cpu_.r;
        r=static_cast<std::uint8_t>((r&0x80)|((r+1)&0x7f));
        ++machine_.opcode_fetches_;
        return value;
    }
    std::uint8_t fetch_sole_opcode(std::uint16_t address) {
        bus();
        if (!spec_.single_instruction || instruction_fetches_!=0) [[unlikely]]
            throw std::logic_error("fetch_sole_opcode cannot fetch a second instruction or prefix");
        return fetch_single(address);
    }
private:
    std::uint8_t fetch_single(std::uint16_t address) {
        if (machine_.cycles()!=instruction_start_ ||
            address!=static_cast<std::uint16_t>(entry_pc_+instruction_fetches_) ||
            (instruction_fetches_ && !single_prefix_)) [[unlikely]]
            throw std::logic_error("A single-instruction segment fetched outside its instruction (wrong entry or second instruction)");
        if (has_remap_) [[unlikely]] code_stays_mapped(address);
        auto& cpu=machine_.cpu_;
        if (!instruction_fetches_) previous_q_=q_ ? *q_ : cpu.q;
        if (q_) *q_=0; else cpu.q=0;
        const auto value=machine_.read(address);
        if (instruction_fetches_<2) cpu.data.uint8_array[instruction_fetches_]=value;
        const bool first=!instruction_fetches_;
        const bool indexed=single_prefix_==0xdd || single_prefix_==0xfd;
        single_prefix_=((first || indexed) && (value==0xdd || value==0xfd || value==0xed)) ||
            (first && value==0xcb) ? value : 0;
        ++instruction_fetches_;
        cpu.r=static_cast<std::uint8_t>((cpu.r&0x80)|((cpu.r+1)&0x7f));
        ++machine_.opcode_fetches_;
        return value;
    }
public:
    std::uint8_t previous_q() const { return previous_q_; }
    void account_fetches(std::uint64_t count) {
        bus();
        if (count && spec_.single_instruction) [[unlikely]]
            throw std::logic_error("A single-instruction segment must fetch its opcode bytes");
        auto& r=machine_.cpu_.r;
        r=static_cast<std::uint8_t>((r&0x80)|((r+count)&0x7f));
        machine_.opcode_fetches_+=count;
    }
    std::uint8_t read_port(std::uint16_t port, std::uint64_t offset);
    std::uint8_t input_increment(std::uint16_t port, std::uint16_t destination);
    void write_port(std::uint16_t port, std::uint8_t value, std::uint64_t offset);
    void finish(const SegmentExit& exit, std::uint16_t next_pc) {
        active();
        check_single_fetch();
        if (spec_.exits.size()==1 && spec_.exits[0]==exit) [[likely]] {
            ++routine_.rendered[0];
            machine_.cpu_.pc.uint16_value=next_pc;
            exit_=&spec_.exits[0];
            finished_=true;
            return;
        }
        finish_slow(exit,next_pc);
    }
    void finish_sole(std::uint16_t next_pc) {
        active();
        check_single_fetch();
        if (!spec_.single_instruction || spec_.exits.size()!=1 ||
            spec_.exits[0].address!=entry_pc_) [[unlikely]]
            throw std::logic_error("finish_sole requires a single-instruction segment with one declared exit");
        ++routine_.rendered[0];
        machine_.cpu_.pc.uint16_value=next_pc;
        exit_=&spec_.exits[0];
        finished_=true;
    }
    void expect_opcode(std::uint16_t address, OpcodePattern pattern) {
        if (checking_opcodes_) [[unlikely]] expect_opcode_cached(address,pattern);
    }
    void expect_opcode_cached(std::uint16_t address, OpcodePattern pattern) {
        if (const auto* c=machine_.fast_opcode_cache_) [[likely]] {
            const auto& mem=machine_.memory_;
            const auto* rom=mem.rom_data();
            if (rom==c->rom_data && (address&0x3fffu)!=0x3fffu && address!=0x03ffu &&
                address<0xc000u && !(mem.memory_control()&0x40)) [[likely]] {
                if (address<0x8000u || !(mem.mapper_control()&0x08)) [[likely]] {
                    const unsigned bank=address<0x0400u ? 0u : mem.banks()[address>>14];
                    const std::size_t off0=static_cast<std::size_t>(bank)*0x4000u+(address&0x3fffu);
                    const std::uint64_t key=(1ull<<63) | (static_cast<std::uint64_t>(off0)<<24) |
                        (static_cast<std::uint64_t>(pattern.prefix)<<16) |
                        (static_cast<std::uint64_t>(pattern.value)<<8) | pattern.mask;
                    if (c->table[(off0 ^ (off0>>11)) & c->mask]==key) [[likely]] {
                        const auto b0=rom[off0];
                        const bool live_ok=!pattern.prefix
                            ? ((b0&pattern.mask)==pattern.value)
                            : (b0==pattern.prefix && (rom[off0+1]&pattern.mask)==pattern.value);
                        if (live_ok) [[likely]] {
                            ++(*c->checks);
                            return;
                        }
                    }
                }
            }
        }
        check_opcode(address,pattern);
    }
    void set_interrupts(bool enable);
    void return_from_nmi();
    [[noreturn]] void guard_failed(std::string_view what) const;
    unsigned copy_count() const { return static_cast<unsigned>((bound_+20)/21); }
    std::optional<SegmentExit> last_exit() const { return exit_ ? std::optional<SegmentExit>(*exit_) : std::nullopt; }
    bool exact() const { return exact_; }
private:
    friend class Machine;
    RoutineContext(Machine& m, RegisteredRoutine& routine, std::uint64_t bound, bool exact, unsigned entry_bank)
        : machine_(m), routine_(routine), spec_(routine.spec), entry_(m.cycles()), bound_(bound),
          exact_(exact), instruction_start_(m.cycles()),
          entry_pc_(m.cpu_.pc.uint16_value), entry_sp_(m.cpu_.sp.uint16_value), entry_bank_(entry_bank),
          checking_opcodes_(m.has_opcode_check()) {}
    void active() const { if (finished_) [[unlikely]] throw_finished(); }
    void bus() const { active(); }
    void at_offset(std::uint64_t offset);
    void check_single_fetch() const {
        if (spec_.single_instruction && (!instruction_fetches_ || single_prefix_)) [[unlikely]]
            throw std::logic_error("A single-instruction segment did not fetch its complete opcode");
    }
    void check_bound() const {
        if (!delivered_) [[likely]] {
            if (elapsed()>bound_) [[unlikely]] throw_bound_exceeded();
            return;
        }
        if (elapsed()>runaway_cap()) [[unlikely]] throw_bound_exceeded();
    }
    [[noreturn]] void throw_finished() const;
    [[noreturn]] void throw_bound_exceeded() const;
    void write_mapper(std::uint16_t address, std::uint8_t value);
    void finish_slow(const SegmentExit& exit, std::uint16_t next_pc);
    std::uint64_t runaway_cap() const { return bound_+2*228*262; }
    Machine& machine_;
    RegisteredRoutine& routine_;
    const SegmentSpec& spec_;
    const std::uint64_t entry_, bound_;
    const bool exact_;
    bool finished_=false, irq_mapper_written_=false, delivered_=false;
    std::uint64_t instruction_start_, nested_cycles_=0;
    unsigned instruction_fetches_=0;
    std::uint8_t single_prefix_=0;
    bool has_remap_=false;
    std::array<Memory::Mapping,5> before_remap_;
    void note_remap();
    void code_stays_mapped(std::uint16_t address) const;
    RegisterSync* sync_=nullptr;
    std::uint8_t* q_=nullptr;
    std::uint8_t previous_q_=0;
    const std::uint16_t entry_pc_,entry_sp_;
    const unsigned entry_bank_;
    const SegmentExit* exit_=nullptr;
    const bool checking_opcodes_;
    void check_opcode(std::uint16_t address, OpcodePattern pattern) {
        if (machine_.fast_opcode_) machine_.fast_opcode_(machine_.fast_opcode_ctx_,machine_,address,pattern);
        else if (machine_.opcode_check_) (*machine_.opcode_check_)(machine_,address,pattern);
    }
};

template<class R, auto Store, auto Load> class RegisterSyncOf final : public RoutineContext::RegisterSync {
public:
    explicit RegisterSyncOf(R& registers) : registers_(registers) {}
    void store(Z80& cpu) const override { Store(cpu,registers_); }
    void load(const Z80& cpu) override { registers_=Load(cpu); }
    std::uint8_t* q_register() override {
        if constexpr (requires { registers_.q; }) return &registers_.q; else return nullptr;
    }
private:
    R& registers_;
};
}
