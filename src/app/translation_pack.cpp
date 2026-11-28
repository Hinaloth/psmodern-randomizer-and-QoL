// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_pack.h"
#include "app/retro_font.h"
#include <algorithm>
#include <stdexcept>

namespace psmodern::app {
namespace {
using View=std::string_view;
[[noreturn]] void bad(const char* why) { throw std::runtime_error(why); }
View trim(View s) {
    const auto first=s.find_first_not_of(" \r\t");
    return first==s.npos ? View{} : s.substr(first,s.find_last_not_of(" \r\t")-first+1);
}
View line(View& s) {
    const auto end=s.find('\n');
    const auto result=s.substr(0,end);
    s.remove_prefix(end==s.npos ? s.size() : end+1);
    return result.ends_with('\r') ? result.substr(0,result.size()-1) : result;
}
struct Budget {
    std::size_t remaining=1024*1024;
    void use(std::size_t bytes) {
        if (bytes>remaining) bad("Prepared translation exceeds 1 MiB.");
        remaining-=bytes;
    }
};
struct Row { std::string key; std::string selected,common; };
// This is the pinned source's record format: top-level lists, plain and
// double-quoted scalars, and four-space literal blocks. Only selected
// fields are copied. Width/height directives do not introduce a record.
constexpr std::array<View,5> title_offsets{"#07e3","#07ee","#07fe","#082f","#083a"};
std::vector<Row> rows(View source,View id,View language,bool menu,bool title=false) {
    std::vector<Row> out;
    Row* current=nullptr;
    while (!source.empty()) {
        auto s=line(source);
        if (s.starts_with("- ")) {
            current=nullptr;
            s.remove_prefix(2);
            if (!s.starts_with(id)) continue;
            auto key=trim(s.substr(id.size()));
            if (title) {
                if (std::ranges::find(title_offsets,key)==title_offsets.end()) continue;
            } else key=trim(key.substr(0,key.find('#')));
            if (key.empty()) continue;
            if (out.size()>=600) bad("Too many translation records.");
            out.push_back({std::string(key),{},{}});
            current=&out.back();
            continue;
        }
        if (!current || !s.starts_with("  ")) continue;
        s.remove_prefix(2);
        const auto colon=s.find(':');
        if (colon==s.npos) continue;
        const auto field=s.substr(0,colon);
        if (field!=language && field!="all") continue;
        auto value=trim(s.substr(colon+1));
        auto& dest=field=="all" ? current->common : current->selected;
        if (!dest.empty()) bad("Duplicate translation field.");
        if (value=="|") {
            while (source.starts_with("    ")) {
                auto part=line(source).substr(4);
                if (menu && !dest.empty()) dest+='\n';
                dest+=part;
            }
        } else {
            if (value.starts_with('"')) {
                if (value.size()<2 || !value.ends_with('"')) bad("Invalid quoted translation.");
                value=value.substr(1,value.size()-2);
            }
            dest=value;
        }
    }
    return out;
}
using Op=TranslationOp;
constexpr std::pair<View,Op> tags[]={
    {"end",Op::end},{"player",Op::player},{"item",Op::item},{"number",Op::number},{"monster",Op::monster},
    {"article",Op::article},{"Article",Op::initial_article},{"s",Op::plural},{"he/she",Op::subject},
    {"his/her",Op::possessive},{"internal hint 02",Op::wrap_hint},{"delay",Op::delay},{"line",Op::line},
    {"wait",Op::wait},{"wait more",Op::more}
};
std::string letters(View text,bool menu=false) {
    std::string result;
    while (!text.empty()) {
        const auto lead=static_cast<unsigned char>(text.front());
        const unsigned length=lead<128 ? 1 : lead>=0xc2 && lead<0xe0 ? 2 : lead>=0xe0 && lead<=0xef ? 3 : 0;
        if (!length || text.size()<length) bad("Invalid translation character.");
        char32_t c=length==1 ? lead : lead & (0x7f>>length);
        for (unsigned i=1;i<length;++i) {
            const auto next=static_cast<unsigned char>(text[i]);
            if ((next&0xc0)!=0x80) bad("Invalid UTF-8 in translation.");
            c=(c<<6)|(next&63);
        }
        if (length==3 && c<0x800) bad("Invalid UTF-8 in translation.");
        if (menu && std::u32string_view(U"\u250c\u2500\u2556\u2502\u2551\u2558\u2550\u255d").find(c)!=View::npos) {
            result+=' ';
        } else if (c=='~' || (menu && c=='_')) result+=' ';
        else if (c=='\'') result+="\xe2\x80\x99";
        else {
            if (!retro::has_glyph(c)) bad("Unsupported translation glyph.");
            result+=text.substr(0,length);
        }
        text.remove_prefix(length);
    }
    return result;
}
TranslationRecord tokenize(View s,Budget& budget) {
    TranslationRecord out;
    bool ended=false;
    while (!s.empty()) {
        if (ended || out.size()>=64) bad("Invalid translation token count or terminator.");
        TranslationToken token{Op::text,{}};
        if (s.front()=='<') {
            const auto close=s.find('>');
            if (close==s.npos) bad("Unterminated translation token.");
            const auto name=s.substr(1,close-1);
            const auto* tag=std::ranges::find_if(tags,[&](const auto& t){return t.first==name;});
            if (tag==std::end(tags)) bad("Unknown translation token.");
            token.op=tag->second;
            ended=token.op==Op::end || token.op==Op::wait || token.op==Op::delay;
            s.remove_prefix(close+1);
        } else {
            const auto run=s.substr(0,s.find('<'));
            token.text=letters(run);
            s.remove_prefix(run.size());
        }
        budget.use(sizeof(token)+token.text.size());
        out.push_back(std::move(token));
    }
    if (!ended) bad("Missing translation terminator.");
    return out;
}
std::vector<Row> merged(const TranslationMembers& members,View file,View id,View language,bool menu) {
    auto base=rows(members.at(std::string(file)),id,language,menu);
    auto overrides=rows(members.at(std::string(language)+"/"+std::string(file)),id,language,menu);
    for (auto& row:base) {
        const auto it=std::ranges::find(overrides,row.key,&Row::key);
        if (it!=overrides.end() && !it->selected.empty()) row.selected=std::move(it->selected);
        if (row.selected.empty() && menu) row.selected=std::move(row.common);
        if (row.selected.empty()) bad("Translation record is missing its selected language.");
    }
    return base;
}
View quoted(View s) {
    const auto first=s.find('"'), last=s.rfind('"');
    if (first==s.npos || last==first || !trim(s.substr(last+1)).empty()) bad("Invalid translation data string.");
    return s.substr(first+1,last-first-1);
}
void lists(View source,TranslationVariant& variant,Budget& budget) {
    std::vector<TranslationName>* dest=nullptr;
    while (!source.empty()) {
        const auto full=line(source);
        const auto s=trim(full.substr(0,full.find(';')));
        if (s=="Items:") dest=&variant.items;
        else if (s=="Names:") dest=&variant.players;
        else if (s=="Enemies:") dest=&variant.monsters;
        else if (s.starts_with("String ")) {
            if (!dest) bad("Misplaced translation list.");
            auto value=quoted(s);
            unsigned article=0;
            if (value.starts_with('<')) {
                const auto end=value.find('>');
                const auto marker=value.substr(0,end+1);
                if (marker=="<A>") article=1;
                else if (marker=="<An>") article=2;
                else if (marker=="<The>") article=3;
                else bad("Unknown list article marker.");
                value.remove_prefix(marker.size());
            }
            auto name=letters(trim(value));
            if (name.empty() && !dest->empty()) bad("Unexpected blank translation name.");
            std::string extended;
            if (const auto first=name.find('['); first!=name.npos) {
                const auto close=name.find(']',first+1);
                if (close==name.npos || name.find_first_of("[]",close+1)!=name.npos)
                    bad("Invalid optional translation name part.");
                extended=name.substr(0,first)+name.substr(first+1,close-first-1)+name.substr(close+1);
                name.erase(first,close-first+1);
            }
            budget.use(sizeof(TranslationName)+name.size()+extended.size());
            dest->push_back({std::move(name),article,std::move(extended)});
        } else if (!(s.empty() || s==".slot 2" || s=="Lists:" || s==".ends" ||
                     s.starts_with(".section "))) bad("Unsupported translation list declaration.");
    }
    if (variant.items.size()!=65 || variant.players.size()!=4 || variant.monsters.size()!=75)
        bad("Unexpected translation list length.");
}
template<std::size_t N>
void grammar(View source,const std::array<View,N>& labels,View macro,std::array<std::string,N>& output,Budget& budget) {
    while (!source.empty()) {
        auto s=trim(line(source));
        const auto colon=s.find(':');
        if (colon==s.npos) continue;
        const auto label=s.substr(0,colon);
        const auto key=std::ranges::find(labels,label);
        if (key==labels.end()) continue;
        s=trim(s.substr(colon+1));
        if (!s.starts_with(macro)) bad("Invalid translation grammar declaration.");
        auto value=letters(quoted(s));
        if (macro=="Article ") std::ranges::reverse(value); // reverse-stored ASCII article, including its space
        auto& target=output[key-labels.begin()];
        if (!target.empty()) bad("Duplicate grammar declaration.");
        budget.use(value.size());
        target=std::move(value);
    }
    for (const auto& value:output) if (value.empty()) bad("Missing translation grammar declaration.");
}
void title_messages(const TranslationMembers& members,View language,TranslationVariant& v,Budget& budget) {
    // The patch replaces the original Continue conversation. These five
    // commented offsets still have translations for the cartridge's own flow.
    const auto file=language=="en" ? "en/script.yaml" : "script.yaml";
    const auto prompts=rows(members.at(file),"offsets:",language,false,true);
    for (unsigned i=0;i<title_offsets.size();++i) {
        const auto row=std::ranges::find(prompts,title_offsets[i],&Row::key);
        if (row==prompts.end()) bad("Missing original Continue prompt.");
        v.title[i]=tokenize(row->selected,budget);
    }
}
TranslationVariant variant(const TranslationMembers& members,View language,Budget& budget) {
    TranslationVariant v;
    v.localized=language=="en";
    for (const auto& row:merged(members,"script.yaml","offsets:",language,false)) {
        budget.use(sizeof(TranslationRecord));
        v.records.push_back(tokenize(row.selected,budget));
    }
    if (v.records.size()!=459) bad("Incomplete SMS Power! script inventory.");
    title_messages(members,language,v,budget);
    for (const auto& row:merged(members,"menus.yaml","name:",language,true)) {
        budget.use(row.key.size()+sizeof(std::vector<std::string>));
        auto& contents=v.menus[row.key];
        View remaining=row.selected;
        while (!remaining.empty()) {
            auto decoded=letters(line(remaining),true);
            auto label=std::string(trim(decoded));
            budget.use(sizeof(std::string)+label.size());
            contents.push_back(std::move(label));
        }
    }
    const auto dir=std::string(language)+"/";
    lists(members.at(dir+"lists.asm"),v,budget);
    constexpr std::array<View,6> arts{"_a","_an","_the","_A","_An","_The"};
    constexpr std::array<View,4> pron{"_PronounShe","_PronounHer","_PronounHe","_PronounHis"};
    grammar(members.at(dir+"articles.asm"),arts,"Article ",v.articles,budget);
    grammar(members.at(dir+"pronouns.asm"),pron,"String ",v.pronouns,budget);
    View plural=members.at(dir+"plurals.asm");
    while (!plural.empty()) {
        const auto s=trim(line(plural));
        if (s.empty() || s.starts_with(';')) continue;
        if (!s.starts_with(".stringmap script ") || !v.plural.empty()) bad("Invalid plural declaration.");
        v.plural=letters(quoted(s));
        budget.use(v.plural.size());
    }
    if (v.plural!="s") bad("Unsupported English plural suffix.");
    return v;
}
}
TranslationPack parse_translation(const TranslationMembers& members) {
    Budget budget;
    return {variant(members,"en",budget),variant(members,"literal",budget)};
}
retro::Script TranslationVariant::render(unsigned record,unsigned player,unsigned item,unsigned monster,unsigned number) const {
    retro::Script result;
    std::string page;
    bool multiple=false;
    const auto& tokens=record<records.size() ? records.at(record) : title.at(record-records.size());
    for (std::size_t i=0;i<tokens.size();++i) {
        const auto& t=tokens[i];
        switch (t.op) {
        case Op::text: page+=t.text;break;
        case Op::player: page+=players.at(player).name;break;
        case Op::item: {
            const auto& entry=items.at(item);
            const bool expanded=i && (tokens[i-1].op==Op::article || tokens[i-1].op==Op::initial_article);
            page+=(expanded && !entry.extended.empty()) ? entry.extended : entry.name;
            break;
        }
        case Op::monster: page+=monsters.at(monster).name;break;
        case Op::number: page+=std::to_string(number);multiple=number!=1;break;
        case Op::article: case Op::initial_article: {
            const bool enemy=tokens.at(i+1).op==Op::monster;
            const auto which=enemy ? monsters.at(monster).article : items.at(item).article;
            if (which) page+=articles.at(which-1+(t.op==Op::initial_article ? 3 : 0));
            break;
        }
        case Op::plural: if (multiple) page+=plural;break;
        case Op::subject: case Op::possessive: page+=pronouns[(player==0 ? 0 : 2)+(t.op==Op::possessive)];break;
        case Op::wrap_hint: break; // proportional wrapping already measures the expanded word
        case Op::line: page+='\n';break;
        case Op::more: result.pages.push_back(std::move(page));page.clear();break;
        case Op::wait: result.ending=retro::TextEnd::button;break;
        case Op::end: result.ending=retro::TextEnd::immediate;break;
        case Op::delay: result.ending=retro::TextEnd::delay;break;
        }
    }
    result.pages.push_back(std::move(page));
    return result;
}
}
