// SPDX-License-Identifier: GPL-3.0-or-later
#include "rom/sha1.h"
#include <array>
#include <bit>
#include <cstring>
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define PSMODERN_SHA1_X86_RUNTIME 1
#endif

namespace psmodern {
namespace {
void sha1_blocks_scalar(std::array<std::uint32_t, 5>& h, const std::uint8_t* ptr, std::size_t blocks) {
    for (std::size_t blk = 0; blk < blocks; ++blk, ptr += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const auto p = 4 * i;
            w[i] = (std::uint32_t(ptr[p]) << 24) | (std::uint32_t(ptr[p+1]) << 16) |
                   (std::uint32_t(ptr[p+2]) << 8) | std::uint32_t(ptr[p+3]);
        }
        for (int i = 16; i < 80; ++i) w[i] = std::rotl(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
        auto [a, b, c, d, e] = h;
        for (int i = 0; i < 20; ++i) {
            const auto temp = std::rotl(a, 5) + ((b & c) | (~b & d)) + e + 0x5a827999u + w[i];
            e = d; d = c; c = std::rotl(b, 30); b = a; a = temp;
        }
        for (int i = 20; i < 40; ++i) {
            const auto temp = std::rotl(a, 5) + (b ^ c ^ d) + e + 0x6ed9eba1u + w[i];
            e = d; d = c; c = std::rotl(b, 30); b = a; a = temp;
        }
        for (int i = 40; i < 60; ++i) {
            const auto temp = std::rotl(a, 5) + ((b & c) | (b & d) | (c & d)) + e + 0x8f1bbcdcu + w[i];
            e = d; d = c; c = std::rotl(b, 30); b = a; a = temp;
        }
        for (int i = 60; i < 80; ++i) {
            const auto temp = std::rotl(a, 5) + (b ^ c ^ d) + e + 0xca62c1d6u + w[i];
            e = d; d = c; c = std::rotl(b, 30); b = a; a = temp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
}
#ifdef PSMODERN_SHA1_X86_RUNTIME
__attribute__((target("sha,sse4.1,ssse3")))
void sha1_blocks_shani(std::array<std::uint32_t, 5>& h, const std::uint8_t* ptr, std::size_t blocks) {
    const __m128i shuf_mask = _mm_set_epi64x(0x0001020304050607LL, 0x08090a0b0c0d0e0fLL);
    __m128i abcd = _mm_set_epi32(int(h[0]), int(h[1]), int(h[2]), int(h[3]));
    __m128i e0 = _mm_set_epi32(int(h[4]), 0, 0, 0);
    for (std::size_t blk = 0; blk < blocks; ++blk, ptr += 64) {
        const __m128i abcd_save = abcd;
        const __m128i e0_save = e0;
        __m128i msg0 = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr)), shuf_mask);
        e0 = _mm_add_epi32(e0, msg0);
        __m128i e1 = abcd;
        abcd = _mm_sha1rnds4_epu32(abcd, e0, 0);

        __m128i msg1 = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + 16)), shuf_mask);
        e1 = _mm_sha1nexte_epu32(e1, msg1);
        e0 = abcd;
        abcd = _mm_sha1rnds4_epu32(abcd, e1, 0);
        msg0 = _mm_sha1msg1_epu32(msg0, msg1);

        __m128i msg2 = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + 32)), shuf_mask);
        e0 = _mm_sha1nexte_epu32(e0, msg2);
        e1 = abcd;
        abcd = _mm_sha1rnds4_epu32(abcd, e0, 0);
        msg1 = _mm_sha1msg1_epu32(msg1, msg2);
        msg0 = _mm_xor_si128(msg0, msg2);

        __m128i msg3 = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + 48)), shuf_mask);
        e1 = _mm_sha1nexte_epu32(e1, msg3);
        e0 = abcd;
        msg0 = _mm_sha1msg2_epu32(msg0, msg3);
        abcd = _mm_sha1rnds4_epu32(abcd, e1, 0);
        msg2 = _mm_sha1msg1_epu32(msg2, msg3);
        msg1 = _mm_xor_si128(msg1, msg3);

