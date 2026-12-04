# Emscripten (WebAssembly) build. Use tools/build-wasm.sh, which drives emcmake with these options:
#   -DRETRO_USE_HW_RENDER=OFF  (software renderer + SDL_Renderer/WebGL)
# SDL2, ogg and vorbis come from Emscripten ports. Theora is replaced by a stub (videos are skipped).
# Based on the idea of the upstream web-build PR (RSDKModding/RSDKv3-Decompilation #197, by some100).

add_executable(${TF_TARGET} ${RETRO_FILES} platforms/web/theoraplay_stub.c)

target_include_directories(${TF_TARGET} PRIVATE platforms/web)

set(TF_WEB_PORTS -sUSE_SDL=2 -sUSE_OGG=1 -sUSE_VORBIS=1)
target_compile_options(${TF_TARGET} PRIVATE ${TF_WEB_PORTS} -O2)
target_link_options(${TF_TARGET} PRIVATE
    ${TF_WEB_PORTS}
    -O2
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=268435456
    -sSTACK_SIZE=1048576
    -sFORCE_FILESYSTEM=1
    "-sEXPORTED_RUNTIME_METHODS=FS,ENV,callMain,UTF8ToString,HEAPU8"
    "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
    -sINVOKE_RUN=0)

set_target_properties(${TF_TARGET} PROPERTIES SUFFIX ".js" CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

# Files (settings.ini, mods/) preloaded into the virtual FS at /game, staged by tools/build-wasm.sh
set(TF_WEB_PRELOAD "" CACHE PATH "Directory preloaded as /game in the virtual FS")
if(TF_WEB_PRELOAD)
    target_link_options(${TF_TARGET} PRIVATE "--preload-file" "${TF_WEB_PRELOAD}@/game")
endif()
