// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/japanese_text.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <stdexcept>
#include <utility>

namespace psmodern::app {
namespace {
// JP:02:8000 maps each character to its upper and lower tiles. These
// Unicode characters are in the corresponding character-code order.
constexpr std::u32string_view alphabet=
    U" アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモ"
    U"ヤユヨラリルレロワヲンッャュョガギグゲゴザジズゼゾダヂヅデド"
    U"バビブベボパピプペポ。ーォ";
static_assert(alphabet.size()==0x4f);

using Op=TranslationOp;
constexpr unsigned dialogue_bank=2;
constexpr unsigned menu_bank=27;
constexpr unsigned bank_size=0x4000;
constexpr unsigned alphabet_table=0x8000;
constexpr unsigned indexed_table=0x80b2;
constexpr unsigned dialogue_start=0x835c, dialogue_end=0xbd94;
constexpr unsigned terminator=0x58;
constexpr unsigned blank_tile=0xc0;

struct RecordLocation { unsigned record, address; };
constexpr RecordLocation direct_dialogue[]{
#include "japanese_dialogue.inc"
};
constexpr int indexed_slots[]{
#include "translation_slots.inc"
};
static_assert(std::size(indexed_slots)==341);

void append_utf8(std::string& out,char32_t ch) {
    if (ch<0x80) {
        out.push_back(static_cast<char>(ch));
    } else {
        out.push_back(static_cast<char>(0xe0 | (ch>>12)));
        out.push_back(static_cast<char>(0x80 | ((ch>>6)&0x3f)));
        out.push_back(static_cast<char>(0x80 | (ch&0x3f)));
    }
}

struct Menu {
    const char* name;
    unsigned pointer,dimensions,bank,first_row,entries;
};
constexpr Menu menus[]{
    {"BattleMenu",       0x3238,0x3232,menu_bank,1,5},
    {"WorldMenu",        0x3807,0x3801,menu_bank,1,5},
    {"ChoiceMenu",       0x38cd,0x38c7,menu_bank,1,2},
    {"ItemActionMenu",   0x3883,0x387d,menu_bank,1,3},
    {"ToolShopMenu",     0x38a1,0x389b,menu_bank,1,2},
    {"HapsbyTravelMenu", 0x3b5d,0x3b52,3,        2,3},
};
struct SpellMenu { const char* name; unsigned entries; };
constexpr SpellMenu spell_menus[]{
    {"BattleSpellsAlisa",5}, {"BattleSpellsMyau",4}, {"BattleSpellsLutz",5},
    {"OverworldSpellsAlisa",2}, {"OverworldSpellsMyau",3}, {"OverworldSpellsLutz",5},
};

class Decoder {
public:
    explicit Decoder(std::span<const std::uint8_t> rom):rom_(rom) {}

    TranslationRecord record(unsigned address) const {
        if (address<dialogue_start || address>=dialogue_end)
            throw std::runtime_error("Invalid Japanese dialogue address.");
        TranslationRecord result;
        std::string text;
        for (;address<dialogue_end;++address) {
            const auto c=byte(address,dialogue_bank);
            if (c<alphabet.size()) {
                append_utf8(text,alphabet[c]);
                continue;
            }
            if (!text.empty()) {
                result.push_back({Op::text,std::move(text)});
                text.clear();
            }
            // JP:00:333A handles substitutions and control codes. All
            // referenced streams use newlines, button pages and these three
            // endings. The printer's standalone clear command is unused.
            switch (c) {
            case 0x4f: result.push_back({Op::player,{}});break;
            case 0x50: result.push_back({Op::monster,{}});break;
            case 0x51: result.push_back({Op::item,{}});break;
            case 0x52: result.push_back({Op::number,{}});break;
            case 0x54: result.push_back({Op::line,{}});break;
            case 0x55: result.push_back({Op::more,{}});break;
            case 0x56: result.push_back({Op::end,{}});return result;
            case 0x57: result.push_back({Op::delay,{}});return result;
            case 0x58: result.push_back({Op::wait,{}});return result;
            default: throw std::runtime_error("Unknown Japanese dialogue command.");
            }
        }
        throw std::runtime_error("Unterminated Japanese dialogue record.");
    }

    TranslationName name(unsigned address,unsigned count,unsigned bank) const {
        std::string value;
        for (unsigned i=0;i<count;++i) {
            const auto c=byte(address+i,bank);
            if (c==terminator) break;
            if (c>=alphabet.size()) throw std::runtime_error("Unknown Japanese name character.");
            append_utf8(value,alphabet[c]);
        }
        trim_padding(value);
        return {value,0,{{0,value}}};
    }

    unsigned word(unsigned address,unsigned bank=0) const {
        return byte(address,bank) | (byte(address+1,bank)<<8);
    }

