// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_text.h"
#include "app/translation_import.h"
#include "app/translation_grammar.h"
#include "app/translation_download.h"
#include "app/frame_driver.h"
#include "app/language_mapping.h"
#include "app/retro_font.h"
#include "game/routines.h"
#include "rom/sha1.h"
#include "temporary_cleanup.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace psmodern::app;
namespace {
void check(bool ok,const std::string& message) { if (!ok) throw std::runtime_error(message); }
// ---------------------------------------------------------------------------
// Expected grammar, generated from the independent table (structure only).
struct ExpectedForm { const char* tag; unsigned form; const char* table; };
struct ExpectedClass { const char* marker; unsigned column; };
struct ExpectedPronoun { const char* tag; unsigned index; };
struct ExpectedBrackets { bool german; unsigned window,none; std::array<unsigned,4> cases; };
struct ExpectedGrammar {
    const char* script;
    std::vector<ExpectedForm> forms;
    std::vector<ExpectedClass> classes;
    std::vector<ExpectedPronoun> pronouns;
    std::array<bool,3> plural;
    ExpectedBrackets brackets;
};
const std::vector<ExpectedGrammar> expected_grammar={
#include "translation_grammar_expected.inc"
};
// The table's prose (section 2): outside German, name windows and a
// dialogue insertion without an article print no bracketed part, and an
// article tag prints all of them.
constexpr unsigned all_brackets=31;
// Reviewed ending cuts (m23-evidence/ending-cuts.md, section 4): words of
// page 0 for the first call of records 304, 305, 306 and 311, by script.
constexpr std::array<std::array<unsigned,4>,script_count> reviewed_cuts{{
    {4,4,5,8},{4,4,5,7},{7,4,6,9},{7,5,6,9},{8,4,6,7},{7,5,5,9},{6,5,5,7},{5,3,3,9}}};
// Words of the whole page 0 and page counts of the real records (section 6).
constexpr std::array<std::array<unsigned,4>,script_count> reviewed_totals{{
    {9,8,10,20},{10,8,11,19},{11,11,11,22},{13,9,11,19},{14,11,11,19},{17,8,11,23},{14,8,13,21},{11,8,15,19}}};
constexpr std::array<unsigned,4> cut_records{304,305,306,311};

// ---------------------------------------------------------------------------
// Fixtures contain invented words only. The archive manifest is tested
// independently of the script grammar and is never relaxed for tests.
struct Shape {
    std::string script;
    std::vector<ExpectedForm> forms;
    std::vector<std::pair<std::string,bool>> markers; // by column; trailing space
    std::vector<ExpectedPronoun> pronouns;
    bool german=false;
    unsigned pronoun_count() const {unsigned n=0;for (const auto& p:pronouns) n=std::max(n,p.index+1);return n;}
};
Shape english(const char* name) {
    return {name,{{"article",1,"ArticlesLower"},{"Article",2,"ArticlesInitialUpper"}},
            {{"<A>",true},{"<An>",true},{"<The>",true}},{{"he/she",0},{"his/her",1}}};
}
const std::set<std::string> elision_markers{"<de l'>","<d'>","<l'>"};
Shape shape(const ExpectedGrammar& e) {
    Shape s{e.script,e.forms,{},e.pronouns,e.brackets.german};
    auto classes=e.classes;
    std::ranges::sort(classes,{},&ExpectedClass::column);
    // Whether a marker consumes a separating space is not in the table. The
    // fixture keeps its own list, independent of the production descriptor:
    // the elisions encode without a space (fr and ca script.tbl), every other
    // marker with one. The matrix asserts the rendered boundary.
    for (const auto& c:classes) s.markers.emplace_back(c.marker,!elision_markers.contains(c.marker));
    return s;
}
std::vector<Shape> shapes() {
    std::vector<Shape> out{english("en"),english("literal")};
    for (const auto& e:expected_grammar) out.push_back(shape(e));
    return out;
}
const std::string apostrophe="\xe2\x80\x99";
// Each matrix cell gets its own made-up word, with an accented letter and,
// in even columns, an elision, so a byte-wise reversal would be caught.
std::vector<std::string> cell_pieces(unsigned form,unsigned column) {
    return {"\xc3\xa0","q",std::string(1,char('a'+form)),std::string(1,char('a'+column)),column%2 ? " " : apostrophe};
}
std::string cell(unsigned form,unsigned column) {
    std::string out;
    for (const auto& p:cell_pieces(form,column)) out+=p;
    return out;
}
std::string stored_cell(unsigned form,unsigned column) {
    auto pieces=cell_pieces(form,column);
    std::string out;
    for (auto it=pieces.rbegin();it!=pieces.rend();++it) out+=(*it==apostrophe && column%4==0) ? "'" : *it;
    return out;
}
// Bracketed parts: kind k (in bit order [ { ( « ‹) holds letter 'a'+k.
constexpr std::array<std::pair<const char*,const char*>,5> kinds{{
    {"[","]"},{"{","}"},{"(",")"},{"\xc2\xab","\xc2\xbb"},{"\xe2\x80\xb9","\xe2\x80\xba"}}};
std::string bracketed(bool german) {
    std::string out;
    for (unsigned k=0;k<(german ? 5u : 1u);++k) out+=std::string(kinds[k].first)+char('a'+k)+kinds[k].second;
    return out;
}
std::string masked(bool german,unsigned mask) {
    std::string out;
    for (unsigned k=0;k<(german ? 5u : 1u);++k) if (mask&(1u<<k)) out+=char('a'+k);
    return out;
}
std::string item_noun(unsigned column) { return std::string("Nit")+char('a'+column); }
std::string monster_noun(unsigned column) { return std::string("Nmo")+char('a'+column); }
std::string player_noun(unsigned p) { return std::string("Npl")+char('a'+p); }
std::string default_text(const Shape& s) { return "One two three four five six seven eight nine "+s.script+"."; }
std::string record_text(const Shape& s,unsigned i) {
    const auto f=s.forms.size();
    if (i>=10 && i<10+f) return "<"+std::string(s.forms[i-10].tag)+"><item><end>";
    if (i>=20 && i<20+f) return "<"+std::string(s.forms[i-20].tag)+"><monster><end>";
    if (i>=30 && i<30+f) return "<"+std::string(s.forms[i-30].tag)+"><player><end>";
    if (i==40) return "<item><end>";
    if (i==41) return "<monster><end>";
    if (i==42) return "<player><end>";
    if (i>=50 && i<50+s.pronouns.size()) return "<"+std::string(s.pronouns[i-50].tag)+"><end>";
    if (i==60) return "<number> unit<s><end>";
    return default_text(s)+"<end>";
}
std::string marked(const Shape& s,unsigned column,const std::string& noun) {
    const auto& [marker,space]=s.markers.at(column);
    return marker+(space ? " " : "")+noun;
}
std::string lists(const Shape& s) {
    const auto classes=unsigned(s.markers.size());
    std::string out="; invented\n.slot 2\n.section \"Lists\" superfree\nLists:\n\nItems:\n  String \" \" ; blank\n";
    unsigned n=1;
    for (unsigned c=0;c<classes;++c,++n) out+="  String \""+marked(s,c,item_noun(c))+"\"\n";
    out+="  String \"Brk"+bracketed(s.german)+"\"\n";++n;
    for (;n<65;++n) out+="  String  \"Plain\"\n";
    out+="Names:\n";
    for (unsigned p=0;p<4;++p) out+="  String \""+marked(s,p%classes,player_noun(p)+bracketed(s.german))+"\"\n";
    out+="Enemies:\n  String \" \"\n";
    n=1;
    for (unsigned c=0;c<classes;++c,++n) out+="  String \""+marked(s,c,monster_noun(c))+"\"\t; note\n";
    out+="  String \"Brk"+bracketed(s.german)+"\"\n";++n;
    for (;n<75;++n) out+="  String \"Plain\"\n";
    return out+".ends\n";
}
std::string articles(const Shape& s) {
    auto forms=s.forms;
    std::ranges::sort(forms,{},&ExpectedForm::form);
    std::string out;
    for (unsigned f=0;f<forms.size();++f) {
        out+="      ld de,"+std::string(forms[f].table)+"\n";
        if (f+1<forms.size()) out+="      cp $0"+std::to_string(forms[f].form)+"      ; invented\n      jr z,_Start_Art\n\n";
        else out+="      jp _Start_Art\n\n; Order is invented\n";
    }
    for (const auto& f:forms) {
        out+=std::string(f.table)+": .dw ";
        for (unsigned c=0;c<s.markers.size();++c) out+=(c ? ", " : "")+("_c"+std::to_string(f.form)+"_"+std::to_string(c));
        out+="\n";
    }
    for (const auto& f:forms)
        for (unsigned c=0;c<s.markers.size();++c)
            out+="_c"+std::to_string(f.form)+"_"+std::to_string(c)+": Article \""+stored_cell(f.form,c)+"\"\n";
    return out;
}
// Every cell of every table refers to one declaration.
std::string shared_articles(const Shape& s,const std::string& stored) {
    auto out=articles(s);
    out.resize(out.find("; Order is invented\n"));
    auto forms=s.forms;
    std::ranges::sort(forms,{},&ExpectedForm::form);
    for (const auto& f:forms) {
        out+=std::string(f.table)+": .dw ";
        for (unsigned c=0;c<s.markers.size();++c) out+=c ? ", _shared" : "_shared";
        out+="\n";
    }
    return out+"_shared: Article \""+stored+"\"\n";
}
std::string pronoun_word(bool female,unsigned index) { return std::string(female ? "Fpr" : "Mpr")+char('a'+index); }
std::string pronouns(const Shape& s) {
    std::string out="; Values by index (invented)\n";
    for (bool female:{true,false}) {
        out+=female ? "_PronounsF:\n.dw " : "_PronounsM:\n.dw ";
        for (unsigned i=0;i<s.pronoun_count();++i) out+=(i ? ", _" : "_")+pronoun_word(female,i);
        out+="\n";
        for (unsigned i=0;i<s.pronoun_count();++i) out+="_"+pronoun_word(female,i)+": String \""+pronoun_word(female,i)+"\"\n";
    }
    return out;
}
constexpr std::array<const char*,5> title_keys{"#07e3","#07ee","#07fe","#082f","#083a"};
TranslationMembers fixture() {
    TranslationMembers m;
    const auto all=shapes();
    auto& base=m["script.yaml"];
    for (unsigned i=0;i<459;++i) base+="- offsets: "+std::to_string(i)+"\n  literal: "+record_text(all[1],i)+"\n";
    base+=" - ignored\n- offsets: # inactive\n  literal: Ignored<unknown>\n";
    for (const auto* key:title_keys) base+=std::string("- offsets: ")+key+"\n  literal: Fixture<end>\n";
    m["menus.yaml"]="- name: Panel\n  all: Common\n  literal: Literal\n- name: Shared\n  all: Same\n";
    for (const auto& s:all) {
        const auto dir=s.script+"/";
        if (s.script!="literal") {
            auto& own=m[dir+"script.yaml"];
            for (unsigned i=0;i<459;++i) own+="- offsets: "+std::to_string(i)+"\n  "+s.script+": "+record_text(s,i)+"\n";
            for (const auto* key:title_keys) own+=std::string("- offsets: ")+key+"\n  "+s.script+": Prompt "+std::string(key+1)+"<end>\n";
            m[dir+"menus.yaml"]="- name: Panel\n  "+s.script+": Edited\n";
        }
        m[dir+"lists.asm"]=lists(s);
        m[dir+"articles.asm"]=articles(s);
        m[dir+"pronouns.asm"]=pronouns(s);
        m[dir+"plurals.asm"]="; invented\n  .stringmap script \"z\"\n";
    }
    m["literal/script.yaml"]="- offsets: unused\n";
    m["literal/menus.yaml"]="- name: unused\n";
    return m;
}
// The milestone 21 member set: the two English scripts only.
TranslationMembers english_fixture() {
    auto m=fixture();
    std::erase_if(m,[](const auto& entry){
        return !(entry.first.find('/')==std::string::npos || entry.first.starts_with("en/") || entry.first.starts_with("literal/"));});
    return m;
}
void replace_record(TranslationMembers& m,const std::string& script,unsigned record,const std::string& text) {
    auto& file=m[script=="literal" ? "script.yaml" : script+"/script.yaml"];
    const auto key="- offsets: "+std::to_string(record)+"\n  "+script+": ";
    const auto at=file.find(key);
    check(at!=std::string::npos,"fixture record");
    const auto start=at+key.size();
    file.replace(start,file.find('\n',start)-start,text);
}
void replace_text(TranslationMembers& m,const std::string& member,const std::string& from,const std::string& to) {
    auto& file=m.at(member);
    const auto at=file.find(from);
    check(at!=std::string::npos,"fixture text "+from);
    file.replace(at,from.size(),to);
}
void refuses(const std::function<void()>& fn,const std::string& reason) {
    try { fn(); } catch (const std::runtime_error& e) {
        check(std::string(e.what()).find(reason)!=std::string::npos,"Refused for another reason: "+std::string(e.what())+" (expected "+reason+")");
        return;
    }
    throw std::runtime_error("Invalid input accepted: "+reason);
}
void refuses_members(const std::function<void(TranslationMembers&)>& change,const std::string& reason) {
    auto m=fixture();
    change(m);
    refuses([&]{(void)parse_translation(m);},reason);
}
const TranslationVariant& script(const TranslationPack& pack,const std::string& name) {
    const auto* v=pack.script(*script_by_name(name));
    check(v!=nullptr,"script missing from pack: "+name);
    return *v;
}
std::string page(const TranslationVariant& v,unsigned record,unsigned player=0,unsigned item=0,unsigned monster=0,unsigned number=0) {
    const auto s=v.render(record,player,item,monster,number);
    check(s.pages.size()==1,"single page expected");
    return s.pages.front();
}
// ---------------------------------------------------------------------------
// Every cell of every form-by-class matrix, every player, the pronouns and
// the plural rule, against the independent table.
void grammar_matrix(const TranslationPack& pack) {
    for (const auto& s:shapes()) {
        const auto& v=script(pack,s.script);
        const auto classes=unsigned(s.markers.size());
        const auto* expected=s.script=="en" || s.script=="literal" ? nullptr :
            &*std::ranges::find_if(expected_grammar,[&](const auto& e){return s.script==e.script;});
        const auto dialogue_mask=[&](unsigned form){return expected && expected->brackets.german ? expected->brackets.cases.at(form-1) : all_brackets;};
        const unsigned none_mask=expected && expected->brackets.german ? expected->brackets.none : 0;
        const unsigned window_mask=expected && expected->brackets.german ? expected->brackets.window : 0;
        const auto where=s.script+": ";
        for (unsigned fi=0;fi<s.forms.size();++fi) {
            const auto form=s.forms[fi].form;
            for (unsigned c=0;c<classes;++c) {
                check(page(v,10+fi,0,1+c,0)==cell(form,c)+item_noun(c),where+"item cell "+s.forms[fi].tag+" column "+std::to_string(c));
                check(page(v,20+fi,0,0,1+c)==cell(form,c)+monster_noun(c),where+"enemy cell "+s.forms[fi].tag+" column "+std::to_string(c));
            }
            const auto brk="Brk"+masked(s.german,dialogue_mask(form));
            check(page(v,10+fi,0,classes+1,0)==brk && page(v,20+fi,0,0,classes+1)==brk,where+"unmarked name takes no article");
            for (unsigned p=0;p<4;++p)
                check(page(v,30+fi,p)==cell(form,p%classes)+player_noun(p)+masked(s.german,dialogue_mask(form)),
                      where+"player "+std::to_string(p)+" after "+s.forms[fi].tag);
        }
        for (unsigned p=0;p<4;++p) {
            check(page(v,42,p)==player_noun(p)+masked(s.german,none_mask),where+"player without a tag");
            check(v.players[p].name==player_noun(p)+masked(s.german,window_mask),where+"player name window");
        }
        const auto bare="Brk"+masked(s.german,none_mask);
        check(page(v,40,0,classes+1)==bare && page(v,41,0,0,classes+1)==bare,where+"names without a tag");
        for (unsigned c=0;c<classes;++c)
            check(page(v,40,0,1+c)==item_noun(c) && page(v,41,0,0,1+c)==monster_noun(c),
                  where+"marked name without a tag starts at its noun, column "+std::to_string(c));
        const auto window="Brk"+masked(s.german,window_mask);
        check(v.items[classes+1].name==window && v.monsters[classes+1].name==window,where+"name windows");
        for (unsigned k=0;k<s.pronouns.size();++k)
            for (unsigned p=0;p<4;++p)
                check(page(v,50+k,p)==pronoun_word(p==0,s.pronouns[k].index),where+"pronoun "+s.pronouns[k].tag);
        const std::array<bool,3> plural=expected ? expected->plural : std::array<bool,3>{true,false,true};
        for (unsigned n:{0u,1u,2u})
            check(page(v,60,0,0,0,n)==std::to_string(n)+" unit"+(plural[n] ? "z" : ""),where+"plural "+std::to_string(n));
    }
}
// English regression: compact and expanded names, menus and the literal script.
void english_regression(const TranslationPack& p) {
    check(p.edited.items[4].name=="Brk" && page(p.edited,40,0,4)=="Brk" && page(p.edited,10,0,4)=="Brka",
          "English compact and expanded item names");
    check(page(p.edited,10,0,2)==cell(1,1)+item_noun(1),"English article");
    check(page(p.literal,0)==default_text(english("literal")) && page(p.edited,0)==default_text(english("en")),"Independent literal");
    check(p.literal.menus.at("Panel").front()=="Literal" && p.edited.menus.at("Panel").front()=="Edited" &&
          p.edited.menus.at("Shared").front()=="Same","Menu precedence");
}
// German case tags are lower-cased by the upstream encoder.
void german_tag_spelling() {
    auto m=fixture();
    replace_record(m,"de",43,"<nom><monster>/<GEN><monster>/<Dat><monster>/<ACC><monster><end>");
    const auto pack=parse_translation(m);
    const auto& e=*std::ranges::find_if(expected_grammar,[](const auto& g){return g.brackets.german;});
    std::string expected;
    for (unsigned f=1;f<=4;++f) expected+=(f>1 ? "/" : "")+cell(f,0)+monster_noun(0);
    check(page(script(pack,"de"),43,0,0,1)==expected,"German case tag spelling");
    (void)e;
}
void declared_and_missing_articles() {
    // A declared empty article is valid and prints nothing before the name.
    auto m=fixture();
    replace_text(m,"fr/articles.asm","_c3_1: Article \""+stored_cell(3,1)+"\"","_c3_1: Article \"\"");
    const auto pack=parse_translation(m);
    const auto fi=unsigned(std::ranges::find(expected_grammar[0].forms,3u,&ExpectedForm::form)-expected_grammar[0].forms.begin());
    check(page(script(pack,"fr"),10+fi,0,2)==item_noun(1),"declared empty article");
    // A missing declaration refuses the import.
    refuses_members([](auto& m){replace_text(m,"fr/articles.asm","_c3_1: Article \""+stored_cell(3,1)+"\"\n","");},
                    "Missing article declaration");
}
// The 1 MiB bound counts what each script retains, per script.
void parsed_bound() {
    const auto shape_of=[](const std::string& name){
        return shape(*std::ranges::find_if(expected_grammar,[&](const auto& e){return name==e.script;}));};
    {   // Repeated references are valid while small...
        auto m=fixture();
        m.at("fr/articles.asm")=shared_articles(shape_of("fr"),"q\xc3\xa0");
        const auto pack=parse_translation(m);
        check(page(script(pack,"fr"),10,0,1)=="\xc3\xa0q"+item_noun(0),"repeated article references");
    }
    // ...but each retained copy counts: 24 cells of 200 KiB cross the bound.
    refuses_members([&](auto& m){m.at("fr/articles.asm")=shared_articles(shape_of("fr"),std::string(200*1024,'q'));},
                    "exceeds 1 MiB");
    // Pronoun rows too: one 300 KiB word in four rows.
    refuses_members([](auto& m){
        m.at("ca/pronouns.asm")="_PronounsF:\n.dw _W, _W\n_PronounsM:\n.dw _W, _W\n_W: String \""+std::string(300*1024,'q')+"\"\n";},
        "exceeds 1 MiB");
    // Two scripts, each under the bound, may exceed 1 MiB together.
    auto m=fixture();
    const std::string big(600*1024,'q');
    replace_text(m,"fr/articles.asm","_c1_0: Article \""+stored_cell(1,0)+"\"","_c1_0: Article \""+big+"\"");
    replace_text(m,"de/articles.asm","_c1_0: Article \""+stored_cell(1,0)+"\"","_c1_0: Article \""+big+"\"");
    const auto pack=parse_translation(m);
    check(script(pack,"fr").articles[0][0]==big && script(pack,"de").articles[0][0]==big,"two scripts over 1 MiB combined");
}
// A selection affects only the insertion right after it.
void selection_clears() {
    auto m=fixture();
    replace_record(m,"de",44,"<gen><player><monster><end>");
    replace_record(m,"fr",44,"<de><item><monster><end>");
    replace_text(m,"fr/articles.asm","_c3_1: Article \""+stored_cell(3,1)+"\"","_c3_1: Article \"\"");
    const auto pack=parse_translation(m);
    const auto de=shape(*std::ranges::find_if(expected_grammar,[](const auto& e){return e.brackets.german;}));
    const auto classes=unsigned(de.markers.size());
    const auto& e=*std::ranges::find_if(expected_grammar,[](const auto& g){return g.brackets.german;});
    for (unsigned p=0;p<4;++p)
        check(page(script(pack,"de"),44,p,0,classes+1)==cell(2,p%classes)+player_noun(p)+masked(true,e.brackets.cases[1])+
              "Brk"+masked(true,e.brackets.none),"case tag then two insertions");
    // The declared-empty article (column 1) still ends the selection.
    check(page(script(pack,"fr"),44,0,2,7)=="Nitb"+std::string("Brk"),"empty article then two insertions");
}
// Elision markers attach directly; a space the list adds after one is kept.
void marker_spacing() {
    auto m=fixture();
    replace_text(m,"ca/lists.asm","String \"<l'>Nitc\"","String \"<l'> Nitc\"");
    const auto pack=parse_translation(m);
    check(page(script(pack,"ca"),40,0,3)==" Nitc","space after an elision marker is kept");
    check(page(script(pack,"fr"),10,0,1)==cell(1,0)+item_noun(0) && cell(1,0).ends_with(apostrophe),"French elision boundary");
}
void refusals() {
    const auto record=[](std::string script,std::string text){
        return [=](TranslationMembers& m){replace_record(m,script,0,text);};};
    for (std::string invalid:{"<future><end>","X","X<end>X","\xf0\x9f\x99\x82<end>"})
        refuses_members(record("en",invalid),"");
    refuses_members(record("fr","<Nom><item><end>"),"Unknown translation token");     // a German tag in French
    refuses_members(record("de","<article><item><end>"),"Unknown translation token"); // no article tag in German
    refuses_members(record("es","<do><monster><end>"),"Unknown translation token");   // another script's spelling
    refuses_members(record("de","<internal hint zz><end>"),"Unknown translation token");
    refuses_members(record("ca","\xe7\x8c\xab<end>"),"Unsupported translation glyph");
    refuses_members(record("pt-br","a[b]<end>"),"Bracket outside a list name");
    refuses_members(record("fr","<de> <item><end>"),"not followed by a name");
    refuses_members(record("fr","<de><end>"),"not followed by a name");
    std::string too_many;
    for (int i=0;i<64;++i) too_many+="<player>";
    refuses_members(record("en",too_many+"<end>"),"token count");
    refuses_members([](auto& m){replace_text(m,"es/lists.asm","String \"<la> ","String \"<zz> ");},"Unknown list article marker");
    refuses_members([](auto& m){replace_text(m,"es/lists.asm","String \"<la> ","String \"<la>");},"lacks its space");
    refuses_members([](auto& m){replace_text(m,"fr/lists.asm","Brk[a]","Brk(a)");},"Unsupported bracket kind");
    refuses_members([](auto& m){replace_text(m,"de/lists.asm","Brk[a]","Brk[a}");},"Unbalanced bracket");
    refuses_members([](auto& m){replace_text(m,"de/lists.asm","Brk[a]","Brk[a");},"");
    refuses_members([](auto& m){replace_text(m,"de/lists.asm","Brk[a]{b}","Brk[a{b}]");},"Nested bracket");
    refuses_members([](auto& m){replace_text(m,"de/lists.asm","Brk[a]","Brka]");},"Unbalanced bracket");
    refuses_members([](auto& m){replace_text(m,"ca/lists.asm","Plain","Pl\xe7\x8c\xab");},"Unsupported translation glyph");
    refuses_members([](auto& m){replace_text(m,"de/articles.asm","ld de,ArticlesLowerDative","ld de,ArticlesLowerAccusative");},"Article selection differs");
    refuses_members([](auto& m){replace_text(m,"pt-br/articles.asm",".dw _c1_0, ",".dw _c1_9, ");},"Missing article declaration");
    refuses_members([](auto& m){replace_text(m,"pt-br/articles.asm",".dw _c1_0, ",".dw ");},"width differs");
    refuses_members([](auto& m){replace_text(m,"es/articles.asm","jr z,_Start_Art","jr z,_Elsewhere");},"Unsupported article declaration");
    refuses_members([](auto& m){m.at("ca/pronouns.asm")+="_Spare:\n";},"Unsupported pronoun declaration");
    refuses_members([](auto& m){m.at("fr/articles.asm")+="_Spare: Article \"q\"\n";},"Unused article declaration");
    refuses_members([](auto& m){m.at("ca/pronouns.asm")+="_Spare: String \"q\"\n";},"Unused pronoun declaration");
    refuses_members([](auto& m){replace_text(m,"es/lists.asm","\"Plain\"","\"Pl<zz>ain\"");},"Misplaced list article marker");
    refuses_members([](auto& m){replace_text(m,"es/lists.asm","String \"<la> ","String \"<la> <la> ");},"Misplaced list article marker");
    refuses_members([](auto& m){replace_text(m,"de/lists.asm","Brk[a]","Brk[<Der> a]");},"Misplaced list article marker");
    refuses_members([](auto& m){replace_text(m,"es/pronouns.asm",".dw _Fpra",".dw _Fpra, _Fpra");},"Pronoun table differs");
    refuses_members([](auto& m){replace_text(m,"de/plurals.asm","\"z\"","\"zz\"");},"Unsupported plural suffix");
    refuses_members([](auto& m){m.erase("ca/plurals.asm");},"Incomplete translation script members");
    refuses_members([](auto& m){replace_text(m,"fr/script.yaml","- offsets: #083a\n  fr: ","- offsets: #083b\n  fr: ");},
                    "Missing original Continue prompt");
}
void reader_fixes() {
    auto m=fixture();
    replace_record(m,"fr",1,"Comment<end> # invented note");
    replace_record(m,"fr",2,"Hash#kept<end>");
    replace_record(m,"fr",3,"\"Quoted<end>\" # note");
    replace_record(m,"de",4,"<end> # only a terminator");
    replace_record(m,"fr",5,"Oui_! Non_?<end>");
    replace_record(m,"pt-br",6,"Hint<internal hint 0A> ok<internal hint 02><end>");
    // A plain value folds its more deeply indented lines into one blank each.
    replace_record(m,"es",7,"Fold <line>\n    next\n      last.<end>\n    ");
    // A Continue prompt ends at its first terminator (a folded repeat follows).
    replace_text(m,"ca/script.yaml","ca: Prompt 07fe<end>","ca: Prompt 07fe<line>\n    <number>.<delay>\n    <number>.<delay>");
    const auto pack=parse_translation(m);
    check(page(script(pack,"es"),7)=="Fold \n next last.","Folded plain value");
    const auto prompt=script(pack,"ca").render(459+2,0,0,0,1);
    check(prompt.pages==std::vector<std::string>{"Prompt 07fe\n 1."} && prompt.ending==retro::TextEnd::delay,
          "Continue prompt ends at its first terminator");
    refuses_members([](auto& m){replace_record(m,"es",7,"Fold<end>\n    more<end>");},"terminator");
    const auto& fr=*pack.script(ScriptId::fr);
    check(page(fr,1)=="Comment" && page(fr,2)=="Hash#kept" && page(fr,3)=="Quoted","Inline comments");
    const auto empty=script(pack,"de").render(4,0,0,0,0);
    check(empty.pages==std::vector<std::string>{""} && empty.ending==retro::TextEnd::immediate,"Terminator-only record");
    check(page(script(pack,"pt-br"),6)=="Hint ok","Wrap hints ignored");
    // `_` is a blank that never breaks a line, also before punctuation.
    const auto nbsp=page(fr,5);
    check(nbsp=="Oui\xc2\xa0! Non\xc2\xa0?","Non-breaking blank");
    check(retro::text_width(nbsp)==retro::text_width("Oui ! Non ?"),"Non-breaking blank is as wide as a space");
    check(retro::wrap(nbsp,retro::text_width("Oui ! Non"))==retro::Lines{"Oui\xc2\xa0!","Non\xc2\xa0?"},
          "Wrapping never breaks at a non-breaking blank");
    std::vector<std::uint32_t> a(retro::width*retro::height),b(a.size());
    retro::text(a,0,8,"Oui\xc2\xa0!",retro::white);
    retro::text(b,0,8,"Oui !",retro::white);
    check(a==b,"Non-breaking blank is drawn as a blank");
    // An over-wide word moves its cut back so the blank keeps its neighbours.
    check(retro::wrap("WW\xc2\xa0!",retro::text_width("WW\xc2\xa0"))==retro::Lines{"W","W\xc2\xa0!"},
          "over-wide word never breaks after a non-breaking blank");
    check(retro::wrap("WWW\xc2\xa0!",retro::text_width("WWW"))==retro::Lines{"WW","W\xc2\xa0!"},
          "over-wide word never starts a line with a non-breaking blank");
    check(retro::wrap("WWWW",retro::text_width("WW"))==retro::Lines{"WW","WW"},"over-wide word without a blank");
    // Menus keep `_` as an ordinary blank.
    check(fr.menus.at("Panel").front()=="Edited","Menus");
}
// ---------------------------------------------------------------------------
// Ending cuts on fixtures: each script and record, the reviewed word count,
// and the two halves reproduce the record exactly once.
void check_cut(const TranslationVariant& v,unsigned record,const std::string& where) {
    const auto row=std::size_t(v.script);
    const auto r=unsigned(std::ranges::find(cut_records,record)-cut_records.begin());
    const auto whole=v.render(record,0,0,0,0);
    auto first=whole,second=whole;
    split_ending(first,v.script,record,true);
    split_ending(second,v.script,record,false);
    const auto& head=first.pages.front();
    check(first.pages.size()==1 && first.ending==retro::TextEnd::delay,where+": first call is one timed page");
    check(unsigned(std::ranges::count(head,' '))+1==reviewed_cuts[row][r] && !head.starts_with(' ') && !head.ends_with(' '),
          where+": first call word count");
    check(head+" "+second.pages.front()==whole.pages.front(),where+": page 0 reproduced once");
    check(second.pages.size()==whole.pages.size() &&
          std::equal(whole.pages.begin()+1,whole.pages.end(),second.pages.begin()+1) && second.ending==whole.ending,
          where+": second call keeps the later pages and the record's ending");
}
void ending_cuts() {
    auto m=fixture();
    std::string sixteen="One two three four five six seven eight nine ten";
    for (int i=2;i<=16;++i) sixteen+="<wait more>Page "+std::to_string(i);
    replace_record(m,"fr-extended",311,sixteen+"<delay>");
    replace_record(m,"de",304,"Aa bb cc dd ee ff-<line>gg.<end>");
    replace_record(m,"es",305,"Aa_bb cc dd ee ff gg<end>");
    replace_record(m,"literal",311,"One two three four five six seven eight<wait>");
    const auto pack=parse_translation(m);
    for (const auto id:all_scripts)
        for (const auto record:cut_records) check_cut(*pack.script(id),record,std::string(script_name(id))+" "+std::to_string(record));
    auto extended=script(pack,"fr-extended").render(311,0,0,0,0);
    check(extended.pages.size()==16 && extended.ending==retro::TextEnd::delay,"sixteen-page record");
    auto second=extended;
    split_ending(second,ScriptId::fr_extended,311,false);
    check(second.pages.size()==16 && second.pages.back()=="Page 16","second call keeps all later pages");
    auto german=script(pack,"de").render(304,0,0,0,0);
    split_ending(german,ScriptId::de,304,false);
    check(german.pages.front()=="ff-\ngg.","line after the cut stays in the second call");
    auto spanish=script(pack,"es").render(305,0,0,0,0);
    split_ending(spanish,ScriptId::es,305,true);
    check(spanish.pages.front()=="Aa\xc2\xa0""bb cc dd ee ff","a non-breaking blank is not a word boundary");
    // Refusals: a tag before the cut, a cut beyond page 0, a doubled space.
    refuses_members([](auto& m){replace_record(m,"ca",305,"<player> two three four five six seven eight<end>");},"follows a tag");
    refuses_members([](auto& m){replace_record(m,"pt-br",306,"One two<wait more>three four five six seven eight<end>");},"beyond");
    refuses_members([](auto& m){replace_record(m,"en",304,"One two three four  five six<end>");},"between two words");
    refuses_members([](auto& m){replace_record(m,"en",304,"One  two three four five<end>");},"between two words");
    refuses_members([](auto& m){replace_record(m,"de",311,"One two three four five six seven eight nine <end>");},"between two words");
    refuses_members([](auto& m){replace_record(m,"fr",304,"One two three four five six seven <line>eight<end>");},"between two words");
}
void archive_and_download() {
    std::atomic_bool cancelled=false;
    TranslationDownload transfer(cancelled);
    std::array<unsigned char,22> empty{};
    transfer.append(empty);
    cancelled=true;
    refuses([&]{transfer.append(empty);},"");
    check(transfer.bytes.size()==empty.size(),"Cancelled transfer accepted more data");
    cancelled=false;
    transfer.bytes.resize(translation_zip_limit-1);
    refuses([&]{transfer.append(empty);},"");
    refuses([&]{read_translation_archive(empty);},"");
}
void synthetic() {
    const auto pack=parse_translation(fixture());
    for (const auto id:all_scripts) check(pack.available(id),"fixture script available");
    const auto old=parse_translation(english_fixture());
    check(old.available(ScriptId::en) && old.available(ScriptId::literal) && !old.available(ScriptId::fr) &&
          !old.available(ScriptId::de),"milestone 21 member set serves the English scripts only");
    check(script_name(ScriptId::fr_extended)=="fr-extended" && script_by_name("pt-br")==ScriptId::pt_br &&
          !script_by_name("la"),"script identifiers");
    grammar_matrix(pack);
    english_regression(pack);
    german_tag_spelling();
    declared_and_missing_articles();
    parsed_bound();
    selection_clears();
    marker_spacing();
    refusals();
    reader_fixes();
    ending_cuts();
    archive_and_download();
}
// ---------------------------------------------------------------------------
// Real archive.
void verify(const TranslationVariant& variant) {
    const auto where=std::string(script_name(variant.script))+": ";
    check(variant.records.size()==459,where+"active record count");
    for (const auto& prompt:variant.title) check(!prompt.empty(),where+"original Continue prompt");
    check(variant.menus.size()==43,where+"menu inventory");
    for (unsigned i=0;i<variant.records.size()+variant.title.size();++i)
        for (unsigned player=0;player<4;++player)
            for (unsigned number:{0,1,2}) check(!variant.render(i,player,1,1,number).pages.empty(),where+"render record");
    // Spell rows fit their panel in the English scripts; the other scripts'
    // fit belongs to the milestone 23 fit sweep.
    if (variant.script!=ScriptId::en && variant.script!=ScriptId::literal) return;
    for (auto name:{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                    "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"}) {
        const auto& rows=variant.menus.at(name);
        check(rows.size()<=6,"Too many spell rows");
        for (const auto& label:rows) check(psmodern::app::retro::text_width(label)<=90,"Spell label too wide");
    }
}
// The real records reproduce the reviewed totals and page counts.
void real_cuts(const TranslationVariant& v) {
    const auto row=std::size_t(v.script);
    for (unsigned r=0;r<4;++r) {
        const auto record=cut_records[r];
        const auto whole=v.render(record,0,0,0,0);
        const auto where=std::string(script_name(v.script))+" "+std::to_string(record);
        check(unsigned(std::ranges::count(whole.pages.front(),' '))+1==reviewed_totals[row][r],where+": page 0 word total");
        check(whole.pages.size()==(v.script==ScriptId::fr_extended && record==311 ? 16u : 1u),where+": page count");
        check_cut(v,record,where);
    }
}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("psmodern-m23-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary() {std::filesystem::create_directories(path);}
    ~Temporary(){psmodern::test::remove_temporary_folder(path);}
};
// The milestone 21 pack bytes: its fourteen members, concatenated in order.
std::string english_pack(const TranslationMembers& members) {
    struct Entry { std::string_view name; std::size_t size; std::string_view digest; };
    constexpr Entry entries[]={
#include "../src/app/translation_manifest.inc"
    };
    std::string out;
    for (const auto& e:entries) out+=members.at(std::string(e.name));
    return out;
}
bool only_english(const InstalledTranslation& t) {
    return t.available(ScriptId::en) && t.available(ScriptId::literal) && !t.available(ScriptId::fr) &&
           !t.available(ScriptId::fr_extended) && !t.available(ScriptId::pt_br) && !t.available(ScriptId::es) &&
           !t.available(ScriptId::ca) && !t.available(ScriptId::de);
}
bool all_eight(const InstalledTranslation& t) {
    return std::ranges::all_of(all_scripts,[&](auto id){return t.available(id);});
}
void storage(const std::filesystem::path& zip) {
    const auto members=read_translation_archive(zip);
    const auto folder=[](const std::filesystem::path& root){return root/"translations";};
    const auto old_name="sms-power-v2.6.1.pack";
    const auto new_name=std::string(translation_pack_filename());
    const auto write=[](const std::filesystem::path& file,const std::string& bytes){
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file,std::ios::binary)<<bytes;};
    {   // Neither pack.
        Temporary temp;
        const auto none=load_translation(temp.path);
        check(!none.pack && !none.warning && !none.available(ScriptId::en),"neither pack");
    }
    {   // Old pack only: the English scripts.
        Temporary temp;
        write(folder(temp.path)/old_name,english_pack(members));
        const auto old=load_translation(temp.path);
        check(only_english(old) && !old.warning,"old pack only");
    }
    Temporary temp;
    write(folder(temp.path)/old_name,english_pack(members));
    const auto old_bytes=read_text_file(folder(temp.path)/old_name,translation_zip_limit,"old pack");
    TranslationImport importer(temp.path);
    const auto published=importer.publish(zip);
    check(all_eight(published) && !published.warning,"Atomic import of eight scripts");
    check(std::filesystem::exists(folder(temp.path)/new_name) &&
          read_text_file(folder(temp.path)/old_name,translation_zip_limit,"old pack")==old_bytes,
          "import keeps the old pack unchanged");
    {   // Both packs: the new one is preferred.
        const auto both=load_translation(temp.path);
        check(all_eight(both) && !both.warning,"both packs");
    }
    const auto archive=read_text_file(zip,translation_zip_limit,"test ZIP");
    const auto* data=reinterpret_cast<const unsigned char*>(archive.data());
    check(all_eight(importer.publish({data,archive.size()})),"Downloaded archive failed to install");
    refuses([&]{importer.publish({data,archive.size()-1});},"");
    check(all_eight(load_translation(temp.path)),"Interrupted download damaged the installation");
    const auto invalid=temp.path/"invalid.zip";
    std::ofstream(invalid,std::ios::binary)<<"incomplete";
    refuses([&]{importer.publish(invalid);},"");
    check(all_eight(load_translation(temp.path)),"Failed replacement lost previous pack");
    {   // New pack only.
        Temporary fresh;
        std::filesystem::create_directories(folder(fresh.path));
        std::filesystem::copy_file(folder(temp.path)/new_name,folder(fresh.path)/new_name);
        const auto only=load_translation(fresh.path);
        check(all_eight(only) && !only.warning,"new pack only");
        // Damaged new pack and no old pack: nothing, with a warning.
        write(folder(fresh.path)/new_name,"damaged");
        const auto damaged=load_translation(fresh.path);
        check(!damaged.pack && damaged.warning.has_value(),"Corrupt installed pack accepted");
    }
    // Full-length damage: one changed member byte, one changed header byte,
    // one appended byte. Each falls back to the old pack with a warning.
    const auto installed=read_text_file(folder(temp.path)/new_name,translation_zip_limit,"new pack");
    for (const auto& [what,damage]:std::initializer_list<std::pair<const char*,std::function<void(std::string&)>>>{
             // A letter's case inside a dialogue value: still parseable, so
             // only the member digest can refuse it.
             {"member byte",[](std::string& b){
                 for (auto at=b.find("\n  literal: ");at!=std::string::npos;at=b.find("\n  literal: ",at+1)) {
                     auto& c=b[at+14];
                     if (std::isalpha(static_cast<unsigned char>(c))) {c^=0x20;return;}
                 }
                 throw std::runtime_error("no dialogue letter to change");}},
             {"header byte",[](std::string& b){b[3]^=0x01;}},
             {"appended byte",[](std::string& b){b+='\n';}}}) {
        auto bytes=installed;
        damage(bytes);
        write(folder(temp.path)/new_name,bytes);
        const auto fallback=load_translation(temp.path);
        check(only_english(fallback) && fallback.warning.has_value(),std::string("installed pack with a changed ")+what);
    }
    // Damaged new pack with a valid old pack: the English scripts and a warning.
    write(folder(temp.path)/new_name,"damaged");
    const auto fallback=load_translation(temp.path);
    check(only_english(fallback) && fallback.warning.has_value(),"damaged new pack with valid old pack");
    // Both damaged.
    write(folder(temp.path)/old_name,"damaged");
    const auto broken=load_translation(temp.path);
    check(!broken.pack && broken.warning.has_value(),"both packs damaged");
}
// The five pack situations at start-up (milestone 23): for a saved script
// of each kind, the warning, the effective languages and the untouched
// preference bytes; the playable choice also reaches the frame driver.
void pack_cases(const std::filesystem::path& rom,const std::filesystem::path& zip) {
    const auto members=read_translation_archive(zip);
    const auto folder=[](const std::filesystem::path& root){return root/"translations";};
    const auto old_name="sms-power-v2.6.1.pack";
    const auto new_name=std::string(translation_pack_filename());
    Temporary imported;
    check(all_eight(TranslationImport(imported.path).publish(zip)),"import for the pack cases");
    const auto new_bytes=read_text_file(folder(imported.path)/new_name,translation_zip_limit,"new pack");
    enum class Pack { neither, old_only, new_only, both, damaged_new };
    for (const auto situation:{Pack::neither,Pack::old_only,Pack::new_only,Pack::both,Pack::damaged_new}) {
        Temporary temp;
        std::filesystem::create_directories(folder(temp.path));
        if (situation==Pack::old_only || situation==Pack::both || situation==Pack::damaged_new)
            std::ofstream(folder(temp.path)/old_name,std::ios::binary)<<english_pack(members);
        if (situation==Pack::new_only || situation==Pack::both)
            std::ofstream(folder(temp.path)/new_name,std::ios::binary)<<new_bytes;
        if (situation==Pack::damaged_new) std::ofstream(folder(temp.path)/new_name,std::ios::binary)<<"damaged";
        const bool eight=situation==Pack::new_only || situation==Pack::both;
        const bool english=eight || situation==Pack::old_only || situation==Pack::damaged_new;
        for (const auto preference:{LanguagePreference::sms_german,LanguagePreference::sms_portuguese,
                                    LanguagePreference::sms_french_extended,LanguagePreference::sms_literal}) {
            save_language(temp.path,preference);
            const auto bytes=read_text_file(temp.path/language_file_name,language_file_limit,"language file");
            const auto installed=load_translation(temp.path);
            check(installed.warning.has_value()==(situation==Pack::damaged_new),"pack case warning");
            const auto session=load_session_roms(rom,{},load_language(temp.path).preference,false,{},installed);
            const auto script=*choice_script(preference);
            const bool playable=eight || (english && script==ScriptId::literal);
            const auto native=native_language(session.source_version);
            check(session.script_active()==playable && session.language_unavailable==!playable && session.active==native,
                  "pack case availability");
            check(session.host_language()==(playable ? screen_language(preference,native) : native) &&
                  session.play_language()==(playable ? play_language(preference,native) : play_language(native)),
                  "pack case effective languages");
            check(std::any_of(session.warnings.begin(),session.warnings.end(),[](const std::string& w){return !w.empty();})==
                  (situation==Pack::damaged_new),"pack case warning reaches the session");
            FrameDriver driver(session.image(session.active),SaveStore(temp.path,session.source_version));
            driver.configure_languages(session);
            check(driver.active_script()==(playable ? std::optional<ScriptId>(script) : std::nullopt) &&
                  driver.play_language()==session.play_language() && driver.active_language()==session.host_language(),
                  "pack case reaches the frame driver");
            check(read_text_file(temp.path/language_file_name,language_file_limit,"language file")==bytes &&
                  load_language(temp.path).preference==preference,"a fallback never changes the preference bytes");
        }
    }
}
void startup(const std::filesystem::path& path,const TranslationPack& pack) {
    Temporary temp;
    InstalledTranslation installed{std::make_shared<TranslationPack>(pack),{}};
    for (auto preference:{LanguagePreference::sms_english,LanguagePreference::sms_literal}) {
        save_language(temp.path,preference);
        const auto session=load_session_roms(path,{},load_language(temp.path).preference,false,{},installed);
        check(session.available(preference) && session.host_language()==Language::english &&
              session.active==native_language(session.source_version),"Single-cartridge SMS startup");
        FrameDriver driver(session.image(session.active),SaveStore(temp.path,session.source_version));
        driver.configure_languages(session);
        check(!driver.machine().cycles() && driver.effective_interface()==InterfaceMode::enhanced &&
              driver.interface_preference()==InterfaceMode::original && driver.active_language()==Language::english,
              "Pack must be active before frame zero");
        const auto fallback=load_session_roms(path,{},preference);
        check(fallback.language_unavailable && fallback.host_language()==native_language(session.source_version) &&
              load_language(temp.path).preference==preference,"Native fallback must preserve preference");
        const auto restricted=load_session_roms(path,{},preference,true,{},installed);
        check(!restricted.pack && restricted.host_language()==native_language(restricted.source_version),
              "Recording must start with native source");
    }
}
// Use distinct marker sentences so that two records with the same English
// words still have to select the correct identity on both cartridges.
void inventory(const LoadedRom& rom,TranslationVariant variant) {
    enum Kind {indexed,shared_index,direct,alternate,split,upstream_only};
    struct Row {Kind kind;unsigned probe;};
    constexpr Row disposition[]={
#include "translation_inventory.inc"
    };
    static_assert(std::size(disposition)==459);
    for (unsigned i=0;i<variant.records.size();++i) {
        const auto marker="["+std::to_string(i)+"]";
        variant.records[i]={{TranslationOp::text,marker+" two three four five six seven eight nine "+marker},
                            {TranslationOp::end,{}}};
    }
    const TranslationText source(variant,*rom.rom);
    std::array<std::uint8_t,8192> ram{};
    const retro::Cartridge c(*rom.rom,ram);
    const auto check_event=[&](unsigned record,unsigned bank,unsigned address,const retro::TextArguments& args) {
        const auto result=source.resolve({retro::TextEvent::fresh,bank,address},args);
        check(result.pages.front().find("["+std::to_string(record)+"]")!=std::string::npos,"Source disposition mismatch");
    };
    unsigned unreachable=0;
    for (unsigned i=0;i<std::size(disposition);++i) {
        auto [kind,probe]=disposition[i];
        unsigned bank=kind==alternate ? 2 : c.byte(0x31d0);
        unsigned address=c.word(probe);
        retro::TextArguments args{};
        if (kind==upstream_only) {++unreachable;continue;}
        if (kind==indexed || kind==shared_index || i==46 || i==122) {
            bank=c.byte(0x575b);
            const auto offset=(i==46 || i==122) ? c.word(probe+1) : 2*(probe+1);
            address=c.word(c.word(0x5760)+offset,bank);
            args.trader_refusal=i==122;
        } else if (i==311) bank=2;
        if (i==378) args.number=1;
        check_event(i,bank,address,args);
    }
    check(unreachable==4,"Upstream-only disposition count");
    // Independent event inventory: walk immediate cartridge calls/jumps to
    // each of the three text entries. Then cover their indirect reply tables.
    for (unsigned pc=3;pc<0x7ffe;++pc) {
        if ((c.byte(pc)!=0xcd && c.byte(pc)!=0xc3) || c.byte(pc-3)!=0x21) continue;
        const auto destination=c.word(pc+1);
        auto address=c.word(pc-2);
        unsigned bank=c.byte(0x31d0);
        if (destination==0x575a) {bank=c.byte(0x575b);address=c.word(c.word(0x5760)+address,bank);}
        else if (destination==0x337d) bank=2;
        else if (destination!=0x31cf) continue;
        (void)source.resolve({retro::TextEvent::fresh,bank,address},{});
    }
    for (const auto& [operand,count]:{std::pair{0x1978,9},std::pair{0x1b5c,10}}) {
        const auto table=c.word(operand);
        for (int i=0;i<count;++i) (void)source.resolve({retro::TextEvent::fresh,c.byte(0x31d0),c.word(table+2*i)},{});
    }
}
void waits(const LoadedRom& rom,const TranslationVariant& variant) {
    using namespace psmodern;
    RoutineRegistry registry;
    game::register_routines(registry,sha1(*rom.rom),{});
    Machine boot(rom.rom);
    for (int i=0;i<128;++i) {boot.run_frame({},registry);boot.take_samples();boot.take_psg_writes();}
    TranslationText source(variant,*rom.rom);
    for (bool chest:{true,false}) {
        auto machine=boot;
        retro::RetroTextSession session(&source);
        const retro::Cartridge cart(*rom.rom,machine.memory().ram());
        const auto address=cart.word(chest ? 0x28dc : 0x4389);
        const auto script=source.resolve({chest ? retro::TextEvent::fresh : retro::TextEvent::alternate_layout,
                                           chest ? cart.byte(0x31d0) : 2,address},{});
        // The cartridge's chest CALL returns directly to another CALL, the
        // yes/no selector. The portrait printer returns to its scene.
        machine.cpu().pc.uint16_value=chest ? 0x28db : 0x4388;
        machine.cpu().sp.uint16_value=0xdfd0;
        const unsigned caller=chest ? 0x28e1 : 0x438e;
        Machine::Hook hook=[&](auto pc,auto mapping)->std::optional<std::uint16_t>{
            if (mapping==Memory::Mapping{Memory::Kind::rom,0}) return session.observe(machine,pc);
            return {};
        };
        unsigned pages=0;
        for (const auto& paragraph:script.pages) pages+=retro::paginate(paragraph,230,4).size();
        const auto expected=pages-1+(script.ending==retro::TextEnd::button);
        unsigned presses=0,age=0,frames=0;
        std::uint64_t revision=0,last_frame=~std::uint64_t{};
        while (machine.cpu().pc.uint16_value!=caller && frames<2400) {
            const auto frame=machine.cycles()/Machine::frame_cycles;
            if (last_frame!=frame) {
                last_frame=frame;++frames;
                const auto& view=session.view();
                session.presented(view);
                if (revision!=view.revision) {revision=view.revision;age=0;}
                FrameInput input;
                if (revision && ++age==5 && presses<expected) {input.pads[0].two=true;++presses;}
                machine.set_input(session.input(input));
                machine.take_samples();machine.take_psg_writes();
            }
            machine.step(registry,hook);
        }
        check(frames<2400 && presses==expected && machine.cpu().sp.uint16_value==0xdfd0,
              "Translation consumed an incorrect press or resumed the wrong caller");
        if (chest) {
            machine.step(registry,hook);
            check(machine.cpu().pc.uint16_value==0x37a3,"Chest failed to resume yes/no selector");
        }
    }
}
// Both real caller operands of each finale record resolve to the reviewed halves.
void ending_bindings(const LoadedRom& rom,const TranslationVariant& v) {
    std::array<std::uint8_t,8192> ram{};
    const retro::Cartridge cart(*rom.rom,ram);
    const TranslationText source(v,*rom.rom);
    struct Pair { unsigned record,first,second,bank; retro::TextEvent first_event,second_event; };
    const unsigned dialogue=cart.byte(0x31d0);
    const Pair pairs[]={{304,0x4574,0x457a,dialogue,retro::TextEvent::fresh,retro::TextEvent::append},
                        {305,0x4580,0x4586,dialogue,retro::TextEvent::fresh,retro::TextEvent::append},
                        {306,0x458c,0x4592,dialogue,retro::TextEvent::fresh,retro::TextEvent::append},
                        {311,0x45cf,0x45d5,2,retro::TextEvent::alternate_layout,retro::TextEvent::alternate_layout}};
    for (const auto& p:pairs) {
        auto first=v.render(p.record,0,0,0,0),second=first;
        split_ending(first,v.script,p.record,true);
        split_ending(second,v.script,p.record,false);
        const auto a=source.resolve({p.first_event,p.bank,cart.word(p.first)},{});
        const auto b=source.resolve({p.second_event,p.bank,cart.word(p.second)},{});
        check(a.pages==first.pages && a.ending==retro::TextEnd::delay && b.pages==second.pages && b.ending==second.ending,
              std::string(script_name(v.script))+": finale operands "+std::to_string(p.record));
    }
}
// ---------------------------------------------------------------------------
// Evidence dump from the real archive (written outside the repository).
std::u32string code_points(std::string_view s) {
    std::u32string out;
    while (!s.empty()) {
        const auto bytes=retro::glyph_bytes(s);
        const auto lead=static_cast<unsigned char>(s.front());
        char32_t c=bytes==1 ? lead : lead&(0x7f>>bytes);
        for (unsigned i=1;i<bytes;++i) c=(c<<6)|(static_cast<unsigned char>(s[i])&63);
        out+=c;
        s.remove_prefix(bytes);
    }
    return out;
}
std::string json(std::string_view s) {
    std::string out="\"";
    for (char c:s) {
        if (c=='"' || c=='\\') out+='\\';
        if (c=='\n') {out+="\\n";continue;}
        out+=c;
    }
    return out+"\"";
}
void dump(const TranslationPack& pack,const std::filesystem::path& out) {
    std::filesystem::create_directories(out);
    std::ofstream matrix(out/"article-matrix.json",std::ios::binary);
    matrix<<"{\n";
    for (const auto id:all_scripts) {
        const auto& v=*pack.script(id);
        const auto& g=grammar_descriptor(id);
        const auto name=std::string(script_name(id));
        std::set<char32_t> visible;
        const auto see=[&](std::string_view s){for (auto c:code_points(s)) if (c!='\n') visible.insert(c);};
        std::ofstream records(out/(name+"-records.txt"),std::ios::binary);
        for (unsigned r=0;r<v.records.size()+v.title.size();++r) {
            const auto& tokens=r<v.records.size() ? v.records[r] : v.title[r-v.records.size()];
            bool players=false,numbers=false;
            for (const auto& t:tokens) {
                players|=t.op==TranslationOp::player || t.op==TranslationOp::pronoun;
                numbers|=t.op==TranslationOp::number;
            }
            for (unsigned p=0;p<(players ? 4u : 1u);++p)
                for (unsigned n=0;n<(numbers ? 3u : 1u);++n) {
                    const auto s=v.render(r,p,1,1,n);
                    records<<"#"<<r<<(players ? " player="+std::to_string(p) : "")<<(numbers ? " number="+std::to_string(n) : "")
                           <<" ending="<<int(s.ending)<<"\n";
                    for (unsigned i=0;i<s.pages.size();++i) {records<<(i ? "--- page break ---\n" : "")<<s.pages[i]<<"\n";see(s.pages[i]);}
                }
            if (ending_cut_words(id,r)) {
                const auto whole=v.render(r,0,0,0,0);
                for (bool first:{true,false}) {
                    auto s=whole;
                    split_ending(s,id,r,first);
                    records<<"#"<<r<<(first ? " FIRST CALL" : " SECOND CALL")<<" pages="<<s.pages.size()<<" ending="<<int(s.ending)<<"\n";
                    for (unsigned i=0;i<s.pages.size();++i) records<<(i ? "--- page break ---\n" : "")<<s.pages[i]<<"\n";
                }
            }
        }
        std::ofstream names(out/(name+"-names.txt"),std::ios::binary);
        for (const auto& [label,list]:{std::pair{"item",&v.items},std::pair{"player",&v.players},std::pair{"enemy",&v.monsters}}) {
            for (unsigned i=0;i<list->size();++i) {
                const auto& e=(*list)[i];
                names<<label<<" "<<i<<" class="<<e.article<<"\n  window: ["<<e.name<<"]\n  no tag: ["<<e.text(0)<<"]\n";
                see(e.name);see(e.text(0));
                for (const auto& f:g.form_tags) {
                    const auto text=(e.article ? v.articles[f.form-1][e.article-1] : std::string())+e.text(g.form_masks[f.form-1]);
                    names<<"  <"<<f.tag<<">: ["<<text<<"]\n";
                    see(text);
                }
            }
        }
        for (const auto& [key,rows]:v.menus) for (const auto& row:rows) see(row);
        for (const auto& gender:v.pronouns) for (const auto& p:gender) see(p);
        see(v.plural);
        matrix<<"  "<<json(name)<<": {";
        for (unsigned f=0;f<v.articles.size();++f) {
            matrix<<(f ? ", " : "")<<json(g.form_tables[f])<<": [";
            for (unsigned c=0;c<v.articles[f].size();++c) matrix<<(c ? ", " : "")<<json(v.articles[f][c]);
            matrix<<"]";
        }
        matrix<<"}"<<(id==ScriptId::de ? "\n" : ",\n");
        std::ofstream chars(out/(name+"-characters.txt"),std::ios::binary);
        unsigned missing=0;
        for (auto c:visible) {
            std::string text;
            if (c<0x80) text+=char(c);
            else if (c<0x800) {text+=char(0xc0|(c>>6));text+=char(0x80|(c&63));}
            else {text+=char(0xe0|(c>>12));text+=char(0x80|((c>>6)&63));text+=char(0x80|(c&63));}
            const bool blank=c==0xa0;
            const bool ok=blank || retro::has_glyph(c);
            missing+=!ok;
            char code[16];
            std::snprintf(code,sizeof code,"U+%04X",unsigned(c));
            chars<<code<<" "<<(blank ? "(no-break blank)" : text)<<" "<<(blank ? "drawn with the space glyph" : ok ? "glyph" : "MISSING")
                 <<" width="<<retro::text_width(text)<<"\n";
        }
        chars<<visible.size()<<" distinct visible characters, "<<missing<<" without a glyph\n";
        check(!missing,name+": character without a glyph");
    }
    matrix<<"}\n";
}
// The session tests' registration matrix written by CMake (asset-free CI):
// one line per test, `name|zip|rom|save|script`, with placeholders for the
// local paths. Every script of translation_script.h must run on both
// cartridges, each with its own region's ROM and save fixture.
void session_matrix(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);
    check(bool(file),"session matrix missing");
    std::set<std::string> seen;
    std::string line;
    unsigned lines=0;
    while (std::getline(file,line)) {
        if (!line.empty() && line.back()=='\r') line.pop_back(); // CMake writes text mode on Windows
        if (line.empty()) continue;
        ++lines;
        std::vector<std::string> fields;
        std::stringstream stream(line);
        for (std::string field;std::getline(stream,field,'|');) fields.push_back(field);
        check(fields.size()==5,"session matrix line: "+line);
        check(seen.insert(fields[0]).second,"session registered twice: "+fields[0]);
        bool known=false;
        for (const auto& [region,folder]:{std::pair{"US","us"},std::pair{"BR","br"}})
            for (const auto id:all_scripts) {
                const auto script=std::string(script_name(id));
                if (fields[0]!="translation_session_"+std::string(region)+"_"+script) continue;
                known=true;
                check(fields[1]=="@ZIP@" && fields[2]=="@ROM_"+std::string(region)+"@" &&
                      fields[3]=="@REFERENCE@/"+std::string(folder)+"/playthrough/link-25/cart-ram.bin" && fields[4]==script,
                      "session arguments do not match its name: "+line);
            }
        check(known,"session for no known region and script: "+fields[0]);
    }
    check(lines==2*script_count && seen.size()==2*script_count,"every script on both cartridges");
}
// translation_invalid_rom: a complete archive and a present file that is not
// a supported ROM. Passes only when the ROM check refuses that file; a
// missing input skips (77), and a damaged archive or a ROM that is accepted
// or cannot be read fails.
int invalid_rom(const std::filesystem::path& zip,const std::filesystem::path& not_rom) {
    for (const auto& path:{zip,not_rom}) if (path.empty() || !std::filesystem::exists(path)) return 77;
    const auto pack=parse_translation(read_translation_archive(zip));
    for (const auto id:all_scripts) check(pack.available(id),"archive script missing");
    try {
        (void)load_rom(not_rom);
    } catch (const psmodern::RomUnreadable& e) {
        std::cerr<<"The file could not be read: "<<e.what()<<'\n';
        return 1;
    } catch (const std::exception& e) {
        try {
            (void)load_session_roms(not_rom,{},LanguagePreference::sms_english,false,{},{std::make_shared<TranslationPack>(pack),{}});
        } catch (const std::exception&) {
            std::cout<<"Refused as a ROM, as expected: "<<e.what()<<'\n';
            return 0;
        }
        std::cerr<<"The session accepted what the ROM check refused.\n";
        return 1;
    }
    std::cerr<<"A file that is not a supported ROM was accepted as one.\n";
    return 1;
}
}
int main(int argc,char** argv) {
    try {
        if (argc==1) { synthetic();return 0; }
        if (argc==4 && std::string_view(argv[1])=="--dump") {
            dump(parse_translation(read_translation_archive(std::filesystem::path(argv[2]))),argv[3]);
            return 0;
        }
        if (argc==3 && std::string_view(argv[1])=="--session-matrix") { session_matrix(argv[2]);return 0; }
        if (argc==4 && std::string_view(argv[1])=="--invalid-rom") return invalid_rom(argv[2],argv[3]);
        if (argc!=2 && argc!=3) return 1;
        // Absent local inputs skip, as the other ROM tests do; a present but
        // corrupt ZIP or invalid ROM still fails below.
        for (int i=1;i<argc;++i) if (!*argv[i] || !std::filesystem::exists(argv[i])) return 77;
        const auto pack=parse_translation(read_translation_archive(std::filesystem::path(argv[1])));
        for (const auto id:all_scripts) {
            check(pack.available(id),"archive script missing");
            verify(*pack.script(id));
            real_cuts(*pack.script(id));
        }
        if (argc==2) storage(argv[1]);
        if (argc==3) {
            startup(argv[2],pack);
            pack_cases(argv[2],argv[1]);
            const auto rom=load_rom(argv[2]);
            std::array<std::uint8_t,8192> ram{};
            const retro::Cartridge cart(*rom.rom,ram);
            for (const auto id:all_scripts) {
                const auto* variant=pack.script(id);
                inventory(rom,*variant);
                waits(rom,*variant);
                ending_bindings(rom,*variant);
                retro::Cartridge translated(*rom.rom,ram,variant);
                TranslationText source(*variant,*rom.rom);
                const auto check_binding=[&](unsigned record,unsigned bank,unsigned address) {
                    const auto actual=source.resolve({retro::TextEvent::fresh,bank,address},{});
                    const auto expected=variant->render(record,0,0,0,0);
                    check(actual.pages==expected.pages && actual.ending==(record<459 ? expected.ending :
                          record==461 ? retro::TextEnd::interruptible : retro::TextEnd::immediate),"Cartridge text binding");
                };
                check_binding(0,2,cart.word(0x4389));
                check_binding(376,cart.byte(0x31d0),cart.word(0x28dc));
                check_binding(4,cart.byte(0x575b),cart.word(0x8000,cart.byte(0x575b)));
                unsigned i=459;
                for (unsigned site:{0x067a,0x0685,0x0695,0x06c6,0x06d1})
                    check_binding(i++,cart.byte(0x31d0),cart.word(site));
                if (id!=ScriptId::en && id!=ScriptId::literal) continue;
                // English spell panels and compact names keep their milestone 21 checks.
                constexpr std::array spells{"BattleSpellsAlisa","BattleSpellsMyau","BattleSpellsLutz",
                    "OverworldSpellsAlisa","OverworldSpellsMyau","OverworldSpellsLutz"};
                bool has_five=false;
                for (unsigned group=0;group<spells.size();++group) {
                    const auto& rows=variant->menus.at(spells[group]);
                    for (unsigned i=0;i+1<rows.size() && !rows[i+1].empty();++i) {
                        const auto cost=translated.spell_cost(translated.spell_id(group,i));
                        const auto price=std::to_string(cost)+(group<3 ? "" : " MP");
                        const auto label=translated.spell_name(group,i);
                        check(label==rows[i+1] && retro::text_width(label)+3+retro::text_width(price)<=(group<3 ? 75 : 112),
                              "Spell label overlaps its cost");
                        check(23+int(i)*(group<3 ? 10 : 11)+retro::glyph_height<=4+22+5*(group<3 ? 10 : 11),
                              "Fifth spell escaped panel");
                        has_five|=i==4;
                    }
                }
                check(has_five && translated.item_name(55).find('[')==std::string::npos,"Spell height and compact item name");
            }
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
