// simd_test -- every accelerated path of arc_util must give byte-identical results to the scalar path (and md5_many to
// the independent pre-optimisation md5). Runs once per ISA that this CPU and build offer; prints which ones it covered.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "arc/base64.hh"
#include "arc/cpu.hh"
#include "arc/hash.hh"
#include "arc/sanitize.hh"
#include "arc/sha1.hh"
#include "arc/sha256.hh"
namespace arc_ref { std::array<std::uint8_t, 16> md5(std::string_view input); }

static long g_fail = 0;
#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            if (++g_fail < 20) { std::printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } \
        }                                                                      \
    } while (0)

static std::mt19937_64 rng(12345);
static std::string rand_bytes(std::size_t n) {
    std::string s(n, '\0');
    for (auto& c : s) c = static_cast<char>(rng());
    return s;
}
static std::string rand_text(std::size_t n, const char* alphabet) {
    const std::size_t k = std::char_traits<char>::length(alphabet);
    std::string s(n, '\0');
    for (auto& c : s) c = alphabet[rng() % k];
    return s;
}

struct Results {
    std::vector<std::string> b64e;
    std::vector<std::string> b64d; // "!" for nullopt
    std::vector<std::string> hex;
    std::vector<std::string> san;
    std::vector<std::array<std::uint8_t, 16>> md5;
    std::vector<std::string> sha256, sha1; // one-shot, hex
    std::vector<std::string> sha256_stream; // fed in odd-sized pieces
};

static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// One fixed, deterministic corpus; run() maps it through the active ISA.
struct Corpus {
    std::vector<std::string> bin;      // arbitrary bytes, many lengths
    std::vector<std::string> b64text;  // strings to decode: valid, with whitespace, '=', garbage, every byte value
    std::vector<std::string> names;    // file names
    std::vector<std::string> msgs;     // md5 inputs
    Corpus() {
        for (std::size_t n = 0; n <= 300; ++n) bin.push_back(rand_bytes(n));
        for (std::size_t n : {1000u, 4096u, 100003u, 1u << 20}) bin.push_back(rand_bytes(n));
        for (std::size_t n = 0; n <= 200; ++n) b64text.push_back(rand_text(n, kB64));
        for (std::size_t n : {1000u, 65536u, 100000u}) b64text.push_back(rand_text(n, kB64));
        // valid text with one foreign byte at every position, for every byte value class we care about
        const std::string base = rand_text(200, kB64);
        for (int bad : std::initializer_list<int>{' ', '\n', '=', '-', '_', 0, 0x80, 0xff, '@', '[', '`', '{', '*', ',', '.', ':'}) {
            for (std::size_t pos = 0; pos < base.size(); pos += 1) {
                std::string s = base;
                s[pos] = static_cast<char>(bad);
                b64text.push_back(s);
            }
        }
        // all 256 byte values, each as the 1st..70th byte of an otherwise valid string
        for (int v = 0; v < 256; ++v) {
            for (std::size_t pos : {0u, 1u, 31u, 32u, 33u, 63u, 64u, 65u, 127u}) {
                std::string s = rand_text(140, kB64);
                s[pos] = static_cast<char>(v);
                b64text.push_back(s);
            }
        }
        // MIME style: a newline every 76 characters, trailing padding
        for (std::size_t n : {10u, 100u, 1000u, 20000u}) {
            std::string raw = rand_bytes(n), enc, wrapped;
            enc = arc::base64_encode(raw);
            for (std::size_t i = 0; i < enc.size(); i += 76) wrapped += enc.substr(i, 76) + "\r\n";
            b64text.push_back(wrapped);
        }
        // file names
        for (int v = 0; v < 256; ++v)
            for (std::size_t pos : {0u, 5u, 15u, 16u, 31u, 32u, 33u, 63u, 64u, 100u}) {
                std::string s = rand_text(120, "abcdefghijklmnopqrstuvwxyz0123456789 ._-");
                s[pos] = static_cast<char>(v);
                names.push_back(s);
            }
        for (std::size_t n = 0; n <= 300; ++n) names.push_back(rand_bytes(n));
        names.push_back("   ..  ");
        names.push_back("....");
        names.push_back("");
        names.push_back(" . ");
        names.push_back("  .a. ");
        // md5 messages: boundaries around the 56/64 padding rule, plus random sizes
        for (std::size_t n : {0u, 1u, 55u, 56u, 57u, 63u, 64u, 65u, 119u, 120u, 127u, 128u, 129u, 1000u, 4096u, 100000u})
            msgs.push_back(rand_bytes(n));
        for (int i = 0; i < 300; ++i) msgs.push_back(rand_bytes(rng() % 700));
    }
};

static Results run(const Corpus& c) {
    Results r;
    for (const auto& s : c.bin) r.b64e.push_back(arc::base64_encode(s));
    for (const auto& s : c.b64text) {
        auto d = arc::base64_decode(s);
        r.b64d.push_back(d ? *d : std::string("\xff!nullopt"));
    }
    for (const auto& s : c.bin) r.hex.push_back(arc::to_hex(reinterpret_cast<const std::uint8_t*>(s.data()), s.size()));
    for (const auto& s : c.names) r.san.push_back(arc::sanitize_filename(s));
    // md5_many over several batch sizes (batch tails, fewer inputs than lanes, many more than lanes)
    r.md5.resize(c.msgs.size());
    std::vector<std::string_view> v(c.msgs.begin(), c.msgs.end());
    arc::md5_many(v.data(), r.md5.data(), v.size());
    for (const auto& m : c.msgs) {
        r.sha256.push_back(arc::sha256_hex(m));
        r.sha1.push_back(arc::sha1_hex(m));
        // streaming, with pieces that straddle block boundaries
        arc::Sha256 st;
        std::size_t pos = 0, step = 1;
        while (pos < m.size()) {
            const std::size_t take = std::min(step, m.size() - pos);
            st.update(m.data() + pos, take);
            pos += take;
            step = step * 3 + 1;
        }
        r.sha256_stream.push_back(st.hex());
    }
    return r;
}

