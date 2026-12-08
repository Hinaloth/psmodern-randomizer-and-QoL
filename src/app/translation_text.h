// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_pack.h"

namespace psmodern::app {
class TranslationText final : public retro::TextSource {
public:
    TranslationText(const TranslationVariant& variant,std::span<const std::uint8_t> rom,bool japanese=false);
    retro::Script resolve(retro::TextKey key,const retro::TextArguments& args) const override;
private:
    const TranslationVariant& variant_;
    bool japanese_;
    struct Binding { unsigned record,operand; };
    std::map<std::pair<unsigned,unsigned>,Binding> bindings_;
};
// Keeps the part of a finale record (304-306, 311) that one of its two native
// calls prints; other records are left whole.
void split_ending(retro::Script& script,ScriptId id,unsigned record,bool first_call);
}
