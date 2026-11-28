cmake_minimum_required(VERSION 3.10)
project(TimeFlashAndroid)

# SDL2 (fetched by tools/build-android.sh into engine/dependencies/android/SDL) and the RSDKv3 engine with TimeFlash.
# libogg / libvorbis / libtheora are fetched into engine/dependencies/android/ too and built by the engine's CMakeLists.
set(TF_ROOT ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(${TF_ROOT}/engine/dependencies/android/SDL SDL)
add_subdirectory(${TF_ROOT}/engine engine)
