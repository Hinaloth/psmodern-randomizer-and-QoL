// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/retro_font.h"
#include "app/retro_helpers.h"
#include <algorithm>
#include <array>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

using namespace psmodern::app;
using namespace psmodern::app::retro;

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void test_glyphs() {
    for (char32_t c = U' '; c <= U'~'; ++c) check(has_glyph(c), "missing ASCII glyph");
    for (auto c : std::u32string_view(U"‘’“”…ÁÀÂÃÇÉÊÍÓÔÕÚÜáàâãçéêíóôõúü·×—→▸▼▲"))
        check(has_glyph(c), "missing accent or punctuation");
    check(!has_glyph(U'猫'), "unsupported character silently accepted");
    check(text_width("l") == 2 && text_width("M") == 5 && text_width("lM") == 8, "proportional advances");
    check(text_width("") == 0 && text_width("á") == 4 && text_width("…") == 5, "UTF-8 advance");
    check(text_width("🌍") == text_width("?") && text_width("\xc3") == text_width("?"), "fallback advance");

    // Synthetic labels with the widths of the longest approved magic rows.
    check(90 - text_width("10") - (15 + text_width("Fewer Boats")) == 11, "two-digit cost gap");
    check(90 - text_width("6") - (15 + text_width("Basic Teller")) == 18, "long spell gap");
    check(90 - text_width("6 MP") - (10 + text_width("Rover Cool")) == 12, "target cost gap");
    std::array<std::uint32_t, width * height> image{};
    for (auto accent : {"Á", "À", "Â", "Ã", "É", "Ê", "Í", "Ó", "Ô", "Õ", "Ú", "Ü"}) {
        image.fill(0);
        text(image, 8, 2, accent);
        check(std::find(image.begin(), image.begin() + 2 * width, white) != image.begin() + 2 * width, "missing accent pixels");
        check(std::all_of(image.begin() + 2 * width, image.begin() + 3 * width, [](auto v) { return v == 0; }), "accent touches uppercase body");
        check(std::count(image.begin() + 3 * width, image.begin() + 4 * width, white) > 0, "missing uppercase body");
    }
    image.fill(0);
    text(image, 5, 2, "l", cyan, Align::right);
    check(image[2 * width + 3] == cyan && image[8 * width + 4] == cyan, "lowercase l shape and alignment");
    check(image[2 * width + 4] == 0, "lowercase l has a spurious second stroke");
    image.fill(0);
    text(image, 255, 191, "W");
    check(image.back() == white && std::count(image.begin(), image.end(), white) == 1, "glyph must clip to viewport");
}
struct ExpectedGlyph {
    char32_t character;
    int width;
    std::array<const char*, glyph_height> rows; // '#' lights the pixel, bit 0 is the left column
};
// Milestone 23 letters for the other SMS Power! languages (art approved by the maintainer).
constexpr ExpectedGlyph new_glyphs[] = {
    {U'¡', 1, {".",".",".","#",".","#","#","#","#","#"}},
    {U'¿', 4, {"....","....","....",".#..","....",".#..",".#..","#...","#..#",".##."}},
    {U'È', 5, {".#...","..#..",".....","#####","#....","####.","#....","#....","#####","....."}},
    {U'Ò', 5, {".#...","..#..",".....",".###.","#...#","#...#","#...#","#...#",".###.","....."}},
    {U'ß', 4, {"....","....",".##.","#..#","#..#","#.#.","#..#","#..#","#.#.","...."}},
    {U'ä', 4, {"....","....",".#.#","....",".###","...#",".###","#..#",".###","...."}},
    {U'è', 4, {".#..","..#.","....","....",".##.","#..#","####","#...",".###","...."}},
    {U'î', 3, {"...",".#.","#.#","...",".#.",".#.",".#.",".#.",".#.","..."}},
    {U'ï', 3, {"...","...","#.#","...",".#.",".#.",".#.",".#.",".#.","..."}},
    {U'ñ', 4, {".#.#","#.#.","....","....","###.","#..#","#..#","#..#","#..#","...."}},
    {U'ò', 4, {".#..","..#.","....","....",".##.","#..#","#..#","#..#",".##.","...."}},
    {U'ö', 4, {"....","....","#..#","....",".##.","#..#","#..#","#..#",".##.","...."}},
    {U'ù', 4, {".#..","..#.","....","....","#..#","#..#","#..#","#..#",".###","...."}},
    {U'û', 4, {".##.","#..#","....","....","#..#","#..#","#..#","#..#",".###","...."}},
    {U'Œ', 8, {"........","........",".#######","#...#...","#...#...","#...###.","#...#...","#...#...",".#######","........"}},
    {U'œ', 7, {".......",".......",".......",".......",".##.##.","#..#..#","#..####","#..#...",".##.###","......."}},
    {U'„', 5, {".....",".....",".....",".....",".....",".....",".....","##.##",".#..#","#..#."}},
};
std::string utf8(char32_t c) {
    if (c < 0x80) return {static_cast<char>(c)};
    if (c < 0x800) return {static_cast<char>(0xc0 | c >> 6), static_cast<char>(0x80 | (c & 0x3f))};
    return {static_cast<char>(0xe0 | c >> 12), static_cast<char>(0x80 | (c >> 6 & 0x3f)), static_cast<char>(0x80 | (c & 0x3f))};
}
void test_new_glyphs() {
    static_assert(std::size(new_glyphs) == 17);
    for (const auto& expected : new_glyphs) {
        const auto letter = utf8(expected.character);
        check(has_glyph(expected.character), "new glyph missing");
        check(glyph_bytes(letter) == letter.size(), "new glyph is one rendered unit");
        check(text_width(letter) == expected.width, "new glyph width");
        std::array<std::uint32_t, width * height> image{};
        text(image, 0, 2, letter);
        for (int row = 0; row < glyph_height; ++row) {
            for (int col = 0; col < 8; ++col) {
                const bool lit = col < expected.width && expected.rows[row][col] == '#';
                check((image[row * width + col] == white) == lit, "new glyph pixel differs from the approved art");
            }
        }
        long expected_pixels = 0;
        for (const char* r : expected.rows) expected_pixels += std::count(r, r + std::char_traits<char>::length(r), '#');
        check(std::count(image.begin(), image.end(), white) == expected_pixels, "new glyph draws outside its ten rows");
    }
}
void test_new_glyph_layout() {
    // Made-up text mixing existing and new letters: widths 5 4 4 4 4 3 4 4 4 4 4 3 1 8 4 4 1 plus 16 gaps.
    check(text_width("Señor ¿qué? ¡Œuf!") == 81, "mixed old and new letters");
    check(text_width("Straße „ö“") == 51, "sharp s, low quote and umlaut");
    check(wrap("ñññ", 4) == Lines{"ñ", "ñ", "ñ"}, "new letters wrap as whole units");
    // Coverage: ASCII (95) + the 38 pre-existing extras + the 17 additions, nothing else.
    int supported = 0;
    for (char32_t c = 0; c < 0x3000; ++c) supported += has_glyph(c);
    check(supported == 95 + 38 + 17, "supported glyph count");
    for (char32_t c = 0x3000; c < 0x20000; c += 1) check(!has_glyph(c), "unexpected glyph above U+3000");
    for (auto c : std::u32string_view(U"ÀÁÂÃÇÉÊÍÓÔÕÚÜàáâãçéêíóôõúü·×—‘’“”…→▲▸▼"))
        check(has_glyph(c), "pre-existing glyph lost");
    check(!has_glyph(U'å') && !has_glyph(U'ÿ') && !has_glyph(U'Ŕ') && !has_glyph(U'‟'), "neighbouring letters stay unsupported");
}
void test_layout() {
    check(wrap("one two red fox", text_width("one two red")) == Lines{"one two", "red fox"}, "last-line orphan");
    check(wrap("ab    cd", text_width("ab cd")) == Lines{"ab cd"}, "exact column fit");
    check(wrap("ab cd", text_width("ab cd") - 1) == Lines{"ab", "cd"}, "one-pixel overflow");
    check(wrap("álá!", 4) == Lines{"á", "l", "á", "!"}, "unbroken UTF-8 token");
    check(wrap("W", 1) == Lines{"W"}, "single wide glyph");
    check(paginate("a\n\nb\nc\n", 224) == std::vector<Lines>{{"a", ""}, {"b", "c"}, {""}}, "two-line pages and blank lines");
    check(paginate("", 224) == std::vector<Lines>{{""}}, "empty message");
    std::array<std::uint32_t, width * height> image{};
    image.fill(cyan);
    box(image, 4, 4, 92, 24);
    check(image[4 * width + 4] == cyan && image[4 * width + 5] == black, "rounded transparent corner");
    check(image[5 * width + 5] == white && image[6 * width + 4] == white, "rounded white corner");
    check(image[12 * width + 4] == white && image[12 * width + 5] == white && image[12 * width + 6] == black, "two-pixel frame");
    check(image[12 * width + 94] == white && image[12 * width + 95] == white && image[12 * width + 96] == cyan, "right edge");
    divider(image, 8, 10, 84);
    check(image[10 * width + 8] == rule && image[10 * width + 91] == rule &&
          image[10 * width + 92] == black && image[11 * width + 8] == black, "one-pixel divider");
    image.fill(cyan);
    box(image, -2, -2, 8, 8);
    check(image[0] == white && image[width + 1] == black && image[6] == cyan, "clipped box");
}

