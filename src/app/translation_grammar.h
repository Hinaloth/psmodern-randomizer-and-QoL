// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_script.h"
#include <span>

namespace psmodern::app {
// Upstream selects articles, cases and pronouns in Z80 assembly that the
// importer cannot run. Each descriptor states that assembly's choices as
// data; the words themselves are always read from the imported members.
//
// Bracket kinds use the upstream skip bits (script.tbl of the German script):
// [] 1, {} 2, () 4, «» 8, ‹› 16. A bracketed part of a name is printed when
// its bit is in the mask in force (text-renderer.asm, DictionaryLookup@Copy).
namespace bracket {
inline constexpr std::uint8_t square=1, curly=2, round=4, guillemet=8, single_guillemet=16, all=31;
}
// A script tag that selects an article form (upstream ARTICLE value, 1-based).
struct GrammarFormTag { std::string_view tag; std::uint8_t form; };
// A list marker that puts a name in an article class. The class is the
// marker's position (upstream code $64 + class). Some markers carry a
// trailing space in the upstream table and need it in the list.
struct GrammarMarker { std::string_view marker; bool trailing_space; };
// A pronoun tag and the pronoun index it selects.
struct GrammarPronounTag { std::string_view tag; std::uint8_t index; };
struct GrammarDescriptor {
    ScriptId script;
    std::span<const GrammarFormTag> form_tags;
    bool form_tags_ignore_case;              // tools.py lower-cases the case tags
    std::span<const std::string_view> form_tables; // form N -> articles.asm table label
    std::span<const std::uint8_t> form_masks;      // form N -> brackets printed in dialogue
    std::span<const GrammarMarker> markers;        // class K -> list marker
    std::span<const GrammarPronounTag> pronoun_tags;
    std::uint8_t pronoun_count;              // entries per gender table in pronouns.asm
    std::uint8_t name_brackets;              // bracket kinds a list name may use
    std::uint8_t window_mask;                // brackets printed in name windows
    // Plural rule (all scripts): <s> appends the one letter of plurals.asm
    // when the last number shown in the record is not 1.
    std::uint8_t plural_letters;
};
const GrammarDescriptor& grammar_descriptor(ScriptId script);
}
