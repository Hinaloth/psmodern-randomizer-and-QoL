// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/options_menu.h"
#include "app/retro_font.h"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
namespace psmodern::app {
RomFont::RomFont(std::span<const std::uint8_t> rom) {
    if(rom.size()!=512*1024)throw std::runtime_error("Cannot load font from an incomplete ROM.");
    // Original 00:03CD plane format and the two-tile character mapping used
    // by 00:33D6. Decode immutable ROM, never live VRAM.
    std::array<std::uint8_t,1408> patterns{};std::size_t source=0x43ad8;
    for(unsigned plane=0;plane<4;++plane) {
        std::size_t destination=plane;
        for(;;) {
            if(source>=0x43d58)throw std::runtime_error("Incomplete ROM font plane.");
            const auto control=rom[source++];if(!control)break;
            const unsigned count=control&127;
            if(!count)throw std::runtime_error("Empty ROM font packet.");
            for(unsigned i=0;i<count;++i) {
                if(source>=0x43d58 || destination>=patterns.size())throw std::runtime_error("Invalid ROM font packet.");
                patterns[destination]=rom[source];destination+=4;if(control&128)++source;
            }
            if(!(control&128))++source;
        }
        if(destination!=patterns.size()+plane)throw std::runtime_error("Wrong ROM font plane length.");
    }
    if(source!=0x43d58)throw std::runtime_error("Wrong ROM font stream length.");
    for(unsigned code=32;code<=95;++code) {
        const auto tile=rom[0x7d17+(code-32)*2+1];
        if(tile<192 || tile>=236)throw std::runtime_error("Invalid ROM font tile.");
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
            unsigned color=0;
            for(unsigned plane=0;plane<4;++plane)color|=((patterns[(tile-192)*32+y*4+plane]>>(7-x))&1)<<plane;
            if(color==2)glyphs_[code-32][y]|=1u<<(7-x);
        }
    }
    // Decode the border/cursor block loaded alongside the original field font.
    std::array<std::uint8_t,384> window_patterns{};source=0x43d58;
    for(unsigned plane=0;plane<4;++plane) {
        std::size_t destination=plane;
        for(;;) {
            if(source>=0x43df8)throw std::runtime_error("Incomplete ROM window plane.");
            const auto control=rom[source++];if(!control)break;
            const unsigned count=control&127;
            if(!count)throw std::runtime_error("Empty ROM window packet.");
            for(unsigned i=0;i<count;++i) {
                if(source>=0x43df8 || destination>=window_patterns.size())throw std::runtime_error("Invalid ROM window packet.");
                window_patterns[destination]=rom[source];destination+=4;if(control&128)++source;
            }
            if(!(control&128))++source;
        }
        if(destination!=window_patterns.size()+plane)throw std::runtime_error("Wrong ROM window plane length.");
    }
    if(source!=0x43df8)throw std::runtime_error("Wrong ROM window stream length.");
    for(unsigned tile=0;tile<window_tiles_.size();++tile)
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
            unsigned color=0;
            for(unsigned plane=0;plane<4;++plane)color|=((window_patterns[tile*32+y*4+plane]>>(7-x))&1)<<plane;
            if(color==2)window_tiles_[tile][y]|=1u<<(7-x);
        }
    // Host-only punctuation required by the approved labels. These slots are
    // blank in the cartridge font: reuse C's curved side, Z's diagonal and
    // reduced zero rings rather than embedding additional font artwork.
    auto pixel=[&](char c,unsigned x,unsigned y){return bool(glyphs_[c-32][y]&(1u<<(7-x)));};
    for(unsigned y=0;y<8;++y) {
        for(unsigned x=0;x<3;++x)if(pixel('C',x,y)) {
            glyphs_['('-32][y]|=1u<<(6-x);
            glyphs_[')'-32][y]|=1u<<(1+x);
        }
        const unsigned source_y=1+y*5/7;
        for(unsigned x=6-source_y;x<=7-source_y;++x)
            if(pixel('Z',x,source_y))glyphs_['/'-32][y]|=1u<<(7-x);
        glyphs_['%'-32][y]=glyphs_['/'-32][y];
    }
    for(unsigned y=0;y<3;++y)for(unsigned x=0;x<3;++x)
        if(pixel('0',x*3,y*3)) {
            glyphs_['%'-32][y]|=1u<<(7-x);
            glyphs_['%'-32][y+5]|=1u<<(3-x);
        }
}
bool RomFont::supports(char c) const {
    if(c==' ')return true;
    if(c<32 || c>95)return false;
    return std::any_of(glyphs_[c-32].begin(),glyphs_[c-32].end(),[](auto row){return row!=0;});
}
void RomFont::text(std::span<std::uint32_t> pixels,int x,int y,std::string_view value,std::uint32_t color) const {
    if(pixels.size()!=256*192)throw std::invalid_argument("Expected a 256 by 192 overlay.");
    text(pixels,256,x,y,value,color);
}
void RomFont::text(std::span<std::uint32_t> pixels,int stride,int x,int y,std::string_view value,std::uint32_t color) const {
    if (stride<=0 || pixels.size()%stride) throw std::invalid_argument("Invalid ROM font surface.");
    const int height=static_cast<int>(pixels.size()/stride);
    for(char c:value) {
        if(!supports(c))throw std::runtime_error("Unsupported ROM menu character.");
        for(int row=0;row<8;++row)for(int column=0;column<8;++column)
            if(x+column>=0 && x+column<stride && y+row>=0 && y+row<height && (glyphs_[c-32][row]&(1u<<(7-column))))
                pixels[(y+row)*stride+x+column]=color;
        x+=8;
    }
}
void RomFont::window(std::span<std::uint32_t> pixels,int x,int y,int width,int height,int cursor_y) const {
    if (pixels.size()!=256*192) throw std::invalid_argument("Expected a 256 by 192 overlay.");
    window(pixels,256,x,y,width,height,cursor_y,menu_style::white);
}
void RomFont::window(std::span<std::uint32_t> pixels,int stride,int x,int y,int width,int height,int cursor_y,std::uint32_t border,int visible_rows) const {
    if(stride<=0 || pixels.size()%stride || x<0 || y<0 || width<16 || height<16 ||
       x>stride-width || static_cast<std::size_t>(y)+height>pixels.size()/stride || width%8 || height%8)
        throw std::invalid_argument("Expected an in-bounds tile-aligned menu window.");
    const int bottom=y+8*std::clamp(visible_rows,0,height/8);
    for(int row=y;row<bottom;++row)std::fill(pixels.begin()+row*stride+x,pixels.begin()+row*stride+x+width,0xff000000);
    auto tile=[&](unsigned index,int tx,int ty,bool flip_x=false,bool flip_y=false) {
        if (ty>=bottom) return;
        for(int py=0;py<8;++py)for(int px=0;px<8;++px)
            if(window_tiles_[index][flip_y ? 7-py : py]&(1u<<(flip_x ? px : 7-px)))
                pixels[(ty+py)*stride+tx+px]=border;
    };
    tile(1,x,y);tile(1,x+width-8,y,true);tile(1,x,y+height-8,false,true);tile(1,x+width-8,y+height-8,true,true);
    for(int tx=x+8;tx<x+width-8;tx+=8){tile(2,tx,y);tile(2,tx,y+height-8,false,true);}
    for(int ty=y+8;ty<y+height-8;ty+=8){tile(ty==cursor_y ? 0 : 3,x,ty);tile(3,x+width-8,ty,true);}
}
namespace menu_style {
void window(std::span<std::uint32_t> pixels,const RomFont& font,const TileWindow& w,int cursor_row,int visible_rows) {
    font.window(pixels,256,w.column*tile,w.row*tile,w.width*tile,w.height*tile,
                cursor_row<0 ? -1 : cursor_row*tile,white,visible_rows);
}
void text(std::span<std::uint32_t> pixels,const RomFont& font,int column,int row,std::string_view value,std::uint32_t color) {
    font.text(pixels,column*tile,row*tile,value,color);
}
}
namespace {
using retro::text;
using namespace settings_style;

enum class Setting { encounters,rewards,meseta,map,widescreen,windows,sound,crt,save,door_keys,cursor,hover,revealed,fake_walls,pitfalls };
constexpr std::array gameplay{Setting::encounters,Setting::rewards,Setting::meseta,Setting::map,Setting::windows,Setting::save};
constexpr std::array picture_sound{Setting::widescreen,Setting::crt,Setting::sound,Setting::save};
// Quality of life (the randomizer branch), a fifth category before Controls,
// which stays last (up from the first category still reaches it).
constexpr std::array quality{Setting::door_keys,Setting::cursor,Setting::hover,Setting::revealed,Setting::fake_walls,Setting::pitfalls,Setting::save};
constexpr unsigned categories=5;
std::span<const Setting> rows(OptionsPage page) {
    if(page==OptionsPage::gameplay)return gameplay;
    if(page==OptionsPage::quality)return quality;
    return picture_sound;
}
std::string_view localized(Language language,std::string_view en,std::string_view pt) {
    return language==Language::portuguese ? pt : en;
}
std::string_view category(unsigned index,Language language) {
    constexpr std::array<std::string_view,categories> en{"Language and translations","Picture and sound","Gameplay","Quality of life","Controls"};
    constexpr std::array<std::string_view,categories> pt{"Idioma e traduções","Imagem e som","Jogabilidade","Qualidade de vida","Controles"};
    return language==Language::portuguese ? pt.at(index) : en.at(index);
}
std::string_view category_help(unsigned index,Language language) {
    constexpr std::array<std::string_view,categories> en{"Cartridge text and community scripts","Widescreen, filter and audio","Fights, rewards, automap and game windows","Door keys, cursor, Hovercraft, map aids","Keyboard and controller"};
    constexpr std::array<std::string_view,categories> pt{"Cartucho e traduções da comunidade","Tela larga, filtro de imagem e áudio","Combates, recompensas, mapa e janelas","Chaves, cursor, Hovercraft, ajudas do mapa","Teclado e controle"};
    return language==Language::portuguese ? pt.at(index) : en.at(index);
}
std::string_view label(Setting row,Language language) {
    switch(row) {
    case Setting::encounters:return localized(language,"Random encounters","Encontros aleatórios");
    case Setting::rewards:return localized(language,"Experience","Experiência");
    case Setting::meseta:return localized(language,"Meseta","Meseta");
    case Setting::map:return localized(language,"Automap","Automapa");
    case Setting::widescreen:return localized(language,"Widescreen","Tela larga");
    case Setting::windows:return localized(language,"Game windows","Janelas do jogo");
    case Setting::sound:return localized(language,"Music and effects","Trilha e efeitos");
    case Setting::crt:return localized(language,"Picture filter","Filtro de imagem");
    case Setting::save:return localized(language,"Save and go back","Salvar e voltar");
    case Setting::door_keys:return localized(language,"Door keys","Chaves das portas");
    case Setting::cursor:return localized(language,"Menu cursor","Cursor dos menus");
    case Setting::hover:return localized(language,"Hover button","Botão do Hovercraft");
    case Setting::revealed:return localized(language,"Revealed map","Mapa revelado");
    case Setting::fake_walls:return localized(language,"Fake walls","Paredes falsas");
    case Setting::pitfalls:return localized(language,"Pitfalls","Alçapões");
    }
    return {};
}
std::string_view help(Setting row,Language language,bool script,SoundAvailability sound) {
    switch(row) {
    case Setting::encounters:return localized(language,"100% is the cartridge rate.\n0% turns off random encounters.","100% é a frequência do cartucho.\n0% desliga os encontros aleatórios.");
    case Setting::rewards:return localized(language,"Experience per fight.\n100% is the cartridge rate.","Experiência por combate.\n100% é o valor do cartucho.");
    case Setting::meseta:return localized(language,"Battle money. Choose a fixed rate\nor match experience.","Dinheiro por combate. Taxa fixa\nou igual à experiência.");
    case Setting::map:return localized(language,"Map opens the dungeon map.\nSide adds a panel in widescreen.","Use Mapa para ver a masmorra.\nLateral inclui painel em tela larga.");
    case Setting::widescreen:return localized(language,"Shows more of towns and maps.\nFill reaches the edges with smoothing.","Amplia a vista em cidades e no mapa.\nPreencher suaviza a imagem até a borda.");
    case Setting::windows:
        return script ? localized(language,"The selected language uses Enhanced\nwhile it is active.","O idioma selecionado requer\nas janelas Aprimoradas.")
                      : localized(language,"Enhanced shows extra item and spell\ndetails in game windows.","Aprimoradas mostram mais detalhes\nde itens e magias nas janelas.");
    case Setting::sound:
        if(sound==SoundAvailability::failed)return localized(language,"FM stopped. It is available again\nafter restarting the game.","FM interrompido. Volta a ficar\ndisponível após reiniciar o jogo.");
        if(sound==SoundAvailability::no_rom)return localized(language,"FM needs the Japanese ROM.\nAdd it from the start screen.","FM precisa da ROM japonesa.\nAdicione a ROM na tela inicial.");
        return localized(language,"PSG is the US and Brazilian audio.\nFM uses the Japanese sound source.","PSG é o som dos EUA e do Brasil.\nFM usa o áudio da versão japonesa.");
    case Setting::crt:return localized(language,"CRT TV adds a phosphor pattern and\na soft glow.","TV de tubo aplica uma grade de\nfósforo e um brilho suave.");
    case Setting::save:return localized(language,"Confirm to save these settings.","Confirme para salvar estes ajustes.");
    case Setting::door_keys:return localized(language,"Facing a locked or magic door, a button\nopens it when the bag holds its key.","Diante de porta trancada ou mágica, um\nbotão a abre se a chave está na bolsa.");
    case Setting::cursor:return localized(language,"Menus open where you left their cursor,\nnot on the top line. Off is the original.","Os menus abrem onde o cursor ficou,\nnão no topo. Desligado é o original.");
    case Setting::hover:return localized(language,"On the world map, facing water a button\nboards the Hovercraft; facing land, leaves it.","No mapa, de frente para a água um botão\nembarca no Hovercraft; para a terra, desce.");
    case Setting::revealed:return localized(language,"With the automap on, it shows each\ndungeon floor whole.","Com o automapa ligado, mostra cada\nandar da masmorra inteiro.");
    case Setting::fake_walls:return localized(language,"The automap hatches a fake wall you saw;\nwalking through it shows the passage.","O automapa hachura uma parede falsa vista;\nao atravessá-la, mostra a passagem.");
    case Setting::pitfalls:return localized(language,"The automap shows a pitfall before you\nfall in (with Revealed map, every one).","O automapa mostra um alçapão antes da\nqueda (com o Mapa revelado, todos).");
    }
    return {};
}
std::string value(Setting row,const OptionsValues& draft,Language language,bool script,SoundAvailability sound) {
    const auto on_off=[&](bool on) { return on ? localized(language,"On","Ligado") : localized(language,"Off","Desligado"); };
    switch(row) {
    case Setting::encounters:return std::to_string(draft.rates.encounter_percent)+"%";
    case Setting::rewards:return std::to_string(draft.rates.experience_percent)+"%";
    case Setting::meseta:
        if(draft.rates.meseta_percent==game::meseta_follows_experience)
            return std::string(localized(language,"Same as EXP","Igual à EXP"))+" ("+std::to_string(draft.rates.experience_percent)+"%)";
        return std::to_string(draft.rates.meseta_percent)+"%";
    case Setting::map:return std::string(draft.automap.value==AutomapMode::side ? localized(language,"Side","Lateral") :
        draft.automap ? localized(language,"Button","Botão") : on_off(false));
    case Setting::door_keys:return std::string(on_off(draft.door_keys));
    case Setting::cursor:return draft.remember_cursor ? std::string(localized(language,"Remembered","Lembrado")) : "Original";
    case Setting::hover:return std::string(on_off(draft.hover_button));
    case Setting::revealed:return std::string(on_off(draft.revealed_map));
    case Setting::fake_walls:return std::string(on_off(draft.fake_walls));
    case Setting::pitfalls:return std::string(on_off(draft.pitfalls));
    case Setting::widescreen:
        switch(draft.widescreen) {
        case WidescreenMode::off:return "Original";
        case WidescreenMode::on:return std::string(localized(language,"Sharp pixels","Pixel nítido"));
        case WidescreenMode::fill:return std::string(localized(language,"Fill screen","Preencher tela"));
        }
        break;
    case Setting::windows:
        if(script || draft.interface_mode==InterfaceMode::enhanced)return std::string(localized(language,"Enhanced","Aprimoradas"));
        return std::string(localized(language,"Classic","Clássicas"));
    case Setting::sound:
        return effective_sound_preference(draft.sound,sound==SoundAvailability::available)==SoundPreference::fm ? "FM" : "PSG";
    case Setting::crt:return draft.crt ? std::string(localized(language,"CRT TV","TV de tubo")) : std::string(on_off(false));
    case Setting::save:break;
    }
    return {};
}
unsigned cycle(unsigned index,unsigned count,bool next) { return (index+(next ? 1 : count-1))%count; }
// Same as Experience, then the meseta choices.
void change_meseta(unsigned& rate,bool next) {
    const auto& c=game::meseta_percent_choices;
    const unsigned count=static_cast<unsigned>(c.count)+1;
    unsigned at=0;
    for(unsigned i=0;i<c.count;++i) if(c.values[i]==rate) at=i+1;
    at=next ? (at+1)%count : (at+count-1)%count;
    rate=at ? c.values[at-1] : game::meseta_follows_experience;
}
void change_rate(unsigned& rate,const game::PercentChoices& choices,bool next) {
    unsigned index=0;
    while(index<choices.count && choices.values[index]!=rate)++index;
    rate=choices.values[cycle(index,choices.count,next)];
}
}

