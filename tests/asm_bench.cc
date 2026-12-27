// asm_bench (not a test): MB/s of the intrinsic kernel of src_ArchiveEngine and of its hand-written assembly twin
// (asm/), on the same buffers, in the same process. Each figure is the MEDIAN of 11 repetitions of >= 40 ms; the last
// column is asm / intrinsics. The rule of the experiment: the assembly "wins" only at >= 1.10x.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "arc/cpu.hh"
#include "arc_asm.h"
#include "kernels.hh"
#include "asm_md5.hh"

using Clock = std::chrono::steady_clock;

// MB/s (of `bytes` per call) as the median over 11 repetitions.
static double median_mbs(const std::function<void()>& f, std::size_t bytes) {
    std::vector<double> v;
    for (int rep = 0; rep < 11; ++rep) {
        long it = 0;
        const auto t0 = Clock::now();
        double el;
        do {
            for (int i = 0; i < 16; ++i) f();
            it += 16;
            el = std::chrono::duration<double>(Clock::now() - t0).count();
        } while (el < 0.040);
        v.push_back((double)bytes * (double)it / el / 1e6);
    }
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

static void row(const char* name, std::size_t size, double intr, double as) {
    std::printf("%-22s %9zu | intrinsics %9.0f MB/s | asm %9.0f MB/s | x%.3f\n", name, size, intr, as, as / intr);
    std::fflush(stdout);
}

int main() {
    using namespace arc::detail;
    std::mt19937_64 g(7);
    const bool avx2 = arc::isa_available(arc::Isa::Avx2), avx512 = arc::isa_available(arc::Isa::Avx512);
    const bool sha = arc::isa_has_sha(arc::Isa::Avx2);
    std::vector<std::uint8_t> src(1 << 22);
    for (auto& b : src) b = (std::uint8_t)g();
    std::vector<char> out(1 << 23);
    std::printf("# median of 11 repetitions, same buffers, same process\n");

    if (avx2) {
        for (std::size_t n : {1024u, 65536u, 4194304u}) {
            row("hex_encode avx2", n, median_mbs([&] { kKernelsAvx2.hex_encode(src.data(), n, out.data()); }, n),
                median_mbs([&] { arcasm_hex_avx2(src.data(), n, out.data()); }, n));
        }
    }
    if (sha) {
        std::uint32_t st[8] = {1, 2, 3, 4, 5, 6, 7, 8}, q[5] = {1, 2, 3, 4, 5};
        for (std::size_t n : {64u, 1024u, 65536u, 4194304u}) {
            row("sha256 blocks", n, median_mbs([&] { kKernelsX86Sha.sha256_blocks(st, src.data(), n / 64); }, n),
                median_mbs([&] { arcasm_sha256_blocks_ni(st, src.data(), n / 64); }, n));
        }
        for (std::size_t n : {64u, 1024u, 65536u, 4194304u}) {
            row("sha1 blocks", n, median_mbs([&] { kKernelsX86Sha.sha1_blocks(q, src.data(), n / 64); }, n),
                median_mbs([&] { arcasm_sha1_blocks_ni(q, src.data(), n / 64); }, n));
        }
    }

    if (avx2) {
        std::vector<std::uint8_t> enc(1 << 23);
        for (std::size_t n : {1024u, 65536u, 4194304u}) {
            row("b64 encode avx2", n, median_mbs([&] { kKernelsAvx2.b64_encode(src.data(), n, out.data()); }, n),
                median_mbs([&] { arcasm_b64_encode_avx2(src.data(), n, out.data()); }, n));
        }
        // decode input: valid base64 text
        std::vector<std::uint8_t> txt(1 << 22);
        static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (auto& c : txt) c = (std::uint8_t)A[g() % 64];
        for (std::size_t n : {1024u, 65536u, 4194304u}) {
            row("b64 decode avx2", n, median_mbs([&] { kKernelsAvx2.b64_decode(txt.data(), n, enc.data()); }, n),
                median_mbs([&] { arcasm_b64_decode_avx2(txt.data(), n, enc.data()); }, n));
        }
        std::vector<char> name(1 << 22);
        for (auto& c : name) c = (char)(32 + g() % 95);
        for (std::size_t n : {128u, 4096u, 65536u}) {
            row("sanitize avx2", n, median_mbs([&] { kKernelsAvx2.sanitize(name.data(), n, out.data()); }, n),
                median_mbs([&] { arcasm_sanitize_avx2(name.data(), n, out.data()); }, n));
        }
        std::vector<std::string> msgs(256, std::string(4096, 'q'));
        std::vector<std::string_view> views(msgs.begin(), msgs.end());
        std::vector<std::array<std::uint8_t, 16>> dig(views.size());
        const std::size_t total = 256 * 4096;
        alignas(64) std::uint32_t S[4][8], M[16 * 8];
        for (auto& r : S) for (auto& w : r) w = (std::uint32_t)g();
        for (auto& w : M) w = (std::uint32_t)g();
        row("md5 compress x8 avx2", 8 * 64, median_mbs([&] { intr_md5_compress8(S, M); }, 8 * 64),
            median_mbs([&] { arcasm_md5_compress8_avx2(S, M); }, 8 * 64));
        row("md5_many 256x4KiB avx2", total, median_mbs([&] { kKernelsAvx2.md5_many(views.data(), dig.data(), views.size()); }, total),
            median_mbs([&] { asmtest::md5_many<8, asmtest::load8, arcasm_md5_compress8_avx2>(views.data(), dig.data(), views.size()); }, total));
    }
    if (avx512) {
        std::vector<std::uint8_t> enc(1 << 23);
        for (std::size_t n : {1024u, 65536u, 4194304u}) {
            row("b64 encode avx512", n, median_mbs([&] { kKernelsAvx512.b64_encode(src.data(), n, out.data()); }, n),
                median_mbs([&] { arcasm_b64_encode_avx512(src.data(), n, out.data()); }, n));
        }
        std::vector<std::uint8_t> txt(1 << 22);
        static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (auto& c : txt) c = (std::uint8_t)A[g() % 64];
        for (std::size_t n : {1024u, 65536u, 4194304u}) {
            row("b64 decode avx512", n, median_mbs([&] { kKernelsAvx512.b64_decode(txt.data(), n, enc.data()); }, n),
                median_mbs([&] { arcasm_b64_decode_avx512(txt.data(), n, enc.data()); }, n));
        }
        std::vector<std::string> msgs(256, std::string(4096, 'q'));
        std::vector<std::string_view> views(msgs.begin(), msgs.end());
        std::vector<std::array<std::uint8_t, 16>> dig(views.size());
        const std::size_t total = 256 * 4096;
        alignas(64) std::uint32_t S[4][16], M[16 * 16];
        for (auto& r : S) for (auto& w : r) w = (std::uint32_t)g();
        for (auto& w : M) w = (std::uint32_t)g();
        row("md5 compress x16 avx512", 16 * 64, median_mbs([&] { intr_md5_compress16(S, M); }, 16 * 64),
            median_mbs([&] { arcasm_md5_compress16_avx512(S, M); }, 16 * 64));
        row("md5_many 256x4KiB avx512", total, median_mbs([&] { kKernelsAvx512.md5_many(views.data(), dig.data(), views.size()); }, total),
            median_mbs([&] { asmtest::md5_many<16, asmtest::load16, arcasm_md5_compress16_avx512>(views.data(), dig.data(), views.size()); }, total));
    }
    return 0;
}