// Synthetic tiles exercise the decoder without retaining cartridge data.
void put_font_packets(std::span<std::uint8_t> output, std::size_t rows,
                      std::initializer_list<std::pair<std::size_t, std::uint8_t>> ink) {
    for (unsigned plane = 0; plane < 4; ++plane) {
        std::vector<std::uint8_t> data(rows);
        if (plane == 1) for (auto [row, bits] : ink) data[row] = bits;
        for (std::size_t i = 0; i < data.size();) {
            const auto byte = data[i];
            unsigned count = 1;
            while (i + count < data.size() && count < 127 && data[i + count] == byte) ++count;
            output[0] = count | (count == 1 ? 0x80 : 0);
            output[1] = byte;
            output = output.subspan(2);
            i += count;
        }
        output.front() = 0;
        output = output.subspan(1);
    }
}

void test_japanese() {
    std::vector<std::uint8_t> rom(0x80000);
    auto data = std::span(rom);
    const auto row = [](unsigned tile) { return (tile - 0xc0) * 8; };
    put_font_packets(data.subspan(0x43ad8), 64 * 8, {
        {row(0xd0) + 1, 0x28}, {row(0xd0) + 6, 0x10}, {row(0xe4) + 4, 0x70},
        {row(0xfd) + 6, 0x50}, {row(0xfd) + 7, 0x50},
        {row(0xfe) + 4, 0x60}, {row(0xfe) + 5, 0x90}, {row(0xfe) + 6, 0x60},
    });
    put_font_packets(data.subspan(0x43f5e), 8 * 8, {{2 * 8 + 7, 0x82}});
    put_font_packets(data.subspan(0x4c010), 0xa5 * 8, {{0xa4 * 8 + 5, 0x24}});
    const JapaneseFont font(rom);
    check(!has_glyph(U'カ'), "Japanese glyphs require a font scope");
    const int ascii_width = text_width("HP 128");
    {
        const ScopedJapaneseFont scope(&font);
        check(has_glyph(U'カ') && has_glyph(U'ガ') && has_glyph(U'パ') && has_glyph(U'年') && has_glyph(U'ォ'),
              "native kana, voiced kana and scene glyphs");
        check(!has_glyph(U'猫') && text_width("HP 128") == ascii_width, "unsupported and Latin glyphs");
        check(text_width("ＨＰ １２８") == ascii_width, "fullwidth Latin fallback");
        check(text_width("カ") == 3 && text_width("年") == 7 && text_width("ォ") == 4, "trim tile bearings");
        check(glyph_bytes("カ\u3099キ") == std::string_view("カ\u3099").size(), "reveals a voiced kana as one glyph");
        check(text_width("カ\u3099キ") == text_width("ガキ"), "decomposed dakuten width");
        std::array<std::uint32_t, width * height> image{}, decomposed{};
        text(image, 5, 2, "ガ", cyan, Align::right);
        text(decomposed, 5, 2, "カ\u3099", cyan, Align::right);
        check(decomposed == image, "precomposed and decomposed dakuten use the same ink");
        check(image[2] == cyan && image[4] == cyan && image[3] == 0 &&
              image[3 * width + 2] == cyan && image[8 * width + 3] == cyan,
              "mark above native body, proportional right alignment and bit order");
        image.fill(0);
        text(image, 0, 2, "ハ\u309a");
        check(image[1] == white && image[2] == white && image[width] == white && image[width + 3] == white &&
              image[2 * width + 1] == white && image[2 * width + 2] == white && image[6 * width + 1] == white,
              "handakuten ring above native body");
        check(wrap("カカ。カ", text_width("カ。")) == Lines{"カ", "カ。", "カ"}, "Japanese full stop stays on its line");
        check(wrap("カカッカ", text_width("カッ")) == Lines{"カ", "カッ", "カ"}, "small kana stays on its line");
        check(wrap("カカーカ", text_width("カー")) == Lines{"カ", "カー", "カ"}, "prolongation mark stays on its line");
        check(wrap("カ「カ", text_width("カ「")) == Lines{"カ", "「カ"}, "opening bracket moves to the next line");
        check(wrap("カHP128カ", text_width("HP128")) == Lines{"カ", "HP128", "カ"}, "Latin token stays intact");
        check(wrap("カ12,345カ", text_width("12,345")) == Lines{"カ", "12,345", "カ"}, "formatted number stays intact");
        check(wrap("カ　カ\n\nカ", text_width("カ")) == Lines{"カ", "カ", "", "カ"}, "ideographic space and hard breaks");
        check(wrap("カ\u3099カ", 1) == Lines{"カ\u3099", "カ"}, "narrow boxes still split between clusters");
        {
            const ScopedJapaneseFont nested(nullptr);
            check(!has_glyph(U'カ'), "nested ordinary font scope");
        }
        check(has_glyph(U'カ'), "nested font scope restores Japanese");
    }
    check(!has_glyph(U'ガ'), "Japanese font never leaks out of its scope");
    rom[0x43f5e] = 0;
    try {
        const JapaneseFont invalid(rom);
        check(false, "decoder accepted an incomplete plane");
    } catch (const std::invalid_argument&) {}
}

