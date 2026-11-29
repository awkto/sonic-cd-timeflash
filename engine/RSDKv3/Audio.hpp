#ifndef AUDIO_H
#define AUDIO_H

#include <stdlib.h>

#include <vorbis/vorbisfile.h>

#if RETRO_PLATFORM != RETRO_VITA && RETRO_PLATFORM != RETRO_OSX
#include "SDL.h"
#endif

#if RETRO_USING_SDL1 || RETRO_USING_SDL2

#if RETRO_USING_SDL2
// The device is opened with SDL_OpenAudioDevice(), so SDL_LockAudio() (which only guards the legacy device 1) would lock nothing.
extern SDL_AudioDeviceID audioDevice;
#if !RETRO_USE_ORIGINAL_CODE
// Issue #29: the device lock is a recursive mutex, so a Lock without its Unlock does not hang the main thread, it blocks the
// audio callback forever (all audio stops, the game keeps running). The depth is counted (every caller is the main thread) and
// checked once per frame by TF_AudioWatch(); AudioLock is the scoped form for functions with early returns.
extern int tfAudioLockDepth;
inline void LockAudioDevice()
{
    SDL_LockAudioDevice(audioDevice);
    ++tfAudioLockDepth;
}
inline void UnlockAudioDevice()
{
    --tfAudioLockDepth;
    SDL_UnlockAudioDevice(audioDevice);
}
#else
#define LockAudioDevice()   SDL_LockAudioDevice(audioDevice)
#define UnlockAudioDevice() SDL_UnlockAudioDevice(audioDevice)
#endif
#else
#define LockAudioDevice()   SDL_LockAudio()
#define UnlockAudioDevice() SDL_UnlockAudio()
#endif

#else
#define LockAudioDevice()   ;
#define UnlockAudioDevice() ;
#endif

// Scoped audio lock: unlocks on every return path
struct AudioLock {
    AudioLock() { LockAudioDevice(); }
    ~AudioLock() { UnlockAudioDevice(); }
    AudioLock(const AudioLock &) = delete;
    AudioLock &operator=(const AudioLock &) = delete;
};

#define TRACK_COUNT   (0x10)
#define SFX_COUNT     (0x100)
#define CHANNEL_COUNT (0x4)
#define SFXDATA_COUNT (0x400000)

#define MAX_VOLUME (100)

#define STREAMFILE_COUNT (2)

#define MIX_BUFFER_SAMPLES (256)

struct TrackInfo {
    char fileName[0x40];
    bool trackLoop;
    uint loopPoint;
};

struct StreamInfo {
    OggVorbis_File vorbisFile;
    int vorbBitstream;
#if RETRO_USING_SDL1
    SDL_AudioSpec spec;
#endif
#if RETRO_USING_SDL2
    SDL_AudioStream *stream;
#endif
    Sint16 buffer[MIX_BUFFER_SAMPLES];
    bool trackLoop;
    uint loopPoint;
    bool loaded;
};

struct SFXInfo {
    char name[0x40];
    Sint16 *buffer;
    size_t length;
    bool loaded;
};

struct ChannelInfo {
    size_t sampleLength;
    Sint16 *samplePtr;
    int sfxID;
    byte loopSFX;
    sbyte pan;
};

struct StreamFile {
    byte *buffer;
    int fileSize;
    int filePos;
};

enum MusicStatuses {
    MUSIC_STOPPED = 0,
    MUSIC_PLAYING = 1,
    MUSIC_PAUSED  = 2,
    MUSIC_LOADING = 3,
    MUSIC_READY   = 4,
};

extern int globalSFXCount;
extern int stageSFXCount;

extern int masterVolume;
extern int trackID;
extern int sfxVolume;
extern int bgmVolume;
extern bool audioEnabled;

extern int nextChannelPos;
extern bool musicEnabled;
extern int musicStatus;
extern TrackInfo musicTracks[TRACK_COUNT];
extern SFXInfo sfxList[SFX_COUNT];

extern ChannelInfo sfxChannels[CHANNEL_COUNT];

extern int currentStreamIndex;
extern StreamFile streamFile[STREAMFILE_COUNT];
extern StreamInfo streamInfo[STREAMFILE_COUNT];
extern StreamFile *streamFilePtr;
extern StreamInfo *streamInfoPtr;

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
extern SDL_AudioSpec audioDeviceFormat;
#endif

int InitAudioPlayback();
void LoadGlobalSfx();

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
void ProcessMusicStream(void *data, Sint16 *stream, int len);
void ProcessAudioPlayback(void *data, Uint8 *stream, int len);
void ProcessAudioMixing(Sint32 *dst, const Sint16 *src, int len, int volume, sbyte pan);

