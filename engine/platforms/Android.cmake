add_library(${TF_TARGET} SHARED ${RETRO_FILES})

# TimeFlash Android app (issue #24, android/ at the repo root, tools/build-android.sh): SDL2 + the software renderer
# (SDL_Renderer on GLES), like the web build; the TimeFlash transitions are SW-only. The scripts see a standard (PC) device.
set(DEP_PATH android)
set(RETRO_SDL_VERSION 2)
set(RETRO_USE_HW_RENDER OFF)
set(RETRO_OUTPUT_NAME ${TF_TARGET}) # lib<TF_TARGET>.so, RetroEngine by default (the app loads it by that name)
target_compile_definitions(${TF_TARGET} PRIVATE TF_ANDROID_STANDARD=1)

set(COMPILE_OGG TRUE)
set(COMPILE_THEORA TRUE)
set(COMPILE_VORBIS TRUE)
set(OGG_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)
set(THEORA_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)
set(VORBIS_FLAGS -ffast-math -fsigned-char -O2 -fPIC -DPIC -DBYTE_ORDER=LITTLE_ENDIAN -D_ARM_ASSEM_ -w)

target_link_libraries(${TF_TARGET}
    android
    log
    z
    OpenSLES
    SDL2
)
