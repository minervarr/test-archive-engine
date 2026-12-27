// Test-side MD5 many-lane driver (lane scheduler and 32-bit transposes), parameterised by the compress function so the
// assembly compress can be run inside exactly the same scheduler as the intrinsic one. Copy of the scheduler of
// src_ArchiveEngine/util/src/simd/md5_multi.inc and of the transposes of x86_avx2.cc / x86_avx512.cc.
#pragma once
#include <immintrin.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace asmtest {

__attribute__((target("avx2"))) inline void load8(const std::uint8_t* const* p, std::uint32_t* Mw) {
    __m256i* M = reinterpret_cast<__m256i*>(Mw);
    for (int half = 0; half < 2; ++half) {
        __m256i r[8];
        for (int l = 0; l < 8; ++l) r[l] = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p[l] + 32 * half));
        const __m256i t0 = _mm256_unpacklo_epi32(r[0], r[1]), t1 = _mm256_unpackhi_epi32(r[0], r[1]);
        const __m256i t2 = _mm256_unpacklo_epi32(r[2], r[3]), t3 = _mm256_unpackhi_epi32(r[2], r[3]);
        const __m256i t4 = _mm256_unpacklo_epi32(r[4], r[5]), t5 = _mm256_unpackhi_epi32(r[4], r[5]);
        const __m256i t6 = _mm256_unpacklo_epi32(r[6], r[7]), t7 = _mm256_unpackhi_epi32(r[6], r[7]);
        const __m256i u0 = _mm256_unpacklo_epi64(t0, t2), u1 = _mm256_unpackhi_epi64(t0, t2);
        const __m256i u2 = _mm256_unpacklo_epi64(t1, t3), u3 = _mm256_unpackhi_epi64(t1, t3);
        const __m256i u4 = _mm256_unpacklo_epi64(t4, t6), u5 = _mm256_unpackhi_epi64(t4, t6);
        const __m256i u6 = _mm256_unpacklo_epi64(t5, t7), u7 = _mm256_unpackhi_epi64(t5, t7);
        __m256i* o = M + 8 * half;
        _mm256_storeu_si256(o + 0, _mm256_permute2x128_si256(u0, u4, 0x20));
        _mm256_storeu_si256(o + 4, _mm256_permute2x128_si256(u0, u4, 0x31));
        _mm256_storeu_si256(o + 1, _mm256_permute2x128_si256(u1, u5, 0x20));
        _mm256_storeu_si256(o + 5, _mm256_permute2x128_si256(u1, u5, 0x31));
        _mm256_storeu_si256(o + 2, _mm256_permute2x128_si256(u2, u6, 0x20));
        _mm256_storeu_si256(o + 6, _mm256_permute2x128_si256(u2, u6, 0x31));
        _mm256_storeu_si256(o + 3, _mm256_permute2x128_si256(u3, u7, 0x20));
        _mm256_storeu_si256(o + 7, _mm256_permute2x128_si256(u3, u7, 0x31));
    }
}

__attribute__((target("avx2,bmi2,avx512f,avx512bw,avx512vl"))) inline void load16(const std::uint8_t* const* p, std::uint32_t* Mw) {
    __m512i* M = reinterpret_cast<__m512i*>(Mw);
    __m512i r[16], t[16], u[16];
    for (int l = 0; l < 16; ++l) r[l] = _mm512_loadu_si512(p[l]);
    for (int k = 0; k < 8; ++k) {
        t[2 * k] = _mm512_unpacklo_epi32(r[2 * k], r[2 * k + 1]);
        t[2 * k + 1] = _mm512_unpackhi_epi32(r[2 * k], r[2 * k + 1]);
    }
    for (int j = 0; j < 4; ++j) {
        u[4 * j + 0] = _mm512_unpacklo_epi64(t[4 * j + 0], t[4 * j + 2]);
        u[4 * j + 1] = _mm512_unpackhi_epi64(t[4 * j + 0], t[4 * j + 2]);
        u[4 * j + 2] = _mm512_unpacklo_epi64(t[4 * j + 1], t[4 * j + 3]);
        u[4 * j + 3] = _mm512_unpackhi_epi64(t[4 * j + 1], t[4 * j + 3]);
    }
#define ASM_GATHER(L)                                                                                   \
    for (int q = 0; q < 4; ++q) {                                                                       \
        const __m512i p01 = _mm512_shuffle_i32x4(u[q], u[4 + q], _MM_SHUFFLE(L, L, L, L));              \
        const __m512i p23 = _mm512_shuffle_i32x4(u[8 + q], u[12 + q], _MM_SHUFFLE(L, L, L, L));         \
        _mm512_storeu_si512(M + 4 * (L) + q, _mm512_shuffle_i32x4(p01, p23, _MM_SHUFFLE(2, 0, 2, 0)));  \
    }
    ASM_GATHER(0)
    ASM_GATHER(1)
    ASM_GATHER(2)
    ASM_GATHER(3)
#undef ASM_GATHER
}

