# Cross toolchain for the R36S RK3326 (Cortex-A35, 64-bit Linux).
# Set R36S_SYSROOT to a sysroot captured from the target ArkOS image/device
# when linking against target-specific libraries. Do not substitute a generic
# ARM sysroot for the final game package.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(DEFINED ENV{R36S_SYSROOT} AND NOT DEFINED CMAKE_SYSROOT)
    set(CMAKE_SYSROOT "$ENV{R36S_SYSROOT}")
endif()

set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc-14 CACHE FILEPATH "AArch64 C compiler (GCC 14)")
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++-14 CACHE FILEPATH "AArch64 C++ compiler (GCC 14 / C++23)")

set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-a35")
set(CMAKE_CXX_FLAGS_INIT "-mcpu=cortex-a35")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
