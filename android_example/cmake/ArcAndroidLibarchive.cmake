# Cross-compiles libarchive 3.7.4 (static, zlib + bzip2 + lzma) for the current Android ABI and defines the
# LibArchive::LibArchive target that src_ArchiveEngine's arc_archive requires. Include it BEFORE add_subdirectory() of
# src_ArchiveEngine:
#     include(<path>/src_android_ArchiveEngine/cmake/ArcAndroidLibarchive.cmake)
if(TARGET LibArchive::LibArchive)
    return()
endif()
include(ExternalProject)

# Windows backslash paths in the toolchain would be read as escape sequences.
file(TO_CMAKE_PATH "${CMAKE_TOOLCHAIN_FILE}" ARC_ANDROID_TOOLCHAIN_FILE)
file(TO_CMAKE_PATH "${ANDROID_NDK}" ARC_ANDROID_NDK_PATH)

set(LIBARCHIVE_VERSION "3.7.4")
set(LIBARCHIVE_URL "https://github.com/libarchive/libarchive/releases/download/v${LIBARCHIVE_VERSION}/libarchive-${LIBARCHIVE_VERSION}.tar.gz")
set(LIBARCHIVE_INSTALL_DIR "${CMAKE_CURRENT_BINARY_DIR}/libarchive-install")

ExternalProject_Add(
    libarchive_ext
    URL               ${LIBARCHIVE_URL}
    CMAKE_ARGS
        -DCMAKE_TOOLCHAIN_FILE=${ARC_ANDROID_TOOLCHAIN_FILE}
        -DANDROID_ABI=${ANDROID_ABI}
        -DANDROID_PLATFORM=${ANDROID_PLATFORM}
        -DANDROID_NDK=${ARC_ANDROID_NDK_PATH}
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_INSTALL_PREFIX=${LIBARCHIVE_INSTALL_DIR}
        -DCMAKE_POLICY_DEFAULT_CMP0057=NEW
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DENABLE_TEST=OFF
        -DENABLE_TAR=OFF
        -DENABLE_CAT=OFF
        -DENABLE_CPIO=OFF
        -DENABLE_XATTR=OFF
        -DENABLE_ACL=OFF
        -DENABLE_ICONV=OFF
        -DENABLE_EXPAT=OFF
        -DENABLE_OPENSSL=OFF
        -DENABLE_MBEDTLS=OFF
        -DENABLE_NETTLE=OFF
        -DENABLE_LIBXML2=OFF
        -DENABLE_LZMA=ON
        -DENABLE_ZLIB=ON
        -DENABLE_BZ2=ON
        -DENABLE_ZSTD=OFF
        -DBUILD_SHARED_LIBS=OFF
    BUILD_BYPRODUCTS ${LIBARCHIVE_INSTALL_DIR}/lib/libarchive.a
    LOG_DOWNLOAD ON
    LOG_CONFIGURE ON
    LOG_BUILD ON
)

file(MAKE_DIRECTORY ${LIBARCHIVE_INSTALL_DIR}/include)
file(MAKE_DIRECTORY ${LIBARCHIVE_INSTALL_DIR}/lib)

add_library(LibArchive::LibArchive STATIC IMPORTED GLOBAL)
add_dependencies(LibArchive::LibArchive libarchive_ext)
set_target_properties(LibArchive::LibArchive PROPERTIES
    IMPORTED_LOCATION ${LIBARCHIVE_INSTALL_DIR}/lib/libarchive.a
    INTERFACE_INCLUDE_DIRECTORIES ${LIBARCHIVE_INSTALL_DIR}/include
)
