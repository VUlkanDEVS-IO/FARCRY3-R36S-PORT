add_executable(r36s_probe r36s_probe.cpp)
target_compile_features(r36s_probe PRIVATE cxx_std_20)
target_compile_options(r36s_probe PRIVATE
    -Wall -Wextra -Wpedantic
    -fno-exceptions
)
target_link_libraries(r36s_probe PRIVATE ${CMAKE_DL_LIBS})

option(R36S_BUILD_GLES_DRAW_BRIDGE "Build the experimental GLES/Xenos draw bridge" OFF)
if(R36S_BUILD_GLES_DRAW_BRIDGE)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../upstream/fc3-nx/sdk/include/rex/graphics/primitive_processor.h")
        message(FATAL_ERROR "Initialize upstream/fc3-nx submodule before building the GLES bridge")
    endif()
    set(R36S_UPSTREAM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../upstream/fc3-nx")
    include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/PatchUpstreamGlesSpirv.cmake")
    add_subdirectory(gles)
endif()
