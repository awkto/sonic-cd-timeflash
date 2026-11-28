add_library(RetroEngine SHARED ${RETRO_FILES})

# TimeFlash Android app (issue #24, android/ at the repo root, tools/build-android.sh): SDL2 + the software renderer
# (SDL_Renderer on GLES), like the web build; the TimeFlash transitions are SW-only. The scripts see a standard (PC) device.
set(DEP_PATH android)
set(RETRO_SDL_VERSION 2)
set(RETRO_USE_HW_RENDER OFF)
set(RETRO_OUTPUT_NAME "RetroEngine")
target_compile_definitions(RetroEngine PRIVATE TF_ANDROID_STANDARD=1)

set(COMPILE_OGG TRUE)
set(COMPILE_THEORA TRUE)
set(COMPILE_VORBIS TRUE)
set(OGG_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)
set(THEORA_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)
set(VORBIS_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)

target_link_libraries(RetroEngine
    android
    log
    z
    OpenSLES
    SDL2
)
