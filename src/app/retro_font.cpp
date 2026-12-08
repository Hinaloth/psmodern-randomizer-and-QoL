// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/retro_font.h"

#include <algorithm>
#include <array>
#include <bit>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace psmodern::app::retro {
namespace {
struct Glyph {
    char32_t character;
    int width;
    std::array<std::uint8_t, glyph_height> rows;
};
constexpr Glyph glyphs[] = {
#include "retro_glyphs.inc"
};
constexpr unsigned ascii_count = 95;
static_assert(std::is_sorted(std::begin(glyphs), std::end(glyphs),
    [](const Glyph& a, const Glyph& b) { return a.character < b.character; }));

thread_local const JapaneseFont* japanese_font = nullptr;
constexpr std::u32string_view native_kana =
    U"アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲンッャュョ";
constexpr std::u32string_view opening_kanji = U"年春星居住区";
constexpr std::u32string_view voiced_kana = U"ウカキクケコサシスセソタチツテトハヒフヘホワヲ";
constexpr std::u32string_view half_voiced_kana = U"ハヒフヘホ";
static_assert(native_kana.size() == 0xfc - 0xcb + 1);

bool has_code(std::u32string_view set, char32_t code) { return set.find(code) != std::u32string_view::npos; }

char32_t compose_kana(char32_t base, char32_t mark) {
    if (mark == U'\u309a' && has_code(half_voiced_kana, base)) return base + 2;
    if (mark != U'\u3099' || !has_code(voiced_kana, base)) return 0;
    switch (base) {
    case U'ウ': return U'ヴ';
    case U'ワ': return U'ヷ';
    case U'ヲ': return U'ヺ';
    default: return base + 1;
    }
}

using Tile = std::array<std::uint8_t, 8>;

// JP:00:04B3 loads four separate packet streams, one per bitplane. The
// background in these font tiles is palette index 1 and the ink is index 2.
template<std::size_t TileCount>
std::array<Tile, TileCount> decode_font_tiles(std::span<const std::uint8_t> packed) {
    std::array<std::array<std::uint8_t, TileCount * 8>, 4> planes{};
    std::size_t source = 0;
    for (auto& plane : planes) {
        std::size_t row = 0;
        while (source < packed.size() && packed[source] != 0) {
            const auto tag = packed[source++];
            const bool literal = tag & 0x80;
            const unsigned count = (tag & 0x7f) ? tag & 0x7f : 256;
            const unsigned input_size = literal ? count : 1;
            if (input_size > packed.size() - source || count > plane.size() - row)
                throw std::invalid_argument("Invalid Japanese font packet.");
            if (literal) std::copy_n(packed.begin() + source, count, plane.begin() + row);
            else std::fill_n(plane.begin() + row, count, packed[source]);
            source += input_size;
            row += count;
        }
        if (source == packed.size() || row != plane.size())
            throw std::invalid_argument("Incomplete Japanese font plane.");
        ++source;
    }
    std::array<Tile, TileCount> tiles{};
    for (std::size_t row = 0; row < TileCount * 8; ++row) {
        const auto ink = planes[1][row] & ~(planes[0][row] | planes[2][row] | planes[3][row]);
        // Cartridge rows start at the most significant bit; text() uses bit zero at the left.
        for (int col = 0; col < 8; ++col)
            if (ink & (0x80 >> col)) tiles[row / 8][row % 8] |= 1u << col;
    }
    return tiles;
}

JapaneseFont::Bitmap fit_tile(const Tile& tile) {
    unsigned used = 0;
    for (auto row : tile) used |= row;
    if (!used) return {7, {}};
    const int left = std::countr_zero(used);
    JapaneseFont::Bitmap bitmap{static_cast<int>(std::bit_width(used)) - left, {}};
    for (std::size_t row = 0; row < tile.size(); ++row) bitmap.rows[row + 2] = tile[row] >> left;
    return bitmap;
}

void add_mark(JapaneseFont::Bitmap& base, const JapaneseFont::Bitmap& mark) {
    const auto top = std::find_if(mark.rows.begin(), mark.rows.end(), [](auto row) { return row != 0; });
    const auto after = std::find_if(mark.rows.rbegin(), mark.rows.rend(), [](auto row) { return row != 0; }).base();
    if (top >= after) return;
    const int shift = std::max(0, base.width - mark.width);
    base.width = std::max(base.width, mark.width);
    // The ring is three rows high. Its third row fits beside the original
    // first row of the body on all five kana that take handakuten.
    for (auto row = top; row != after; ++row) base.rows[row - top] |= *row << shift;
}

char32_t japanese_as_ascii(char32_t code) {
    if (code >= U'\uff01' && code <= U'\uff5e') return code - 0xfee0;
    switch (code) {
    case U'、': return U',';
    case U'「': case U'『': case U'【': return U'[';
    case U'」': case U'』': case U'】': return U']';
    case U'・': return U'·';
    default: return code;
    }
}

const Glyph* find_glyph(char32_t code) {
    if (code >= U' ' && code <= U'~') return &glyphs[code - U' '];
    auto it = std::lower_bound(std::begin(glyphs) + ascii_count, std::end(glyphs), code,
        [](const Glyph& glyph, char32_t c) { return glyph.character < c; });
    return it != std::end(glyphs) && it->character == code ? it : nullptr;
}
struct Scalar { char32_t code; unsigned bytes; };
Scalar next_scalar(std::string_view input) {
    const auto lead = static_cast<unsigned char>(input.front());
    if (lead < 0x80) return {lead, 1};
    // A bad sequence consumes one byte. A valid but unsupported code point
    // occupies one fallback glyph, including a four-byte scalar.
    constexpr Scalar invalid{U'\ufffd', 1};
    if (lead < 0xc2 || lead > 0xf4) return invalid;
    const unsigned size = lead < 0xe0 ? 2 : (lead < 0xf0 ? 3 : 4);
    if (size > input.size()) return invalid;
    char32_t code = lead & (0x7f >> size);
    for (unsigned i = 1; i < size; ++i) {
        const auto part = static_cast<unsigned char>(input[i]);
        if ((part & 0xc0) != 0x80) return invalid;
        code = (code << 6) | (part & 0x3f);
    }
    if ((size == 3 && code < 0x800) || (size == 4 && code < 0x10000) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return invalid;
    return {code, size};
}

struct Letter {
    char32_t code;
    unsigned bytes;
    int width;
    const std::array<std::uint8_t, glyph_height>& rows;
};

Letter next_letter(std::string_view input) {
    auto [code, bytes] = next_scalar(input);
    if (japanese_font && code >= U'\u3000') {
        if (code >= U'ァ' && code <= U'ヺ' && bytes < input.size()) {
            const auto mark = next_scalar(input.substr(bytes));
            if (const auto composed = compose_kana(code, mark.code)) {
                code = composed;
                bytes += mark.bytes;
            }
        }
        if (const auto* glyph = japanese_font->glyph(code)) return {code, bytes, glyph->width, glyph->rows};
        code = japanese_as_ascii(code);
    }
    // A no-break space (SMS Power! scripts' `_`) is drawn as a space; wrapping
    // splits only at ASCII blanks, so it never ends a line.
    const auto* glyph = code == 0xa0 ? &glyphs[0] : find_glyph(code);
    if (!glyph) glyph = &glyphs['?' - ' '];
    return {code, bytes, glyph->width, glyph->rows};
}

void fill(std::span<std::uint32_t> pixels, int x, int y, int w, int h, std::uint32_t color) {
    const int left = std::max(x, 0), right = std::min(x + w, width);
    const int bottom = std::min(y + h, height);
    if (left >= right) return;
    for (int row = std::max(y, 0); row < bottom; ++row) {
        auto offset = row * width + left;
        std::fill_n(pixels.begin() + offset, right - left, color);
    }
}

// Move one word to a short last line when both resulting lines still have
// two words or more. Paragraphs and explicit hard breaks remain independent.
void balance_last_line(Lines& lines, std::size_t start, int budget) {
    if (lines.size() - start < 2 || lines.back().find(' ') != std::string::npos) return;
    auto& previous = lines[lines.size() - 2];
    const auto cut = previous.rfind(' ');
    if (cut == previous.find(' ')) return;
    std::string candidate = previous.substr(cut + 1) + " " + lines.back();
    if (text_width(candidate) <= budget) {
        lines.back() = std::move(candidate);
        previous.resize(cut);
    }
}

void wrap_paragraph(std::string_view paragraph, int budget, Lines& output) {
    const auto start = output.size();
    std::string line;
    int used = 0;
    while (!paragraph.empty()) {
        const auto begin = paragraph.find_first_not_of(" \t\r");
        if (begin == std::string_view::npos) break;
        paragraph.remove_prefix(begin);
        const auto word = paragraph.substr(0, paragraph.find_first_of(" \t\r"));
        paragraph.remove_prefix(word.size());
        const int word_width = text_width(word);
        // One inter-letter gap on each side of the space glyph.
        constexpr int separator = 2 + glyphs[0].width;
        if (!line.empty() && used + separator + word_width <= budget) {
            line += ' ';
            line += word;
            used += separator + word_width;
            continue;
        }
        if (!line.empty()) {
            output.push_back(std::move(line));
            line.clear();
            used = 0;
        }
        if (word_width <= budget) {
            line.assign(word);
            used = word_width;
            continue;
        }
        // Preserve a full name or unbroken token even in a very narrow box.
        // A cut never leaves a non-breaking blank at either side of a break
        // when moving the cut back lets the blank and its neighbours fit.
        std::vector<std::string_view> letters;
        for (auto rest = word; !rest.empty();) {
            const auto bytes = next_letter(rest).bytes;
            letters.push_back(rest.substr(0, bytes));
            rest.remove_prefix(bytes);
        }
        const auto blank = [&](std::size_t i) { return letters[i] == "\xc2\xa0"; };
        const auto span_width = [&](std::size_t from, std::size_t to) {
            int total = 0;
            for (auto i = from; i < to; ++i) total += (total ? 1 : 0) + next_letter(letters[i]).width;
            return total;
        };
        std::size_t first = 0;
        for (std::size_t i = 0; i < letters.size(); ++i) {
            if (i > first && span_width(first, i + 1) > budget) {
                auto cut = i;
                while (cut > first + 1 && (blank(cut - 1) || blank(cut))) --cut;
                if (blank(cut - 1) || blank(cut) || span_width(cut, i + 1) > budget) cut = i;
                std::string piece;
                for (auto k = first; k < cut; ++k) piece += letters[k];
                output.push_back(std::move(piece));
                first = cut;
            }
        }
        for (auto k = first; k < letters.size(); ++k) line += letters[k];
        used = span_width(first, letters.size());
    }
    output.push_back(std::move(line));
    balance_last_line(output, start, budget);
}

bool has_japanese(std::string_view line) {
    for (; !line.empty();) {
        const auto [code, bytes] = next_scalar(line);
        if ((code >= U'\u3000' && code <= U'\u9fff') || (code >= U'\uff01' && code <= U'\uff5e')) return true;
        line.remove_prefix(bytes);
    }
    return false;
}

bool starts_line(char32_t code) {
    return !has_code(U"。)]}〉》〕!?.,:;%ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶー\u3099\u309a゛゜·…", code);
}

bool ends_line(char32_t code) {
    return !has_code(U"([{〈《〔", code);
}

bool latin_token(char32_t code) {
    return (code >= U'A' && code <= U'Z') || (code >= U'a' && code <= U'z') ||
           (code >= U'0' && code <= U'9') || has_code(U"'-,./_:", code);
}

void wrap_japanese(std::string_view paragraph, int budget, Lines& output) {
    struct Unit { std::string_view bytes; char32_t code; int width; bool space; };
    std::vector<Unit> units;
    for (; !paragraph.empty();) {
        const auto letter = next_letter(paragraph);
        const auto bytes = paragraph.substr(0, letter.bytes);
        paragraph.remove_prefix(letter.bytes);
        const bool ascii_blank = letter.code == U' ' || letter.code == U'\t' || letter.code == U'\r';
        if (ascii_blank || letter.code == U'\u3000') {
            if (units.empty() || units.back().space) continue;
            units.push_back(ascii_blank ? Unit{" ", U' ', glyphs[0].width, true}
                                        : Unit{bytes, letter.code, letter.width, true});
        } else units.push_back({bytes, letter.code, letter.width, false});
    }
    if (!units.empty() && units.back().space) units.pop_back();
    if (units.empty()) output.emplace_back();
    for (std::size_t first = 0; first < units.size();) {
        std::size_t end = first, cut = first, next = first;
        int used = 0;
        for (; end < units.size(); ++end) {
            if (end > first && !units[end - 1].space) {
                const bool spaced = units[end].space;
                const auto left = units[end - 1].code, right = units[end + spaced].code;
                if (left != U'\u00a0' && right != U'\u00a0' && ends_line(left) && starts_line(right) &&
                    (spaced || !latin_token(left) || !latin_token(right))) {
                    cut = end;
                    next = end + spaced;
                }
            }
            used += units[end].width + (end != first);
            if (used > budget && end > first) break;
        }
        if (end == units.size() || cut == first) {
            // An indivisible sequence may exceed the whole line budget.
            // Split it between clusters, trimming a separator at the cut.
            cut = end;
            next = end;
            if (units[cut - 1].space) --cut;
            if (next < units.size() && units[next].space) ++next;
        }
        auto& line = output.emplace_back();
        for (auto i = first; i < cut; ++i) line += units[i].bytes;
        first = next;
    }
}

thread_local DrawObserver* observer = nullptr;
void report(DrawKind kind, int x, int y, int w, int h, std::uint32_t color,
            std::string_view line = {}, int anchor = 0, Align align = Align::left) {
    if (observer) observer->drawn({kind, x, y, w, h, line, color, anchor, align});
}
} // namespace

JapaneseFont::JapaneseFont(std::span<const std::uint8_t> verified_rom) {
    constexpr std::size_t main_begin = 0x43ad8, main_end = 0x43ebe;
    constexpr std::size_t intro_begin = 0x43f5e, intro_end = 0x43fe4;
    constexpr std::size_t boss_begin = 0x4c010, boss_end = 0x4cdbe;
    if (verified_rom.size() < boss_end) throw std::invalid_argument("Incomplete Japanese font ROM.");
    // The font loads at JP:00:10E3 and JP:01:45A4 select ROM bank 10 and
    // copy these streams to tiles C0–FF and B8–BF respectively.
    const auto main = decode_font_tiles<64>(verified_rom.subspan(main_begin, main_end - main_begin));
    const auto intro = decode_font_tiles<8>(verified_rom.subspan(intro_begin, intro_end - intro_begin));
    // The small ォ used by the last boss is tile A4 in its background graphics at JP:13:8010.
    const auto boss = decode_font_tiles<0xa5>(verified_rom.subspan(boss_begin, boss_end - boss_begin));
    const auto set = [&](char32_t code, Bitmap bitmap) { glyphs_[code - U'\u3000'] = bitmap; };
    for (std::size_t i = 0; i < native_kana.size(); ++i) set(native_kana[i], fit_tile(main[0xcb - 0xc0 + i]));
    for (std::size_t i = 0; i < opening_kanji.size(); ++i) opening_[i] = fit_tile(intro[2 + i]);
    const auto dakuten = fit_tile(main[0xfd - 0xc0]);
    const auto handakuten = fit_tile(main[0xfe - 0xc0]);
    set(U'\u3000', {7, {}});
    set(U'。', handakuten);
    set(U'ー', fit_tile(main[0xff - 0xc0]));
    set(U'ォ', fit_tile(boss.back()));
    set(U'゛', dakuten);
    set(U'゜', handakuten);
    set(U'\u3099', dakuten);
    set(U'\u309a', handakuten);
    for (auto code : voiced_kana) {
        auto glyph = glyphs_[code - U'\u3000'];
        add_mark(glyph, dakuten);
        set(compose_kana(code, U'\u3099'), glyph);
    }
    for (auto code : half_voiced_kana) {
        auto glyph = glyphs_[code - U'\u3000'];
        add_mark(glyph, handakuten);
        set(compose_kana(code, U'\u309a'), glyph);
    }
}

const JapaneseFont::Bitmap* JapaneseFont::glyph(char32_t character) const {
    if (character >= U'\u3000' && character <= U'\u30fc') {
        const auto& glyph = glyphs_[character - U'\u3000'];
        return glyph.width ? &glyph : nullptr;
    }
    const auto index = opening_kanji.find(character);
    return index != std::u32string_view::npos ? &opening_[index] : nullptr;
}

ScopedJapaneseFont::ScopedJapaneseFont(const JapaneseFont* font) : previous_(japanese_font) {
    japanese_font = font;
}

ScopedJapaneseFont::~ScopedJapaneseFont() { japanese_font = previous_; }

DrawObserver* set_draw_observer(DrawObserver* next) {
    auto* previous = observer;
    observer = next;
    return previous;
}

unsigned glyph_bytes(std::string_view input) { return next_letter(input).bytes; }
bool has_glyph(char32_t character) {
    if (japanese_font && japanese_font->glyph(character)) return true;
    return find_glyph(japanese_font ? japanese_as_ascii(character) : character) != nullptr;
}

int text_width(std::string_view line) {
    int total = 0;
    while (!line.empty()) {
        const auto letter = next_letter(line);
        total += (total ? 1 : 0) + letter.width;
        line.remove_prefix(letter.bytes);
    }
    return total;
}

void text(std::span<std::uint32_t> pixels, int x, int y, std::string_view line,
          std::uint32_t color, Align align) {
    if (pixels.size() < width * height) return;
    const int anchor = x;
    if (align == Align::right) x -= text_width(line);
    if (align == Align::center) x -= text_width(line) / 2;
    if (observer) report(DrawKind::text, x, y, text_width(line), glyph_height, color, line, anchor, align);
    while (!line.empty() && x < width) {
        const auto letter = next_letter(line);
        for (int row = 0; row < glyph_height; ++row) {
            const int yy = y - 2 + row;
            if (yy < 0 || yy >= height) continue;
            for (int col = 0; col < letter.width; ++col) {
                const int xx = x + col;
                if (xx >= 0 && xx < width && (letter.rows[row] & (1u << col)))
                    pixels[yy * width + xx] = color;
            }
        }
        x += letter.width + 1;
        line.remove_prefix(letter.bytes);
    }
}

void box(std::span<std::uint32_t> pixels, int x, int y, int w, int h, std::uint32_t color) {
    if (pixels.size() < width * height || w < 4 || h < 4) return;
    report(DrawKind::box, x, y, w, h, color);
    fill(pixels, x + 1, y, w - 2, h, black);
    fill(pixels, x, y + 1, w, h - 2, black);
    fill(pixels, x + 2, y, w - 4, 2, color);
    fill(pixels, x + 2, y + h - 2, w - 4, 2, color);
    fill(pixels, x, y + 2, 2, h - 4, color);
    fill(pixels, x + w - 2, y + 2, 2, h - 4, color);
    for (int corner_y : {y + 1, y + h - 3})
        for (int corner_x : {x + 1, x + w - 3})
            fill(pixels, corner_x, corner_y, 2, 2, color);
}

void divider(std::span<std::uint32_t> pixels, int x, int y, int w, std::uint32_t color) {
    if (pixels.size() < width * height) return;
    report(DrawKind::divider, x, y, w, 1, color);
    fill(pixels, x, y, w, 1, color);
}

Lines wrap(std::string_view message, int max_width) {
    if (max_width <= 0) throw std::invalid_argument("retro text width must be positive");
    Lines result;
    for (;;) {
        const auto end = message.find('\n');
        const auto paragraph = message.substr(0, end);
        if (japanese_font && has_japanese(paragraph)) wrap_japanese(paragraph, max_width, result);
        else wrap_paragraph(paragraph, max_width, result);
        if (end == std::string_view::npos) break;
        message.remove_prefix(end + 1);
    }
    return result;
}

std::vector<Lines> paginate(std::string_view message, int max_width, unsigned lines_per_page) {
    if (!lines_per_page) throw std::invalid_argument("retro page must have at least one line");
    auto lines = wrap(message, max_width);
    std::vector<Lines> pages;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i % lines_per_page == 0) pages.emplace_back();
        pages.back().push_back(std::move(lines[i]));
    }
    return pages;
}
}