void test_helpers() {
    using G=PlayLanguage;
    for (unsigned id = 1; id <= 18; ++id)
        for (auto scene : {SpellScene::field, SpellScene::battle})
            for (auto language : {G::english, G::portuguese, G::french, G::spanish, G::catalan, G::german}) {
                auto help = spell_help(id, language, scene);
                check(!help.empty() && text_width(help) <= 232, "spell helper must fit one line");
            }
    for (unsigned id = 1; id <= 0x40; ++id)
        for (auto language : {G::english, G::portuguese, G::french, G::spanish, G::catalan, G::german}) {
            auto help = item_help(id, language);
            check(!help.empty() && text_width(help) <= 232, "item helper must fit one line");
        }
    check(spell_help(0, G::english).empty() && item_help(0xff, G::english).empty(), "unknown entries");
    check(spell_help(0x11, G::english, SpellScene::field) !=
          spell_help(0x11, G::english, SpellScene::battle), "context-sensitive spell");
    check(item_help(0x24, G::english).find("10 HP") != std::string_view::npos, "small food effect");
    check(spell_help(2, G::portuguese).find("80 PF") != std::string_view::npos, "large heal effect");
    check(spell_help(2, G::german).find("80 LP") != std::string_view::npos && item_help(0x28, G::spanish)==spell_help(9, G::spanish),
          "helps follow the in-play language");
}
}
int main() {
    try {
        test_glyphs();
        test_new_glyphs();
        test_new_glyph_layout();
        test_layout();
        test_japanese();
        test_helpers();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
