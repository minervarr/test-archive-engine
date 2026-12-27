// The intrinsic MD5 compress of src_ArchiveEngine (util/src/simd/md5_multi.inc, the very same source, with the macros of
// x86_avx2.cc and x86_avx512.cc), compiled here and exported, so the assembly compress can be timed core against core.
#include <immintrin.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "asm_md5.hh"

namespace {
namespace v8 {
#define ARC_TARGET __attribute__((target("avx2,bmi2")))
#define ARC_LANES 8
#define ARC_VEC __m256i
#define ARC_ADD(a, b) _mm256_add_epi32((a), (b))
#define ARC_SET1(k) _mm256_set1_epi32(static_cast<int>(k))
#define ARC_LOADV(p) _mm256_load_si256(reinterpret_cast<const __m256i*>(p))
#define ARC_STOREV(p, v) _mm256_store_si256(reinterpret_cast<__m256i*>(p), (v))
#define ARC_ROL(x, s) _mm256_or_si256(_mm256_slli_epi32((x), (s)), _mm256_srli_epi32((x), 32 - (s)))
#define ARC_F(b, c, d) _mm256_xor_si256((d), _mm256_and_si256((b), _mm256_xor_si256((c), (d))))
#define ARC_G(b, c, d) _mm256_xor_si256((c), _mm256_and_si256((d), _mm256_xor_si256((b), (c))))
#define ARC_H(b, c, d) _mm256_xor_si256(_mm256_xor_si256((b), (c)), (d))
#define ARC_I(b, c, d) _mm256_xor_si256((c), _mm256_or_si256((b), _mm256_xor_si256((d), _mm256_set1_epi32(-1))))
ARC_TARGET static void arc_md5_load_block(const std::uint8_t* const*, __m256i*) {} // unused here: only the compress is exported
#include "md5_multi.inc"
#undef ARC_TARGET
#undef ARC_LANES
#undef ARC_VEC
#undef ARC_ADD
#undef ARC_SET1
#undef ARC_LOADV
#undef ARC_STOREV
#undef ARC_ROL
#undef ARC_F
#undef ARC_G
#undef ARC_H
#undef ARC_I
} // namespace v8
namespace v16 {
#define ARC_TARGET __attribute__((target("avx2,bmi2,avx512f,avx512bw,avx512vl,avx512vbmi")))
#define ARC_LANES 16
#define ARC_VEC __m512i
#define ARC_ADD(a, b) _mm512_add_epi32((a), (b))
#define ARC_SET1(k) _mm512_set1_epi32(static_cast<int>(k))
#define ARC_LOADV(p) _mm512_load_si512(p)
#define ARC_STOREV(p, v) _mm512_store_si512(p, (v))
#define ARC_ROL(x, s) _mm512_rol_epi32((x), (s))
#define ARC_F(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0xCA)
#define ARC_G(b, c, d) _mm512_ternarylogic_epi32((d), (b), (c), 0xCA)
#define ARC_H(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0x96)
#define ARC_I(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0x39)
ARC_TARGET static void arc_md5_load_block(const std::uint8_t* const*, __m512i*) {}
#include "md5_multi.inc"
#undef ARC_TARGET
#undef ARC_LANES
#undef ARC_VEC
} // namespace v16
} // namespace

__attribute__((target("avx2,bmi2"))) void intr_md5_compress8(std::uint32_t (*S)[8], const void* M) {
    v8::arc_md5_compress(S, static_cast<const __m256i*>(M));
}
__attribute__((target("avx2,bmi2,avx512f,avx512bw,avx512vl,avx512vbmi"))) void intr_md5_compress16(std::uint32_t (*S)[16], const void* M) {
    v16::arc_md5_compress(S, static_cast<const __m512i*>(M));
}
