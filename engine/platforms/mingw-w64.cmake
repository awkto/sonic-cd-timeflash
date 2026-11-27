# CMake toolchain file: cross-compile the engine for Windows x64 with mingw-w64 (Debian/Ubuntu: apt install mingw-w64).
# Use via tools/package-native.sh, or by hand:
#   cmake -S engine -B engine/build-win -DCMAKE_TOOLCHAIN_FILE=engine/platforms/mingw-w64.cmake -DPLATFORM=MinGW \
#         -DTF_MINGW_PREFIX=/path/to/prefix-with-static-SDL2-ogg-vorbis-theora
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(TF_MINGW_TRIPLE x86_64-w64-mingw32)
# the posix thread model is needed for std::thread / std::mutex
set(CMAKE_C_COMPILER ${TF_MINGW_TRIPLE}-gcc-posix)
set(CMAKE_CXX_COMPILER ${TF_MINGW_TRIPLE}-g++-posix)
set(CMAKE_RC_COMPILER ${TF_MINGW_TRIPLE}-windres)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
