// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_credits.h"
#include "app/options_menu.h"
#include "app/retro_font.h"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace psmodern::app {
namespace {
// One person or group, with its role on the card and in the launcher, in
// English and in Portuguese.
struct Entry {
    std::string_view names;
    std::string_view card_en,launcher_en,card_pt,launcher_pt;
};
// The milestone 21 credits of the English scripts (upstream README).
constexpr Entry maxim{"Maxim","Project lead and programming","project lead and programming",
                      "Coordenação e programação","coordenação e programação"};
constexpr Entry gaiden{"Z80 Gaiden","Programming","programming","Programação","programação"};
constexpr Entry jensen{"Paul Jensen","Translation and editing","translation and editing","Tradução e edição","tradução e edição"};
constexpr Entry satsu{"Satsu","Additional translation","additional translation","Tradução adicional","tradução adicional"};
constexpr Entry popfan{"Popfan","Literal script revisions","literal script revisions",
                       "Revisão do texto literal","revisão do texto literal"};
constexpr Entry cifaldi{"Frank Cifaldi","Localized script editor","localized script editing",
                        "Edição localizada","edição localizada"};
// The milestone 23 scripts' translators: each folder's credits.asm names
// them under its language, and the upstream README gives the same roles.
// The French credits screen names four translators in this order (the
// README omits Elz); two entries keep each line inside the card.
constexpr Entry french_first{"ichigobankai, Wil76","French translation","French translation",
                             "Tradução francesa","tradução francesa"};
constexpr Entry french_second{"Elz, Vingazole","French translation","French translation",
                              "Tradução francesa","tradução francesa"};
constexpr Entry french_extended{"Cleeem","Extended French translation","extended French translation",
                                "Tradução francesa estendida","tradução francesa estendida"};
constexpr Entry portuguese{"ajkmetiuk","Brazilian translation","Brazilian translation",
                           "Tradução brasileira","tradução brasileira"};
constexpr Entry spanish{"kusfo","Spanish translation","Spanish translation",
                        "Tradução espanhola","tradução espanhola"};
// One Catalan line per translator keeps both inside the card's margin.
constexpr Entry catalan_first{"kusfo","Catalan translation","Catalan translation",
                              "Tradução catalã","tradução catalã"};
constexpr Entry catalan_second{"RetroAND","Catalan translation","Catalan translation",
                               "Tradução catalã","tradução catalã"};
constexpr Entry german{"Popfan","German translation","German translation",
                       "Tradução alemã","tradução alemã"};

std::vector<const Entry*> entries(ScriptId script,CreditSurface surface) {
    std::vector<const Entry*> shared{&maxim,&gaiden,&jensen,&satsu};
    const auto with=[&](std::initializer_list<const Entry*> more) {
        auto all=shared;
        all.insert(all.end(),more);
        return all;
    };
    switch (script) {
    case ScriptId::en: return with({&popfan,&cifaldi});
    // The literal card has no localization credit; the launcher block of
    // milestone 21 named both English editors and stays as it was.
    case ScriptId::literal: return surface==CreditSurface::card ? with({&popfan}) : with({&popfan,&cifaldi});
    case ScriptId::fr: return with({&popfan,&french_first,&french_second});
    case ScriptId::fr_extended: return with({&popfan,&french_first,&french_second,&french_extended});
    case ScriptId::pt_br: return with({&popfan,&portuguese});
    case ScriptId::es: return with({&popfan,&spanish});
    case ScriptId::ca: return with({&popfan,&catalan_first,&catalan_second});
    // The German credits name Frank Cifaldi with the English translators
    // and Popfan as the German translator.
    case ScriptId::de: return with({&cifaldi,&german});
    }
    throw std::invalid_argument("Unknown script.");
}
} // namespace

std::vector<Credit> script_credits(ScriptId script,CreditSurface surface,Language language) {
    std::vector<Credit> lines;
    const bool card=surface==CreditSurface::card,pt=language==Language::portuguese;
    for (const auto* entry:entries(script,surface))
        lines.push_back({entry->names,pt ? (card ? entry->card_pt : entry->launcher_pt) :
                                           (card ? entry->card_en : entry->launcher_en)});
    return lines;
}
std::string credit_line(const Credit& credit,CreditSurface surface) {
    return std::string(credit.names)+(surface==CreditSurface::card ? "  -  " : " - ")+std::string(credit.role);
}
std::string_view credit_heading(CreditSurface surface,Language language) {
    if (surface==CreditSurface::launcher) return "SMS Power! v2.6.1";
    return language==Language::portuguese ? "Retradução SMS Power!" : "SMS Power! Retranslation";
}

std::string scripts_available(Language language,unsigned scripts) {
    return std::to_string(scripts)+(language==Language::portuguese ? " variantes disponíveis em Idioma." :
                                                                   " scripts available in Language.");
}

void render_credits_card(std::span<std::uint32_t> pixels,ScriptId script,Language language) {
    using namespace credits_layout;
    std::fill(pixels.begin(),pixels.end(),retro::black);
    retro::box(pixels,card_x,card_y,card_width,card_height);
    const auto credits=script_credits(script,CreditSurface::card,language);
    const auto count=static_cast<unsigned>(credits.size());
    retro::text(pixels,128,card_top,credit_heading(CreditSurface::card,language),retro::gold,retro::Align::center);
    for (unsigned i=0;i<count;++i)
        retro::text(pixels,128,card_row(count,i+1),credit_line(credits[i],CreditSurface::card),retro::white,retro::Align::center);
}

void render_translation_screen(std::span<std::uint32_t> pixels,Language language,ScriptId script,
                               unsigned selected,std::string_view status) {
    using namespace credits_layout;
    using namespace settings_style;
    const bool br=language==Language::portuguese;
    std::fill(pixels.begin(),pixels.end(),retro::black);
    frame(pixels);
    heading(pixels,credit_heading(CreditSurface::launcher,language));
    const auto lines=script_credits(script,CreditSurface::launcher,language);
    const auto count=static_cast<unsigned>(lines.size());
    for (unsigned i=0;i<count;++i)
        retro::text(pixels,launcher_left,launcher_top+launcher_step(count)*int(i),credit_line(lines[i],CreditSurface::launcher),muted);
    retro::divider(pixels,18,launcher_divider,220,edge);
    const std::array<const char*,4> actions{br ? "Baixar e instalar" : "Download and install",
                                            br ? "Importar Source code (zip)" : "Import Source code (zip)",
                                            br ? "Abrir página oficial" : "Open official release",
                                            br ? "Voltar" : "Back"};
    for (unsigned i=0;i<actions.size();++i) {
        const int y=121+12*int(i);
        if (i==selected) highlight(pixels,y);
        retro::text(pixels,25,y,actions[i],i==selected ? gold : retro::white);
    }
    retro::divider(pixels,18,169,220,edge);
    retro::text(pixels,launcher_left,176,status,muted);
}
}
