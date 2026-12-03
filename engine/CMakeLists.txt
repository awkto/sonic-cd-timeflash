cmake_minimum_required(VERSION 3.10)

project(RetroEngine)

set(DECOMP_VERSION 1.3.3)

option(RETRO_FORCE_CASE_INSENSITIVE "Forces case insensivity." OFF)
option(RETRO_MOD_LOADER "Enables or disables the mod loader." ON)
option(RETRO_USE_HW_RENDER "Enables usage of Hardware Render as an option." ON)
option(RETRO_DISABLE_PLUS "Disables Plus. Should be set on for any public releases." OFF)
option(RETRO_ORIGINAL_CODE "Removes any change that differs from the original code, a playable game can't be built this way." OFF)

set(RETRO_SDL_VERSION 2 CACHE STRING "select between SDL2 and SDL1, defaults to SDL2")

if(RETRO_ORIGINAL_CODE)
    set(RETRO_MOD_LOADER OFF)
endif()

set(RETRO_NAME "RSDKv3")

set(RETRO_OUTPUT_NAME ${RETRO_NAME} CACHE STRING "The exported name of the executable.")

# Embedding the engine in another app's CMake build (e.g. next to another RSDK engine in one Android app). The defaults
# build TimeFlash's own targets and app unchanged.
#  TF_TARGET          the engine's CMake target (and on Android the library name: lib<TF_TARGET>.so)
#  TF_DEP_PREFIX      prefix of the ogg / vorbis / theora static targets built from source (<prefix>ogg, ...)
#  TF_OGG_DIR, TF_VORBIS_DIR, TF_THEORA_DIR   where those sources are (default: dependencies/<platform>/lib*)
#  TF_JNI_GAME_CLASS, TF_JNI_MAP_CLASS        Android: the Java classes the JNI functions belong to (TFAndroid.cpp,
#                     TFFast.cpp: the game activity; TFMap.cpp: the level map's native class)
#  TF_EXTRA_SOURCES   more sources built into the engine: the embedding app's bridge, which implements the TF_Embed*
#                     hooks (TimeFlash.hpp) for its own pause / end handling; setting it defines TF_EMBED_HOOKS=1
set(TF_TARGET "RetroEngine" CACHE STRING "The engine's CMake target name.")
set(TF_DEP_PREFIX "lib" CACHE STRING "Prefix of the ogg / vorbis / theora targets built from source.")
set(TF_OGG_DIR "" CACHE PATH "${TF_DEP_PREFIX}ogg sources (default dependencies/<platform>/libogg).")
set(TF_VORBIS_DIR "" CACHE PATH "${TF_DEP_PREFIX}vorbis sources (default dependencies/<platform>/libvorbis).")
set(TF_THEORA_DIR "" CACHE PATH "${TF_DEP_PREFIX}theora sources (default dependencies/<platform>/libtheora).")
set(TF_JNI_GAME_CLASS "dev.awkto.timeflash.GameActivity" CACHE STRING "Android: the Java class of the game JNI functions.")
set(TF_JNI_MAP_CLASS "dev.awkto.timeflash.MapNative" CACHE STRING "Android: the Java class of the level map JNI functions.")
set(TF_EXTRA_SOURCES "" CACHE STRING "More sources built into the engine (an embedding app's TF_Embed* hooks).")

set(RETRO_FILES
    dependencies/all/tinyxml2/tinyxml2.cpp
    RSDKv3/Animation.cpp
    RSDKv3/Audio.cpp
    RSDKv3/Collision.cpp
    RSDKv3/Debug.cpp
    RSDKv3/Drawing.cpp
    RSDKv3/Ini.cpp
    RSDKv3/Input.cpp
    RSDKv3/fcaseopen.c
    RSDKv3/main.cpp
    RSDKv3/Math.cpp
    RSDKv3/ModAPI.cpp
    RSDKv3/Object.cpp
    RSDKv3/Palette.cpp
    RSDKv3/Player.cpp
    RSDKv3/Reader.cpp
    RSDKv3/RetroEngine.cpp
    RSDKv3/Scene.cpp
    RSDKv3/Scene3D.cpp
    RSDKv3/Script.cpp
    RSDKv3/Sprite.cpp
    RSDKv3/TestHarness.cpp
    RSDKv3/TimeFlash.cpp
    RSDKv3/TFTransition.cpp
    RSDKv3/TFCamera.cpp
    RSDKv3/TFAndroid.cpp
    RSDKv3/TFMap.cpp
    RSDKv3/TFFast.cpp
    RSDKv3/TFZoom.cpp
    RSDKv3/TFPause.cpp
    RSDKv3/TFUI.cpp
    RSDKv3/TFFront.cpp
    RSDKv3/String.cpp
    RSDKv3/Text.cpp
    RSDKv3/Userdata.cpp
    RSDKv3/Video.cpp
)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    # the web build uses a stub instead (platforms/web)
    list(APPEND RETRO_FILES dependencies/all/theoraplay/theoraplay.c)
