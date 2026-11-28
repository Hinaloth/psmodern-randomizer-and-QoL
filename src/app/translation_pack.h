// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_archive.h"
#include "app/retro_text.h"
#include <array>

namespace psmodern::app {
enum class TranslationOp { text, end, player, item, number, monster, article, initial_article,
    plural, subject, possessive, wrap_hint, delay, line, wait, more };
struct TranslationToken { TranslationOp op; std::string text; };
using TranslationRecord=std::vector<TranslationToken>;
struct TranslationName { std::string name; unsigned article=0; std::string extended; };
struct TranslationVariant {
    bool localized=false;
    std::vector<TranslationRecord> records;
    std::array<TranslationRecord,5> title;
    std::map<std::string,std::vector<std::string>,std::less<>> menus;
    std::vector<TranslationName> items,players,monsters;
    std::array<std::string,6> articles;
    std::array<std::string,4> pronouns;
    std::string plural;
    retro::Script render(unsigned record,unsigned player,unsigned item,unsigned monster,unsigned number) const;
};
struct TranslationPack { TranslationVariant edited,literal; };
TranslationPack parse_translation(const TranslationMembers& members);
}
