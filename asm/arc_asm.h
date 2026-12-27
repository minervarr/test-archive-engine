// Hand-written x86-64 assembly twins (GAS, Intel syntax, System V ABI) of the intrinsic kernels of src_ArchiveEngine.
// An EXPERIMENT that lives in test_ArchiveEngine only: nothing here is part of src_ArchiveEngine. Every function has the
// signature and the contract of the kernel of the same name in util/src/simd/kernels.hh.
#pragma once
#include <cstddef>
#include <cstdint>

extern "C" {
std::size_t arcasm_hex_avx2(const std::uint8_t* in, std::size_t n, char* out);
void arcasm_sha256_blocks_ni(std::uint32_t state[8], const std::uint8_t* data, std::size_t nblocks);
void arcasm_sha1_blocks_ni(std::uint32_t state[5], const std::uint8_t* data, std::size_t nblocks);
std::size_t arcasm_b64_encode_avx2(const std::uint8_t* in, std::size_t n, char* out);
std::size_t arcasm_b64_decode_avx2(const std::uint8_t* in, std::size_t n, std::uint8_t* out);
std::size_t arcasm_sanitize_avx2(const char* in, std::size_t n, char* out);
std::size_t arcasm_b64_encode_avx512(const std::uint8_t* in, std::size_t n, char* out);
std::size_t arcasm_b64_decode_avx512(const std::uint8_t* in, std::size_t n, std::uint8_t* out);
void arcasm_md5_compress8_avx2(std::uint32_t (*S)[8], const void* M);     // S[4][8], M = 16 vectors of 8 lanes
void arcasm_md5_compress16_avx512(std::uint32_t (*S)[16], const void* M); // S[4][16], M = 16 vectors of 16 lanes
}