#define PSMODERN_SHA1_STEP(M_CUR, M_NEXT, M_P1, M_P2, EA, EB, ROUND) \
        do { \
            EA = _mm_sha1nexte_epu32(EA, M_CUR); \
            EB = abcd; \
            M_NEXT = _mm_sha1msg2_epu32(M_NEXT, M_CUR); \
            abcd = _mm_sha1rnds4_epu32(abcd, EA, ROUND); \
            M_P1 = _mm_sha1msg1_epu32(M_P1, M_CUR); \
            M_P2 = _mm_xor_si128(M_P2, M_CUR); \
        } while (0)

        PSMODERN_SHA1_STEP(msg0, msg1, msg3, msg2, e0, e1, 0);
        PSMODERN_SHA1_STEP(msg1, msg2, msg0, msg3, e1, e0, 1);
        PSMODERN_SHA1_STEP(msg2, msg3, msg1, msg0, e0, e1, 1);
        PSMODERN_SHA1_STEP(msg3, msg0, msg2, msg1, e1, e0, 1);
        PSMODERN_SHA1_STEP(msg0, msg1, msg3, msg2, e0, e1, 1);
        PSMODERN_SHA1_STEP(msg1, msg2, msg0, msg3, e1, e0, 1);
        PSMODERN_SHA1_STEP(msg2, msg3, msg1, msg0, e0, e1, 2);
        PSMODERN_SHA1_STEP(msg3, msg0, msg2, msg1, e1, e0, 2);
        PSMODERN_SHA1_STEP(msg0, msg1, msg3, msg2, e0, e1, 2);
        PSMODERN_SHA1_STEP(msg1, msg2, msg0, msg3, e1, e0, 2);
        PSMODERN_SHA1_STEP(msg2, msg3, msg1, msg0, e0, e1, 2);
        PSMODERN_SHA1_STEP(msg3, msg0, msg2, msg1, e1, e0, 3);
        PSMODERN_SHA1_STEP(msg0, msg1, msg3, msg2, e0, e1, 3);
#undef PSMODERN_SHA1_STEP

        e1 = _mm_sha1nexte_epu32(e1, msg1);
        e0 = abcd;
        msg2 = _mm_sha1msg2_epu32(msg2, msg1);
        abcd = _mm_sha1rnds4_epu32(abcd, e1, 3);
        msg3 = _mm_xor_si128(msg3, msg1);

        e0 = _mm_sha1nexte_epu32(e0, msg2);
        e1 = abcd;
        msg3 = _mm_sha1msg2_epu32(msg3, msg2);
        abcd = _mm_sha1rnds4_epu32(abcd, e0, 3);

        e1 = _mm_sha1nexte_epu32(e1, msg3);
        e0 = abcd;
        abcd = _mm_sha1rnds4_epu32(abcd, e1, 3);

        e0 = _mm_sha1nexte_epu32(e0, e0_save);
        abcd = _mm_add_epi32(abcd, abcd_save);
    }
    alignas(16) std::uint32_t out_abcd[4], out_e[4];
    _mm_store_si128(reinterpret_cast<__m128i*>(out_abcd), abcd);
    _mm_store_si128(reinterpret_cast<__m128i*>(out_e), e0);
    h[0] = out_abcd[3]; h[1] = out_abcd[2]; h[2] = out_abcd[1]; h[3] = out_abcd[0]; h[4] = out_e[3];
}
using BlockFn = void (*)(std::array<std::uint32_t, 5>&, const std::uint8_t*, std::size_t);
BlockFn select_sha1_blocks() {
    __builtin_cpu_init();
    if (__builtin_cpu_supports("sha") && __builtin_cpu_supports("sse4.1") && __builtin_cpu_supports("ssse3"))
        return &sha1_blocks_shani;
    return &sha1_blocks_scalar;
}
#endif
}
std::string sha1(std::span<const std::uint8_t> bytes) {
    std::array<std::uint32_t, 5> h{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
#ifdef PSMODERN_SHA1_X86_RUNTIME
    static const BlockFn process_blocks = select_sha1_blocks();
#else
    constexpr auto process_blocks = &sha1_blocks_scalar;
#endif
    const std::size_t full_blocks = bytes.size() / 64;
    const auto* ptr = bytes.data();
    if (full_blocks) process_blocks(h, ptr, full_blocks);
    std::uint8_t tail[128]{};
    const std::size_t rem = bytes.size() - full_blocks * 64;
    if (rem) std::memcpy(tail, ptr + full_blocks * 64, rem);
    tail[rem] = 0x80;
    const std::size_t tail_blocks = (rem + 9 <= 64) ? 1 : 2;
    const auto bits = static_cast<std::uint64_t>(bytes.size()) * 8;
    for (int i = 0; i < 8; ++i) tail[tail_blocks * 64 - 8 + i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    process_blocks(h, tail, tail_blocks);
    static constexpr char hex[] = "0123456789abcdef";
    std::string out(40, '0');
    for (int i = 0; i < 5; ++i) {
        const auto word = h[i];
        for (int j = 0; j < 8; ++j) out[i * 8 + j] = hex[(word >> (28 - 4 * j)) & 15];
    }
    return out;
}
}