int main() {
    const Corpus corpus;
    CHECK(arc::isa_force(arc::Isa::Scalar), "scalar must always be forceable");
    const Results ref = run(corpus);

    // independent oracles for the scalar answers themselves
    for (std::size_t i = 0; i < corpus.msgs.size(); ++i)
        CHECK(ref.md5[i] == arc_ref::md5(corpus.msgs[i]), "md5 msg %zu len %zu", i, corpus.msgs[i].size());
    for (std::size_t i = 0; i < corpus.bin.size(); ++i) {
        auto back = arc::base64_decode(ref.b64e[i]);
        CHECK(back && *back == corpus.bin[i], "b64 round trip %zu", i);
    }

    // Known-answer vectors (FIPS 180 / RFC 3174) so the scalar reference itself is checked, not only compared.
    CHECK(arc::sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
    CHECK(arc::sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    CHECK(arc::sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 448 bits");
    CHECK(arc::sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "sha1 empty");
    CHECK(arc::sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1 abc");
    CHECK(arc::sha1_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "84983e441c3bd26ebaae4aa1f95129e5e54670f1", "sha1 448 bits");
    for (std::size_t i = 0; i < ref.sha256.size(); ++i) CHECK(ref.sha256[i] == ref.sha256_stream[i], "sha256 streaming vs one-shot %zu", i);

    int covered = 0;
    for (arc::Isa isa : {arc::Isa::Avx2, arc::Isa::Avx512, arc::Isa::Neon}) {
        if (!arc::isa_available(isa)) {
            std::printf("  %-7s not available on this CPU/build: skipped\n", arc::isa_name(isa));
            continue;
        }
        CHECK(arc::isa_force(isa), "force");
        CHECK(arc::isa_active() == isa, "active");
        const long before = g_fail;
        const Results got = run(corpus);
        for (std::size_t i = 0; i < ref.b64e.size(); ++i) CHECK(got.b64e[i] == ref.b64e[i], "%s b64 encode, len %zu", arc::isa_name(isa), corpus.bin[i].size());
        for (std::size_t i = 0; i < ref.b64d.size(); ++i) CHECK(got.b64d[i] == ref.b64d[i], "%s b64 decode case %zu", arc::isa_name(isa), i);
        for (std::size_t i = 0; i < ref.hex.size(); ++i) CHECK(got.hex[i] == ref.hex[i], "%s hex, len %zu", arc::isa_name(isa), corpus.bin[i].size());
        for (std::size_t i = 0; i < ref.san.size(); ++i) CHECK(got.san[i] == ref.san[i], "%s sanitize case %zu", arc::isa_name(isa), i);
        for (std::size_t i = 0; i < ref.md5.size(); ++i) CHECK(got.md5[i] == ref.md5[i], "%s md5_many msg %zu len %zu", arc::isa_name(isa), i, corpus.msgs[i].size());
        for (std::size_t i = 0; i < ref.sha256.size(); ++i) CHECK(got.sha256[i] == ref.sha256[i], "%s sha256 msg %zu len %zu", arc::isa_name(isa), i, corpus.msgs[i].size());
        for (std::size_t i = 0; i < ref.sha256.size(); ++i) CHECK(got.sha256_stream[i] == ref.sha256[i], "%s sha256 stream msg %zu", arc::isa_name(isa), i);
        for (std::size_t i = 0; i < ref.sha1.size(); ++i) CHECK(got.sha1[i] == ref.sha1[i], "%s sha1 msg %zu len %zu", arc::isa_name(isa), i, corpus.msgs[i].size());
        CHECK(arc::sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "%s sha256 abc", arc::isa_name(isa));
        // md5_many with every count 0..40 (partial batches)
        std::vector<std::string_view> v(corpus.msgs.begin(), corpus.msgs.end());
        for (std::size_t cnt = 0; cnt <= 40; ++cnt) {
            std::vector<std::array<std::uint8_t, 16>> o(cnt);
            arc::md5_many(v.data(), o.data(), cnt);
            for (std::size_t i = 0; i < cnt; ++i) CHECK(o[i] == ref.md5[i], "%s md5_many count %zu item %zu", arc::isa_name(isa), cnt, i);
        }
        std::printf("  %-7s %s%s\n", arc::isa_name(isa), g_fail == before ? "identical to scalar" : "MISMATCH", arc::isa_has_sha(isa) ? " (sha1/sha256 on hardware SHA instructions)" : " (sha1/sha256 portable at this level)");
        ++covered;
    }
    arc::isa_reset();
    if (g_fail) { std::printf("simd_test: %ld failures\n", g_fail); return 1; }
    std::printf("simd_test: ok (%d accelerated ISA(s) compared against scalar)\n", covered);
    return 0;
}
