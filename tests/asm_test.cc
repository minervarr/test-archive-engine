// asm_test: every hand-written assembly kernel of asm/ gives, byte for byte, what the intrinsic kernel of
// src_ArchiveEngine gives (same bytes, same returned count, nothing written outside the exact output), and, through the
// public scalar path, what the scalar code gives. Known-answer vectors for SHA-1/SHA-256 (FIPS 180-4).
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "arc/cpu.hh"
#include "arc/hash.hh"
#include "arc/sha1.hh"
#include "arc/sha256.hh"
#include "arc_asm.h"
#include "kernels.hh"
#include "asm_md5.hh"
#include "base64_reference.hh"

namespace arc_ref { std::array<std::uint8_t, 16> md5(std::string_view); }

static long g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; if (g_fail < 25) { std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

static std::mt19937_64 rng(2026);
static std::string rbytes(std::size_t n) { std::string s(n, 0); for (auto& c : s) c = (char)rng(); return s; }

// ---- scalar references built on the public API -----------------------------------------------------------------------
static std::string scalar_hex(const std::uint8_t* p, std::size_t n) {
    arc::isa_force(arc::Isa::Scalar);
    const std::string r = arc::to_hex(p, n);
    arc::isa_reset();
    return r;
}

// SHA with an arbitrary block function (padding, big-endian length), digest as raw bytes.
template <class State, int Words, class Fn>
static std::string sha_with(Fn blocks, const std::uint32_t (&iv)[Words], std::string_view msg) {
    std::uint32_t st[Words];
    std::memcpy(st, iv, sizeof st);
    const std::size_t full = msg.size() / 64;
    if (full) blocks(st, reinterpret_cast<const std::uint8_t*>(msg.data()), full);
    std::string tail(msg.substr(full * 64));
    tail.push_back((char)0x80);
    while (tail.size() % 64 != 56) tail.push_back(0);
    const std::uint64_t bits = (std::uint64_t)msg.size() * 8;
    for (int i = 7; i >= 0; --i) tail.push_back((char)(bits >> (8 * i)));
    blocks(st, reinterpret_cast<const std::uint8_t*>(tail.data()), tail.size() / 64);
    std::string out;
    for (int i = 0; i < Words; ++i) for (int b = 3; b >= 0; --b) out.push_back((char)(st[i] >> (8 * b)));
    return out;
}
static const std::uint32_t kIv256[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
static const std::uint32_t kIv1[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
static std::string hexs(const std::string& raw) { return scalar_hex(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size()); }

int main() {
    const auto& avx2 = arc::detail::kKernelsAvx2;
    const auto& avx512 = arc::detail::kKernelsAvx512;
    const auto& sha = arc::detail::kKernelsX86Sha;
    const bool has_avx2 = arc::isa_available(arc::Isa::Avx2);
    const bool has_sha = arc::isa_has_sha(arc::Isa::Avx2);

    // ---- hex ----------------------------------------------------------------------------------------------------------
    if (has_avx2) {
        for (std::size_t n = 0; n <= 200; ++n) {
            const std::string in = rbytes(n);
            const auto* p = reinterpret_cast<const std::uint8_t*>(in.data());
            std::string a(2 * n + 64, '\xAB'), b(2 * n + 64, '\xAB');
            const std::size_t ua = arcasm_hex_avx2(p, n, a.data()), ub = avx2.hex_encode(p, n, b.data());
            CHECK(ua == ub && a == b, "hex n=%zu used asm=%zu intrinsics=%zu", n, ua, ub);
            // against the scalar code: kernel prefix + scalar completion
            std::string full = a.substr(0, 2 * ua);
            full += scalar_hex(p + ua, n - ua);
            CHECK(full == scalar_hex(p, n), "hex vs scalar n=%zu", n);
        }
    } else std::printf("no AVX2: hex skipped\n");

    // ---- SHA-256 / SHA-1 -----------------------------------------------------------------------------------------------
    if (has_sha) {
        auto asm256 = [](std::uint32_t* s, const std::uint8_t* d, std::size_t n) { arcasm_sha256_blocks_ni(s, d, n); };
        auto asm1 = [](std::uint32_t* s, const std::uint8_t* d, std::size_t n) { arcasm_sha1_blocks_ni(s, d, n); };
        // known answers
        CHECK(hexs(sha_with<int, 8>(asm256, kIv256, "abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
        CHECK(hexs(sha_with<int, 8>(asm256, kIv256, "")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
        CHECK(hexs(sha_with<int, 8>(asm256, kIv256, std::string(1000000, 'a'))) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 million a");
        CHECK(hexs(sha_with<int, 5>(asm1, kIv1, "abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1 abc");
        CHECK(hexs(sha_with<int, 5>(asm1, kIv1, "")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "sha1 empty");
        CHECK(hexs(sha_with<int, 5>(asm1, kIv1, std::string(1000000, 'a'))) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "sha1 million a");
        // every length 0..300 against the scalar implementation of the library
        for (std::size_t n = 0; n <= 300; ++n) {
            const std::string m = rbytes(n);
            arc::isa_force(arc::Isa::Scalar);
            const std::string w256 = arc::sha256_hex(m), w1 = arc::sha1_hex(m);
            arc::isa_reset();
            CHECK(hexs(sha_with<int, 8>(asm256, kIv256, m)) == w256, "sha256 n=%zu", n);
            CHECK(hexs(sha_with<int, 5>(asm1, kIv1, m)) == w1, "sha1 n=%zu", n);
        }
        // raw block functions: random state, 1..9 blocks, against the intrinsic kernel
        for (int t = 0; t < 400; ++t) {
            const std::size_t nb = 1 + rng() % 9;
            const std::string d = rbytes(nb * 64);
            std::uint32_t s1[8], s2[8], q1[5], q2[5];
            for (int i = 0; i < 8; ++i) s1[i] = s2[i] = (std::uint32_t)rng();
            for (int i = 0; i < 5; ++i) q1[i] = q2[i] = (std::uint32_t)rng();
            arcasm_sha256_blocks_ni(s1, reinterpret_cast<const std::uint8_t*>(d.data()), nb);
            sha.sha256_blocks(s2, reinterpret_cast<const std::uint8_t*>(d.data()), nb);
            CHECK(std::memcmp(s1, s2, sizeof s1) == 0, "sha256 raw state t=%d", t);
            arcasm_sha1_blocks_ni(q1, reinterpret_cast<const std::uint8_t*>(d.data()), nb);
            sha.sha1_blocks(q2, reinterpret_cast<const std::uint8_t*>(d.data()), nb);
            CHECK(std::memcmp(q1, q2, sizeof q1) == 0, "sha1 raw state t=%d", t);
        }
    } else std::printf("no SHA extensions: SHA skipped\n");


    // ---- base64 -----------------------------------------------------------------------------------------------------------
    auto b64_enc_check = [&](const char* name, auto asmfn, auto intrfn) {
        for (std::size_t n = 0; n <= 400; ++n) {
            const std::string in = rbytes(n);
            const auto* p = reinterpret_cast<const std::uint8_t*>(in.data());
            std::string a(n * 2 + 128, '\xAB'), b(n * 2 + 128, '\xAB');
            const std::size_t ua = asmfn(p, n, a.data()), ub = intrfn(p, n, b.data());
            CHECK(ua == ub && a == b, "%s encode n=%zu used asm=%zu intr=%zu", name, n, ua, ub);
            const std::size_t outn = ua / 3 * 4;
            std::string full = a.substr(0, outn) + base64_ref::ref_encode(std::string_view(in).substr(ua));
            CHECK(full == base64_ref::ref_encode(in), "%s encode vs scalar n=%zu", name, n);
        }
    };
    auto b64_dec_check = [&](const char* name, auto asmfn, auto intrfn) {
        for (std::size_t n = 0; n <= 600; n += (n < 140 ? 1 : 7)) {
            const std::string raw = rbytes(n);
            std::string txt = base64_ref::ref_encode(raw);
            for (int variant = 0; variant < 4; ++variant) {
                std::string t = txt;
                if (variant == 1 && t.size() > 10) t[t.size() / 2] = '\n';                  // whitespace inside
                if (variant == 2 && t.size() > 10) t[rng() % t.size()] = '!';               // invalid byte
                if (variant == 3 && t.size() > 70) t[67] = (char)0xC3;                      // byte >= 0x80
                const auto* p = reinterpret_cast<const std::uint8_t*>(t.data());
                std::string a(t.size() + 128, '\xAB'), b(t.size() + 128, '\xAB');
                const std::size_t ua = asmfn(p, t.size(), reinterpret_cast<std::uint8_t*>(a.data()));
                const std::size_t ub = intrfn(p, t.size(), reinterpret_cast<std::uint8_t*>(b.data()));
                CHECK(ua == ub && a == b, "%s decode n=%zu variant=%d used asm=%zu intr=%zu", name, n, variant, ua, ub);
                if (variant == 0) {
                    std::string full = a.substr(0, ua / 4 * 3);
                    const auto rest = base64_ref::ref_decode(std::string_view(t).substr(ua));
                    CHECK(rest.has_value() && full + *rest == raw, "%s decode vs scalar n=%zu", name, n);
                }
            }
        }
    };
    if (has_avx2) {
        b64_enc_check("avx2", arcasm_b64_encode_avx2, avx2.b64_encode);
        b64_dec_check("avx2", arcasm_b64_decode_avx2, avx2.b64_decode);
    }
    const bool has_vbmi = arc::isa_available(arc::Isa::Avx512);
    if (has_vbmi) {
        b64_enc_check("avx512", arcasm_b64_encode_avx512, avx512.b64_encode);
        b64_dec_check("avx512", arcasm_b64_decode_avx512, avx512.b64_decode);
    } else std::printf("no AVX-512: its base64 skipped\n");

    // ---- sanitize -------------------------------------------------------------------------------------------------------------
    if (has_avx2) {
        static const char bad[] = "/\\:*?\"<>|";
        for (std::size_t n = 0; n <= 300; ++n) {
            std::string in(n, 0);
            for (auto& c : in) {
                const unsigned r = (unsigned)(rng() % 7);
                c = r == 0 ? bad[rng() % 9] : r == 1 ? (char)(rng() % 32) : r == 2 ? (char)(0x80 + rng() % 128) : (char)(32 + rng() % 95);
            }
            std::string a(n + 64, '\xAB'), b(n + 64, '\xAB');
            const std::size_t ua = arcasm_sanitize_avx2(in.data(), n, a.data()), ub = avx2.sanitize(in.data(), n, b.data());
            CHECK(ua == ub && a == b, "sanitize n=%zu used asm=%zu intr=%zu", n, ua, ub);
            std::string want = in;
            for (auto& c : want) if ((unsigned char)c < 32 || std::strchr(bad, c)) c = '_';
            CHECK(a.compare(0, ua, want, 0, ua) == 0, "sanitize vs scalar n=%zu", n);
        }
    }

    // ---- md5: the compress of the assembly inside the same scheduler, against the reference md5 and the intrinsic compress ----------
    auto md5_check = [&](const char* name, auto many, std::size_t lanes) {
        for (int t = 0; t < 60; ++t) {
            const std::size_t count = 1 + rng() % (lanes * 3 + 3);
            std::vector<std::string> msgs(count);
            std::vector<std::string_view> views(count);
            for (std::size_t i = 0; i < count; ++i) {
                const std::size_t len = (rng() % 3 == 0) ? rng() % 8 : (rng() % 3 == 0 ? 55 + rng() % 12 : rng() % 700);
                msgs[i] = rbytes(len);
                views[i] = msgs[i];
            }
            std::vector<std::array<std::uint8_t, 16>> out(count);
            many(views.data(), out.data(), count);
            for (std::size_t i = 0; i < count; ++i)
                CHECK(out[i] == arc_ref::md5(views[i]), "%s md5 t=%d msg=%zu len=%zu", name, t, i, views[i].size());
        }
        // empty and exact block sizes
        for (std::size_t len : {0u, 1u, 55u, 56u, 63u, 64u, 65u, 119u, 120u, 128u, 1000u}) {
            std::vector<std::string> msgs(lanes + 1, std::string(len, 'x'));
            std::vector<std::string_view> views(msgs.begin(), msgs.end());
            std::vector<std::array<std::uint8_t, 16>> out(views.size());
            many(views.data(), out.data(), views.size());
            for (std::size_t i = 0; i < views.size(); ++i) CHECK(out[i] == arc_ref::md5(views[i]), "%s md5 len=%zu", name, len);
        }
    };
    if (has_avx2)
        md5_check("avx2", asmtest::md5_many<8, asmtest::load8, arcasm_md5_compress8_avx2>, 8);
    if (has_vbmi)
        md5_check("avx512", asmtest::md5_many<16, asmtest::load16, arcasm_md5_compress16_avx512>, 16);
    // the raw compress against the intrinsic one on random state and message words
    if (has_avx2) {
        for (int t = 0; t < 2000; ++t) {
            alignas(64) std::uint32_t S1[4][8], S2[4][8], M[16 * 8];
            for (auto& r : S1) for (auto& w : r) w = (std::uint32_t)rng();
            std::memcpy(S2, S1, sizeof S1);
            for (auto& w : M) w = (std::uint32_t)rng();
            arcasm_md5_compress8_avx2(S1, M);
            intr_md5_compress8(S2, M);
            CHECK(std::memcmp(S1, S2, sizeof S1) == 0, "md5 compress8 t=%d", t);
        }
    }
    if (has_vbmi) {
        for (int t = 0; t < 2000; ++t) {
            alignas(64) std::uint32_t S1[4][16], S2[4][16], M[16 * 16];
            for (auto& r : S1) for (auto& w : r) w = (std::uint32_t)rng();
            std::memcpy(S2, S1, sizeof S1);
            for (auto& w : M) w = (std::uint32_t)rng();
            arcasm_md5_compress16_avx512(S1, M);
            intr_md5_compress16(S2, M);
            CHECK(std::memcmp(S1, S2, sizeof S1) == 0, "md5 compress16 t=%d", t);
        }
    }

    if (g_fail) { std::printf("asm_test: %ld failures\n", g_fail); return 1; }
    std::printf("asm_test: ok\n");
    return 0;
}
