add_executable(r36s_probe r36s_probe.cpp)
target_compile_features(r36s_probe PRIVATE cxx_std_17)
target_compile_options(r36s_probe PRIVATE
    -Wall -Wextra -Wpedantic
    -fno-exceptions
)
target_link_libraries(r36s_probe PRIVATE ${CMAKE_DL_LIBS})

add_executable(r36s_sdl3_gl_probe sdl3_gl_probe.cpp)
target_compile_features(r36s_sdl3_gl_probe PRIVATE cxx_std_17)
target_compile_options(r36s_sdl3_gl_probe PRIVATE
    -Wall -Wextra -Wpedantic
    -fno-exceptions
)
target_link_libraries(r36s_sdl3_gl_probe PRIVATE ${CMAKE_DL_LIBS})