endif()

if(NOT PLATFORM)
    if(WIN32) # THIS ASSUMES VCPKG OR SOURCES !!!!!!!
        set(PLATFORM "Windows" CACHE STRING "The platform to compile for.")
    elseif(ANDROID)
        set(PLATFORM "Android" CACHE STRING "The platform to compile for.")
    else()
        set(PLATFORM ${CMAKE_SYSTEM_NAME} CACHE STRING "The platform to compile for.")
    endif()
endif()

include(platforms/${PLATFORM}.cmake)

set_target_properties(${TF_TARGET} PROPERTIES OUTPUT_NAME ${RETRO_OUTPUT_NAME})

if(TF_EXTRA_SOURCES)
    target_sources(${TF_TARGET} PRIVATE ${TF_EXTRA_SOURCES})
    target_compile_definitions(${TF_TARGET} PRIVATE TF_EMBED_HOOKS=1)
endif()

# JNI names: the Java class name mangled (_ -> _1, . -> _)
string(REPLACE "_" "_1" TF_JNI_GAME_MANGLED "${TF_JNI_GAME_CLASS}")
string(REPLACE "." "_" TF_JNI_GAME_MANGLED "${TF_JNI_GAME_MANGLED}")
string(REPLACE "_" "_1" TF_JNI_MAP_MANGLED "${TF_JNI_MAP_CLASS}")
string(REPLACE "." "_" TF_JNI_MAP_MANGLED "${TF_JNI_MAP_MANGLED}")
target_compile_definitions(${TF_TARGET} PRIVATE TF_JNI_GAME=${TF_JNI_GAME_MANGLED} TF_JNI_MAP=${TF_JNI_MAP_MANGLED})

if(COMPILE_OGG)
    if(TF_OGG_DIR)
        set(OGG_DIR ${TF_OGG_DIR})
    else()
        set(OGG_DIR dependencies/${DEP_PATH}/libogg)
    endif()
    add_library(
        ${TF_DEP_PREFIX}ogg
        STATIC
        ${OGG_DIR}/src/bitwise.c
        ${OGG_DIR}/src/framing.c
    )

    target_compile_options(${TF_DEP_PREFIX}ogg PRIVATE ${OGG_FLAGS})

    target_include_directories(${TF_DEP_PREFIX}ogg PRIVATE ${OGG_DIR}/include)
    target_include_directories(${TF_TARGET} PRIVATE ${OGG_DIR}/include)
    target_link_libraries(${TF_TARGET} ${TF_DEP_PREFIX}ogg)
endif()

if(COMPILE_VORBIS)
    if(TF_VORBIS_DIR)
        set(VORBIS_DIR ${TF_VORBIS_DIR})
    else()
        set(VORBIS_DIR dependencies/${DEP_PATH}/libvorbis)
    endif()
    if(TF_OGG_DIR)
        set(OGG_DIR ${TF_OGG_DIR})
    else()
        set(OGG_DIR dependencies/${DEP_PATH}/libogg)
    endif()
    add_library(${TF_DEP_PREFIX}vorbis STATIC
        ${VORBIS_DIR}/lib/analysis.c
        ${VORBIS_DIR}/lib/barkmel.c
        ${VORBIS_DIR}/lib/bitrate.c
        ${VORBIS_DIR}/lib/block.c
        ${VORBIS_DIR}/lib/codebook.c
        ${VORBIS_DIR}/lib/envelope.c
        ${VORBIS_DIR}/lib/floor0.c
        ${VORBIS_DIR}/lib/floor1.c
        ${VORBIS_DIR}/lib/info.c
        ${VORBIS_DIR}/lib/lookup.c
        ${VORBIS_DIR}/lib/lpc.c
        ${VORBIS_DIR}/lib/lsp.c
        ${VORBIS_DIR}/lib/mapping0.c
        ${VORBIS_DIR}/lib/mdct.c
        ${VORBIS_DIR}/lib/psy.c
        ${VORBIS_DIR}/lib/registry.c
        ${VORBIS_DIR}/lib/res0.c
        ${VORBIS_DIR}/lib/sharedbook.c
        ${VORBIS_DIR}/lib/smallft.c
        ${VORBIS_DIR}/lib/synthesis.c
        ${VORBIS_DIR}/lib/tone.c
        ${VORBIS_DIR}/lib/vorbisenc.c
        ${VORBIS_DIR}/lib/vorbisfile.c
        ${VORBIS_DIR}/lib/window.c
    )

    target_compile_options(${TF_DEP_PREFIX}vorbis PRIVATE ${VORBIS_FLAGS})

    target_include_directories(${TF_DEP_PREFIX}vorbis
    PRIVATE
    ${VORBIS_DIR}/include
    ${VORBIS_DIR}/lib
    ${OGG_DIR}/include
    )
    target_include_directories(${TF_TARGET} PRIVATE ${VORBIS_DIR}/include)
    target_link_libraries(${TF_TARGET} ${TF_DEP_PREFIX}vorbis ${TF_DEP_PREFIX}ogg)
