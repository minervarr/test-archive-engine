// simd_bench -- not a ctest. For each hot path and size, MB/s of every available ISA and the ratio to the scalar path.
// Goal of the project: an accelerated path stays only if it is >= 1.5x the scalar one at some realistic size.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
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

static double best_seconds(const std::function<void()>& f, int reps) {
    double best = 1e30;
    for (int r = 0; r < 9; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < reps; ++i) f();
        auto t1 = std::chrono::steady_clock::now();
        best = std::min(best, std::chrono::duration<double>(t1 - t0).count());
    }
    return best / reps;
}

static std::string rnd(std::size_t n, std::mt19937_64& g, bool b64) {
    static const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s(n, 0);
    for (auto& c : s) c = b64 ? a[g() % 64] : static_cast<char>(g());
    return s;
}

struct Row { const char* op; std::size_t size; double mbs[4]; bool have[4]; };

int main() {
    std::mt19937_64 g(7);
    const arc::Isa isas[4] = {arc::Isa::Scalar, arc::Isa::Avx2, arc::Isa::Avx512, arc::Isa::Neon};
    std::vector<Row> rows;
    volatile std::size_t sink = 0;

    auto measure = [&](const char* op, std::size_t size, std::size_t bytes_per_call, const std::function<void()>& fn) {
        Row r{op, size, {0, 0, 0, 0}, {false, false, false, false}};
        const int reps = (int)std::max<std::size_t>(1, (16u << 20) / std::max<std::size_t>(bytes_per_call, 1));
        for (int k = 0; k < 4; ++k) {
            if (!arc::isa_force(isas[k])) continue;
            r.mbs[k] = (double)bytes_per_call / best_seconds(fn, reps) / 1e6;
            r.have[k] = true;
        }
        rows.push_back(r);
    };

    for (std::size_t n : {16u, 64u, 1024u, 65536u, 4u << 20}) {
        std::string raw = rnd(n, g, false);
        std::string enc;
        arc::isa_force(arc::Isa::Scalar);
        enc = arc::base64_encode(raw);
        measure("base64_encode", n, n, [&] { sink += arc::base64_encode(raw).size(); });
        measure("base64_decode", n, enc.size(), [&] { sink += arc::base64_decode(enc)->size(); });
        measure("to_hex", n, n, [&] { sink += arc::to_hex(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size()).size(); });
    }
    for (std::size_t n : {12u, 40u, 64u, 128u, 255u}) {
        std::string name = rnd(n, g, true);
        for (std::size_t i = 3; i < n; i += 7) name[i] = ':';
        measure("sanitize_filename", n, n, [&] { sink += arc::sanitize_filename(name).size(); });
    }
    // md5_many: many messages of one size, compared on aggregate bytes/s (scalar = loop of md5)
    for (std::size_t n : {64u, 4096u, 1u << 20}) {
        const std::size_t cnt = std::max<std::size_t>(32, (8u << 20) / n);
        std::vector<std::string> store;
        for (std::size_t i = 0; i < cnt; ++i) store.push_back(rnd(n, g, false));
        std::vector<std::string_view> v(store.begin(), store.end());
        std::vector<std::array<std::uint8_t, 16>> out(cnt);
        measure("md5_many", n, n * cnt, [&] { arc::md5_many(v.data(), out.data(), cnt); sink += out[0][0]; });
    }
    for (std::size_t n : {64u, 4096u, 1u << 20, 16u << 20}) {
        std::string raw = rnd(n, g, false);
        measure("sha256", n, n, [&] { sink += arc::sha256(raw)[0]; });
        measure("sha1", n, n, [&] { sink += arc::sha1(raw)[0]; });
    }
    arc::isa_reset();

    std::printf("%-18s %9s |", "operation", "size");
    for (int k = 0; k < 4; ++k) std::printf(" %-18s", arc::isa_name(isas[k]));
    std::printf("\n");
    for (const auto& r : rows) {
        std::printf("%-18s %9zu |", r.op, r.size);
        for (int k = 0; k < 4; ++k) {
            if (!r.have[k]) { std::printf(" %-18s", "-"); continue; }
            char b[40];
            if (k == 0) std::snprintf(b, sizeof b, "%.0f MB/s", r.mbs[k]);
            else std::snprintf(b, sizeof b, "%.0f MB/s x%.2f", r.mbs[k], r.mbs[k] / r.mbs[0]);
            std::printf(" %-18s", b);
        }
        std::printf("\n");
    }
    return (int)(sink == 0xdeadbeefu);
}