void SettingsNavigation::reset() {
    armed_=false;previous_={};repeat_=0;
}
MenuInput SettingsNavigation::poll(const MenuInput& input,double now) {
    MenuInput result;
    if(!input.focused) { reset();return result; }
    if(!armed_) { armed_=!input.any();previous_=input;return result; }
    result.accept=input.accept && !previous_.accept;
    result.cancel=input.cancel && !previous_.cancel;
    result.toggle=input.toggle && !previous_.toggle;
    const bool fresh=(input.up&&!previous_.up)||(input.down&&!previous_.down)||
        (input.left&&!previous_.left)||(input.right&&!previous_.right);
    if((input.up!=input.down || input.left!=input.right) && (fresh || now>=repeat_)) {
        repeat_=now+(fresh ? .35 : .12);
        result.up=input.up&&!input.down;result.down=input.down&&!input.up;
        result.left=input.left&&!input.right;result.right=input.right&&!input.left;
    }
    previous_=input;
    return result;
}
namespace settings_style {
void fill(std::span<std::uint32_t> pixels,int x,int y,int w,int h,std::uint32_t ink) {
    if(pixels.size()<retro::width*retro::height)return;
    for(int row=y;row<y+h;++row)
        std::fill_n(pixels.begin()+row*retro::width+x,w,ink);
}
void frame(std::span<std::uint32_t> pixels) {
    retro::box(pixels,8,5,240,182,edge);
    fill(pixels,10,7,236,178,panel);
}
void highlight(std::span<std::uint32_t> pixels,int y,int x,int w) {
    fill(pixels,x,y-3,w,12,selected);
    for(int i=0;i<7;++i)fill(pixels,x+2,y-1+i,4-std::abs(3-i),1,gold);
}
void heading(std::span<std::uint32_t> pixels,std::string_view title) {
    text(pixels,19,13,title,gold);
    retro::divider(pixels,18,25,220,edge);
}
void paragraph(std::span<std::uint32_t> pixels,int y,std::string_view message,unsigned max_lines,std::uint32_t ink) {
    const auto lines=retro::wrap(message,216);
    for(unsigned i=0;i<std::min<std::size_t>(lines.size(),max_lines);++i)
        text(pixels,20,y+11*int(i),lines[i],ink);
}
}

