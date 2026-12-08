// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/language_screen.h"
#include "app/retro_font.h"
#include <algorithm>

namespace psmodern::app {
namespace {
using retro::text;
using namespace settings_style;
std::string_view local(Language language,std::string_view en,std::string_view pt) {
    return language==Language::portuguese ? pt : en;
}
std::string_view play_name(PlayLanguage choice,Language language) {
    constexpr std::array<std::string_view,play_language_count> en{"English","Portuguese","French","Spanish","Catalan","German","Japanese"};
    constexpr std::array<std::string_view,play_language_count> pt{"Inglês","Português","Francês","Espanhol","Catalão","Alemão","Japonês"};
    return (language==Language::portuguese ? pt : en).at(std::size_t(choice));
}
std::string_view detail(LanguagePreference value,Language language) {
    using P=LanguagePreference;
    switch(value) {
    case P::native:return local(language,"Follows the cartridge selected to play.","Segue o cartucho escolhido para jogar.");
    case P::english:return local(language,"Text from the original US cartridge.","Texto original do cartucho dos EUA.");
    case P::portuguese:return local(language,"Text from the Brazilian Tec Toy cartridge.","Texto do cartucho brasileiro da Tec Toy.");
    case P::japanese:return local(language,"Original Japanese text on the US game.","Texto japonês original no jogo dos EUA.");
    case P::sms_english:return local(language,"Adapted for natural reading in English.","Adaptação para leitura natural em inglês.");
    case P::sms_literal:return local(language,"Follows the Japanese wording more closely.","Segue mais de perto o texto japonês.");
    case P::sms_french:return local(language,"Standard French community translation.","Tradução comunitária padrão em francês.");
    case P::sms_french_extended:return local(language,"French with extra passages about the world.","Francês com trechos extras de história.");
    default:return local(language,"Community translation by SMS Power!","Tradução comunitária do SMS Power!");
    }
}
Language cartridge_for(LanguagePreference preference,Language native) {
    if(preference==LanguagePreference::english || preference==LanguagePreference::japanese)return Language::english;
    if(preference==LanguagePreference::portuguese)return Language::portuguese;
    return native;
}
}
std::string_view language_display_name(LanguagePreference choice,Language language) {
    using P=LanguagePreference;
    switch(choice) {
    case P::native:return local(language,"Automatic","Automático");
    case P::english:return "English";
    case P::portuguese:case P::sms_portuguese:return "Português (Brasil)";
    case P::japanese:return local(language,"Japanese (ROM)","Japonês (ROM)");
    case P::sms_english:return local(language,"English (adapted)","English (adaptação)");
    case P::sms_literal:return "English (literal)";
    case P::sms_french:return "Français";
    case P::sms_french_extended:return local(language,"Français (extra story)","Français (história extra)");
    case P::sms_spanish:return "Español";
    case P::sms_catalan:return "Català";
    case P::sms_german:return "Deutsch";
    }
    return {};
}
void LanguageScreen::open(LanguagePreference preference,bool us_available,bool br_available,Language native,
                          ScriptSet scripts,bool launcher,bool japanese_available) {
    scripts_=scripts;offered_=OfferedChoices(scripts);
    us_=us_available;br_=br_available;japanese_=japanese_available;native_=native;launcher_=launcher;
    active_=available(preference) ? preference : LanguagePreference::native;
    missing_=!available(preference) && uses_enhanced_text(preference) ? std::optional{preference} : std::nullopt;
    visible_=true;navigation_.reset();
    source(choice_script(active_).has_value());
}
void LanguageScreen::show_sms() {
    source(true);
    navigation_.reset();
}
void LanguageScreen::source(bool sms) {
    sms_=sms;top_=0;draft_=active_;
    unsigned row=0;
    for(unsigned i=0;i<choice_count();++i)if(choice(i)==active_)row=i;
    focus(row);
}
unsigned LanguageScreen::choice_count() const {
    return sms_ ? offered_.count-cartridge_language_count : cartridge_language_count;
}
LanguagePreference LanguageScreen::choice(unsigned row) const {
    if(row>=choice_count())throw std::out_of_range("No such language choice.");
    return offered_.values[row+(sms_ ? cartridge_language_count : 0)];
}
void LanguageScreen::focus(unsigned row) {
    selected_=row;
    if(row>=choice_count())return;
    draft_=choice(row);
    if(row<top_)top_=row;
    else if(row>=top_+visible_rows)top_=row+1-visible_rows;
}
bool LanguageScreen::available(LanguagePreference preference) const {
    if(const auto script=choice_script(preference))return scripts_.contains(*script);
    switch(preference) {
    case LanguagePreference::native:return us_ || br_;
    case LanguagePreference::english:return us_;
    case LanguagePreference::portuguese:return br_;
    case LanguagePreference::japanese:return us_ && japanese_;
    default:return false;
    }
}
void LanguageScreen::missing(LanguagePreference choice,LanguagePreference active,ScriptSet scripts) {
    if(!uses_enhanced_text(choice))throw std::invalid_argument("Expected a replacement text choice.");
    open(active,us_,br_,native_,scripts,launcher_,japanese_ && choice!=LanguagePreference::japanese);
    missing_=choice;
}
void LanguageScreen::failed() {
    failed_=true;selected_=save_row();
}
void LanguageScreen::failed(ScriptSet scripts) {
    const auto intended=draft_;
    scripts_=scripts;offered_=OfferedChoices(scripts);
    if(!available(active_))active_=LanguagePreference::native;
    source(choice_script(available(intended) ? intended : active_).has_value());
    if(available(intended))for(unsigned i=0;i<choice_count();++i)if(choice(i)==intended)focus(i);
    missing_.reset();
    failed();
}
LanguageAction LanguageScreen::update(const MenuInput& input,double now) {
    if(!visible_)return LanguageAction::none;
    const auto key=navigation_.poll(input,now);
    if(key.cancel || key.toggle) { close();return LanguageAction::close; }
    if((key.left && sms_) || (key.right && !sms_)) {
        source(key.right);failed_=false;missing_.reset();
        return LanguageAction::none;
    }
    const auto count=choice_count();
    if(key.up || key.down) {
        const unsigned total=count+(manage_pack() ? 2 : 1);
        focus((selected_+(key.down ? 1 : total-1))%total);
        failed_=false;missing_.reset();
        return LanguageAction::none;
    }
    if(!key.accept)return LanguageAction::none;
    if(manage_pack() && (selected_==count+1 || count==0))return LanguageAction::translations;
    if(selected_==save_row())return count && available(draft_) && draft_!=active_ ? LanguageAction::save : LanguageAction::none;
    if(available(draft_))selected_=save_row();
    return LanguageAction::none;
}
void LanguageScreen::render(std::span<std::uint32_t> pixels,Language language) const {
    frame(pixels);
    heading(pixels,local(language,"Language and translations","Idioma e traduções"));
    fill(pixels,sms_ ? 126 : 17,29,sms_ ? 110 : 104,13,settings_style::selected);
    text(pixels,23,32,local(language,"< Cartridge","< Cartucho"),sms_ ? muted : gold);
    text(pixels,133,32,"SMS Power! >",sms_ ? gold : muted);
    const auto active=std::string(local(language,"In use: ","Em uso: "))+std::string(language_display_name(active_,language))+
        (choice_script(active_) ? " (SMS Power!)" : "");
    text(pixels,20,47,active,muted);
    const auto count=choice_count();
    if(count==0) {
        paragraph(pixels,64,local(language,"SMS Power! is not installed.","SMS Power! não instalado."),1,gold);
        paragraph(pixels,80,launcher_ ?
            local(language,"Open the installer to download or import the official ZIP.","Abra o instalador para baixar ou importar o ZIP oficial.") :
            local(language,"Download or import the official ZIP from the start screen.","Baixe ou importe o ZIP oficial pela tela inicial."));
    } else {
        for(unsigned i=0;i<visible_rows && top_+i<count;++i) {
            const auto row=top_+i;const int y=61+12*int(i);const auto option=choice(row);
            if(row==selected_)highlight(pixels,y);
            text(pixels,25,y,language_display_name(option,language),!available(option) ? muted : row==selected_ ? gold : retro::white);
            if(option==active_)text(pixels,230,y,local(language,"Current","Em uso"),gold,retro::Align::right);
        }
        if(count>visible_rows) {
            auto range=std::to_string(top_+1)+"-"+std::to_string(std::min(top_+visible_rows,count))+" / "+std::to_string(count);
            text(pixels,230,111,range,muted,retro::Align::right);
        }
        else if(sms_ && scripts_==ScriptSet::english_pair()) {
            const auto hint=launcher_ ? local(language,"Older pack: English only","Pacote antigo: só inglês") :
                local(language,"English only. Update at the start screen.","Só inglês. Atualize na tela inicial.");
            text(pixels,20,111,hint,gold);
        }
    }
    retro::divider(pixels,18,120,220,edge);
    if(count) {
        const auto cartridge=cartridge_for(draft_,native_);
        const auto game=play_name(play_language(draft_,cartridge),language);
        const auto host=play_name(play_language(screen_language(draft_,cartridge)),language);
        auto meaning=std::string(local(language,"Game: ","Jogo: "))+std::string(game)+
            std::string(local(language,"  /  Options and launcher: ","  /  Opções e início: "))+std::string(host);
        paragraph(pixels,127,detail(draft_,language),1);
        paragraph(pixels,138,meaning,2);
    }
    if(failed_)paragraph(pixels,160,local(language,"Save failed. Please retry.","Falha ao salvar. Tente novamente."),1,gold);
    else if(missing_==LanguagePreference::japanese || (draft_==LanguagePreference::japanese && !available(draft_)))
        paragraph(pixels,160,local(language,"Add the US Rev-A and Japanese ROMs.","Adicione as ROMs US Rev-A e japonesa."),1,gold);
    else if(missing_)paragraph(pixels,160,local(language,"Script missing. Import the ZIP again.","Tradução ausente. Importe o ZIP novamente."),1,gold);
    else if(count && !available(draft_))paragraph(pixels,160,draft_==LanguagePreference::english ?
        local(language,"Needs the US cartridge ROM.","Precisa da ROM do cartucho dos EUA.") :
        local(language,"Needs the Brazilian cartridge ROM.","Precisa da ROM do cartucho brasileiro."),1,gold);
    else if(draft_==LanguagePreference::japanese)
        paragraph(pixels,160,local(language,"Japanese uses Enhanced game windows.","Japonês usa as janelas Aprimoradas."),1);
    else if(sms_ && count)paragraph(pixels,160,local(language,"SMS Power! uses Enhanced game windows.","SMS Power! usa as janelas Aprimoradas."),1,gold);
    else if(!launcher_ && count)paragraph(pixels,160,local(language,"Game text changes on returning to play.","O texto muda ao voltar ao jogo."),1);
    retro::divider(pixels,18,169,220,rule);
    if(count) {
        if(selected_==save_row())highlight(pixels,176,16,95);
        text(pixels,25,176,local(language,"Apply language","Aplicar idioma"),draft_!=active_ && available(draft_) ? gold : muted);
    }
    if(manage_pack()) {
        const int x=count ? 112 : 16;
        if(selected_==save_row()+1 || count==0)highlight(pixels,176,x,78);
        text(pixels,x+9,176,count ? local(language,"Manage pack","Gerenciar pacote") :
            local(language,"Install pack","Instalar pacote"),gold);
    }
    text(pixels,232,176,local(language,"Back","Voltar"),muted,retro::Align::right);
}
}