byte *TF_MusicCached(const char *fileName, size_t *size);
bool TF_MusicRelease(byte *p); // true if the buffer belongs to the TimeFlash music cache (do not free)
inline void FreeMusInfo()
{
    LockAudioDevice();

#if RETRO_USING_SDL2
    if (streamInfo[currentStreamIndex].stream)
        SDL_FreeAudioStream(streamInfo[currentStreamIndex].stream);
#endif
    ov_clear(&streamInfo[currentStreamIndex].vorbisFile);
#if RETRO_USING_SDL2
    streamInfo[currentStreamIndex].stream = nullptr;
#endif
    if (streamFile[currentStreamIndex].buffer && !TF_MusicRelease(streamFile[currentStreamIndex].buffer))
        free(streamFile[currentStreamIndex].buffer);
    streamFile[currentStreamIndex].buffer = NULL;

    UnlockAudioDevice();
}
#else
void ProcessMusicStream() {}
void ProcessAudioPlayback() {}
void ProcessAudioMixing() {}

inline void FreeMusInfo() { ov_clear(&streamInfo[currentStreamIndex].vorbisFile); }
#endif

#if RETRO_USE_MOD_LOADER
extern char globalSfxNames[SFX_COUNT][0x40];
extern char stageSfxNames[SFX_COUNT][0x40];
void SetSfxName(const char *sfxName, int sfxID, bool global);
#endif

#if !RETRO_USE_ORIGINAL_CODE
// TimeFlash music continuity (issue #7), see Audio.cpp
enum { TF_MUSIC_RESTART = 0, TF_MUSIC_SEEK = 1, TF_MUSIC_CROSSFADE = 2 };
extern int tfMusicSync;         // effective mode (settings.ini MusicSync, RSDK_MUSIC_SYNC)
extern int tfMusicFadeMs;       // crossfade length (MusicFadeMs, RSDK_MUSIC_FADE_MS)
extern char tfMusicSyncCfg[0x20]; // settings.ini values (written back unchanged)
extern int tfMusicFadeMsCfg;
void TF_MusicInitSettings();
void TF_MusicSwapCommit();      // after a swap succeeded: runs the PlayMusic the arrival script asked for, synced to the old track
void TF_MusicStageLoad();       // a normal (non-swap) stage load: forget swap state
void TF_MusicService();         // once per frame on the main thread: frees a finished crossfade stream, closes the dump
void TF_AudioDumpClose();
extern bool tfWarpSoundCfg;     // settings.ini [TimeFlash] WarpStripSound (#47), env RSDK_WARPSTRIP_SOUND
bool TF_WarpSoundPlay(int ms, int fadeMs); // warpstrip: a slice of the vanilla time-warp sound on its own voice (false = off / not found)
void TF_AudioWatch();           // once per frame on the main thread: logs a leaked audio lock or a stalled audio callback (#29)
#endif

void LoadMusic();
void SetMusicTrack(char *filePath, byte trackID, bool loop, uint loopPoint);
bool PlayMusic(int track);
inline void StopMusic()
{
    musicStatus = MUSIC_STOPPED;
    FreeMusInfo();
}

void LoadSfx(char *filePath, byte sfxID);
void PlaySfx(int sfx, bool loop);
inline void StopSfx(int sfx)
{
    for (int i = 0; i < CHANNEL_COUNT; ++i) {
        if (sfxChannels[i].sfxID == sfx) {
            MEM_ZERO(sfxChannels[i]);
            sfxChannels[i].sfxID = -1;
        }
    }
}
void SetSfxAttributes(int sfx, int loopCount, sbyte pan);

inline void SetMusicVolume(int volume)
{
    if (volume < 0)
        volume = 0;
    if (volume > MAX_VOLUME)
        volume = MAX_VOLUME;
    masterVolume = volume;
}

inline bool PauseSound()
{
    if (musicStatus == MUSIC_PLAYING) {
        musicStatus = MUSIC_PAUSED;
        return true;
    }
    return false;
}

inline void ResumeSound()
{
    if (musicStatus == MUSIC_PAUSED)
        musicStatus = MUSIC_PLAYING;
}

inline void StopAllSfx()
{
    for (int i = 0; i < CHANNEL_COUNT; ++i) sfxChannels[i].sfxID = -1;
}
inline void ReleaseGlobalSfx()
{
    StopAllSfx();
    for (int i = globalSFXCount - 1; i >= 0; --i) {
        if (sfxList[i].loaded) {
            StrCopy(sfxList[i].name, "");
            free(sfxList[i].buffer);
            sfxList[i].length = 0;
            sfxList[i].loaded = false;
        }
    }
    globalSFXCount = 0;
}
bool TF_SfxOwned(void *p);
inline void ReleaseStageSfx()
{
    for (int i = stageSFXCount + globalSFXCount; i >= globalSFXCount; --i) {
        if (sfxList[i].loaded) {
            StrCopy(sfxList[i].name, "");
            if (!TF_SfxOwned(sfxList[i].buffer)) // buffers adopted by a TimeFlash snapshot outlive the slot
                free(sfxList[i].buffer);
            sfxList[i].length = 0;
            sfxList[i].loaded = false;
        }
    }
    stageSFXCount = 0;
}

inline void ReleaseAudioDevice()
{
#if !RETRO_USE_ORIGINAL_CODE
    TF_AudioDumpClose();
#endif
    StopMusic();
    StopAllSfx();
    ReleaseStageSfx();
    ReleaseGlobalSfx();
}

#endif // !AUDIO_H
