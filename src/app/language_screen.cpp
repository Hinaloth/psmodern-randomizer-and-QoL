// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/language_screen.h"
#include "app/localization.h"

namespace psmodern::app {
void LanguageScreen::open(LanguagePreference preference,bool us_available,bool br_available,Language,ScriptSet scripts) {
    offered_=OfferedChoices(scripts);
    const auto row=offered_.index(preference);
    if(!row)throw std::invalid_argument("Unavailable language screen entry.");
    draft_=preference;us_=us_available;br_=br_available;
    selected_=*row;top_=selected_>=visible_rows ? selected_+1-visible_rows : 0;
    visible_=true;armed_=failed_=false;previous_={};next_repeat_=0;missing_.reset();
}
void LanguageScreen::missing(LanguagePreference script,LanguagePreference draft,ScriptSet scripts) {
    if(!choice_script(script))throw std::invalid_argument("Only a script can be missing.");
    open(draft,us_,br_,Language::english,scripts);
    missing_=script;
}
void LanguageScreen::failed(ScriptSet scripts) {
    offered_=OfferedChoices(scripts);
    if(!offered_.index(draft_))draft_=LanguagePreference::native;
    selected_=save_row();top_=selected_>=visible_rows ? selected_+1-visible_rows : 0;
    missing_.reset();failed_=true;
}
LanguagePreference LanguageScreen::choice(unsigned row) const {
    if(row>=offered_.count)throw std::out_of_range("No such language choice.");
    return offered_.values[row];
}
bool LanguageScreen::available(LanguagePreference preference) const {
    if(choice_script(preference))return offered_.index(preference).has_value();
    switch(preference) {
    case LanguagePreference::native:return us_ || br_;
    case LanguagePreference::english:return us_;
    case LanguagePreference::portuguese:return br_;
    default:return false;
    }
}
LanguageAction LanguageScreen::update(const MenuInput& input,double now) {
    if(!visible_)return LanguageAction::none;
    if(!input.focused) { armed_=false;previous_=input;return LanguageAction::none; }
    if(!armed_) { if(!input.any())armed_=true;previous_=input;return LanguageAction::none; }
    const bool cancel=(input.cancel && !previous_.cancel)||(input.toggle && !previous_.toggle);
    const bool accept=input.accept && !previous_.accept;
    const bool fresh=(input.up && !previous_.up)||(input.down && !previous_.down);
    const bool move=input.up!=input.down && (fresh || now>=next_repeat_);
    previous_=input;
    if(cancel) { close();return LanguageAction::close; }
    if(move) {
        next_repeat_=now+(fresh ? .35 : .12);
        selected_=(selected_+(input.down ? 1 : rows()-1))%rows();
        // The list scrolls as the Controls screen's does.
        if(selected_<top_)top_=selected_;
        else if(selected_>=top_+visible_rows)top_=selected_+1-visible_rows;
    }
    if(accept) {
        if(selected_==cancel_row()) { close();return LanguageAction::close; }
        if(selected_==save_row())return available(draft_) ? LanguageAction::save : LanguageAction::none;
        const auto value=choice(selected_);
        if(available(value)) { draft_=value;failed_=false;missing_.reset(); }
    }
    return LanguageAction::none;
}
void LanguageScreen::render(std::span<std::uint32_t> pixels,const RomFont& font,Language language) const {
    constexpr int x=16,y=16,width=224,height=160;
    constexpr std::uint32_t white=0xffffffff,grey=0xffaaaaaa,yellow=0xffffff00;
    font.window(pixels,x,y,width,height,first_row_y+row_step*int(selected_-top_));
    // The hint above takes the title's line while the list is scrolled.
    if(top_>0)font.text(pixels,hint_x,hint_above_y,ui_text(UiText::more_above,language),grey);
    else {
        const auto title=ui_text(UiText::language,language);
        font.text(pixels,(256-int(title.size())*8)/2,hint_above_y,title,white);
    }
    // The hint below sits on the line right above the status line, and the
    // cartridge's letters fill their whole tile: while it shows, the status
    // line is left out, as in the approved mockup A (milestone 23).
    const bool more_below=top_+visible_rows<rows();
    if(more_below)font.text(pixels,hint_x,hint_below_y,ui_text(UiText::more_below,language),grey);
    for(unsigned i=0;i<visible_rows && top_+i<rows();++i) {
        const unsigned row=top_+i;const int line=first_row_y+row_step*int(i);
        if(row==save_row()) { font.text(pixels,32,line,ui_text(UiText::save,language),available(draft_) ? white : grey);continue; }
        if(row==cancel_row()) { font.text(pixels,32,line,ui_text(UiText::cancel,language),white);continue; }
        const auto value=choice(row);
        const bool enabled=available(value);
        font.text(pixels,32,line,language_label(value,language),enabled ? (draft_==value ? yellow : white) : grey);
        // The saved choice remains visible even if its ROM is unavailable.
        if(draft_==value)font.text(pixels,216,line,"-",enabled ? yellow : grey);
    }
    std::string status(ui_text(UiText::applies_to_app,language));
    if(missing_)status=std::string(language_label(*missing_,language))+std::string(ui_text(UiText::script_missing,language));
    else if(failed_)status=ui_text(UiText::save_failed,language);
    else if(selected_==1 && !us_)status=ui_text(UiText::needs_us_rom,language);
    else if(selected_==2 && !br_)status=ui_text(UiText::needs_br_rom,language);
    else if(!available(draft_))status=ui_text(draft_==LanguagePreference::english ? UiText::needs_us_rom : UiText::needs_br_rom,language);
    if(!more_below)font.text(pixels,32,status_y,status,white);
}
}
