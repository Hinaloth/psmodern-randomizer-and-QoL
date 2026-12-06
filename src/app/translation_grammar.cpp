// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_grammar.h"

namespace psmodern::app {
namespace {
using V=std::string_view;
namespace b=bracket;
// Evidence: psrp/tools.py ScriptEntry.parse_tag maps tags to ARTICLE values
// (article 1, Article 2, de/do/del 3 for the possessive forms, à 4 for the
// French directive form, nom/gen/dat/acc 1-4 compared lower-cased).
// Each <lang>/articles.asm compares ARTICLE with $01, $02 ... and falls
// through to its last table. Each <lang>/script.tbl lists the list markers
// from code $64. Outside German, an article tag selects every bracketed part
// (text-renderer.asm); name windows skip all of them (item-drawing.asm).
// German masks are text-renderer.asm's skip-mask lookup per case and
// item-drawing.asm's square-brackets-only window mask.
constexpr std::uint8_t all2[]={b::all,b::all};
constexpr std::uint8_t all3[]={b::all,b::all,b::all};
constexpr std::uint8_t all4[]={b::all,b::all,b::all,b::all};

constexpr GrammarFormTag english_tags[]={{"article",1},{"Article",2}};
constexpr V english_tables[]={"ArticlesLower","ArticlesInitialUpper"};
constexpr GrammarMarker english_markers[]={{"<A>",true},{"<An>",true},{"<The>",true}};
constexpr GrammarPronounTag english_pronouns[]={{"he/she",0},{"his/her",1}};

constexpr GrammarFormTag french_tags[]={{"article",1},{"Article",2},{"de",3},{"à",4}};
constexpr V french_tables[]={"ArticlesLower","ArticlesInitialUpper","ArticlesPossessive","ArticlesDirective"};
constexpr GrammarMarker french_markers[]={{"<de l'>",false},{"<du>",true},{"<de la>",true},{"<des>",true},
                                          {"<d'>",false},{"<de>",true}};
constexpr GrammarPronounTag french_pronouns[]={{"Il/Elle",0},{"il/elle",1}};

// The encoder accepts de, do and del alike; each script is held to its own
// spelling (Catalan uses none; its articles.asm comment names de).
constexpr GrammarFormTag portuguese_tags[]={{"article",1},{"Article",2},{"do",3}};
constexpr GrammarFormTag spanish_tags[]={{"article",1},{"Article",2},{"del",3}};
constexpr GrammarFormTag catalan_tags[]={{"article",1},{"Article",2},{"de",3}};
constexpr V possessive_tables[]={"ArticlesLower","ArticlesInitialUpper","ArticlesPossessive"};

constexpr GrammarMarker portuguese_markers[]={{"<um>",true},{"<uma>",true},{"<o>",true},{"<a>",true},
                                              {"<as>",true},{"<nome>",true}};
constexpr GrammarPronounTag portuguese_pronouns[]={{"ele/ela",0}};

constexpr GrammarMarker spanish_markers[]={{"<un>",true},{"<una>",true},{"<el>",true},{"<la>",true},{"<los>",true}};
// The Spanish script spells its pronoun tag the Catalan way; the encoder
// accepts both spellings for pronoun 0.
constexpr GrammarPronounTag spanish_pronouns[]={{"él/ella",0},{"ell/ella",0}};

constexpr GrammarMarker catalan_markers[]={{"<un>",true},{"<una>",true},{"<l'>",false},{"<el>",true},
                                           {"<la>",true},{"<els>",true},{"<en>",true},{"<na>",true}};
constexpr GrammarPronounTag catalan_pronouns[]={{"ell/ella",0},{"el seu/la seva",1}};

constexpr GrammarFormTag german_tags[]={{"nom",1},{"gen",2},{"dat",3},{"acc",4}};
constexpr V german_tables[]={"ArticlesUpperNominative","ArticlesLowerGenitive","ArticlesLowerDative",
                             "ArticlesLowerAccusative"};
constexpr std::uint8_t german_masks[]={b::guillemet, b::guillemet|b::curly,
                                       b::single_guillemet|b::guillemet|b::round, b::guillemet|b::round};
constexpr GrammarMarker german_markers[]={{"<Der>",true},{"<Die>",true},{"<Das>",true},{"<Ein>",true},
                                          {"<Eine>",true},{"<EinN>",true}};
constexpr GrammarPronounTag german_pronouns[]={{"Sie/Er",0},{"sie/er",1}};

constexpr GrammarDescriptor descriptors[]={
    {ScriptId::en,english_tags,false,english_tables,all2,english_markers,english_pronouns,2,b::square,0,1},
    {ScriptId::literal,english_tags,false,english_tables,all2,english_markers,english_pronouns,2,b::square,0,1},
    {ScriptId::fr,french_tags,false,french_tables,all4,french_markers,french_pronouns,2,b::square,0,1},
    {ScriptId::fr_extended,french_tags,false,french_tables,all4,french_markers,french_pronouns,2,b::square,0,1},
    {ScriptId::pt_br,portuguese_tags,false,possessive_tables,all3,portuguese_markers,portuguese_pronouns,1,b::square,0,1},
    {ScriptId::es,spanish_tags,false,possessive_tables,all3,spanish_markers,spanish_pronouns,1,b::square,0,1},
    {ScriptId::ca,catalan_tags,false,possessive_tables,all3,catalan_markers,catalan_pronouns,2,b::square,0,1},
    {ScriptId::de,german_tags,true,german_tables,german_masks,german_markers,german_pronouns,2,b::all,b::square,1},
};
static_assert(std::size(descriptors)==script_count);
}
const GrammarDescriptor& grammar_descriptor(ScriptId script) {
    const auto& d=descriptors[static_cast<std::size_t>(script)];
    return d;
}
}
