# Windows build with mingw-w64 (cross or native). Everything is linked statically so the result is a single .exe.
# Dependencies (SDL2, ogg, vorbis, theora) are found with pkg-config in TF_MINGW_PREFIX (see tools/package-native.sh).
# Hardware rendering is expected OFF (-DRETRO_USE_HW_RENDER=OFF, no GLEW); the software renderer is used.
find_package(PkgConfig REQUIRED)

add_executable(${TF_TARGET} ${RETRO_FILES})

set(TF_MINGW_PREFIX "" CACHE PATH "Prefix holding static SDL2/ogg/vorbis/theora built for mingw-w64")
set(ENV{PKG_CONFIG_PATH} "${TF_MINGW_PREFIX}/lib/pkgconfig")
set(ENV{PKG_CONFIG_LIBDIR} "${TF_MINGW_PREFIX}/lib/pkgconfig")

pkg_check_modules(TF_DEPS REQUIRED IMPORTED_TARGET sdl2 ogg vorbis vorbisfile theoradec)
# pkg-config's static list for sdl2 already contains -lmingw32 -lSDL2main -lSDL2 -mwindows plus the system libs
pkg_check_modules(TF_SDL2 REQUIRED sdl2)
target_include_directories(${TF_TARGET} PRIVATE ${TF_DEPS_STATIC_INCLUDE_DIRS})
target_link_directories(${TF_TARGET} PRIVATE ${TF_DEPS_STATIC_LIBRARY_DIRS})
target_link_libraries(${TF_TARGET}
    ${TF_SDL2_STATIC_LIBRARIES} ${TF_DEPS_STATIC_LIBRARIES}
    winmm comctl32 -static -static-libgcc -static-libstdc++)

set_target_properties(${TF_TARGET} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