struct Md5Lane {
    const std::uint8_t* cur = nullptr;
    const std::uint8_t* tp = nullptr;
    std::size_t full = 0;
    int tail_left = 0;
    std::size_t job = 0;
    bool active = false;
    alignas(16) std::uint8_t tail[128];
};

// Same scheduler as arc_md5_many_impl; Comp(S, M) is the compress function under test.
template <int LANES, void (*Load)(const std::uint8_t* const*, std::uint32_t*), void (*Comp)(std::uint32_t (*)[LANES], const void*)>
void md5_many(const std::string_view* in, std::array<std::uint8_t, 16>* out, std::size_t count) {
    alignas(64) static const std::uint8_t kZero[64] = {0};
    Md5Lane lanes[LANES];
    alignas(64) std::uint32_t S[4][LANES];
    alignas(64) std::uint32_t M[16 * LANES];
    std::size_t next = 0;
    int nactive = 0;
    auto start = [&](int l) {
        if (next >= count) return;
        Md5Lane& L = lanes[l];
        const std::string_view s = in[next];
        L.job = next++;
        const auto* data = reinterpret_cast<const std::uint8_t*>(s.data());
        L.full = s.size() / 64;
        L.cur = data;
        const std::size_t rem = s.size() - L.full * 64;
        std::memset(L.tail, 0, sizeof L.tail);
        if (rem) std::memcpy(L.tail, data + L.full * 64, rem);
        L.tail[rem] = 0x80;
        const std::size_t tail_len = (rem < 56) ? 64 : 128;
        const std::uint64_t bits = static_cast<std::uint64_t>(s.size()) * 8;
        std::memcpy(L.tail + tail_len - 8, &bits, 8);
        L.tp = L.tail;
        L.tail_left = static_cast<int>(tail_len / 64);
        L.active = true;
        ++nactive;
        S[0][l] = 0x67452301u; S[1][l] = 0xefcdab89u; S[2][l] = 0x98badcfeu; S[3][l] = 0x10325476u;
    };
    for (int l = 0; l < LANES; ++l) start(l);
    while (nactive > 0) {
        const std::uint8_t* ptr[LANES];
        for (int l = 0; l < LANES; ++l) ptr[l] = !lanes[l].active ? kZero : (lanes[l].full ? lanes[l].cur : lanes[l].tp);
        Load(ptr, M);
        Comp(S, M);
        for (int l = 0; l < LANES; ++l) {
            Md5Lane& L = lanes[l];
            if (!L.active) continue;
            if (L.full) { L.cur += 64; --L.full; } else { L.tp += 64; --L.tail_left; }
            if (L.full == 0 && L.tail_left == 0) {
                const std::uint32_t d[4] = {S[0][l], S[1][l], S[2][l], S[3][l]};
                std::memcpy(out[L.job].data(), d, 16);
                L.active = false;
                --nactive;
                start(l);
            }
        }
    }
}

} // namespace asmtest

// the intrinsic compress of src_ArchiveEngine (same source, md5_multi.inc), exported for a core-to-core comparison
void intr_md5_compress8(std::uint32_t (*S)[8], const void* M);
void intr_md5_compress16(std::uint32_t (*S)[16], const void* M);
