// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace psmodern::app {
// The eight SMS Power! v2.6.1 scripts PSModern imports. The order is stable
// and the names are the upstream folder names.
enum class ScriptId : std::uint8_t { en, literal, fr, fr_extended, pt_br, es, ca, de };
inline constexpr std::size_t script_count=8;
inline constexpr std::array<std::string_view,script_count> script_names{
    "en","literal","fr","fr-extended","pt-br","es","ca","de"};
constexpr std::string_view script_name(ScriptId id) { return script_names[static_cast<std::size_t>(id)]; }
constexpr std::optional<ScriptId> script_by_name(std::string_view name) {
    for (std::size_t i=0;i<script_count;++i) if (script_names[i]==name) return static_cast<ScriptId>(i);
    return std::nullopt;
}
constexpr std::array<ScriptId,script_count> all_scripts{ScriptId::en,ScriptId::literal,ScriptId::fr,
    ScriptId::fr_extended,ScriptId::pt_br,ScriptId::es,ScriptId::ca,ScriptId::de};
}
