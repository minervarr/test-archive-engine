# SPDX-License-Identifier: AGPL-3.0-only
# test_ArchiveEngine: the arc_fs assert-based tests of archive_engine.
# The engine lives in a SIBLING repository (src_ArchiveEngine); the documentation in doc_ArchiveEngine.
# Nothing is nested; override the path with the cache variable below.
#
#   cmake -S test_ArchiveEngine -B build -G Ninja && cmake --build build && ctest --test-dir build
cmake_minimum_required(VERSION 3.22.1)
project(archive_engine_tests LANGUAGES C CXX)

set(ARC_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src_ArchiveEngine" CACHE PATH
    "Path of the archive_engine repository (src_ArchiveEngine)")
set(ARC_DOC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../doc_ArchiveEngine" CACHE PATH
    "Path of the archive_engine documentation repository (doc_ArchiveEngine); informational only")

get_filename_component(ARC_SRC_DIR "${ARC_SRC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
if(NOT EXISTS "${ARC_SRC_DIR}/CMakeLists.txt")
  message(FATAL_ERROR
    "test_ArchiveEngine: the engine (src_ArchiveEngine) was not found at '${ARC_SRC_DIR}'.\n"
    "Clone/place src_ArchiveEngine next to test_ArchiveEngine, or pass -DARC_SRC_DIR=/path/to/src_ArchiveEngine.")
endif()

# The tests rely on assert(); they #undef NDEBUG themselves, but default to Debug like the original.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Engine modules: the library defaults (util, fs, archive, tag ON; net OFF - it needs a curl
# in scope). arc_archive downloads libarchive at configure/build time; pass -DARC_BUILD_ARCHIVE=OFF offline.
add_subdirectory("${ARC_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/engine")

enable_testing()
# Plain assert() programs, no framework. Target names and executable names as in the original.
foreach(t paths_test walk_test media_index_test list_test)
  add_executable(arc_${t} tests/${t}.cc)
  target_link_libraries(arc_${t} PRIVATE arc_fs)
  set_target_properties(arc_${t} PROPERTIES OUTPUT_NAME ${t})
  add_test(NAME arc_${t} COMMAND arc_${t})
endforeach()

# arc_json: the JSON DOM; nlohmann/json (system copy, if present) is only the oracle.
find_path(ARC_NLOHMANN_INCLUDE nlohmann/json.hpp)
if(ARC_NLOHMANN_INCLUDE AND TARGET arc_json)
  add_executable(arc_json_test tests/json_test.cc)
  target_include_directories(arc_json_test PRIVATE "${ARC_NLOHMANN_INCLUDE}")
  target_link_libraries(arc_json_test PRIVATE arc_json)
  add_test(NAME arc_json_test COMMAND arc_json_test)
else()
  message(STATUS "test_ArchiveEngine: nlohmann/json not found, arc_json_test not built")
endif()

# arc_tag: FLAC/MP3 tag writer with no third-party code. TagLib (system copy, if present) is only the READER the
# test uses to check what was written.
find_path(ARC_TAGLIB_INCLUDE taglib/fileref.h)
find_library(ARC_TAGLIB_LIB tag)
if(ARC_TAGLIB_INCLUDE AND ARC_TAGLIB_LIB)
  add_executable(arc_tag_test tests/tag_test.cc)
  target_include_directories(arc_tag_test PRIVATE "${ARC_TAGLIB_INCLUDE}" "${ARC_TAGLIB_INCLUDE}/taglib")
  target_link_libraries(arc_tag_test PRIVATE arc_tag "${ARC_TAGLIB_LIB}")
  add_test(NAME arc_tag_test COMMAND arc_tag_test)
else()
  message(STATUS "test_ArchiveEngine: TagLib not found, arc_tag_test not built")
endif()

# arc_util: md5 / base64 against the Lean model (lean/), plus the pre-optimisation md5 as an oracle.
add_executable(arc_md5_base64_test tests/md5_base64_test.cc tests/md5_reference.cc)
target_link_libraries(arc_md5_base64_test PRIVATE arc_util)
add_test(NAME arc_md5_base64_test COMMAND arc_md5_base64_test)
# every accelerated path (AVX2 / AVX-512 / NEON) must equal the scalar one, byte for byte
add_executable(arc_simd_test tests/simd_test.cc tests/md5_reference.cc)
target_link_libraries(arc_simd_test PRIVATE arc_util)
add_test(NAME arc_simd_test COMMAND arc_simd_test)
# not a test: every accelerated path against the scalar one
add_executable(arc_simd_bench EXCLUDE_FROM_ALL tests/simd_bench.cc)
target_link_libraries(arc_simd_bench PRIVATE arc_util)
target_compile_options(arc_simd_bench PRIVATE -O2)
# not a test: timing of the optimised md5 against the original
add_executable(arc_md5_bench EXCLUDE_FROM_ALL tests/md5_bench.cc tests/md5_reference.cc)
target_link_libraries(arc_md5_bench PRIVATE arc_util)
target_compile_options(arc_md5_bench PRIVATE -O2)

# EXPERIMENT (off by default, x86-64 only): hand-written assembly twins of the intrinsic kernels, in asm/. Never part of
# src_ArchiveEngine. Build with -DARC_ASM_EXPERIMENT=ON; the test is registered, the benchmark is EXCLUDE_FROM_ALL.
option(ARC_ASM_EXPERIMENT "Hand-written x86-64 assembly twins of the SIMD kernels (test/benchmark only)" OFF)
if(ARC_ASM_EXPERIMENT AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  enable_language(ASM)
  file(GLOB ARC_ASM_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/asm/*.S")
  add_library(arc_asm_kernels STATIC ${ARC_ASM_SOURCES})
  set_target_properties(arc_asm_kernels PROPERTIES LINKER_LANGUAGE CXX)
  add_executable(arc_asm_test tests/asm_test.cc tests/asm_md5_intr.cc tests/md5_reference.cc)
  target_include_directories(arc_asm_test PRIVATE asm tests "${ARC_SRC_DIR}/util/src/simd")
  target_link_libraries(arc_asm_test PRIVATE arc_asm_kernels arc_util)
  add_test(NAME arc_asm_test COMMAND arc_asm_test)
  add_executable(arc_asm_bench EXCLUDE_FROM_ALL tests/asm_bench.cc tests/asm_md5_intr.cc tests/md5_reference.cc)
  target_include_directories(arc_asm_bench PRIVATE asm tests "${ARC_SRC_DIR}/util/src/simd")
  target_link_libraries(arc_asm_bench PRIVATE arc_asm_kernels arc_util)
endif()
