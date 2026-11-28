// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/translation_pack.h"

namespace psmodern::app {
class TranslationText final : public retro::TextSource {
public:
    TranslationText(const TranslationVariant& variant,std::span<const std::uint8_t> rom);
    retro::Script resolve(retro::TextKey key,const retro::TextArguments& args) const override;
private:
    const TranslationVariant& variant_;
    struct Binding { unsigned record,operand; };
    std::map<std::pair<unsigned,unsigned>,Binding> bindings_;
};
}
