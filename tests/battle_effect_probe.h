// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "probe.h"
#include <string>

namespace psmodern::battle_effect_probe {
// Tables contain addresses and costs supplied by the player's image. Match
// the effect rather than assigning an unrelated spell's cost to a scenario.
inline unsigned spell_id(const probe::Rom &rom, std::uint16_t effect) {
    for (const auto [table, count] : {std::pair{0x1A8Au, 18u}, std::pair{0x1DFEu, 19u}})
        for (unsigned id = 0; id < count; ++id) {
            const auto at = static_cast<std::uint16_t>(table + 2 * id);
            const auto target =
                static_cast<std::uint16_t>(rom.byte(0, at) | (rom.byte(0, at + 1) << 8));
            if (target == effect)
                return id;
        }
    throw std::runtime_error("effect absent from both spell tables");
}
inline unsigned cost(const probe::Rom &rom, unsigned spell) {
    probe::check(spell < 19, "spell cost index");
    return rom.byte(0, static_cast<std::uint16_t>(0x1DDC + spell));
}

// Compare a whole effect while feeding identical input at each replacement
// boundary. The oracle (milestone 14: state transferred from the engine to a
// native machine on the pinned core) advances to the exact same cycle.
// Ordered sound writes are checked at every sample point; full state is
// checked through the documented equality at every 256th top-level boundary
// and always at the final return.
template <class Controls>
void compare_call(Machine &machine, RoutineRegistry &registry, Controls controls,
                  const std::string &context, std::uint16_t stop = 0x0180) {
    oracle::NativeMachine original(machine);
    (void)machine.take_psg_writes();
    (void)machine.take_samples();
    (void)original.take_psg_writes();
    (void)original.take_samples();
    original.begin_session();
    auto compare = [&](bool final) {
        const auto expected = original.take_psg_writes(), actual = machine.take_psg_writes();
        if (expected != actual) throw std::runtime_error("effect ordered sound writes/cycles: " + context);
        (void)original.take_samples();
        (void)machine.take_samples();
        // Prefix and HALT continuations are not instruction boundaries.
        const bool stable = machine.cpu().resume == 0;
        if (final || stable) {
            original.sync_from_core();
            if (!oracle::equal(machine, original, oracle::Scope::whole)) {
                std::string fields;
                for (const auto &difference :
                     oracle::differences(machine, original, oracle::Scope::whole))
                    fields += " " + difference;
                probe::check(fields.empty(), "effect state differs at cycle " +
                                                 std::to_string(machine.cycles()) + ": " + context +
                                                 fields);
            }
        }
    };
    for (unsigned steps = 0; machine.cpu().pc.uint16_value != stop; ++steps) {
        if (steps >= 30000000) throw std::runtime_error("effect failed to return: " + context);
        const Pad input = controls(machine);
        machine.set_pad(0, input);
        original.set_pad(0, input);
        try {
            machine.step(registry);
        } catch (const std::exception &error) {
            original.end_session();
            throw std::runtime_error(std::string(error.what()) + " [" + context + "]");
        }
        while (original.cycles() < machine.cycles())
            original.step_in_session();
        if (original.cycles() != machine.cycles())
            throw std::runtime_error("effect instruction boundary differs: " + context);
        if (steps % 256 == 0)
            compare(false);
    }
    compare(true);
    original.end_session();
}
inline Pad press_both(const Machine &machine) {
    const bool press = ((machine.cycles() / Machine::frame_cycles) / 3) % 2;
    return Pad{.one = press, .two = press};
}
} // namespace psmodern::battle_effect_probe
