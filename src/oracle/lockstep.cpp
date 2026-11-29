// SPDX-License-Identifier: GPL-3.0-or-later
#include "oracle/lockstep.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace psmodern::oracle {
namespace {
std::atomic<std::uint64_t> checks{0};
struct RomView {
    std::shared_ptr<const Memory::Rom> owner;
    const std::uint8_t* data=nullptr;
    std::size_t size=0;
};
std::shared_ptr<const Memory::Rom> load_image(const char* path) {
    if (!path || !*path) return nullptr;
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error(std::string("Opcode check: cannot read the configured ROM ")+path);
    return std::make_shared<const Memory::Rom>(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
}
const std::vector<RomView>& images() {
    static const auto list=[] {
        std::vector<RomView> out;
#if defined(PSMODERN_CHECK_ROM_US) && defined(PSMODERN_CHECK_ROM_BR)
        for (const char* path:{PSMODERN_CHECK_ROM_US,PSMODERN_CHECK_ROM_BR})
            if (auto image=load_image(path)) out.push_back({image,image->data(),image->size()});
#endif
        return out;
    }();
    return list;
}
std::string hex(unsigned value, int width) {
    std::ostringstream text; text<<std::hex<<std::uppercase<<std::setfill('0')<<std::setw(width)<<value; return text.str();
}
[[noreturn]] void throw_opcode_not_rom(unsigned bank, std::uint16_t address) {
    throw std::runtime_error("Opcode check: rendered instruction at "+hex(bank,2)+":"+hex(address,4)+" is not in ROM");
}
[[noreturn]] void throw_opcode_mismatch(unsigned bank, std::uint16_t address, OpcodePattern pattern) {
    throw std::runtime_error("Opcode check: the renderer at "+hex(bank,2)+":"+hex(address,4)+" declares opcode "+
        (pattern.prefix ? hex(pattern.prefix,2)+" " : std::string())+hex(pattern.value,2)+"/"+hex(pattern.mask,2)+
        ", which is not the instruction in the image");
}
[[noreturn]] void throw_other_rom_mismatch(unsigned bank, std::uint16_t address) {
    throw std::runtime_error("Opcode check: the renderer at "+hex(bank,2)+":"+hex(address,4)+
        " does not match the instruction of the other game image");
}
struct ImageMatch {
    std::weak_ptr<const Memory::Rom> last_owner{};
    const void* last_image=nullptr;
    const std::uint8_t* last_rom_data=nullptr;
    const std::uint8_t* other_data=nullptr;
    std::size_t other_size=0;
    void refresh(const Memory& mem) {
        const auto& img=mem.image();
        const auto& list=images();
        int matched=-1;
        for (std::size_t i=0;i<list.size();++i) {
            if (*list[i].owner==*img) { matched=static_cast<int>(i); break; }
        }
        const auto* other=matched>=0 && list.size()==2 ? &list[matched==0 ? 1 : 0] : nullptr;
        other_data=other ? other->data : nullptr;
        other_size=other ? other->size : 0;
        last_owner=img;
        last_image=img.get();
        last_rom_data=mem.rom_data();
    }
};
inline void check_opcode_impl(const Machine& engine, std::uint16_t address, OpcodePattern pattern, ImageMatch& cache) {
    const auto& mem=engine.memory();
    const auto mapping=mem.mapping(address);
    if (mapping.kind!=Memory::Kind::rom) [[unlikely]] throw_opcode_not_rom(mapping.bank,address);
    const std::size_t off0=mapping.bank*0x4000u+(address&0x3fffu);
    const auto* rom=mem.rom_data();
    const auto b0=rom[off0];
    const bool contiguous=((address&0x3fffu)!=0x3fffu && address!=0x03ffu);
    std::size_t off1=off0+1;
    bool second_in_rom=true;
    if (!pattern.prefix) {
        if ((b0&pattern.mask)!=pattern.value) [[unlikely]] throw_opcode_mismatch(mapping.bank,address,pattern);
    } else {
        if (b0!=pattern.prefix) [[unlikely]] throw_opcode_mismatch(mapping.bank,address,pattern);
        std::uint8_t b1;
        if (contiguous) {
            b1=rom[off0+1];
        } else {
            const auto second=static_cast<std::uint16_t>(address+1);
            const auto m1=mem.mapping(second);
            second_in_rom=m1.kind==Memory::Kind::rom;
            if (second_in_rom) off1=m1.bank*0x4000u+(second&0x3fffu);
            b1=engine.peek(second);
        }
        if ((b1&pattern.mask)!=pattern.value) [[unlikely]] throw_opcode_mismatch(mapping.bank,address,pattern);
    }
    const auto locked=cache.last_owner.lock();
    if (!locked || locked.get()!=mem.image().get() || mem.rom_data()!=cache.last_rom_data) [[unlikely]] cache.refresh(mem);
    if (cache.other_data) {
        const auto ob0=off0<cache.other_size ? cache.other_data[off0] : std::uint8_t{0};
        if (!pattern.prefix) {
            if ((ob0&pattern.mask)!=pattern.value) [[unlikely]] throw_other_rom_mismatch(mapping.bank,address);
        } else {
            if (ob0!=pattern.prefix) [[unlikely]] throw_other_rom_mismatch(mapping.bank,address);
            const auto ob1=!second_in_rom ? engine.peek(static_cast<std::uint16_t>(address+1)) :
                off1<cache.other_size ? cache.other_data[off1] : std::uint8_t{0};
            if ((ob1&pattern.mask)!=pattern.value) [[unlikely]] throw_other_rom_mismatch(mapping.bank,address);
        }
    }
}
}
std::shared_ptr<const Memory::Rom> share_opcode_image(std::shared_ptr<const Memory::Rom> image) {
    if (image) {
        for (const auto& reference:images())
            if (*reference.owner==*image) return reference.owner;
    }
    return image;
}
void check_opcode(const Machine& engine, std::uint16_t address, OpcodePattern pattern) {
    checks.fetch_add(1,std::memory_order_relaxed);
    static thread_local ImageMatch cache;
    check_opcode_impl(engine,address,pattern,cache);
}
std::uint64_t opcode_checks() { return checks.load(std::memory_order_relaxed); }
Coverage& coverage() { static Coverage instance; return instance; }
// The instrumentation of one run: write and port traces on both machines
// and the engine's boundary observer, removed on every exit.
class Lockstep::Session {
public:
    Session(Lockstep& lockstep, Machine& engine)
        : lockstep_(lockstep), engine_(engine), engine_ports(engine), oracle_ports(lockstep.oracle_),
          engine_writes(engine), oracle_writes(lockstep.oracle_),
          cov_(&coverage()), cov_enabled_(cov_->enabled) {
        engine_ports.accesses().swap(lockstep.engine_ports_buf_); engine_ports.accesses().clear();
        oracle_ports.accesses().swap(lockstep.oracle_ports_buf_); oracle_ports.accesses().clear();
        engine_writes.writes().swap(lockstep.engine_writes_buf_); engine_writes.writes().clear();
        oracle_writes.writes().swap(lockstep.oracle_writes_buf_); oracle_writes.writes().clear();
        const bool in_body=(lockstep.mode_==Mode::instructions || cov_enabled_);
        engine.set_fast_boundary_observer(&on_boundary,this,in_body,false);
        engine.set_fast_opcode_check(&on_opcode,this);
        const auto cached_owner=lockstep.image_cache_.last_owner.lock();
        if (!cached_owner || cached_owner.get()!=engine.memory().image().get() ||
            lockstep.image_cache_.last_rom_data!=engine.memory().rom_data()) {
            lockstep.image_cache_={};
            lockstep.opcode_cache_.fill(0);
        }
        opcode_cache_view_={lockstep.opcode_cache_.data(),lockstep.opcode_cache_.size()-1,
                            lockstep.image_cache_.last_rom_data,&local_checks_};
        engine.set_fast_opcode_cache(&opcode_cache_view_);
        lockstep.oracle_.begin_session();
    }
    ~Session() {
        lockstep_.oracle_.end_session();
        engine_.set_fast_boundary_observer(nullptr,nullptr);
        engine_.set_fast_opcode_check(nullptr,nullptr);
        engine_.set_fast_opcode_cache(nullptr);
        if (local_checks_) checks.fetch_add(local_checks_,std::memory_order_relaxed);
        engine_ports.accesses().clear(); engine_ports.accesses().swap(lockstep_.engine_ports_buf_);
        oracle_ports.accesses().clear(); oracle_ports.accesses().swap(lockstep_.oracle_ports_buf_);
        engine_writes.writes().clear(); engine_writes.writes().swap(lockstep_.engine_writes_buf_);
        oracle_writes.writes().clear(); oracle_writes.writes().swap(lockstep_.oracle_writes_buf_);
    }
    Session(const Session&)=delete;
    Session& operator=(const Session&)=delete;
    static void on_boundary(void* ctx, const Machine::Boundary& boundary) {
        auto& s=*static_cast<Session*>(ctx);
        s.last=boundary;
        if (s.cov_enabled_) [[unlikely]] {
            auto& c=*s.cov_;
            const auto mapping=s.engine_.memory().mapping(boundary.pc);
            if (mapping.kind==Memory::Kind::rom) {
                if (c.native.empty()) { c.native.resize(32*0x4000); c.rendered.resize(32*0x4000); }
                const auto index=(mapping.bank&31)*0x4000u+(boundary.pc&0x3fffu);
                (boundary.in_body ? c.rendered : c.native)[index]=1;
            }
        }
        if (s.lockstep_.mode_==Mode::instructions || (boundary.depth==0 && !boundary.in_body)) {
            auto& ls=s.lockstep_;
            ++ls.comparisons_;
            if (boundary.in_body) ++ls.body_comparisons_;
            if (boundary.depth==0 && !boundary.in_body) {
                ls.segment_pc_=boundary.pc;
                const auto& mem=s.engine_.memory();
                if (boundary.pc<0x0400u) ls.segment_bank_=0;
                else if (boundary.pc<0x4000u && !(mem.memory_control()&0x40)) ls.segment_bank_=mem.banks()[0];
                else ls.segment_bank_=mem.mapping(boundary.pc).bank;
            }
            const auto target_cycle=s.engine_.cycles();
            auto& ew=s.engine_writes.writes(); auto& ow=s.oracle_writes.writes();
            auto& ep=s.engine_ports.accesses(); auto& op=s.oracle_ports.accesses();
            const bool allow_batch=(ls.mode_==Mode::segments);
            if (ls.oracle_.step_and_match_boundary(s.engine_,target_cycle,allow_batch)) [[likely]] {
                if ((ew.size() | ow.size() | ep.size() | op.size())==0) [[likely]] return;
                if (ew==ow && ep==op) [[likely]] {
                    ew.clear(); ow.clear(); ep.clear(); op.clear();
                    return;
                }
            }
            --ls.comparisons_;
            if (boundary.in_body) --ls.body_comparisons_;
            ls.compare(s.engine_,boundary,Scope::boundary,s);
        }
    }
    static void on_opcode(void* ctx, const Machine& engine, std::uint16_t address, OpcodePattern pattern) {
        auto& s=*static_cast<Session*>(ctx);
        ++s.local_checks_;
        const auto& mem=engine.memory();
        auto& cache=s.lockstep_.image_cache_;
        auto& table=s.lockstep_.opcode_cache_;
        const auto locked=cache.last_owner.lock();
        const auto* rom=mem.rom_data();
        const bool same_img=rom && locked && locked.get()==mem.image().get() && rom==cache.last_rom_data;
        if (same_img && (address&0x3fffu)!=0x3fffu && address!=0x03ffu) [[likely]] {
            std::size_t off0;
            bool in_rom=false;
            if (address<0x4000u && !(mem.memory_control()&0x40) &&
                (address<0x0400u || mem.banks()[0]==0)) [[likely]] {
                off0=address;
                in_rom=true;
            } else {
                const auto mapping=mem.mapping(address);
                if (mapping.kind==Memory::Kind::rom) {
                    off0=mapping.bank*0x4000u+(address&0x3fffu);
                    in_rom=true;
                }
            }
            if (in_rom) [[likely]] {
                const std::uint64_t key=(1ull<<63) | (static_cast<std::uint64_t>(off0)<<24) |
                    (static_cast<std::uint64_t>(pattern.prefix)<<16) |
                    (static_cast<std::uint64_t>(pattern.value)<<8) | pattern.mask;
                const std::size_t slot=(off0 ^ (off0>>11)) & 2047u;
                if (table[slot]==key) [[likely]] {
                    const auto b0=rom[off0];
                    const bool live_ok=!pattern.prefix
                        ? ((b0&pattern.mask)==pattern.value)
                        : (b0==pattern.prefix && (rom[off0+1]&pattern.mask)==pattern.value);
                    if (live_ok) [[likely]] return;
                }
                ImageMatch tmp{cache.last_owner,cache.last_image,cache.last_rom_data,cache.other_data,cache.other_size};
                check_opcode_impl(engine,address,pattern,tmp);
                cache={tmp.last_owner,tmp.last_image,tmp.last_rom_data,tmp.other_data,tmp.other_size};
                s.opcode_cache_view_.rom_data=cache.last_rom_data;
                table[slot]=key;
                return;
            }
        }
        if (!same_img) table.fill(0);
        ImageMatch tmp{cache.last_owner,cache.last_image,cache.last_rom_data,cache.other_data,cache.other_size};
        check_opcode_impl(engine,address,pattern,tmp);
        cache={tmp.last_owner,tmp.last_image,tmp.last_rom_data,tmp.other_data,tmp.other_size};
        s.opcode_cache_view_.rom_data=cache.last_rom_data;
    }
    Lockstep& lockstep_;
    Machine& engine_;
    Console::PortTrace engine_ports, oracle_ports;
    Console::WriteTrace engine_writes, oracle_writes;
    Coverage* cov_;
    bool cov_enabled_;
    std::uint64_t local_checks_=0;
    Machine::FastOpcodeCache opcode_cache_view_{};
    Machine::Boundary last{};
};

Lockstep::Lockstep(const Machine& engine, std::string label, Mode mode)
    : oracle_(static_cast<const Console&>(engine)), label_(std::move(label)), mode_(mode) {
    if (engine.depth()) throw std::logic_error("Lockstep must start at a top-level boundary");
}
void Lockstep::fail(const Machine& engine, const Machine::Boundary& boundary, const std::string& what) const {
    std::ostringstream report;
    report<<"Lockstep divergence: recording "<<label_<<", frame "<<engine.cycles()/Machine::frame_cycles+1
          <<", cycle "<<engine.cycles()<<", segment "<<std::hex<<std::uppercase<<std::setfill('0')
          <<std::setw(2)<<segment_bank_<<':'<<std::setw(4)<<segment_pc_<<", instruction "
          <<std::setw(2)<<engine.memory().mapping(boundary.pc).bank<<':'<<std::setw(4)<<boundary.pc<<std::dec
          <<", depth "<<boundary.depth<<(boundary.in_body ? ", inside a body" : "")<<'\n'<<what;
    throw std::runtime_error(report.str());
}
void Lockstep::compare(Machine& engine, const Machine::Boundary& boundary, Scope scope, Session& session) {
    ++comparisons_;
    if (boundary.in_body) ++body_comparisons_;
    if (boundary.depth==0 && !boundary.in_body) {
        segment_pc_=boundary.pc;
        const auto& mem=engine.memory();
        segment_bank_=(boundary.pc<0x0400u || (boundary.pc<0x4000u && mem.banks()[0]==0)) ? 0u : mem.mapping(boundary.pc).bank;
    }
    const auto target_cycle=engine.cycles();
    auto& ew=session.engine_writes.writes(); auto& ow=session.oracle_writes.writes();
    auto& ep=session.engine_ports.accesses(); auto& op=session.oracle_ports.accesses();
    // Boundary callbacks already attempted to advance once. Retrying
    // here could hide a skipped oracle boundary in strict mode.
    if (scope==Scope::whole) {
        if (mode_==Mode::instructions) (void)oracle_.advance_to_boundary(target_cycle,false);
        else while (oracle_.cycles()<target_cycle) oracle_.step_in_session();
    }
    if (scope==Scope::whole) {
        oracle_.sync_from_core();
        if (!engine.can_compare_unsettled(oracle_)) oracle_.settle();
        else oracle_.settle_events();
    } else oracle_.settle_events();
    if (oracle_.cycles()!=target_cycle || oracle_.session_resumed()) [[unlikely]] {
        oracle_.sync_from_core();
        fail(engine,boundary,"the oracle did not reach this instruction boundary without skipping another (oracle cycle "+
             std::to_string(oracle_.cycles())+")\n");
    }
    const bool writes_ok=(ew.empty() && ow.empty()) || ew==ow;
    const bool ports_ok=(ep.empty() && op.empty()) || ep==op;
    const bool state_ok=(scope==Scope::boundary) ? oracle_.equal_boundary_core(engine) : equal_whole_proven(engine,oracle_,proven_);
    bool queues_ok=true;
    if (scope==Scope::whole) {
        queues_ok=engine.memory().cartridge_ram_dirty()==oracle_.memory().cartridge_ram_dirty() &&
            engine.psg_unsettled().writes()==oracle_.psg_unsettled().writes();
    }
    if (!writes_ok || !ports_ok || !state_ok || !queues_ok) [[unlikely]] {
        oracle_.sync_from_core();
        if (scope==Scope::boundary) oracle_.settle();
        std::ostringstream report;
        if (!writes_ok) {
            const auto at=std::mismatch(ow.begin(),ow.end(),ew.begin(),ew.end());
            report<<"memory writes differ at write "<<(at.first-ow.begin()+1)<<" (oracle "<<ow.size()<<", engine "<<ew.size()<<")";
            if (at.first!=ow.end()) report<<std::hex<<", oracle address "<<at.first->address;
            if (at.second!=ew.end()) report<<std::hex<<", engine address "<<at.second->address;
            report<<std::dec<<'\n';
        }
        if (!ports_ok) {
            const auto at=std::mismatch(op.begin(),op.end(),ep.begin(),ep.end());
            report<<"port accesses differ at access "<<(at.first-op.begin()+1)<<" (oracle "<<op.size()<<", engine "<<ep.size()<<")\n";
        }
        if (!state_ok)
            for (const auto& line:differences(engine,oracle_,scope)) report<<line<<'\n';
        if (scope==Scope::whole && !queues_ok)
            for (const auto& line:queue_differences(engine,oracle_)) report<<line<<'\n';
        fail(engine,boundary,report.str());
    }
    if (!ew.empty()) ew.clear();
    if (!ow.empty()) ow.clear();
    if (!ep.empty()) ep.clear();
    if (!op.empty()) op.clear();
}
std::uint64_t Lockstep::run_frame(Machine& engine, const FrameInput& input, RoutineRegistry* routines,
                                  const FrameCallback& at_frame, const Machine::Hook& hook,
                                  const Machine::WriteObserver& writes, bool need_samples) {
    Session session(*this,engine);
    oracle_.set_input(input);
    const Machine::FrameObserver frame=[&] {
        ++frame_comparisons_;
        compare(engine,session.last,Scope::whole,session);
        oracle_.discard_psg_output();
        if (at_frame) {
            FrameSample sample;
            sample.writes=engine.take_psg_writes();
            if (need_samples) sample.samples=engine.take_samples();
            else engine.discard_psg_samples();
            at_frame(engine,sample);
        } else {
            engine.discard_psg_output();
        }
    };
    return engine.run_frame(input,routines,hook,writes,frame);
}
void Lockstep::synchronize(Machine& engine) {
    Session session(*this,engine);
    ++frame_comparisons_;
    compare(engine,{engine.cpu().pc.uint16_value,0,false,false},Scope::whole,session);
}
std::uint64_t Lockstep::step(Machine& engine, RoutineRegistry* routines, const Machine::Hook& hook) {
    Session session(*this,engine);
    const auto elapsed=engine.step(hook,routines);
    ++frame_comparisons_;
    compare(engine,{engine.cpu().pc.uint16_value,0,false,false},Scope::whole,session);
    return elapsed;
}
void Lockstep::reset(const Machine& engine, std::string label, Mode mode) {
    if (engine.depth()) throw std::logic_error("Lockstep must start at a top-level boundary");
    static_cast<Console&>(oracle_)=static_cast<const Console&>(engine);
    label_=std::move(label);
    mode_=mode;
    comparisons_=body_comparisons_=frame_comparisons_=0;
    segment_pc_=0; segment_bank_=0;
    image_cache_={};
    opcode_cache_.fill(0);
    proven_={};
}
void Lockstep::reset_probe(const Machine& engine, std::string label) {
    reset(engine,std::move(label),Mode::instructions);
    // Only the private, immutable objects returned by share_opcode_image
    // prove image identity. Copies and modified fixtures use the usual scan.
    const auto& image=engine.memory().image();
    const auto& list=images();
    for (std::size_t i=0;i<list.size();++i) {
        if (list[i].owner!=image) continue;
        const auto* other=list.size()==2 ? &list[1-i] : nullptr;
        image_cache_={image,image.get(),list[i].data,other ? other->data : nullptr,other ? other->size : 0};
        break;
    }
}
Lockstep::Loop::Loop(Lockstep& lockstep, Machine& engine)
    : session_(std::make_unique<Session>(lockstep,engine)) {}
Lockstep::Loop::~Loop()=default;
std::uint64_t Lockstep::Loop::step(RoutineRegistry* routines, const Machine::Hook& hook) {
    auto& s=*session_;
    const auto elapsed=s.engine_.step(hook,routines);
    ++s.lockstep_.frame_comparisons_;
    s.lockstep_.compare(s.engine_,{s.engine_.cpu().pc.uint16_value,0,false,false},Scope::whole,s);
    return elapsed;
}
void Lockstep::Loop::synchronize() {
    auto& s=*session_;
    ++s.lockstep_.frame_comparisons_;
    s.lockstep_.compare(s.engine_,{s.engine_.cpu().pc.uint16_value,0,false,false},Scope::whole,s);
}
}
