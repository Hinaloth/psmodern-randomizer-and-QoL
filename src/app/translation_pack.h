// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_archive.h"
#include "app/translation_script.h"
#include "app/retro_text.h"
#include <array>
#include <optional>

namespace psmodern::app {
enum class TranslationOp { text, end, player, item, number, monster, article, plural, pronoun,
    wrap_hint, delay, line, wait, more };
// value: the article form (1-based, as upstream's ARTICLE) or the pronoun index.
struct TranslationToken {
    TranslationOp op;
    std::string text;
    std::uint8_t value=0;
    bool operator==(const TranslationToken&) const=default;
};
using TranslationRecord=std::vector<TranslationToken>;
// A list name split at its bracketed parts. bracket 0 marks a part that is
// always printed; otherwise it is the part's bracket bit (translation_grammar.h).
struct TranslationNamePart { std::uint8_t bracket=0; std::string text; };
struct TranslationName {
    std::string name;      // as name windows print it
    unsigned article=0;    // list marker class + 1; 0 when the name has no marker
    std::vector<TranslationNamePart> parts;
    std::string text(std::uint8_t brackets) const;
};
struct TranslationVariant {
    ScriptId script=ScriptId::en;
    std::vector<TranslationRecord> records;
    std::array<TranslationRecord,5> title;
    std::map<std::string,std::vector<std::string>,std::less<>> menus;
    std::vector<TranslationName> items,players,monsters;
    // [form-1][class]; an empty string is a declared empty article.
    std::vector<std::vector<std::string>> articles;
    std::array<std::vector<std::string>,2> pronouns; // female (Alisa), male
    std::string plural;
    retro::Script render(unsigned record,unsigned player,unsigned item,unsigned monster,unsigned number) const;
};
// A pack read from the milestone 21 file holds the two English scripts; a
// pack read from the archive or the milestone 23 file holds all eight.
struct TranslationPack {
    TranslationVariant edited,literal;
    std::array<std::optional<TranslationVariant>,script_count-2> added; // fr .. de, in ScriptId order
    const TranslationVariant* script(ScriptId id) const;
    bool available(ScriptId id) const { return script(id)!=nullptr; }
};
TranslationPack parse_translation(const TranslationMembers& members);
// The finale prints records 304, 305, 306 and 311 through two native calls.
// Returns how many words of page 0 the first call receives, 0 for any other
// record (reviewed per script, milestone 23).
unsigned ending_cut_words(ScriptId script,unsigned record);
}
