// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/map_kit.h"
#include "game/routines.h"

namespace psmodern::game {
namespace {
namespace k = map_kit;

// Both encodings start with a count. Zero terminates a stream and the high
// bit selects a literal run. The sign branch ends the segment so the next
// transfer opens its own interrupt window.
template<class Z>
k::Exit read_count(Z& z, std::uint16_t at) {
    z.load_from_hl(at,z.r.a);
    z.or_a(at+1);
    if (auto exit=z.final_return_if(at+2,k::Condition::z)) return *exit;
    return z.final_jump_if(at+3,k::Condition::m);
}

// The room's tile words use two streams. Each pass fills every other byte.
template<class Z>
k::Exit tile_byte(Z& z, bool literal) {
    const auto at = literal ? 0x6B85 : 0x6B76;
    z.load_increment(at);
    if (!literal) z.decrement_hl(0x6B78);
    z.increment_pair(literal ? 0x6B87 : 0x6B79,z.r.d,z.r.e);
    return z.final_jump_if(literal ? 0x6B88 : 0x6B7A,k::Condition::pe);
}

template<class Z>
void combine_plane(Z& z, std::uint16_t at) {
    z.bus().fetch(at);
    z.r.a |= z.bus().read(z.hl());
    kit::logic_flags(z.r,false);
    z.bus().advance(7);
}

// Three stored planes go to the video port. Their union supplies the fourth.
// Both paths keep their original spacing between consecutive port writes.
template<class Z>
k::Exit pattern_row(Z& z, bool literal) {
    const auto at = literal ? 0x6BB5 : 0x6B98;
    z.load_from_hl(at,z.r.a);
    z.output_increment(at+1);
    z.increment(at+3,z.r.b);
    combine_plane(z,at+4);
    z.output_increment(at+5);
    z.increment(at+7,z.r.b);
    combine_plane(z,at+8);
    z.output_increment(at+9);
    if (literal) {
        z.push(0x6BC0,z.r.a,z.r.f);
        z.pop(0x6BC1,z.r.a,z.r.f);
    } else {
        for (unsigned i=0; i<3; ++i) z.decrement_hl(0x6BA3+i);
    }
    z.output(literal ? 0x6BC2 : 0x6BA6);
    return z.final_jump_if(literal ? 0x6BC4 : 0x6BA8,k::Condition::nz);
}

template<class Logic>
void add_transfer(RoutineRegistry& registry, RoutineEntry unit, std::uint16_t pc,
                  std::uint16_t branch, k::Permissions permissions, unsigned cycles, Logic logic) {
    // A game stream writes tile bytes in RAM or pattern bytes to VDP data.
    // The guards keep out incoming pointers into the mapper or an unrelated
    // port, where an individual write can change the next window. They read
    // registers only, which a delivery inside the body restores, so they hold
    // across one.
    static const k::Guard tile_target{"DE is below the cartridge control registers",[](const Machine& machine) {
        return machine.cpu().de.uint16_value<0xFFFC;
    }};
    static const k::Guard pattern_port{"C selects the video data port",[](const Machine& machine) {
        return (machine.cpu().bc.uint16_value & 255)==0xBE;
    }};
    auto bound=k::mapped_constant(cycles).bound([logic](const Machine& m, std::uint64_t maximum) {
        return k::cost(m,logic,maximum);
    });
    registry.add_exact({1,pc},k::segment(unit,{k::conditional_at(branch)},permissions),
                       unit==dungeon_tile_entries.front() ? tile_target : pattern_port,
                       std::move(bound),k::make_body(logic));
}
}

void register_dungeon_streams(RoutineRegistry& registry) {
    const auto tiles = dungeon_tile_entries.front(), patterns = dungeon_pattern_entries.front();
    k::add_segment(registry,tiles,k::segment(tiles,{k::core_final_at(0x6B67)},{.scratch_stack=2}),k::mapped_constant(7+10+17),
        [](auto& z) {
            z.load_immediate(0x6B62,z.r.b);
            z.load_de(0x6B64);
            return z.final_call(0x6B67);
        });
    // The tile reader is also called just before the line interrupt. Its
    // first eleven cycles leave a boundary between testing and branching.
    k::add_segment(registry,{1,0x6B6E},k::segment(tiles,{k::core_final_at(0x6B6F)}),k::mapped_constant(7+4),[](auto& z) {
        z.load_from_hl(0x6B6E,z.r.a);
        z.or_a(0x6B6F);
        return k::fall_through(0x6B6F,0x6B70);
    });
    k::add_segment(registry,{1,0x6B70},k::segment(tiles,{k::returned_at(0x6B70),k::conditional_at(0x6B71)}),
        k::MappedTiming{[](const Machine& m) { return (m.cpu().af.uint8_values.at_0 & k::zero_flag) ? 11 : 5+10; }},[](auto& z) {
        if (auto exit=z.final_return_if(0x6B70,k::Condition::z)) return *exit;
        return z.final_jump_if(0x6B71,k::Condition::m);
    });
    k::add_segment(registry,{1,0x6B6A},k::segment(tiles,{k::core_final_at(0x6B6B)}),k::mapped_constant(6+10),[](auto& z) {
        z.increment_hl(0x6B6A);
        z.load_de(0x6B6B);
        return k::fall_through(0x6B6B,0x6B6E);
    });
    // Return to the common count reader after either kind of run. Ending at
    // the original jump leaves a separate interrupt window for the header.
    for (const std::uint16_t pc : {0x6B7D,0x6B8B}) {
        const std::uint16_t jump=pc==0x6B7D ? 0x6B7E : pc;
        auto spec=k::segment(tiles,{k::core_final_at(jump)});
        spec.single_instruction=pc==jump;
        k::add_segment(registry,{1,pc},std::move(spec),k::mapped_constant(6*(jump-pc)+10),[=](auto& z) {
            if (pc==0x6B7D) z.increment_hl(pc);
            return z.final_jump(jump);
        });
    }
    for (auto pc : {0x6B74,0x6B76,0x6B81,0x6B85}) {
        const bool literal = pc>=0x6B81;
        // LDI, optional DEC HL, INC DE and JP cc. A prefixed run also
        // copies the count and advances HL, and a literal masks the count.
        const unsigned prefix=pc==0x6B81 ? 7+4+6 : pc==0x6B74 ? 4+6 : 0;
        const unsigned cycles=prefix+16+(literal ? 0 : 6)+6+10;
        add_transfer(registry,tiles,pc,literal ? 0x6B88 : 0x6B7A,{},cycles,[pc,literal](auto& z) {
            if (pc==0x6B81) z.and_immediate(0x6B81);
            if (pc==0x6B81 || pc==0x6B74) {
                z.copy(literal ? 0x6B83 : 0x6B74,z.r.c,z.r.a);
                z.increment_hl(literal ? 0x6B84 : 0x6B75);
            }
            return tile_byte(z,literal);
        });
    }
    for (auto pc : {0x6B8E,0x6B90}) {
        k::add_segment(registry,{1,static_cast<std::uint16_t>(pc)},
            k::segment(patterns,{k::returned_at(0x6B92),k::conditional_at(0x6B93)}),
            [pc](auto& z) {
                if (pc==0x6B8E) z.load_immediate(0x6B8E,z.r.c);
                return read_count(z,0x6B90);
            });
    }
    for (const std::uint16_t pc : {0x6BAB,0x6BC7}) {
        const std::uint16_t jump=pc==0x6BAB ? 0x6BAE : pc;
        auto spec=k::segment(patterns,{k::core_final_at(jump)});
        spec.single_instruction=pc==jump;
        k::add_segment(registry,{1,pc},std::move(spec),k::mapped_constant(6*(jump-pc)+10),[=](auto& z) {
            for (auto at=pc;at<jump;++at) z.increment_hl(at);
            return z.final_jump(jump);
        });
    }
    for (auto pc : {0x6B96,0x6B98,0x6BB1,0x6BB5}) {
        const bool literal = pc>=0x6BB1;
        // LD (read), three OUTI, two INC B, two OR (HL), then either
        // PUSH/POP or three DEC HL, followed by OUT and JP cc.
        const unsigned prefix=pc==0x6BB1 ? 7+4+6 : pc==0x6B96 ? 4+6 : 0;
        const unsigned cycles=prefix+7+3*16+2*4+2*7+(literal ? 11+10 : 3*6)+11+10;
        add_transfer(registry,patterns,pc,literal ? 0x6BC4 : 0x6BA8,
            {.scratch_stack=literal ? 2u : 0u},cycles,[pc,literal](auto& z) {
                if (pc==0x6BB1) z.and_immediate(0x6BB1);
                if (pc==0x6BB1 || pc==0x6B96) {
                    z.copy(literal ? 0x6BB3 : 0x6B96,z.r.b,z.r.a);
                    z.increment_hl(literal ? 0x6BB4 : 0x6B97);
                }
                return pattern_row(z,literal);
            });
    }
}
}
