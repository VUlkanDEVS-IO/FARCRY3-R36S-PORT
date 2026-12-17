# Clang cross toolchain for ArkOS / R36S (RK3326 Cortex-A35, Linux AArch64).
# Requires an AArch64 GNU sysroot. For final builds, set R36S_SYSROOT to a sysroot
# captured from the exact ArkOS target. Debian Buster's sysroot is only a GLIBC
# compatibility baseline, not a substitute for target SDL/DRM/GLES libraries.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(DEFINED ENV{R36S_SYSROOT} AND NOT DEFINED CMAKE_SYSROOT)
    set(CMAKE_SYSROOT "$ENV{R36S_SYSROOT}")
endif()

if(NOT CMAKE_SYSROOT)
    message(FATAL_ERROR "Set R36S_SYSROOT to an AArch64 Linux sysroot before configuring the R36S build.")
endif()

find_program(R36S_CLANG clang REQUIRED)
find_program(R36S_CLANGXX clang++ REQUIRED)

set(CMAKE_C_COMPILER "${R36S_CLANG}" CACHE FILEPATH "Clang C compiler")
set(CMAKE_CXX_COMPILER "${R36S_CLANGXX}" CACHE FILEPATH "Clang C++ compiler")
set(CMAKE_C_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_C_COMPILER_EXTERNAL_TOOLCHAIN /usr)
set(CMAKE_CXX_COMPILER_EXTERNAL_TOOLCHAIN /usr)

set(CMAKE_C_FLAGS_INIT "--sysroot=${CMAKE_SYSROOT} -mcpu=cortex-a35")
set(CMAKE_CXX_FLAGS_INIT "--sysroot=${CMAKE_SYSROOT} -mcpu=cortex-a35 -ffp-contract=off -fno-strict-aliasing")
set(CMAKE_EXE_LINKER_FLAGS_INIT "--sysroot=${CMAKE_SYSROOT} --gcc-toolchain=/usr")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "--sysroot=${CMAKE_SYSROOT} --gcc-toolchain=/usr")

set(CMAKE_FIND_ROOT_PATH "${CMAKE_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
