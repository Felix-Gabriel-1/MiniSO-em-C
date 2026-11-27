cmake_minimum_required(VERSION 3.16)
project(MiniSO_GUI LANGUAGES C CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)
pkg_check_modules(SDL2_MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)

add_executable(MiniSO-GUI
    main.cpp
    Sons.cpp
    ../DOSPROJECT/src/miniso_vfs.c
)

target_compile_features(MiniSO-GUI PRIVATE cxx_std_11)
target_compile_options(MiniSO-GUI PRIVATE -Wall -Wextra)
target_link_libraries(MiniSO-GUI PRIVATE
    PkgConfig::SDL2
    PkgConfig::SDL2_IMAGE
    PkgConfig::SDL2_MIXER
)

install(TARGETS MiniSO-GUI RUNTIME DESTINATION bin)
install(DIRECTORY sons DESTINATION share/miniso)