void OptionsMenu::open(OptionsValues values,bool pending,LanguagePreference language) {
    game::validate(values.rates);
    saved_=draft_=values;language_=language;pending_=pending;
    sound_availability_=SoundAvailability::no_rom;
    visible_=true;category_=0;
    go_home();
}
void OptionsMenu::go_home() {
    page_=OptionsPage::home;selected_=category_;draft_=saved_;
    failed_=partial_=applied_=false;
    navigation_.reset();
}
void OptionsMenu::sound_available(SoundAvailability availability) {
    sound_availability_=availability;
    if(availability!=SoundAvailability::available && draft_.sound==SoundPreference::fm)
        draft_.sound=saved_.sound;
}
bool OptionsMenu::shared_changed() const {
    return draft_.rates!=saved_.rates || draft_.automap!=saved_.automap || draft_.revealed_map!=saved_.revealed_map ||
        draft_.widescreen!=saved_.widescreen || draft_.interface_mode!=saved_.interface_mode ||
        draft_.door_keys!=saved_.door_keys || draft_.remember_cursor!=saved_.remember_cursor || draft_.hover_button!=saved_.hover_button || draft_.fake_walls!=saved_.fake_walls ||
        draft_.pitfalls!=saved_.pitfalls;
}
void OptionsMenu::shared_saved() {
    saved_.rates=draft_.rates;saved_.automap=draft_.automap;saved_.revealed_map=draft_.revealed_map;
    saved_.widescreen=draft_.widescreen;saved_.interface_mode=draft_.interface_mode;
    saved_.door_keys=draft_.door_keys;saved_.remember_cursor=draft_.remember_cursor;saved_.hover_button=draft_.hover_button;saved_.fake_walls=draft_.fake_walls;saved_.pitfalls=draft_.pitfalls;
    applied_=true;
}
void OptionsMenu::saved(bool pending) {
    pending_=pending;
    go_home();
}
void OptionsMenu::failed() {
    partial_|=applied_;
    failed_=true;
}
MenuAction OptionsMenu::update(const MenuInput& input,double now) {
    if(!visible_)return MenuAction::none;
    const auto key=navigation_.poll(input,now);
    if(key.toggle || (key.cancel && page_==OptionsPage::home))return MenuAction::close;
    if(key.cancel) { go_home();return MenuAction::none; }
    if(page_==OptionsPage::home) {
        if(key.up || key.down) { selected_=category_=cycle(selected_,categories,key.down);return MenuAction::none; }
        if(!key.accept)return MenuAction::none;
        if(category_==0)return MenuAction::language;
        if(category_==categories-1)return MenuAction::controls;
        page_=category_==1 ? OptionsPage::picture_sound : category_==3 ? OptionsPage::quality : OptionsPage::gameplay;
        selected_=0;
        navigation_.reset();
        return MenuAction::none;
    }
    const auto visible_rows=rows(page_);
    if(key.up || key.down) { selected_=cycle(selected_,static_cast<unsigned>(visible_rows.size()),key.down);return MenuAction::none; }
    const auto setting=visible_rows[selected_];
    if(setting==Setting::save && key.accept) { applied_=false;return MenuAction::apply; }
    if(!key.left && !key.right && !key.accept)return MenuAction::none;
    const bool next=key.right || key.accept;
    switch(setting) {
    case Setting::encounters:change_rate(draft_.rates.encounter_percent,game::encounter_percent_choices,next);break;
    case Setting::rewards:change_rate(draft_.rates.experience_percent,game::experience_percent_choices,next);break;
    case Setting::meseta:change_meseta(draft_.rates.meseta_percent,next);break;
    case Setting::map:draft_.automap=static_cast<AutomapMode::Value>(cycle(draft_.automap.value,3,next));break;
    case Setting::door_keys:draft_.door_keys=!draft_.door_keys;break;
    case Setting::cursor:draft_.remember_cursor=!draft_.remember_cursor;break;
    case Setting::hover:draft_.hover_button=!draft_.hover_button;break;
    case Setting::revealed:draft_.revealed_map=!draft_.revealed_map;break;
    case Setting::fake_walls:draft_.fake_walls=!draft_.fake_walls;break;
    case Setting::pitfalls:draft_.pitfalls=!draft_.pitfalls;break;
    case Setting::widescreen:draft_.widescreen=static_cast<WidescreenMode>(cycle(unsigned(draft_.widescreen),3,next));break;
    case Setting::windows:
        if(!uses_enhanced_text(language_))draft_.interface_mode=draft_.interface_mode==InterfaceMode::original ? InterfaceMode::enhanced : InterfaceMode::original;
        break;
    case Setting::sound:
        if(sound_availability_==SoundAvailability::available)
            draft_.sound=draft_.sound==SoundPreference::fm ? SoundPreference::psg : SoundPreference::fm;
        break;
    case Setting::crt:draft_.crt=!draft_.crt;break;
    case Setting::save:break;
    }
    failed_=false;
    return MenuAction::none;
}
void OptionsMenu::render(std::span<std::uint32_t> pixels,Language language) const {
    frame(pixels);
    const bool home=page_==OptionsPage::home;
    heading(pixels,home ? localized(language,"Options","Opções") : category(category_,language));
    if(home) {
        // Five categories, 27 lines apart (four were 29), above the footer.
        for(unsigned i=0;i<categories;++i) {
            const int y=32+27*int(i);
            if(i==selected_)highlight(pixels,y);
            text(pixels,25,y,category(i,language),i==selected_ ? gold : retro::white);
            text(pixels,25,y+12,category_help(i,language),muted);
            if(i+1<categories)retro::divider(pixels,19,y+23,218,rule);
        }
    } else {
        const auto visible_rows=rows(page_);
        const bool script=uses_enhanced_text(language_);
        // Seven or eight rows (Quality of life) sit closer together to keep
        // the help clear.
        const int spacing=visible_rows.size()<=5 ? 19 : visible_rows.size()==6 ? 16 : visible_rows.size()==7 ? 14 : 12;
        for(unsigned i=0;i<visible_rows.size();++i) {
            const int y=34+spacing*int(i);
            if(i==selected_)highlight(pixels,y);
            const auto setting=visible_rows[i];
            text(pixels,25,y,label(setting,language),i==selected_ ? gold : retro::white);
            text(pixels,231,y,value(setting,draft_,language,script,sound_availability_),muted,retro::Align::right);
            if(i+1<visible_rows.size())retro::divider(pixels,19,y+(spacing==19 ? 13 : spacing-4),218,rule);
        }
        retro::divider(pixels,18,127,220,edge);
        paragraph(pixels,135,help(visible_rows[selected_],language,script,sound_availability_));
        if(failed_)paragraph(pixels,158,partial_ ?
            localized(language,"Some changes saved. Retry the rest.","Parte foi salva. Tente salvar o restante.") :
            localized(language,"Save failed. Please retry.","Falha ao salvar. Tente novamente."),1,gold);
        else if(shared_changed() || sound_changed() || crt_changed())
            paragraph(pixels,158,localized(language,"Unsaved changes.","Alterações não salvas."),1,gold);
        else if(pending_)paragraph(pixels,158,localized(language,"Rates saved. Waiting for the game.","Taxas salvas. Aguardando o jogo."),1,gold);
    }
    retro::divider(pixels,18,170,220,edge);
    paragraph(pixels,176,home ? localized(language,"Confirm: open  /  Back: game","Confirmar: abrir  /  Voltar: jogo") :
        localized(language,"Left/right: change  /  Back: cancel","Esq./dir.: mudar  /  Voltar: cancelar"),1);
}

FrameInput InputRelease::filter(FrameInput input,bool held,bool keyboard_focused) {
    if(!waiting_)return input;
    if(!keyboard_focused)return {};
    const auto& p=input.pads[0];const auto& q=input.pads[1];
    if(!held && !input.pause && !input.reset && !p.up&&!p.down&&!p.left&&!p.right&&!p.one&&!p.two &&
       !q.up&&!q.down&&!q.left&&!q.right&&!q.one&&!q.two)waiting_=false;
    return {};
}
}