    std::vector<std::string> menu(unsigned address,unsigned columns,unsigned first_row,
                                  unsigned entries,unsigned bank) const {
        // Callers use row 1 as the first label, past the native top border.
        std::vector<std::string> result(1);
        for (unsigned i=0;i<entries;++i)
            result.push_back(tile_row(address,columns,first_row+2*i,bank));
        return result;
    }

    std::vector<std::string> opening_caption() const {
        // JP:01:45D6 loads the 15-by-5 caption from bank 03. The date is on
        // row 1 and the place is on row 3, with its diacritics above it.
        const unsigned address=word(0x45d9),columns=byte(0x45df,0)/2;
        return {{},tile_row(address,columns,1,3),tile_row(address,columns,3,3),{}};
    }

private:
    static void trim_padding(std::string& text) {
        while (!text.empty() && text.back()==' ') text.pop_back();
    }

    unsigned byte(unsigned address,unsigned bank) const {
        const auto offset=address<0x8000 ? address : bank*bank_size+(address&0x3fff);
        if (address>=0xc000 || offset>=rom_.size())
            throw std::runtime_error("Japanese text address lies outside the ROM.");
        return rom_[offset];
    }

    char32_t tile_character(unsigned top,unsigned bottom) const {
        if (bottom==blank_tile) return U' ';
        // The opening's scene font gives the date and place their own tiles.
        constexpr std::u32string_view caption_glyphs=U"AW年春星居住区";
        if (bottom>=0xb8 && bottom<0xb8+caption_glyphs.size())
            return caption_glyphs[bottom-0xb8];
        if (bottom>=0xc1 && bottom<=0xca) return U'0'+(bottom-0xc1);
        const unsigned marks=top==0xfd || top==0xfe ? top : blank_tile;
        for (unsigned code=1;code<alphabet.size();++code) {
            const unsigned address=alphabet_table+2*code;
            if (byte(address,dialogue_bank)==marks && byte(address+1,dialogue_bank)==bottom)
                return alphabet[code];
        }
        throw std::runtime_error("Unknown Japanese menu tile.");
    }

    std::string tile_row(unsigned address,unsigned columns,unsigned row,unsigned bank) const {
        std::string result;
        for (unsigned col=1;col+1<columns;++col) {
            const auto at=address+2*(row*columns+col);
            append_utf8(result,tile_character(byte(at-2*columns,bank),byte(at,bank)));
        }
        trim_padding(result);
        return result;
    }
    std::span<const std::uint8_t> rom_;
};
} // namespace

TranslationVariant load_japanese_text(std::span<const std::uint8_t> rom) {
    if (rom.size()!=32*bank_size ||
        identify_cartridge_digest(sha1(rom))!=CartridgeKind::japanese_sound)
        throw std::runtime_error("Japanese text requires the original Japanese cartridge.");

    const Decoder decoder(rom);
    TranslationVariant variant;
    variant.records.resize(japanese_indexed_record_base+std::size(indexed_slots));
    for (const auto& [record,address]:direct_dialogue)
        variant.records.at(record)=decoder.record(address);
    // The indexed slots line up with the US Rev-A cartridge even where the
    // imported translations combine different Japanese messages into one.
    for (unsigned slot=0;slot<std::size(indexed_slots);++slot) {
        if (indexed_slots[slot]<0) continue;
        variant.records[japanese_indexed_record_base+slot]=
            decoder.record(decoder.word(indexed_table+2*slot,dialogue_bank));
    }

    // JP:00:3326 (party), JP:02:BD94 (items), JP:03:867F (enemies).
    for (unsigned i=0;i<4;++i)
        variant.players.push_back(decoder.name(0x3326+4*i,4,0));
    for (unsigned i=0;i<65;++i)
        variant.items.push_back(decoder.name(0xbd94+8*i,8,dialogue_bank));
    // Enemy zero is the empty encounter sentinel. Its ROM data is unused.
    variant.monsters.emplace_back();
    for (unsigned i=1;i<75;++i)
        variant.monsters.push_back(decoder.name(0x867f+32*i,8,3));

    for (const auto& menu:menus)
        variant.menus.emplace(menu.name,
            decoder.menu(decoder.word(menu.pointer),(decoder.word(menu.dimensions)&0xff)/2,
                         menu.first_row,menu.entries,menu.bank));
    // JP:00:35B0 points to six fixed 6-column by 12-row layouts.
    const auto spell_start=decoder.word(0x35b0);
    for (unsigned i=0;i<std::size(spell_menus);++i)
        variant.menus.emplace(spell_menus[i].name,
            decoder.menu(spell_start+i*144,6,2,spell_menus[i].entries,menu_bank));
    variant.menus.emplace("OpeningCinema",decoder.opening_caption());
    return variant;
}
}