endif()

if(COMPILE_THEORA)
    if(TF_THEORA_DIR)
        set(THEORA_DIR ${TF_THEORA_DIR})
    else()
        set(THEORA_DIR dependencies/${DEP_PATH}/libtheora)
    endif()

    add_library(${TF_DEP_PREFIX}theora STATIC
        ${THEORA_DIR}/lib/analyze.c
        ${THEORA_DIR}/lib/apiwrapper.c
        ${THEORA_DIR}/lib/bitpack.c
        ${THEORA_DIR}/lib/cpu.c
        ${THEORA_DIR}/lib/decapiwrapper.c
        ${THEORA_DIR}/lib/decinfo.c
        ${THEORA_DIR}/lib/decode.c
        ${THEORA_DIR}/lib/dequant.c
        ${THEORA_DIR}/lib/encapiwrapper.c
        ${THEORA_DIR}/lib/encfrag.c
        ${THEORA_DIR}/lib/encinfo.c
        ${THEORA_DIR}/lib/encode.c
        ${THEORA_DIR}/lib/encoder_disabled.c
        ${THEORA_DIR}/lib/enquant.c
        ${THEORA_DIR}/lib/fdct.c
        ${THEORA_DIR}/lib/fragment.c
        ${THEORA_DIR}/lib/huffdec.c
        ${THEORA_DIR}/lib/huffenc.c
        ${THEORA_DIR}/lib/idct.c
        ${THEORA_DIR}/lib/info.c
        ${THEORA_DIR}/lib/internal.c
        ${THEORA_DIR}/lib/mathops.c
        ${THEORA_DIR}/lib/mcenc.c
        ${THEORA_DIR}/lib/quant.c
        ${THEORA_DIR}/lib/rate.c
        ${THEORA_DIR}/lib/state.c
        ${THEORA_DIR}/lib/tokenize.c
    )

    target_compile_options(${TF_DEP_PREFIX}theora PRIVATE ${THEORA_FLAGS})

    target_include_directories(${TF_DEP_PREFIX}theora PRIVATE ${THEORA_DIR}/include ${OGG_DIR}/include)
    target_include_directories(${TF_TARGET} PRIVATE ${THEORA_DIR}/include)
    target_link_libraries(${TF_TARGET} ${TF_DEP_PREFIX}theora)
endif()

target_include_directories(${TF_TARGET} PRIVATE
    RSDKv3/
    dependencies/all/theoraplay/
    dependencies/all/tinyxml2/
)

if(DEFINED DEP_PATH)
    target_include_directories(${TF_TARGET} PRIVATE
        dependencies/${DEP_PATH}/
    )
endif()


target_compile_definitions(${TF_TARGET} PRIVATE
    RETRO_USE_MOD_LOADER=$<BOOL:${RETRO_MOD_LOADER}>
    RETRO_USING_OPENGL=$<BOOL:${RETRO_USE_HW_RENDER}>
    RETRO_USE_SDL${RETRO_SDL_VERSION}=1
    FORCE_CASE_INSENSITIVE=$<BOOL:${RETRO_FORCE_CASE_INSENSITIVE}>
    RETRO_USE_ORIGINAL_CODE=$<BOOL:${RETRO_ORIGINAL_CODE}>
    
    RSDK_AUTOBUILD=$<BOOL:${RETRO_DISABLE_PLUS}>
    
    RETRO_DEV_EXTRA="${PLATFORM} - ${CMAKE_CXX_COMPILER_ID}"
    DECOMP_VERSION="${DECOMP_VERSION}"
)