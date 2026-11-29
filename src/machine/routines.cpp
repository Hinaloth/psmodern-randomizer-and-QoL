// SPDX-License-Identifier: GPL-3.0-or-later
#include "machine/routines.h"
#include "machine/machine.h"
#include <algorithm>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace psmodern {
void RoutineRegistry::validate(RoutineEntry entry, const SegmentSpec& spec) const {
    bool valid=!spec.exits.empty() && spec.unit.bank<32 && spec.unit.address<0xc000;
    for (const auto& exit:spec.exits) {
        valid=valid && exit.address<0xc000 && std::count(spec.exits.begin(),spec.exits.end(),exit)==1;
        if (exit.sprite_outputs) valid=valid && exit.sprite_outputs<=8 && entry.bank==1 &&
            entry.address>=0x589e && (entry.address&1)==0 && exit.address<=0x599c &&
            exit.address==entry.address+2*(exit.sprite_outputs-1) && spec.unit==RoutineEntry{1,0x588b} &&
            spec.exits.size()==1 && exit.kind==RoutineExit::core_final && !exit.stack &&
            spec.single_instruction==(exit.sprite_outputs==1) && !spec.slot2_mapper &&
            !spec.scratch_stack && !spec.inherited_stack && !spec.observe_entry &&
            !exit.conditional && !exit.after && exit.interrupt_mask==InterruptMask::none &&
            !exit.cartridge_control && !exit.wram_seed && !exit.cartridge_flags && !exit.reset_stack &&
            !exit.return_from_nmi && !exit.native_frame_tail && !exit.window_bank_store && !exit.mapper_immediate;
        if (exit.window_bank_store) valid=valid && entry==RoutineEntry{0,0x3A89} &&
            spec.unit==RoutineEntry{0,0x3A83} && exit.kind==RoutineExit::core_final && exit.address==entry.address &&
            spec.exits.size()==1 && spec.single_instruction && !spec.slot2_mapper &&
            !spec.scratch_stack && !spec.inherited_stack && !spec.observe_entry &&
            !exit.conditional && !exit.after && !exit.stack && exit.interrupt_mask==InterruptMask::none &&
            !exit.cartridge_control && !exit.wram_seed && !exit.cartridge_flags && !exit.reset_stack &&
            !exit.return_from_nmi && !exit.native_frame_tail && !exit.mapper_immediate;
        if (exit.native_frame_tail && exit.kind==RoutineExit::copy_repeat) {
            valid=valid && (entry==RoutineEntry{1,0x61B9} || entry==RoutineEntry{1,0x61C2}) &&
                spec.unit==entry && !spec.observe_entry && !exit.cartridge_control &&
                !exit.wram_seed && !exit.cartridge_flags && !exit.reset_stack &&
                !exit.return_from_nmi && !exit.window_bank_store && !exit.mapper_immediate &&
                !exit.sprite_outputs && exit.interrupt_mask==InterruptMask::none;
        } else if (exit.native_frame_tail) {
            valid=valid && entry==RoutineEntry{0,0x3451} && spec.unit==RoutineEntry{0,0x3439} &&
                spec.exits.size()==1 && exit.kind==RoutineExit::core_final && exit.address==0x3454 &&
                !exit.stack && !exit.conditional && !exit.after && exit.interrupt_mask==InterruptMask::none &&
                !exit.cartridge_control && !exit.wram_seed && !exit.cartridge_flags && !exit.reset_stack &&
                !exit.return_from_nmi && !exit.mapper_immediate &&
                !spec.slot2_mapper && !spec.single_instruction && !spec.observe_entry &&
                !spec.inherited_stack && !spec.scratch_stack;
        }
        if (exit.interrupt_mask!=InterruptMask::none)
            valid=valid && (exit.interrupt_mask==InterruptMask::enable || exit.interrupt_mask==InterruptMask::disable) &&
                exit.kind==RoutineExit::core_final && !exit.conditional && !exit.after &&
                !spec.slot2_mapper;
        if (exit.cartridge_control) {
            // Only the fixed-bank interrupt epilogue may combine the earlier
            // slot-2 mapper restore with its final cartridge-control restore.
            const bool irq_restore=spec.slot2_mapper && spec.unit==RoutineEntry{0,0x0143} &&
                (entry==RoutineEntry{0,0x0143} || entry==RoutineEntry{0,0x0147}) &&
                spec.exits.size()==1 && exit.address==0x014c && exit.stack==4 &&
                spec.inherited_stack==4 && !spec.scratch_stack && !spec.single_instruction &&
                !exit.wram_seed && !exit.cartridge_flags && !exit.reset_stack &&
                !exit.return_from_nmi && !exit.mapper_immediate;
            valid=valid && exit.kind==RoutineExit::core_final && !exit.conditional && !exit.after &&
                exit.interrupt_mask==InterruptMask::none &&
                (!spec.slot2_mapper || irq_restore);
        }
        if (exit.wram_seed) valid=valid && exit.kind==RoutineExit::core_final &&
            ((exit.seed_target==SeedTarget::work_ram && *exit.wram_seed>=0xc000 && *exit.wram_seed<0xe000) ||
             (exit.seed_target==SeedTarget::cartridge_ram && *exit.wram_seed==0x8000) ||
             (exit.seed_target==SeedTarget::sprite_shadow_zero && *exit.wram_seed==0xc800 &&
              ((entry==RoutineEntry{0,0x0ff3} && spec.unit==entry) ||
               (entry==RoutineEntry{0,0x15dc} && spec.unit==RoutineEntry{0,0x15d9}) ||
               (entry==RoutineEntry{0,0x16d6} && spec.unit==RoutineEntry{0,0x16b2})) &&
              exit.address==entry.address+9 &&
              spec.exits.size()==1 && !exit.stack && !spec.inherited_stack && !spec.scratch_stack &&
              !spec.single_instruction && !spec.observe_entry && !exit.native_frame_tail)) && !exit.cartridge_control &&
            exit.interrupt_mask==InterruptMask::none && !exit.conditional && !exit.after &&
            !spec.slot2_mapper;
        if (!exit.wram_seed) valid=valid && exit.seed_target==SeedTarget::work_ram;
        if (exit.cartridge_flags) {
            const auto range=*exit.cartridge_flags;
            valid=valid && range.first>=0x8000 && range.first<=range.last && range.last<0xC000 &&
                exit.kind==RoutineExit::core_final && !exit.cartridge_control && !exit.wram_seed &&
                exit.interrupt_mask==InterruptMask::none && !exit.conditional && !exit.after &&
                !spec.slot2_mapper;
        }
        if (exit.return_from_nmi)
            valid=valid && exit.kind==RoutineExit::core_final && !exit.conditional && !exit.after &&
                exit.interrupt_mask==InterruptMask::none && !exit.cartridge_control && !exit.wram_seed &&
                !exit.cartridge_flags && !exit.reset_stack && !exit.mapper_immediate &&
                !spec.slot2_mapper && !spec.single_instruction;
        if (exit.reset_stack || exit.mapper_immediate) {
            valid=valid && exit.kind==RoutineExit::core_final && !exit.conditional && !exit.after &&
                exit.interrupt_mask==InterruptMask::none && !exit.cartridge_control && !exit.wram_seed &&
                !exit.cartridge_flags && !exit.return_from_nmi && !spec.slot2_mapper &&
                !spec.scratch_stack && !spec.inherited_stack && !exit.stack &&
                !(exit.reset_stack && exit.mapper_immediate);
            if (exit.reset_stack) valid=valid && spec.single_instruction && spec.observe_entry;
            if (exit.mapper_immediate) valid=valid && exit.mapper_immediate->address>=0xfffc;
        }
        if (exit.kind==RoutineExit::output_repeat)
            valid=valid && !spec.observe_entry; // 00:03AA (legacy) or a rendered OTIR slice
        if (exit.kind==RoutineExit::copy_repeat || exit.kind==RoutineExit::output_repeat)
            valid=valid && spec.exits.size()==1 && exit.address==entry.address &&
                !exit.stack && !exit.conditional && !exit.after &&
                !spec.single_instruction && !spec.slot2_mapper &&
                !spec.scratch_stack && !spec.inherited_stack;
        // A single-instruction segment is its final instruction at the entry.
        if (spec.single_instruction) valid=valid && exit.address==entry.address;
    }
    // A core_final exit at the entry address is the whole segment: it must say so.
    for (const auto& exit:spec.exits)
        if (exit.kind==RoutineExit::core_final && exit.address==entry.address) valid=valid && spec.single_instruction;
    // The scratch stack is a few pushes; the bound keeps the dispatch scan short.
    valid=valid && spec.scratch_stack<=max_scratch_stack;
    // Held and inherited stack words: even, within the scratch stack below and
    // the inherited bytes above the entry SP; a return pops no held word.
    const bool irq_register_restore=entry==RoutineEntry{0,0x014f} && spec.unit==entry &&
        spec.inherited_stack==12 && spec.exits.size()==1 &&
        spec.exits[0].kind==RoutineExit::core_final && spec.exits[0].address==0x0157 &&
        spec.exits[0].stack==12 && spec.exits[0].interrupt_mask==InterruptMask::enable &&
        !spec.exits[0].conditional && !spec.exits[0].after && !spec.exits[0].cartridge_control &&
        !spec.exits[0].wram_seed && !spec.exits[0].cartridge_flags && !spec.exits[0].reset_stack &&
        !spec.exits[0].return_from_nmi && !spec.exits[0].mapper_immediate && !spec.scratch_stack &&
        !spec.single_instruction && !spec.slot2_mapper;
    valid=valid && spec.inherited_stack%2==0 &&
        (spec.inherited_stack<=max_inherited_stack || irq_register_restore);
    if (spec.single_instruction) valid=valid && spec.inherited_stack==0;
    for (const auto& exit:spec.exits) {
        const int stack=exit.stack;
        valid=valid && stack%2==0 && stack>=-static_cast<int>(spec.scratch_stack) &&
            stack<=static_cast<int>(spec.inherited_stack);
        if (exit.kind==RoutineExit::returned) valid=valid && stack>=0 && !exit.conditional && exit.after==0;
        // A single instruction has no loop to declare (it may be a
        // conditional transfer).
        if (spec.single_instruction) valid=valid && stack==0 && exit.after==0;
        valid=valid && exit.after<=max_exit_after;
    }
    if (!valid) throw std::invalid_argument("Invalid registered segment");
}
namespace {
std::uint64_t next_generation() {
    static std::atomic<std::uint64_t> generation{0};
    return generation.fetch_add(1,std::memory_order_relaxed)+1;
}
}
RoutineRegistry::RoutineRegistry(const RoutineRegistry& o)
    : routines_(o.routines_), observed_pcs_(o.observed_pcs_), idle_poll_loop_(o.idle_poll_loop_),
      census_(o.census_), generation_(next_generation()) {
    rebuild_index();
}
RoutineRegistry& RoutineRegistry::operator=(const RoutineRegistry& o) {
    if (this!=&o) {
        RoutineRegistry copy(o);
        if (pinned_) retired_.push_back(std::move(routines_));
        routines_=std::move(copy.routines_);
        bank0_=std::move(copy.bank0_);
        hash_=std::move(copy.hash_);
        hash_count_=copy.hash_count_;
        observed_pcs_=copy.observed_pcs_;
        idle_poll_loop_=std::move(copy.idle_poll_loop_);
        census_=std::move(copy.census_);
        generation_=copy.generation_;
    }
    return *this;
}
RoutineRegistry::RoutineRegistry(RoutineRegistry&& o) {
    *this=std::move(o);
}
RoutineRegistry& RoutineRegistry::operator=(RoutineRegistry&& o) {
    if (this!=&o) {
        if (o.pinned_) return *this=static_cast<const RoutineRegistry&>(o);
        // std::map nodes keep their addresses when the map moves, so a body
        // suspended at depth keeps a valid routine until the pin is released.
        if (pinned_) retired_.push_back(std::move(routines_));
        routines_=std::move(o.routines_); bank0_=std::move(o.bank0_); hash_=std::move(o.hash_);
        hash_count_=std::exchange(o.hash_count_,0); observed_pcs_=o.observed_pcs_;
        idle_poll_loop_=std::move(o.idle_poll_loop_);
        census_=std::move(o.census_); generation_=next_generation();
    }
    return *this;
}
void RoutineRegistry::set_idle_poll_loop(IdlePollLoop loop) {
    idle_poll_loop_=std::move(loop);
    generation_=next_generation();
}
void RoutineRegistry::add(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body,
                          std::source_location where) {
    validate(entry,spec);
    insert(entry,std::move(spec),std::move(bound),std::move(body),false,std::nullopt,where);
}
void RoutineRegistry::add_exact_impl(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body,
                                     std::source_location where, std::uint64_t fixed_bound, void (*fast_body)(RoutineContext&)) {
    validate(entry,spec);
    insert(entry,std::move(spec),std::move(bound),std::move(body),true,std::nullopt,where,fixed_bound,fast_body);
}
void RoutineRegistry::add_exact_fixed_impl(RoutineEntry entry, SegmentSpec spec, std::uint64_t fixed_bound, RegisteredRoutine::Body body,
                                           std::source_location where, void (*fast_body)(RoutineContext&)) {
    validate(entry,spec);
    if (!fixed_bound) throw std::invalid_argument("Invalid registered routine");
    insert(entry,std::move(spec),[fixed_bound](const Machine&) { return fixed_bound; },std::move(body),true,std::nullopt,where,fixed_bound,fast_body);
}
void RoutineRegistry::add_exact_guarded_impl(RoutineEntry entry, SegmentSpec spec, EntryGuard guard, RegisteredRoutine::Bound bound,
                                             RegisteredRoutine::Body body, std::source_location where, void (*fast_body)(RoutineContext&)) {
    validate(entry,spec);
    if (!guard.holds || guard.name.empty()) throw std::invalid_argument("Invalid entry guard");
    insert(entry,std::move(spec),std::move(bound),std::move(body),true,std::move(guard),where,0,fast_body);
}
namespace {
// The file name of a registration site without its directories.
std::string_view file_name(const std::source_location& where) {
    const std::string_view path=where.file_name();
    const auto slash=path.find_last_of("/\\");
    return slash==std::string_view::npos ? path : path.substr(slash+1);
}
}
void RoutineRegistry::index_routine(RoutineEntry entry, RegisteredRoutine* routine) {
    if (entry.bank==0 && entry.address<0x4000) {
        if (!bank0_) bank0_=std::make_unique<std::array<RegisteredRoutine*,0x4000>>();
        (*bank0_)[entry.address]=routine;
        return;
    }
    if (hash_.empty() || (hash_count_+1)*2>=hash_.size()) {
        const std::size_t next_size=hash_.empty() ? 256 : hash_.size()*2;
        std::vector<HashSlot> next(next_size);
        const std::size_t mask=next_size-1;
        for (const auto& slot:hash_) {
            if (slot.key==0xffffffffu) continue;
            std::size_t idx=((slot.key*2654435761u)>>16)&mask;
            while (next[idx].key!=0xffffffffu) idx=(idx+1)&mask;
            next[idx]=slot;
        }
        hash_=std::move(next);
    }
    const std::uint32_t key=(static_cast<std::uint32_t>(entry.bank)<<16)|entry.address;
    const std::size_t mask=hash_.size()-1;
    std::size_t idx=((key*2654435761u)>>16)&mask;
    while (hash_[idx].key!=0xffffffffu) idx=(idx+1)&mask;
    hash_[idx]={key,routine};
    ++hash_count_;
}
void RoutineRegistry::rebuild_index() {
    bank0_.reset();
    hash_.clear();
    hash_count_=0;
    for (auto& [entry,routine]:routines_) index_routine(entry,&routine);
}
void RoutineRegistry::insert(RoutineEntry entry, SegmentSpec spec, RegisteredRoutine::Bound bound, RegisteredRoutine::Body body, bool exact,
                             std::optional<EntryGuard> guard, std::source_location where, std::uint64_t,
                             void (*fast_body)(RoutineContext&)) {
    if (entry.bank>=32 || entry.address>=0xc000 || !bound || !body)
        throw std::invalid_argument("Invalid registered routine");
    const bool observe=spec.observe_entry;
    const auto exits=std::max<std::size_t>(1,spec.exits.size());
    exact=exact || spec.single_instruction;
    RegisteredRoutine routine{std::move(bound),std::move(body),std::move(spec),{},exact,{},
        std::vector<std::uint64_t>(exits),std::move(guard),file_name(where),fast_body};
    auto [it,inserted]=routines_.emplace(entry,std::move(routine));
    if (!inserted)
        throw std::invalid_argument("Duplicate registered routine");
    try { index_routine(entry,&it->second); }
    catch (...) { routines_.erase(it); throw; }
    if (observe) observed_pcs_.set(entry.address);
    generation_=next_generation();
}
// The bound is the estimating dry run of the path. A handler delivered inside
// the body can change what the body reads afterwards, so an exact body is
// held to it only while nothing was delivered.
namespace {
constexpr std::uint16_t region_address[5]{0x0000,0x0400,0x4000,0x8000,0xc000};
unsigned region(std::uint16_t address) { return address<0x0400 ? 0 : 1+(address>>14); }
}
void RoutineContext::note_remap() {
    if (has_remap_) return;
    has_remap_=true;
    for (unsigned i=0;i<5;++i) before_remap_[i]=machine_.memory().mapping(region_address[i]);
}
void RoutineContext::code_stays_mapped(std::uint16_t address) const {
    if (!has_remap_ || machine_.memory().mapping(address)==before_remap_[region(address)]) return;
    static constexpr char digits[]="0123456789ABCDEF";
    std::string at;
    for (int shift=12;shift>=0;shift-=4) at+=digits[(address>>shift)&15];
    throw UnhandledState("A rewritten segment remapped the memory holding its own code at "+at+
                         " (the original goes on in the new mapping)");
}
void RoutineContext::at_offset(std::uint64_t offset) {
    bus();
    if (offset<elapsed()) throw std::invalid_argument("Registered routine port offset is in the past");
    advance(offset-elapsed());
}
std::uint8_t RoutineContext::read_port(std::uint16_t port, std::uint64_t offset) {
    at_offset(offset); return machine_.read_port(port,machine_.cycles());
}
std::uint8_t RoutineContext::input_increment(std::uint16_t port, std::uint16_t destination) {
    bus();
    // INI exposes its I/O read at T12, but the original memory observer
    // sees the store at the instruction entry. Keep this operation atomic.
    if (!delivered_ && (elapsed()>bound_ || 16>bound_-elapsed()))
        throw std::runtime_error("Registered routine exceeded its declared cycle bound");
    if (delivered_ && elapsed()+16>runaway_cap())
        throw std::runtime_error("Registered routine ran away after an interrupt delivery");
    if (!exact_ && destination>=0xfffc && !(destination==0xffff && spec_.slot2_mapper))
        throw std::runtime_error("Registered routine cannot write the mapper");
    const auto value=machine_.read_port(port,machine_.cycles()+12);
    write(destination,value);
    advance(16);
    return value;
}
void RoutineContext::write_port(std::uint16_t port, std::uint8_t value, std::uint64_t offset) {
    bus();
    const auto low=static_cast<std::uint8_t>(port);
    if (!exact_ && low<0x40 && !(low&1)) throw std::runtime_error("Registered routine cannot change memory mapping");
    if (!exact_ && low>=0x80 && low<0xc0 && (low&1)) {
        auto reg=machine_.settled_vdp().control_write_register(value);
        if (reg && (*reg==0 || *reg==1 || *reg==10))
            throw std::runtime_error("Registered routine cannot write an interrupt control register");
    }
    at_offset(offset);
    if (low<0x40 && !(low&1)) note_remap();
    machine_.write_port(port,value,machine_.cycles(),&spec_.unit,entry_sp_);
}
// EI and DI (Z80.c 1734-1751). The request word's INT bit follows the line as
// the core leaves it; the boundary arbitration recomputes it from the sample.
void RoutineContext::set_interrupts(bool enable) {
    active();
    auto& cpu=machine_.cpu();
    cpu.iff1=cpu.iff2=enable ? 1 : 0;
    if (!enable) cpu.request&=static_cast<std::uint8_t>(~Z80::request_int);
    else if (cpu.int_line) cpu.request|=Z80::request_int;
}
// RETN (Z80.c 1141-1146): DATA[2] keeps IFF1 from before, which blocks an INT
// at the next boundary only when it was 0; then IFF1 = IFF2.
void RoutineContext::return_from_nmi() {
    active();
    auto& cpu=machine_.cpu();
    cpu.data.uint8_array[2]=cpu.iff1;
    cpu.iff1=cpu.iff2;
    if (cpu.iff1 && cpu.int_line) cpu.request|=Z80::request_int;
}
void RoutineContext::throw_finished() const {
    throw std::logic_error("Registered routine already returned");
}
void RoutineContext::throw_bound_exceeded() const {
    if (!delivered_) throw std::runtime_error("Registered routine exceeded its declared cycle bound");
    throw std::runtime_error("Registered routine ran away after an interrupt delivery");
}
void RoutineContext::write_mapper(std::uint16_t address, std::uint8_t value) {
    if (!exact_ && !(address==0xffff && spec_.slot2_mapper))
        throw std::runtime_error("Registered routine cannot write the mapper");
    if (address==0xffff && spec_.slot2_mapper && spec_.exits.size()==1 && spec_.exits.front().cartridge_control) {
        if (irq_mapper_written_) throw std::runtime_error("Interrupt mapper may be restored only once");
        irq_mapper_written_=true;
    }
    note_remap();
    machine_.write(address,value);
}
void RoutineContext::finish_slow(const SegmentExit& exit, std::uint16_t next_pc) {
    if (spec_.exits.empty()) throw std::runtime_error("A segment with an empty exit list cannot render its final instruction");
    const auto found=std::find(spec_.exits.begin(),spec_.exits.end(),exit);
    if (found==spec_.exits.end()) throw std::runtime_error("Registered routine exit is not declared");
    ++routine_.rendered[static_cast<std::size_t>(found-spec_.exits.begin())];
    machine_.cpu().pc.uint16_value=next_pc;
    exit_=&*found;
    finished_=true;
}
void RoutineContext::guard_failed(std::string_view what) const {
    static constexpr char digits[]="0123456789ABCDEF";
    auto hex=[&](unsigned value, int width) {
        std::string out;
        for (int shift=4*(width-1);shift>=0;shift-=4) out+=digits[(value>>shift)&15];
        return out;
    };
    throw GuardFailure("Unhandled machine state in the segment at "+hex(entry_bank_,2)+":"+hex(entry_pc_,4)+
                       " (unit "+hex(spec_.unit.bank,2)+":"+hex(spec_.unit.address,4)+"): "+std::string(what));
}
}
