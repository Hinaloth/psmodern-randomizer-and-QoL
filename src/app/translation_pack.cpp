// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_pack.h"
#include "app/translation_grammar.h"
#include "app/retro_font.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <set>

namespace psmodern::app {
namespace {
using View=std::string_view;
[[noreturn]] void bad(const std::string& why) { throw std::runtime_error(why); }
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
// The bound on parsed data applies to each script separately.
struct Budget {
    std::size_t remaining=1024*1024;
    void use(std::size_t bytes) {
        if (bytes>remaining) bad("Prepared translation script exceeds 1 MiB.");
        remaining-=bytes;
    }
};
struct Row { std::string key; std::string selected,common; };
// A YAML comment starts at a '#' that follows a blank.
View drop_comment(View value) {
    for (std::size_t i=1;i<value.size();++i)
        if (value[i]=='#' && (value[i-1]==' ' || value[i-1]=='\t')) return trim(value.substr(0,i));
    return value.starts_with('#') ? View{} : value;
}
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
        } else if (value.starts_with('"')) {
            const auto close=value.find('"',1);
            if (close==value.npos || !drop_comment(trim(value.substr(close+1))).empty() ||
                value.substr(0,close).find('\\')!=value.npos) bad("Invalid quoted translation.");
            dest=value.substr(1,close-1);
        } else {
            // A plain scalar continues on more deeply indented lines; YAML
            // folds each break into one blank. Blank trailing lines end it.
            dest=drop_comment(value);
            std::string pending;
            while (source.starts_with("   ") && !source.starts_with("  - ")) {
                const auto part=drop_comment(trim(line(source)));
                if (part.empty()) {pending+='\n';continue;}
                dest+=pending.empty() ? std::string(" ") : pending;
                pending.clear();
                dest+=part;
            }
        }
    }
    return out;
}
constexpr View brackets="[]{}()\xc2\xab\xc2\xbb\xe2\x80\xb9\xe2\x80\xba";
char32_t decode(View& text) {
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
    text.remove_prefix(length);
    return c;
}
void append(std::string& out,char32_t c) {
    if (c<0x80) out+=char(c);
    else if (c<0x800) {out+=char(0xc0|(c>>6));out+=char(0x80|(c&63));}
    else {out+=char(0xe0|(c>>12));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
}
// Upstream prints the character the source holds; its encoder only turns a
// straight apostrophe into the typographic one. In dialogue and names `_`
// is upstream's blank that never breaks a line; it becomes U+00A0.
std::string letters(View text,bool menu=false) {
    std::string result;
    while (!text.empty()) {
        const auto c=decode(text);
        if (menu && std::u32string_view(U"┌─╖│║╘═╝").find(c)!=View::npos) {
            result+=' ';
        } else if (c=='~' || (menu && c=='_')) result+=' ';
        else if (c=='_') result+="\xc2\xa0";
        else if (c=='\'') result+="\xe2\x80\x99";
        else {
            if (!menu && (c<0x80 ? brackets.find(char(c))!=View::npos : c==0xab || c==0xbb || c==0x2039 || c==0x203a))
                bad("Bracket outside a list name in translation.");
            if (!retro::has_glyph(c)) bad("Unsupported translation glyph.");
            append(result,c);
        }
    }
    return result;
}
using Op=TranslationOp;
constexpr std::pair<View,Op> fixed_tags[]={
    {"end",Op::end},{"player",Op::player},{"item",Op::item},{"number",Op::number},{"monster",Op::monster},
    {"s",Op::plural},{"delay",Op::delay},{"line",Op::line},{"wait",Op::wait},{"wait more",Op::more}
};
bool same_ignoring_case(View a,View b) {
    return a.size()==b.size() && std::ranges::equal(a,b,[](char x,char y){
        return (x>='A' && x<='Z' ? x+32 : x)==(y>='A' && y<='Z' ? y+32 : y);});
}
// Wrap hints use upstream's two-hex-digit form and are ignored.
bool wrap_hint(View name) {
    constexpr View prefix="internal hint ";
    return name.size()==prefix.size()+2 && name.starts_with(prefix) &&
        std::ranges::all_of(name.substr(prefix.size()),[](char c){return std::isxdigit(static_cast<unsigned char>(c));});
}
TranslationToken tag(View name,const GrammarDescriptor& g) {
    if (const auto* t=std::ranges::find(fixed_tags,name,&std::pair<View,Op>::first);t!=std::end(fixed_tags))
        return {t->second,{}};
    if (wrap_hint(name)) return {Op::wrap_hint,{}};
    for (const auto& f:g.form_tags)
        if (g.form_tags_ignore_case ? same_ignoring_case(f.tag,name) : f.tag==name) return {Op::article,{},f.form};
    for (const auto& p:g.pronoun_tags) if (p.tag==name) return {Op::pronoun,{},p.index};
    bad("Unknown translation token <"+std::string(name)+">.");
}
bool list_op(Op op) { return op==Op::player || op==Op::item || op==Op::monster; }
TranslationRecord tokenize(View s,Budget& budget,const GrammarDescriptor& g) {
    TranslationRecord out;
    bool ended=false;
    while (!s.empty()) {
        if (ended || out.size()>=64) bad("Invalid translation token count or terminator.");
        TranslationToken token{Op::text,{}};
        if (s.front()=='<') {
            const auto close=s.find('>');
            if (close==s.npos) bad("Unterminated translation token.");
            token=tag(s.substr(1,close-1),g);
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
    // Upstream keeps an article selection until the next substring; it is
    // only meaningful directly before a list insertion.
    for (std::size_t i=0;i<out.size();++i)
        if (out[i].op==Op::article && !list_op(out[i+1].op)) bad("Article or case tag not followed by a name.");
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
View code(View full) { return trim(full.substr(0,full.find(';'))); }
// Brackets are parsed before the letter check. Each part opens and closes
// with the same kind and does not nest.
constexpr std::pair<View,View> bracket_kinds[]={
    {"[","]"},{"{","}"},{"(",")"},{"\xc2\xab","\xc2\xbb"},{"\xe2\x80\xb9","\xe2\x80\xba"}};
TranslationName name(View value,const GrammarDescriptor& g) {
    TranslationName result;
    if (value.starts_with('<')) {
        const auto end=value.find('>');
        if (end==value.npos) bad("Unterminated list marker.");
        const auto marker=value.substr(0,end+1);
        const auto m=std::ranges::find(g.markers,marker,&GrammarMarker::marker);
        if (m==g.markers.end()) bad("Unknown list article marker "+std::string(marker)+".");
        value.remove_prefix(marker.size());
        if (m->trailing_space) {
            if (!value.starts_with(' ')) bad("List article marker lacks its space.");
            value.remove_prefix(1);
        }
        result.article=unsigned(m-g.markers.begin())+1;
    } else value=trim(value);
    // Only one marker, at the start; a tag anywhere else is refused, not printed.
    if (value.find_first_of("<>")!=value.npos) bad("Misplaced list article marker.");
    std::string plain;
    const auto flush=[&](std::uint8_t kind,View text) {
        if (!text.empty() || kind) result.parts.push_back({kind,letters(text)});
    };
    while (!value.empty()) {
        std::size_t at=value.npos;
        unsigned kind=0;
        for (unsigned k=0;k<std::size(bracket_kinds);++k) {
            for (auto s:{bracket_kinds[k].first,bracket_kinds[k].second}) {
                const auto p=value.find(s);
                if (p<at) {at=p;kind=k;}
            }
        }
        if (at==value.npos) {flush(0,value);break;}
        const auto& [open,close]=bracket_kinds[kind];
        if (value.substr(at,open.size())!=open) bad("Unbalanced bracket in list name.");
        if (!(g.name_brackets&(1u<<kind))) bad("Unsupported bracket kind in list name.");
        flush(0,value.substr(0,at));
        value.remove_prefix(at+open.size());
        const auto end=value.find(close);
        if (end==value.npos) bad("Unbalanced bracket in list name.");
        const auto inside=value.substr(0,end);
        for (const auto& [o,c]:bracket_kinds)
            if (inside.find(o)!=View::npos || inside.find(c)!=View::npos) bad("Nested bracket in list name.");
        flush(static_cast<std::uint8_t>(1u<<kind),inside);
        value.remove_prefix(end+close.size());
    }
    result.name=result.text(g.window_mask);
    return result;
}
void lists(View source,TranslationVariant& variant,Budget& budget,const GrammarDescriptor& g) {
    std::vector<TranslationName>* dest=nullptr;
    while (!source.empty()) {
        const auto s=code(line(source));
        if (s=="Items:") dest=&variant.items;
        else if (s=="Names:") dest=&variant.players;
        else if (s=="Enemies:") dest=&variant.monsters;
        else if (s.starts_with("String ")) {
            if (!dest) bad("Misplaced translation list.");
            auto entry=name(quoted(s),g);
            if (entry.name.empty() && !dest->empty()) bad("Unexpected blank translation name.");
            std::size_t size=sizeof(TranslationName)+entry.name.size();
            for (const auto& p:entry.parts) size+=sizeof(p)+p.text.size();
            budget.use(size);
            dest->push_back(std::move(entry));
        } else if (!(s.empty() || s==".slot 2" || s=="Lists:" || s==".ends" ||
                     s.starts_with(".section "))) bad("Unsupported translation list declaration.");
    }
    if (variant.items.size()!=65 || variant.players.size()!=4 || variant.monsters.size()!=75)
        bad("Unexpected translation list length.");
}
std::vector<View> words(View s) {
    std::vector<View> out;
    while (!(s=trim(s)).empty()) {
        const auto end=s.find_first_of(", \t");
        out.push_back(s.substr(0,end));
        s.remove_prefix(end==s.npos ? s.size() : end);
        s=trim(s);
        if (s.starts_with(',')) s.remove_prefix(1);
    }
    return out;
}
// Characters of a reverse-stored article, reversed by code point.
std::string reversed(const std::string& value) {
    std::vector<View> letters;
    for (View rest=value;!rest.empty();) {
        const auto before=rest;
        (void)decode(rest);
        letters.push_back(before.substr(0,before.size()-rest.size()));
    }
    std::string out;
    for (auto it=letters.rbegin();it!=letters.rend();++it) out+=*it;
    return out;
}
// articles.asm: a selection chain (`ld de,Table` / `cp $0N` / jumps to
// _Start_Art), one `.dw` row per table and one Article per label.
void articles(View source,TranslationVariant& v,Budget& budget,const GrammarDescriptor& g) {
    std::map<std::string,std::optional<std::string>,std::less<>> words_by_label;
    std::map<std::string,std::vector<View>,std::less<>> tables;
    std::vector<std::pair<unsigned,View>> chain; // (compared value or 0 for the fall-through, table)
    View pending;
    bool chain_done=false;
    while (!source.empty()) {
        const auto s=code(line(source));
        if (s.empty()) continue;
        if (s.starts_with("ld de,")) {
            if (chain_done || !pending.empty()) bad("Invalid article selection.");
            pending=trim(s.substr(6));
        } else if (s.starts_with("cp $")) {
            const auto value=s.substr(4);
            if (pending.empty() || value.size()!=2 || !std::isxdigit(static_cast<unsigned char>(value[0])) ||
                !std::isxdigit(static_cast<unsigned char>(value[1]))) bad("Invalid article selection.");
            chain.emplace_back(std::stoul(std::string(value),nullptr,16),pending);
        } else if (s=="jr z,_Start_Art" || s=="jp z,_Start_Art") {
            if (pending.empty() || chain.empty() || chain.back().second!=pending) bad("Invalid article selection.");
            pending={};
        } else if (s=="jr _Start_Art" || s=="jp _Start_Art") {
            if (pending.empty()) bad("Invalid article selection.");
            chain.emplace_back(0,pending);
            pending={};chain_done=true;
        } else if (const auto colon=s.find(':');colon!=s.npos) {
            const auto label=trim(s.substr(0,colon));
            const auto rest=trim(s.substr(colon+1));
            if (rest.starts_with(".dw ")) {
                if (!tables.emplace(std::string(label),words(rest.substr(4))).second) bad("Duplicate article table.");
            } else if (rest.starts_with("Article ")) {
                // Declarations are charged where rows retain them.
                auto value=reversed(letters(quoted(rest)));
                if (!words_by_label.emplace(std::string(label),std::move(value)).second) bad("Duplicate article declaration.");
            } else bad("Unsupported article declaration.");
        } else bad("Unsupported article declaration.");
    }
    // The chain must select the descriptor's table for each form, the last
    // one by falling through.
    const auto forms=g.form_tables.size();
    if (!chain_done || chain.size()!=forms) bad("Article selection differs from the grammar descriptor.");
    for (unsigned f=0;f<forms;++f) {
        const bool last=f+1==forms;
        if (chain[f].first!=(last ? 0u : f+1) || chain[f].second!=g.form_tables[f])
            bad("Article selection differs from the grammar descriptor.");
    }
    if (tables.size()!=forms) bad("Unexpected article table.");
    v.articles.assign(forms,{});
    std::set<View> used;
    for (unsigned f=0;f<forms;++f) {
        const auto table=tables.find(g.form_tables[f]);
        if (table==tables.end()) bad("Missing article table.");
        if (table->second.size()!=g.markers.size()) bad("Article table width differs from the list classes.");
        for (const auto label:table->second) {
            const auto word=words_by_label.find(label);
            if (word==words_by_label.end()) bad("Missing article declaration "+std::string(label)+".");
            // Each cell holds its own copy, so each reference is charged.
            budget.use(sizeof(std::string)+word->second->size());
            v.articles[f].push_back(*word->second);
            used.insert(label);
        }
    }
    // A declaration no row uses is outside the descriptor's grammar.
    if (used.size()!=words_by_label.size()) bad("Unused article declaration.");
}
// pronouns.asm: _PronounsF / _PronounsM, each followed by one `.dw` row.
void pronouns(View source,TranslationVariant& v,Budget& budget,const GrammarDescriptor& g) {
    std::map<std::string,std::string,std::less<>> strings;
    std::array<std::vector<View>,2> rows;
    std::array<bool,2> seen{};
    int pending=-1;
    while (!source.empty()) {
        const auto s=code(line(source));
        if (s.empty()) continue;
        if (s=="_PronounsF:" || s=="_PronounsM:") {
            pending=s=="_PronounsF:" ? 0 : 1;
            if (seen[pending]) bad("Duplicate pronoun table.");
            seen[pending]=true;
        } else if (s.starts_with(".dw ")) {
            if (pending<0) bad("Misplaced pronoun table.");
            rows[pending]=words(s.substr(4));
            pending=-1;
        } else if (const auto colon=s.find(':');colon!=s.npos && trim(s.substr(colon+1)).starts_with("String ")) {
            auto value=letters(quoted(s.substr(colon+1)));
            if (value.empty() || !strings.emplace(std::string(trim(s.substr(0,colon))),std::move(value)).second)
                bad("Invalid pronoun declaration.");
        } else bad("Unsupported pronoun declaration.");
    }
    std::set<View> used;
    for (unsigned gender=0;gender<2;++gender) {
        if (!seen[gender] || rows[gender].size()!=g.pronoun_count) bad("Pronoun table differs from the grammar descriptor.");
        for (const auto label:rows[gender]) {
            const auto it=strings.find(label);
            if (it==strings.end()) bad("Missing pronoun declaration.");
            budget.use(sizeof(std::string)+it->second.size());
            v.pronouns[gender].push_back(it->second);
            used.insert(label);
        }
    }
    if (used.size()!=strings.size()) bad("Unused pronoun declaration.");
}
void plurals(View source,TranslationVariant& v,Budget& budget,const GrammarDescriptor& g) {
    bool seen=false;
    while (!source.empty()) {
        const auto s=code(line(source));
        if (s.empty()) continue;
        if (!s.starts_with(".stringmap script ") || seen) bad("Invalid plural declaration.");
        seen=true;
        v.plural=letters(quoted(s));
    }
    // Upstream loads the suffix as one tile into a register (`ld a,n`).
    unsigned count=0;
    for (View rest=v.plural;!rest.empty();++count) (void)decode(rest);
    if (count!=g.plural_letters) bad("Unsupported plural suffix.");
    budget.use(v.plural.size());
}
void title_messages(const TranslationMembers& members,View language,TranslationVariant& v,Budget& budget,
                    const GrammarDescriptor& g) {
    // The patch replaces the original Continue conversation. These five
    // commented offsets still have translations for the cartridge's own flow;
    // every script has its own, the literal one in the base file.
    const auto file=language=="literal" ? std::string("script.yaml") : std::string(language)+"/script.yaml";
    const auto prompts=rows(members.at(file),"offsets:",language,false,true);
    for (unsigned i=0;i<title_offsets.size();++i) {
        const auto row=std::ranges::find(prompts,title_offsets[i],&Row::key);
        if (row==prompts.end() || row->selected.empty()) bad("Missing original Continue prompt.");
        // The upstream build never encodes these commented entries, and some
        // scripts repeat their folded last line after the terminator. The
        // prompt ends at its first terminator, as the cartridge stops there.
        View text=row->selected;
        std::size_t stop=text.npos;
        for (View end:{View("<end>"),View("<wait>"),View("<delay>")})
            if (const auto at=text.find(end);at!=text.npos) stop=std::min(stop,at+end.size());
        if (stop!=text.npos) text=text.substr(0,stop);
        try { v.title[i]=tokenize(text,budget,g); }
        catch (const std::runtime_error& e) {
            bad(std::string(e.what())+" ("+std::string(language)+" prompt "+row->key+")");
        }
    }
}
// Reviewed cut positions (words of page 0 for the first call), in the order
// of records 304, 305, 306 and 311, by script.
constexpr std::array<std::array<unsigned char,4>,script_count> ending_cuts{{
    {4,4,5,8},{4,4,5,7},{7,4,6,9},{7,5,6,9},{8,4,6,7},{7,5,5,9},{6,5,5,7},{5,3,3,9}}};
// The first call must receive plain words of page 0, cut at a single space.
void check_ending_cuts(const TranslationVariant& v) {
    for (unsigned record:{304u,305u,306u,311u}) {
        const auto words=ending_cut_words(v.script,record);
        const auto& tokens=v.records.at(record);
        if (tokens.front().op!=Op::text) bad("Ending cut of record "+std::to_string(record)+" follows a tag.");
        const auto& text=tokens.front().text;
        std::size_t at=0;
        for (unsigned i=0;i<words;++i,++at) {
            at=text.find(' ',at);
            if (at==text.npos) bad("Ending cut of record "+std::to_string(record)+" lies beyond the plain text of its first page.");
        }
        --at;
        // Every counted word is non-empty: no leading or doubled blank.
        if (text.starts_with(' ') || text.substr(0,at+1).find("  ")!=text.npos)
            bad("Ending cut of record "+std::to_string(record)+" is not between two words.");
        if (!at || text[at-1]==' ' || at+1>=text.size() || text[at+1]==' ')
            bad("Ending cut of record "+std::to_string(record)+" is not between two words.");
    }
}
TranslationVariant variant(const TranslationMembers& members,ScriptId script) {
    Budget budget;
    const auto& g=grammar_descriptor(script);
    const auto language=script_name(script);
    TranslationVariant v;
    v.script=script;
    for (const auto& row:merged(members,"script.yaml","offsets:",language,false)) {
        budget.use(sizeof(TranslationRecord));
        try { v.records.push_back(tokenize(row.selected,budget,g)); }
        catch (const std::runtime_error& e) {
            bad(std::string(e.what())+" ("+std::string(language)+" record "+row.key+")");
        }
    }
    if (v.records.size()!=459) bad("Incomplete SMS Power! script inventory.");
    check_ending_cuts(v);
    title_messages(members,language,v,budget,g);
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
    lists(members.at(dir+"lists.asm"),v,budget,g);
    articles(members.at(dir+"articles.asm"),v,budget,g);
    pronouns(members.at(dir+"pronouns.asm"),v,budget,g);
    plurals(members.at(dir+"plurals.asm"),v,budget,g);
    return v;
}
constexpr std::array<View,6> script_members{"script.yaml","menus.yaml","lists.asm","articles.asm","pronouns.asm","plurals.asm"};
}
std::string TranslationName::text(std::uint8_t mask) const {
    std::string out;
    for (const auto& p:parts) if (!p.bracket || (p.bracket&mask)) out+=p.text;
    return out;
}
const TranslationVariant* TranslationPack::script(ScriptId id) const {
    if (id==ScriptId::en) return &edited;
    if (id==ScriptId::literal) return &literal;
    const auto& slot=added[static_cast<std::size_t>(id)-2];
    return slot ? &*slot : nullptr;
}
unsigned ending_cut_words(ScriptId script,unsigned record) {
    const auto& row=ending_cuts[static_cast<std::size_t>(script)];
    switch (record) {
    case 304: return row[0];
    case 305: return row[1];
    case 306: return row[2];
    case 311: return row[3];
    default: return 0;
    }
}
TranslationPack parse_translation(const TranslationMembers& members) {
    TranslationPack pack{variant(members,ScriptId::en),variant(members,ScriptId::literal),{}};
    // Either the milestone 21 member set (two scripts) or all eight scripts.
    unsigned present=0;
    for (std::size_t i=2;i<script_count;++i)
        for (const auto file:script_members)
            present+=members.contains(std::string(script_names[i])+"/"+std::string(file));
    if (present!=0 && present!=(script_count-2)*script_members.size()) bad("Incomplete translation script members.");
    if (present)
        for (std::size_t i=2;i<script_count;++i) pack.added[i-2]=variant(members,static_cast<ScriptId>(i));
    return pack;
}
retro::Script TranslationVariant::render(unsigned record,unsigned player,unsigned item,unsigned monster,unsigned number) const {
    const auto& g=grammar_descriptor(script);
    retro::Script result;
    std::string page;
    bool multiple=false;
    std::uint8_t form=0;
    const auto& tokens=record<records.size() ? records.at(record) : title.at(record-records.size());
    for (const auto& t:tokens) {
        switch (t.op) {
        case Op::text: page+=t.text;break;
        case Op::player: case Op::item: case Op::monster: {
            const auto& entry=t.op==Op::player ? players.at(player) : t.op==Op::item ? items.at(item) : monsters.at(monster);
            // An article or case tag selects the article of the name's class
            // and the bracketed parts its form prints (text-renderer.asm).
            if (form && entry.article) page+=articles.at(form-1).at(entry.article-1);
            page+=entry.text(form ? g.form_masks[form-1] : 0);
            form=0;
            break;
        }
        case Op::article: form=t.value;break;
        case Op::number: page+=std::to_string(number);multiple=number!=1;break;
        case Op::plural: if (multiple) page+=plural;break;
        case Op::pronoun: page+=pronouns[player==0 ? 0 : 1].at(t.value);break;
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
