#include "RetroEngine.hpp"
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

int globalSFXCount = 0;
int stageSFXCount  = 0;

int masterVolume  = MAX_VOLUME;
int trackID       = -1;
int sfxVolume     = MAX_VOLUME;
int bgmVolume     = MAX_VOLUME;
bool audioEnabled = false;

int nextChannelPos;
bool musicEnabled;
int musicStatus;
TrackInfo musicTracks[TRACK_COUNT];
SFXInfo sfxList[SFX_COUNT];

ChannelInfo sfxChannels[CHANNEL_COUNT];

int currentStreamIndex = 0;
StreamFile streamFile[STREAMFILE_COUNT];
StreamInfo streamInfo[STREAMFILE_COUNT];
StreamFile *streamFilePtr = NULL;
StreamInfo *streamInfoPtr = NULL;

int currentMusicTrack = -1;

#if !RETRO_USE_ORIGINAL_CODE
// ---------------------------------------------------------------------------------------------------------------------
// TimeFlash music continuity (issue #7)
//
// Each period has its own version of the zone theme (track 0). While a swap is loading, the arrival script's PlayMusic() is
// only recorded (tfPendingTrack); once the swap is known to have succeeded (TF_MusicSwapCommit) the new track is opened and
// started at the old track's play position instead of at 0:
//   position = old decoder position minus what is still queued in the SDL stream (= what has actually been mixed), in seconds;
//   new position = the same time offset in the new track; if that is past the end of the new track it wraps into the new
//   track's own loop region (loopPoint + (pos - loopPoint) mod (length - loopPoint)). Playback then loops with the new
//   track's own loop point as usual.
// The ogg bytes of every period are already in memory (TF_MusicCached), so the open + ov_pcm_seek is a memory operation.
// Modes: seek = hard cut at the matched position, crossfade = the old stream keeps playing for MusicFadeMs while the new
// one fades in (equal power), restart = vanilla (new track from 0).
// Jingles (anything but track 0: invincibility, speed shoes, boss, game over, act clear) are never replaced by a swap; when a
// swap happens during one, the stage track resumes after it in the new period's version, at the position the stage music
// would have reached (the time spent in the jingle is added).
// Threading: the main thread does all of this inside LockAudioDevice(); the audio callback only reads the crossfade state
// and advances its progress counter. Nothing here creates a thread (the web build runs the same code).
// ---------------------------------------------------------------------------------------------------------------------
int tfMusicSync        = TF_MUSIC_CROSSFADE;
int tfMusicFadeMs      = 300;
char tfMusicSyncCfg[0x20] = "crossfade";
int tfMusicFadeMsCfg   = 300;

static int tfPendingTrack = -1;
static double tfSeekSec   = -1;    // request for the next LoadMusic: start at this time offset (mapped into the new track)
static bool tfXfWant      = false; // request for the next LoadMusic: crossfade from the stream that is playing now
static bool tfJingleSwap  = false; // a swap happened while a jingle was playing
static struct {
    bool valid;
    double sec;
    Uint32 ticks;
} tfResume; // stage-track position when the current jingle started
static char tfCurFile[0x40]; // file of the stream that is currently active
static struct {
    bool active, finished, eof;
    int slot;
    long long done, total;
} tfXf = { false, false, false, 0, 0, 0 };
static bool tfSfxMute = false;
static bool tfSfxMuteKeepWarp = false; // RSDK_SFX_MUTE=2: mute the game's sound effects but keep the warpstrip slice (#47 test aid)
static float tfGainA = 1.0f, tfGainB = 1.0f; // gain ramp applied to the active stream for the current mix chunk
static struct { // what the last LoadMusic did (for the swap log line)
    double seekedSec, seekMs, loadMs, newSec;
    long long seekedSmp;
    long long total;
    unsigned loop;
    bool seeked;
} tfLast;

static FILE *tfDump           = NULL;
static bool tfDumpTried       = false;
static long long tfDumpFrames = 0;

static inline double MusNowMs() { return SDL_GetPerformanceCounter() * 1000.0 / SDL_GetPerformanceFrequency(); }

void TF_MusicInitSettings()
{
    int mode = !strcasecmp(tfMusicSyncCfg, "restart") ? TF_MUSIC_RESTART : !strcasecmp(tfMusicSyncCfg, "seek") ? TF_MUSIC_SEEK : TF_MUSIC_CROSSFADE;
    const char *e = getenv("RSDK_MUSIC_SYNC");
    if (e)
        mode = !strcasecmp(e, "restart") ? TF_MUSIC_RESTART : !strcasecmp(e, "seek") ? TF_MUSIC_SEEK : TF_MUSIC_CROSSFADE;
    tfMusicSync   = mode;
    tfMusicFadeMs = tfMusicFadeMsCfg;
    e             = getenv("RSDK_MUSIC_FADE_MS");
    if (e)
        tfMusicFadeMs = atoi(e);
    if (tfMusicFadeMs < 0)
        tfMusicFadeMs = 0;
    if (tfMusicFadeMs > 5000)
        tfMusicFadeMs = 5000;
    e = getenv("RSDK_SFX_MUTE"); // test aid: 1 = mix no sound effects, so an audio dump contains only music
    tfSfxMute = e && atoi(e);
    tfSfxMuteKeepWarp = e && atoi(e) == 2;
    if (tfSwapOn)
        printf("TF: music sync: %s (fade %d ms)\n", mode == TF_MUSIC_RESTART ? "restart" : mode == TF_MUSIC_SEEK ? "seek" : "crossfade", tfMusicFadeMs);
}

// Play position of the active stream in seconds: decoder position minus the audio still queued in the SDL stream (the part the
// decoder has produced but the mixer has not consumed yet). Caller holds the audio lock.
static bool TF_MusicNowSec(double &sec)
{
    if (!streamInfoPtr || !streamFilePtr || !streamFilePtr->buffer || !streamInfoPtr->loaded || !streamInfoPtr->vorbisFile.vi)
        return false;
    OggVorbis_File *vf = &streamInfoPtr->vorbisFile;
    double rate        = (double)vf->vi->rate;
    double lead        = 0;
#if RETRO_USING_SDL2
    if (streamInfoPtr->stream && audioDeviceFormat.freq && audioDeviceFormat.channels)
        lead = (double)SDL_AudioStreamAvailable(streamInfoPtr->stream) / (audioDeviceFormat.channels * 2) / audioDeviceFormat.freq;
#endif
    sec = (double)ov_pcm_tell(vf) / rate - lead;
    if (sec < 0) { // the decoder has just wrapped around the loop point: the queued tail belongs to the end of the track
        if (streamInfoPtr->trackLoop) {
            double len = (double)ov_pcm_total(vf, -1) / rate;
            sec += len - (double)streamInfoPtr->loopPoint / rate;
        }
        if (sec < 0)
            sec = 0;
    }
    return true;
}

static ogg_int64_t TF_MusicMapPos(double sec, OggVorbis_File *vf, bool loop, uint loopPoint)
{
    ogg_int64_t n = ov_pcm_total(vf, -1);
    ogg_int64_t p = (ogg_int64_t)(sec * vf->vi->rate + 0.5);
    if (p < 0)
        p = 0;
    if (n > 0 && p >= n) {
        if (loop && loopPoint < n)
            p = loopPoint + (p - loopPoint) % (n - loopPoint);
        else
            p = 0;
    }
    return p;
}

static void TF_MusicFreeSlot(int i)
{
    LockAudioDevice();
#if RETRO_USING_SDL2
    if (streamInfo[i].stream)
        SDL_FreeAudioStream(streamInfo[i].stream);
    streamInfo[i].stream = nullptr;
#endif
    ov_clear(&streamInfo[i].vorbisFile);
    if (streamFile[i].buffer && !TF_MusicRelease(streamFile[i].buffer))
        free(streamFile[i].buffer);
    streamFile[i].buffer   = NULL;
    streamFile[i].fileSize = 0;
    streamInfo[i].loaded   = false;
    UnlockAudioDevice();
}

#if RETRO_USING_SDL2
// The old stream during a crossfade: decoded and mixed like the main one, with its own gain ramp (audio thread)
static void TF_MusicMixFade(Sint32 *dst, size_t bytes_wanted, float g0, float g1)
{
    StreamInfo *si = &streamInfo[tfXf.slot];
    if (tfXf.eof || !si->stream || !si->loaded)
        return;
    while (SDL_AudioStreamAvailable(si->stream) < bytes_wanted) {
        long n = ov_read(&si->vorbisFile, (char *)si->buffer, sizeof(si->buffer), 0, 2, 1, &si->vorbBitstream);
        if (n == 0) {
            if (si->trackLoop) {
                ov_pcm_seek(&si->vorbisFile, si->loopPoint);
                continue;
            }
            tfXf.eof = true;
            break;
        }
        if (n < 0 || SDL_AudioStreamPut(si->stream, si->buffer, (int)n) == -1) {
            tfXf.eof = true;
            break;
        }
    }
    int got = SDL_AudioStreamGet(si->stream, si->buffer, (int)bytes_wanted);
    if (got > 0) {
        int cnt = got / (int)sizeof(Sint16);
        for (int i = 0; i < cnt; ++i)
            si->buffer[i] = (Sint16)(si->buffer[i] * (g0 + (g1 - g0) * i / cnt));
        ProcessAudioMixing(dst, si->buffer, cnt, (bgmVolume * masterVolume) / MAX_VOLUME, 0);
    }
}
#endif

void TF_MusicStageLoad()
{
    tfPendingTrack = -1;
    tfSeekSec      = -1;
    tfXfWant       = false;
    tfJingleSwap   = false;
    tfResume.valid = false;
}

// ---- warpstrip sound (#47) ----
// The warpstrip transition plays the start of the vanilla time-warp sound effect (the global SFX the Time Warp object plays,
// Scripts/Global/TimeWarp.txt: PlaySfx(SFX_G_TIMEWARP)), which the engine has already loaded from the player's Data.rsdk with the
// other global sounds. Only a short slice is used (full volume, then a fade to silence) and it is mixed on its own voice, so it
// takes none of the game's four SFX channels and never touches the music (the stage track keeps playing, the swap's music sync
// works as usual). The slice is copied out of the loaded sound once per play; nothing is written anywhere.
bool tfWarpSoundCfg = true;
static struct {
    Sint16 *buf; // the slice (interleaved, device format)
    size_t pos, end, fadeStart;
    bool on;
} tfWarpSnd = { NULL, 0, 0, 0, false };
static SDL_atomic_t tfWarpSndDone; // set by the callback when the slice ran out
static int tfWarpSndId = -2;       // -2 = not looked up yet, -1 = not in the game data
static double tfWarpSndMs = 0;

static int TF_WarpSoundFind()
{
    if (tfWarpSndId != -2 && (tfWarpSndId < 0 || sfxList[tfWarpSndId].loaded))
        return tfWarpSndId;
    tfWarpSndId = -1;
    for (int i = 0; i < globalSFXCount && i < SFX_COUNT; ++i) {
        if (!sfxList[i].loaded || !sfxList[i].buffer)
            continue;
        char low[0x40];
        int n = 0;
        for (; sfxList[i].name[n] && n < 0x3F; ++n) low[n] = (char)tolower((unsigned char)sfxList[i].name[n]);
        low[n] = 0;
        if (strstr(low, "timewarp")) {
            tfWarpSndId = i;
            break;
        }
    }
    return tfWarpSndId;
}

bool TF_WarpSoundPlay(int ms, int fadeMs)
{
#if RETRO_USING_SDL1 || RETRO_USING_SDL2
    bool want     = tfWarpSoundCfg;
    const char *e = getenv("RSDK_WARPSTRIP_SOUND");
    if (e && *e)
        want = atoi(e) != 0;
    if (!want || !audioEnabled || !audioDeviceFormat.freq)
        return false;
    int id = TF_WarpSoundFind();
    if (id < 0) {
        static bool said = false;
        if (!said)
            printf("TF: warpstrip sound: no time-warp sound in the game data (no global SFX named *TimeWarp*), silent\n");
        said = true;
        return false;
    }
    const size_t ch = audioDeviceFormat.channels ? audioDeviceFormat.channels : 2;
    size_t len      = (size_t)audioDeviceFormat.freq * ms / 1000 * ch;
    if (len > sfxList[id].length)
        len = sfxList[id].length;
    size_t fade = (size_t)audioDeviceFormat.freq * fadeMs / 1000 * ch;
    if (fade > len)
        fade = len;
    Sint16 *buf = (Sint16 *)malloc(len * sizeof(Sint16) + 1);
    if (!buf)
        return false;
    memcpy(buf, sfxList[id].buffer, len * sizeof(Sint16));
    Sint16 *old;
    long long at;
    {
        AudioLock lock; // #29: scoped
        old                 = tfWarpSnd.buf;
        tfWarpSnd.buf       = buf;
        tfWarpSnd.pos       = 0;
        tfWarpSnd.end       = len;
        tfWarpSnd.fadeStart = len - fade;
        tfWarpSnd.on        = true;
        SDL_AtomicSet(&tfWarpSndDone, 0);
        at = tfDumpFrames;
    }
    free(old);
    tfWarpSndMs = MusNowMs();
    printf("TF: warpstrip sound: %s (global sfx %d, %d ms of it) slice %d ms, fade-out %d ms, music %s audio_frame=%lld\n", sfxList[id].name, id,
           (int)(sfxList[id].length / ch * 1000 / audioDeviceFormat.freq), (int)(len / ch * 1000 / audioDeviceFormat.freq),
           (int)(fade / ch * 1000 / audioDeviceFormat.freq),
           musicStatus == MUSIC_PLAYING ? "playing" : musicStatus == MUSIC_PAUSED ? "paused" : musicStatus == MUSIC_STOPPED ? "stopped" : "loading", at);
    return true;
#else
    (void)ms;
    (void)fadeMs;
    return false;
#endif
}

// ---- jump sound (#60) ----
// [TimeFlash] JumpSound=cd|classic|hybrid (env RSDK_TF_JUMPSOUND). cd = the game's own Global/Jump.wav from the player's data;
// classic ("Sonic 3 style") and hybrid are TimeFlash's own synthesized sounds (tools/gen-jump.py), shipped in the mod as
// Data/SoundFX/Global/JumpClassic.wav / JumpHybrid.wav. They are loaded into the jump's global SFX slot (found by its name in
// GameConfig, so every script that plays SFX_G_JUMP / SfxName[Jump] - Sonic, Tails, the special stage, flippers, spin
// platforms - gets the same sound), and Jump.wav is loaded back for cd. The slot's buffer is replaced on the main thread:
// a channel still playing the old sound is stopped under the audio lock first, then the old buffer is freed.
int tfJumpSound = TF_JUMP_CD, tfJumpSoundCfg = TF_JUMP_CD;
static const char *tfJumpNames[TF_JUMP_COUNT] = { "cd", "classic", "hybrid" };
static const char *tfJumpFiles[TF_JUMP_COUNT] = { "Global/Jump.wav", "Global/JumpClassic.wav", "Global/JumpHybrid.wav" };
static int tfJumpSlot   = -1; // the global SFX slot GameConfig loads Global/Jump.wav into (-1 = none / not loaded yet)
static int tfJumpLoaded = TF_JUMP_CD; // what the slot holds now

const char *TF_JumpSoundName(int js) { return js >= 0 && js < TF_JUMP_COUNT ? tfJumpNames[js] : "?"; }

int TF_JumpSoundFromName(const char *name)
{
    if (!name)
        return -1;
    for (int j = 0; j < TF_JUMP_COUNT; ++j)
        if (!strcasecmp(name, tfJumpNames[j]))
            return j;
    if (name[0] >= '0' && name[0] < '0' + TF_JUMP_COUNT && !name[1])
        return name[0] - '0';
    return -1;
}

void TF_JumpSoundInitSettings()
{
    const char *e = getenv("RSDK_TF_JUMPSOUND");
    int js        = TF_JumpSoundFromName(e && *e ? e : NULL);
    tfJumpSound   = js >= 0 ? js : (tfJumpSoundCfg >= 0 && tfJumpSoundCfg < TF_JUMP_COUNT ? tfJumpSoundCfg : TF_JUMP_CD);
    printf("TF: jump sound %s\n", tfJumpNames[tfJumpSound]);
    const char *ev = getenv("RSDK_TF_JUMPVOLUME");
    int jv         = ev && *ev ? atoi(ev) : tfJumpVolumeCfg;
    tfJumpVolume   = jv >= 1 && jv <= 100 ? jv : 100;
    if (tfJumpVolume != 100)
        printf("TF: jump volume %d%%\n", tfJumpVolume);
    TF_JumpSoundApply(); // no-op before the global SFX are loaded (LoadGlobalSfx calls TF_JumpSoundGlobalsLoaded)
}

void TF_JumpSoundGlobalsLoaded()
{
    // LoadGlobalSfx just loaded GameConfig's sounds: find the jump slot again, it holds the game's own sound now
    tfJumpSlot   = -1;
    tfJumpLoaded = TF_JUMP_CD;
    for (int i = 0; i < globalSFXCount && i < SFX_COUNT; ++i)
        if (sfxList[i].loaded && !strcasecmp(sfxList[i].name, tfJumpFiles[TF_JUMP_CD])) {
            tfJumpSlot = i;
            break;
        }
    if (tfJumpSlot < 0)
        printf("TF: jump sound: no %s in the global sounds, JumpSound has no effect\n", tfJumpFiles[TF_JUMP_CD]);
    TF_JumpSoundApply();
}

void TF_JumpSoundApply()
{
    if (tfJumpSlot < 0 || !audioEnabled || tfJumpLoaded == tfJumpSound)
        return;
    const int slot = tfJumpSlot;
    SFXInfo old    = sfxList[slot];
    int stopped    = 0;
    {
        // the audio callback reads sfxList[id] only for a channel playing id (to loop it), so with none left the slot is the
        // main thread's alone (PlaySfx runs here too)
        AudioLock lock;
        for (int c = 0; c < CHANNEL_COUNT; ++c)
            if (sfxChannels[c].sfxID == slot) {
                MEM_ZERO(sfxChannels[c]);
                sfxChannels[c].sfxID = -1;
                ++stopped;
            }
    }
    char path[0x40];
    StrCopy(path, tfJumpFiles[tfJumpSound]);
    sfxList[slot].loaded = false;
    sfxList[slot].buffer = NULL;
    LoadSfx(path, slot);
    if (!sfxList[slot].loaded || !sfxList[slot].buffer) {
        sfxList[slot] = old; // keep what was there
        printf("TF: jump sound %s: could not load Data/SoundFX/%s, keeping %s\n", tfJumpNames[tfJumpSound], path, old.name);
        return;
    }
    free(old.buffer);
    tfJumpLoaded = tfJumpSound;
    const size_t ch = audioDeviceFormat.channels ? audioDeviceFormat.channels : 2;
    printf("TF: jump sound %s: global sfx %d <- Data/SoundFX/%s (%d ms)%s\n", tfJumpNames[tfJumpSound], slot, path,
           audioDeviceFormat.freq ? (int)(sfxList[slot].length / ch * 1000 / audioDeviceFormat.freq) : 0,
           stopped ? ", stopped the jump that was playing" : "");
}

// [TimeFlash] JumpVolume=1-100 (#69, #77: the pick lists offer 100 / 50 / 20, env RSDK_TF_JUMPVOLUME): the jump's slot is mixed at that share of the SFX volume,
// whichever sound the slot holds (Sonic CD's, Sonic 3 style or hybrid). Applied per channel at mix time, so it is live.
int tfJumpVolume = 100, tfJumpVolumeCfg = 100;
const int tfJumpVolumes[TF_JUMPVOL_COUNT] = { 100, 50, 20 };

int TF_JumpVolumeIndex(int pct)
{
    for (int i = 0; i < TF_JUMPVOL_COUNT; ++i)
        if (tfJumpVolumes[i] == pct)
            return i;
    return -1;
}

void TF_SetJumpVolume(int pct, bool notice)
{
    if (pct < 1 || pct > 100)
        return;
    tfJumpVolume = tfJumpVolumeCfg = pct;
    printf("TF: jump volume %d%%\n", pct);
    if (notice) {
        char n[0x30];
        snprintf(n, sizeof(n), pct == 100 ? "JUMP VOLUME: FULL" : "JUMP VOLUME: %d%%", pct);
        TF_Notice(n);
    }
}

static inline int TF_SfxMixVolume(int sfxID)
{
    return sfxID >= 0 && sfxID == tfJumpSlot && tfJumpVolume < 100 ? sfxVolume * tfJumpVolume / 100 : sfxVolume;
}

void TF_SetJumpSound(int js)
{
    if (js < 0 || js >= TF_JUMP_COUNT)
        return;
    tfJumpSound = tfJumpSoundCfg = js;
    TF_JumpSoundApply();
    TF_Notice(js == TF_JUMP_CD ? "JUMP SOUND: SONIC CD" : js == TF_JUMP_CLASSIC ? "JUMP SOUND: SONIC 3 STYLE" : "JUMP SOUND: HYBRID");
}

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
// audio callback: mix the slice (sfx volume), full gain, then a quadratic fade to silence
static void TF_WarpSoundMix(Sint32 *dst, size_t samples)
{
    if (!tfWarpSnd.on || !tfWarpSnd.buf)
        return;
    const bool mute = tfSfxMute && !tfSfxMuteKeepWarp;
    const int vol   = sfxVolume > MAX_VOLUME ? MAX_VOLUME : sfxVolume;
    const float fl  = (float)(tfWarpSnd.end - tfWarpSnd.fadeStart);
    for (size_t i = 0; i < samples && tfWarpSnd.pos < tfWarpSnd.end; ++i, ++tfWarpSnd.pos) {
        if (mute || !vol)
            continue;
        float g = vol * (0.85f / MAX_VOLUME); // a little under the game's own sounds
        if (tfWarpSnd.pos >= tfWarpSnd.fadeStart && fl > 0) {
            float a = (tfWarpSnd.pos - tfWarpSnd.fadeStart) / fl;
            g *= (1 - a) * (1 - a);
        }
        dst[i] += (Sint32)(tfWarpSnd.buf[tfWarpSnd.pos] * g);
    }
    if (tfWarpSnd.pos >= tfWarpSnd.end) {
        tfWarpSnd.on = false;
        SDL_AtomicSet(&tfWarpSndDone, 1);
    }
}
#endif

void TF_MusicService()
{
    if (SDL_AtomicGet(&tfWarpSndDone)) {
        SDL_AtomicSet(&tfWarpSndDone, 0);
        printf("TF: warpstrip sound finished after %.0f ms, music %s (track %d)\n", MusNowMs() - tfWarpSndMs,
               musicStatus == MUSIC_PLAYING ? "playing" : musicStatus == MUSIC_PAUSED ? "paused" : musicStatus == MUSIC_STOPPED ? "stopped" : "loading",
               trackID);
    }
    if (tfXf.finished) {
        LockAudioDevice();
        if (tfXf.finished) {
            tfXf.finished = false;
            if (!tfXf.active)
                TF_MusicFreeSlot(tfXf.slot);
        }
        UnlockAudioDevice();
    }
}

// ---- audio watchdog (#29), log only ----
// Every LockAudioDevice() runs on the main thread, and no frame starts inside one, so a non-zero depth here is a leaked lock:
// the audio callback can never take the device mutex again (silence while the game runs on). The callback also bumps a
// heartbeat; when the device should be playing and no callback has run for TF_AUDIO_STALL_MS of frames that did run, that is
// logged as an audio stall (also catches a device that stopped or a callback stuck inside the mixer). Frames that come after a
// long gap (app in the background, Android blocks the engine thread on pause) restart the measurement. Nothing is reported
// before the first callback (a browser starts audio only after the first click).
int tfAudioLockDepth = 0;
static SDL_atomic_t tfCbCount;   // callbacks started
static SDL_atomic_t tfCbBusy;    // 1 while the callback runs
#define TF_AUDIO_STALL_MS (1000)

void TF_AudioWatch()
{
    static int lastDepth = 0, lastCb = -1;
    static Uint32 lastCbTicks = 0, lastFrameTicks = 0;
    static bool stalled = false;
    if (tfAudioLockDepth != lastDepth) {
        if (tfAudioLockDepth)
            printf("TF: audio lock leak: depth %d at the start of a frame (an audio lock was not released; the audio callback is blocked)\n",
                   tfAudioLockDepth);
        lastDepth = tfAudioLockDepth;
    }
    if (!audioEnabled)
        return;
    Uint32 now = SDL_GetTicks();
    int cb     = SDL_AtomicGet(&tfCbCount);
    bool gap   = lastFrameTicks && now - lastFrameTicks > 500;
    lastFrameTicks = now;
    if (cb != lastCb || lastCb < 0 || gap) {
        if (stalled && cb != lastCb)
            printf("TF: audio resumed after %u ms without a callback\n", now - lastCbTicks);
        if (cb != lastCb || gap)
            stalled = false;
        lastCb      = cb;
        lastCbTicks = now;
        return;
    }
#if RETRO_USING_SDL2
    if (!stalled && cb > 0 && now - lastCbTicks > TF_AUDIO_STALL_MS && SDL_GetAudioDeviceStatus(audioDevice) == SDL_AUDIO_PLAYING) {
        stalled = true;
        printf("TF: audio stall: no audio callback for %u ms (lock depth %d, callback %s, %d callbacks so far, driver %s)\n", now - lastCbTicks,
               tfAudioLockDepth, SDL_AtomicGet(&tfCbBusy) ? "stuck inside the mixer" : "not called", cb, SDL_GetCurrentAudioDriver());
        fflush(stdout);
    }
#endif
}

void TF_AudioDumpClose()
{
    if (tfDump) {
        fclose(tfDump);
        tfDump = NULL;
    }
}

static void TF_AudioDumpHeader()
{
    unsigned dataBytes = (unsigned)(tfDumpFrames * 4);
    unsigned freq      = audioDeviceFormat.freq;
    unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0 };
    unsigned riff      = 36 + dataBytes, br = freq * 4;
    memcpy(h + 4, &riff, 4);
    memcpy(h + 24, &freq, 4);
    memcpy(h + 28, &br, 4);
    memcpy(h + 40, &dataBytes, 4);
    long pos = ftell(tfDump);
    fseek(tfDump, 0, SEEK_SET);
    fwrite(h, 1, 44, tfDump);
    fseek(tfDump, pos, SEEK_SET);
    fflush(tfDump);
}

// RSDK_AUDIO_DUMP=path: tap of the final mixed output (what is handed to the device), stereo s16 WAV
static void TF_AudioDumpWrite(const Sint16 *buf, size_t samples)
{
    if (!tfDump) {
        if (tfDumpTried)
            return;
        tfDumpTried     = true;
        const char *path = getenv("RSDK_AUDIO_DUMP");
        if (!path || !path[0] || audioDeviceFormat.format != AUDIO_S16SYS || audioDeviceFormat.channels != 2)
            return;
        tfDump = fopen(path, "wb");
        if (!tfDump)
            return;
        unsigned char zero[44] = { 0 };
        fwrite(zero, 1, 44, tfDump);
        printf("TF: audio dump -> %s (%d Hz)\n", path, audioDeviceFormat.freq);
    }
    fwrite(buf, sizeof(Sint16), samples, tfDump);
    tfDumpFrames += samples / 2;
}
#endif

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
SDL_AudioSpec audioDeviceFormat;

#if RETRO_USING_SDL2
SDL_AudioDeviceID audioDevice;
SDL_AudioStream *ogv_stream;
#endif

#define AUDIO_FREQUENCY (44100)
#define AUDIO_FORMAT    (AUDIO_S16SYS) /**< Signed 16-bit samples */
#define AUDIO_SAMPLES   (0x800)
#define AUDIO_CHANNELS  (2)

#define ADJUST_VOLUME(s, v) (s = (s * v) / MAX_VOLUME)
#endif

int InitAudioPlayback()
{
    StopAllSfx(); //"init"
#if RETRO_USING_SDL1 || RETRO_USING_SDL2
    SDL_AudioSpec want;
    want.freq     = AUDIO_FREQUENCY;
    want.format   = AUDIO_FORMAT;
    want.samples  = AUDIO_SAMPLES;
    want.channels = AUDIO_CHANNELS;
    want.callback = ProcessAudioPlayback;

#if RETRO_USING_SDL2
    if ((audioDevice = SDL_OpenAudioDevice(nullptr, 0, &want, &audioDeviceFormat, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE)) > 0) {
        audioEnabled = true;
        SDL_PauseAudioDevice(audioDevice, 0);
        PrintLog("Opened audio device: %d", audioDevice);
#if !RETRO_USE_ORIGINAL_CODE
        printf("Audio: opened device %d: %d Hz, %d ch, format 0x%x, %d samples\n", (int)audioDevice, audioDeviceFormat.freq, audioDeviceFormat.channels,
               audioDeviceFormat.format, audioDeviceFormat.samples);
#endif
    }
    else {
        PrintLog("Unable to open audio device: %s", SDL_GetError());
#if !RETRO_USE_ORIGINAL_CODE
        printf("Audio: unable to open audio device: %s\n", SDL_GetError());
#endif
        audioEnabled = false;
        return true; // no audio but game wont crash now
    }

    // Init video sound stuff
    // TODO: Unfortunately, we're assuming that video sound is stereo at 48000Hz.
    // This is true of every .ogv file in the game (the Steam version, at least),
    // but it would be nice to make this dynamic. Unfortunately, THEORAPLAY's API
    // makes this awkward.
    ogv_stream = SDL_NewAudioStream(AUDIO_F32SYS, 2, 48000, audioDeviceFormat.format, audioDeviceFormat.channels, audioDeviceFormat.freq);
    if (!ogv_stream) {
        PrintLog("Failed to create stream: %s", SDL_GetError());
        SDL_CloseAudioDevice(audioDevice);
        audioEnabled = false;
        return true; // no audio but game wont crash now
    }
#elif RETRO_USING_SDL1
    if (SDL_OpenAudio(&want, &audioDeviceFormat) == 0) {
        audioEnabled = true;
        SDL_PauseAudio(0);
    }
    else {
        PrintLog("Unable to open audio device: %s", SDL_GetError());
        audioEnabled = false;
        return true; // no audio but game wont crash now
    }
#endif // !RETRO_USING_SDL1

#endif

    LoadGlobalSfx();

    return true;
}

void LoadGlobalSfx()
{
    FileInfo info;
    FileInfo infoStore;
    char strBuffer[0x100];
    byte fileBuffer = 0;
    int fileBuffer2 = 0;

    globalSFXCount = 0;

    if (LoadFile("Data/Game/GameConfig.bin", &info)) {
        infoStore = info;

        FileRead(&fileBuffer, 1);
        FileRead(strBuffer, fileBuffer);
        strBuffer[fileBuffer] = 0;

        FileRead(&fileBuffer, 1);
        FileRead(&strBuffer, fileBuffer); // Load 'Data'
        strBuffer[fileBuffer] = 0;

        FileRead(&fileBuffer, 1);
        FileRead(strBuffer, fileBuffer);
        strBuffer[fileBuffer] = 0;

        // Read Obect Names
        byte objectCount = 0;
        FileRead(&objectCount, 1);
        for (byte o = 0; o < objectCount; ++o) {
            FileRead(&fileBuffer, 1);
            FileRead(strBuffer, fileBuffer);
            strBuffer[fileBuffer] = 0;
        }

        // Read Script Paths
        for (byte s = 0; s < objectCount; ++s) {
            FileRead(&fileBuffer, 1);
            FileRead(strBuffer, fileBuffer);
            strBuffer[fileBuffer] = 0;
        }

        byte varCnt = 0;
        FileRead(&varCnt, 1);
        for (byte v = 0; v < varCnt; ++v) {
            FileRead(&fileBuffer, 1);
            FileRead(strBuffer, fileBuffer);
            strBuffer[fileBuffer] = 0;

            // Read Variable Value
            FileRead(&fileBuffer2, 4);
        }

        // Read SFX
        FileRead(&fileBuffer, 1);
        globalSFXCount = fileBuffer;
        for (byte s = 0; s < globalSFXCount; ++s) {
            FileRead(&fileBuffer, 1);
            FileRead(strBuffer, fileBuffer);
            strBuffer[fileBuffer] = 0;

            GetFileInfo(&infoStore);
            CloseFile();
            LoadSfx(strBuffer, s);
            SetFileInfo(&infoStore);

#if RETRO_USE_MOD_LOADER
            SetSfxName(strBuffer, s, true);
#endif
        }

        CloseFile();

#if RETRO_USE_MOD_LOADER
        Engine.LoadXMLSoundFX();
#endif
    }

#if !RETRO_USE_ORIGINAL_CODE
    TF_JumpSoundGlobalsLoaded(); // #60: JumpSound picks what the jump's slot holds
#endif

    // sfxDataPosStage = sfxDataPos;
    nextChannelPos = 0;
    for (int i = 0; i < CHANNEL_COUNT; ++i) sfxChannels[i].sfxID = -1;
}

size_t readVorbis(void *mem, size_t size, size_t nmemb, void *ptr)
{
    StreamFile *file = (StreamFile *)ptr;

    size_t n = size * nmemb;
    if (size * nmemb > file->fileSize - file->filePos)
        n = file->fileSize - file->filePos;

    if (n) {
        memcpy(mem, &file->buffer[file->filePos], n);
        file->filePos += n;
    }
    return n;
}
int seekVorbis(void *ptr, ogg_int64_t offset, int whence)
{
    StreamFile *file = (StreamFile *)ptr;

    switch (whence) {
        case SEEK_SET: whence = 0; break;
        case SEEK_CUR: whence = file->filePos; break;
        case SEEK_END: whence = file->fileSize; break;
        default: break;
    }
    file->filePos = (int)(whence + offset);
    return 0;
}
long tellVorbis(void *ptr)
{
    StreamFile *file = (StreamFile *)ptr;
    return file->filePos;
}
int closeVorbis(void *ptr) { return 1; }

void ProcessMusicStream(Sint32 *stream, size_t bytes_wanted)
{
    if (!streamFilePtr || !streamInfoPtr)
        return;
    if (!streamFilePtr->fileSize)
        return;
    switch (musicStatus) {
        case MUSIC_READY:
        case MUSIC_PLAYING: {
#if RETRO_USING_SDL2
            while (musicStatus == MUSIC_PLAYING && SDL_AudioStreamAvailable(streamInfoPtr->stream) < bytes_wanted) {
                // We need more samples: get some
                long bytes_read = ov_read(&streamInfoPtr->vorbisFile, (char *)streamInfoPtr->buffer, sizeof(streamInfoPtr->buffer), 0, 2, 1,
                                          &streamInfoPtr->vorbBitstream);

                if (bytes_read == 0) {
                    // We've reached the end of the file
                    if (streamInfoPtr->trackLoop) {
                        ov_pcm_seek(&streamInfoPtr->vorbisFile, streamInfoPtr->loopPoint);
                        continue;
                    }
                    else {
                        musicStatus = MUSIC_STOPPED;
                        break;
                    }
                }

                if (musicStatus != MUSIC_PLAYING || SDL_AudioStreamPut(streamInfoPtr->stream, streamInfoPtr->buffer, (int)bytes_read) == -1)
                    return;
            }

            // Now that we know there are enough samples, read them and mix them
            int bytes_done = SDL_AudioStreamGet(streamInfoPtr->stream, streamInfoPtr->buffer, (int)bytes_wanted);
            if (bytes_done == -1) {
                return;
            }
            if (bytes_done != 0) {
#if !RETRO_USE_ORIGINAL_CODE
                if (tfGainA != 1.0f || tfGainB != 1.0f) { // crossfade: fade-in ramp over this chunk
                    int cnt = bytes_done / (int)sizeof(Sint16);
                    for (int i = 0; i < cnt; ++i)
                        streamInfoPtr->buffer[i] = (Sint16)(streamInfoPtr->buffer[i] * (tfGainA + (tfGainB - tfGainA) * i / cnt));
                }
#endif
                ProcessAudioMixing(stream, streamInfoPtr->buffer, bytes_done / sizeof(Sint16), (bgmVolume * masterVolume) / MAX_VOLUME, 0);
            }
#endif

#if RETRO_USING_SDL1
            size_t bytes_gotten = 0;
            byte *buffer        = (byte *)malloc(bytes_wanted);
            memset(buffer, 0, bytes_wanted);
            while (bytes_gotten < bytes_wanted) {
                // We need more samples: get some
                long bytes_read = ov_read(&streamInfoPtr->vorbisFile, (char *)streamInfoPtr->buffer,
                                          sizeof(streamInfoPtr->buffer) > (bytes_wanted - bytes_gotten) ? (bytes_wanted - bytes_gotten)
                                                                                                        : sizeof(streamInfoPtr->buffer),
                                          0, 2, 1, &streamInfoPtr->vorbBitstream);

                if (bytes_read == 0) {
                    // We've reached the end of the file
                    if (streamInfoPtr->trackLoop) {
                        ov_pcm_seek(&streamInfoPtr->vorbisFile, streamInfoPtr->loopPoint);
                        continue;
                    }
                    else {
                        musicStatus = MUSIC_STOPPED;
                        break;
                    }
                }

                if (bytes_read > 0) {
                    memcpy(buffer + bytes_gotten, streamInfoPtr->buffer, bytes_read);
                    bytes_gotten += bytes_read;
                }
                else {
                    PrintLog("Music read error: vorbis error: %d", bytes_read);
                }
            }

            if (bytes_gotten > 0) {
                SDL_AudioCVT convert;
                MEM_ZERO(convert);
                int cvtResult = SDL_BuildAudioCVT(&convert, streamInfoPtr->spec.format, streamInfoPtr->spec.channels, streamInfoPtr->spec.freq,
                                                  audioDeviceFormat.format, audioDeviceFormat.channels, audioDeviceFormat.freq);
                if (cvtResult == 0) {
                    if (convert.len_mult > 0) {
                        convert.buf = (byte *)malloc(bytes_gotten * convert.len_mult);
                        convert.len = bytes_gotten;
                        memcpy(convert.buf, buffer, bytes_gotten);
                        SDL_ConvertAudio(&convert);
                    }
                }

                if (cvtResult == 0)
                    ProcessAudioMixing(stream, (const Sint16 *)convert.buf, bytes_gotten / sizeof(Sint16), (bgmVolume * masterVolume) / MAX_VOLUME,
                                       0);

                if (convert.len > 0 && convert.buf)
                    free(convert.buf);
            }
            if (bytes_wanted > 0)
                free(buffer);
#endif
            break;
        }
        case MUSIC_STOPPED:
        case MUSIC_PAUSED:
        case MUSIC_LOADING:
            // dont play
            break;
    }
}

void ProcessAudioPlayback(void *userdata, Uint8 *stream, int len)
{
    (void)userdata; // Unused

#if !RETRO_USE_ORIGINAL_CODE
    SDL_AtomicIncRef(&tfCbCount);
    SDL_AtomicSet(&tfCbBusy, 1);
    struct BusyEnd {
        ~BusyEnd() { SDL_AtomicSet(&tfCbBusy, 0); }
    } busyEnd;
#endif

    if (!audioEnabled)
        return;

    Sint16 *output_buffer = (Sint16 *)stream;

    size_t samples_remaining = (size_t)len / sizeof(Sint16);
    while (samples_remaining != 0) {
        Sint32 mix_buffer[MIX_BUFFER_SAMPLES];
        memset(mix_buffer, 0, sizeof(mix_buffer));

        const size_t samples_to_do = (samples_remaining < MIX_BUFFER_SAMPLES) ? samples_remaining : MIX_BUFFER_SAMPLES;

        // Mix music
#if !RETRO_USE_ORIGINAL_CODE && RETRO_USING_SDL2
        float xfOut0 = 0, xfOut1 = 0;
        bool xfOn    = tfXf.active;
        long long xfFrames = samples_to_do / 2;
        if (xfOn) {
            double t0 = tfXf.total ? (double)tfXf.done / tfXf.total : 1.0;
            double t1 = tfXf.total ? (double)(tfXf.done + xfFrames) / tfXf.total : 1.0;
            if (t0 > 1.0) t0 = 1.0;
            if (t1 > 1.0) t1 = 1.0;
            tfGainA = (float)sin(t0 * 1.5707963);
            tfGainB = (float)sin(t1 * 1.5707963);
            xfOut0  = (float)cos(t0 * 1.5707963);
            xfOut1  = (float)cos(t1 * 1.5707963);
        }
        else
            tfGainA = tfGainB = 1.0f;
#endif
        ProcessMusicStream(mix_buffer, samples_to_do * sizeof(Sint16));
#if !RETRO_USE_ORIGINAL_CODE && RETRO_USING_SDL2
        if (xfOn) {
            TF_MusicMixFade(mix_buffer, samples_to_do * sizeof(Sint16), xfOut0, xfOut1);
            tfXf.done += xfFrames;
            if (tfXf.done >= tfXf.total) {
                tfXf.active   = false;
                tfXf.finished = true; // the main thread frees the stream (TF_MusicService)
                tfGainA = tfGainB = 1.0f;
            }
        }
#endif

#if RETRO_USING_SDL2
        // Process music being played by a ogv video
        if (videoPlaying == 1) {
            // Fetch THEORAPLAY audio packets, and shove them into the SDL Audio Stream
            const size_t bytes_to_do = samples_to_do * sizeof(Sint16);

            const THEORAPLAY_AudioPacket *packet;

            while ((packet = THEORAPLAY_getAudio(videoDecoder)) != NULL) {
                SDL_AudioStreamPut(ogv_stream, packet->samples, packet->frames * sizeof(float) * 2); // 2 for stereo
                THEORAPLAY_freeAudio(packet);
            }

            Sint16 buffer[MIX_BUFFER_SAMPLES];

            // If we need more samples, assume we've reached the end of the file,
            // and flush the audio stream so we can get more. If we were wrong, and
            // there's still more file left, then there will be a gap in the audio. Sorry.
            if (SDL_AudioStreamAvailable(ogv_stream) < bytes_to_do)
                SDL_AudioStreamFlush(ogv_stream);

            // Fetch the converted audio data, which is ready for mixing.
            int get = SDL_AudioStreamGet(ogv_stream, buffer, (int)bytes_to_do);

            // Mix the converted audio data into the final output
            if (get != -1)
                ProcessAudioMixing(mix_buffer, buffer, get / sizeof(Sint16), bgmVolume, 0);
        }
        else {
            SDL_AudioStreamClear(ogv_stream); // Prevent leftover audio from playing at the start of the next video
        }
#endif

#if RETRO_USING_SDL1
        // Process music being played by a video
        // TODO: SDL1.2 lacks SDL_AudioStream so until someone finds good way to replicate that, I'm gonna leave this commented out
        /*if (videoPlaying) {
            // Fetch THEORAPLAY audio packets
            const size_t bytes_to_do = samples_to_do * sizeof(Sint16);
            size_t bytes_done        = 0;

            byte *vid_buffer             = (byte *)malloc(bytes_to_do);
            memset(vid_buffer, 0, bytes_to_do);

            const THEORAPLAY_AudioPacket *packet;

            while ((packet = THEORAPLAY_getAudio(videoDecoder)) != NULL) {
                int data_size = packet->frames * sizeof(float) * 2;
                if (bytes_done < bytes_to_do) {
                    memcpy(vid_buffer + bytes_done, packet->samples, data_size >= bytes_to_do ? bytes_to_do : data_size); // 2 for stereo
                    bytes_done += data_size >= bytes_to_do ? bytes_to_do : data_size;
                }
                THEORAPLAY_freeAudio(packet);
            }

            Sint16 convBuffer[MIX_BUFFER_SAMPLES];

            // If we need more samples, assume we've reached the end of the file,
            // and flush the audio stream so we can get more. If we were wrong, and
            // there's still more file left, then there will be a gap in the audio. Sorry.
            if (bytes_done < bytes_to_do) {
                memset(vid_buffer, 0, bytes_to_do);
            }

            if (bytes_done > 0) {
                SDL_AudioCVT convert;
                MEM_ZERO(convert);
                int cvtResult =
                    SDL_BuildAudioCVT(&convert, AUDIO_S16SYS, 2, 48000, audioDeviceFormat.format, audioDeviceFormat.channels, audioDeviceFormat.freq);
                if (cvtResult == 0) {
                    if (convert.len_mult > 0) {
                        convert.buf = (byte *)malloc(bytes_done * convert.len_mult);
                        convert.len = bytes_done;
                        memcpy(convert.buf, vid_buffer, bytes_done);
                        SDL_ConvertAudio(&convert);
                    }
                }

                if (cvtResult == 0)
                    ProcessAudioMixing(mix_buffer, (const Sint16 *)convert.buf, bytes_done / sizeof(Sint16), MAX_VOLUME, 0);

                if (convert.len > 0 && convert.buf)
                    free(convert.buf);
            }
        }*/
#endif

        // Mix SFX
        for (byte i = 0; i < CHANNEL_COUNT; ++i) {
            ChannelInfo *sfx = &sfxChannels[i];
            if (sfx == NULL)
                continue;

            if (sfx->sfxID < 0)
                continue;

            if (sfx->samplePtr) {
                Sint16 buffer[MIX_BUFFER_SAMPLES];

                size_t samples_done = 0;
                while (samples_done != samples_to_do) {
                    size_t sampleLen = (sfx->sampleLength < samples_to_do - samples_done) ? sfx->sampleLength : samples_to_do - samples_done;
                    memcpy(&buffer[samples_done], sfx->samplePtr, sampleLen * sizeof(Sint16));

                    samples_done += sampleLen;
                    sfx->samplePtr += sampleLen;
                    sfx->sampleLength -= sampleLen;

                    if (sfx->sampleLength == 0) {
                        if (sfx->loopSFX) {
                            sfx->samplePtr    = sfxList[sfx->sfxID].buffer;
                            sfx->sampleLength = sfxList[sfx->sfxID].length;
                        }
                        else {
                            MEM_ZEROP(sfx);
                            sfx->sfxID = -1;
                            break;
                        }
                    }
                }

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
#if !RETRO_USE_ORIGINAL_CODE
                if (!tfSfxMute)
#endif
                    ProcessAudioMixing(mix_buffer, buffer, (int)samples_done, TF_SfxMixVolume(sfx->sfxID), sfx->pan); // #69 jump volume
#endif
            }
        }

#if !RETRO_USE_ORIGINAL_CODE
        TF_WarpSoundMix(mix_buffer, samples_to_do); // #47
#endif

        // Clamp mixed samples back to 16-bit and write them to the output buffer
        for (size_t i = 0; i < sizeof(mix_buffer) / sizeof(*mix_buffer); ++i) {
            const Sint16 max_audioval = ((1 << (16 - 1)) - 1);
            const Sint16 min_audioval = -(1 << (16 - 1));

            const Sint32 sample = mix_buffer[i];

            if (sample > max_audioval)
                *output_buffer++ = max_audioval;
            else if (sample < min_audioval)
                *output_buffer++ = min_audioval;
            else
                *output_buffer++ = sample;
        }

#if !RETRO_USE_ORIGINAL_CODE
        TF_AudioDumpWrite(output_buffer - samples_to_do, samples_to_do);
#endif
        samples_remaining -= samples_to_do;
    }
#if !RETRO_USE_ORIGINAL_CODE
    if (tfDump)
        TF_AudioDumpHeader();
#endif
}

#if RETRO_USING_SDL1 || RETRO_USING_SDL2
void ProcessAudioMixing(Sint32 *dst, const Sint16 *src, int len, int volume, sbyte pan)
{
    if (volume == 0)
        return;

    if (volume > MAX_VOLUME)
        volume = MAX_VOLUME;

    float panL = 0;
    float panR = 0;
    int i      = 0;

    if (pan < 0) {
        panR = 1.0f - abs(pan / 100.0f);
        panL = 1.0f;
    }
    else if (pan > 0) {
        panL = 1.0f - abs(pan / 100.0f);
        panR = 1.0f;
    }

    while (len--) {
        Sint32 sample = *src++;
        ADJUST_VOLUME(sample, volume);

        if (pan != 0) {
            if ((i % 2) != 0) {
                sample *= panR;
            }
            else {
                sample *= panL;
            }
        }

        *dst++ += sample;

        i++;
    }
}
#endif

#if RETRO_USE_MOD_LOADER
char globalSfxNames[SFX_COUNT][0x40];
char stageSfxNames[SFX_COUNT][0x40];
void SetSfxName(const char *sfxName, int sfxID, bool global)
{
    char *sfxNamePtr = global ? globalSfxNames[sfxID] : stageSfxNames[sfxID];

    int sfxNamePos = 0;
    int sfxPtrPos  = 0;
    byte mode      = 0;
    while (sfxName[sfxNamePos]) {
        if (sfxName[sfxNamePos] == '.' && mode == 1)
            mode = 2;
        else if ((sfxName[sfxNamePos] == '/' || sfxName[sfxNamePos] == '\\') && !mode)
            mode = 1;
        else if (sfxName[sfxNamePos] != ' ' && mode == 1)
            sfxNamePtr[sfxPtrPos++] = sfxName[sfxNamePos];
        ++sfxNamePos;
    }
    sfxNamePtr[sfxPtrPos] = 0;
    PrintLog("Set %s SFX (%d) name to: %s", (global ? "Global" : "Stage"), sfxID, sfxNamePtr);
}
#endif

void LoadMusic()
{
    currentStreamIndex++;
    currentStreamIndex %= STREAMFILE_COUNT;

    LockAudioDevice();

#if !RETRO_USE_ORIGINAL_CODE
    double tfT0       = MusNowMs();
    int tfPrevIndex   = (currentStreamIndex + STREAMFILE_COUNT - 1) % STREAMFILE_COUNT;
    bool tfCanFade    = false;
    memset(&tfLast, 0, sizeof(tfLast));
#if RETRO_USING_SDL2
    // the stream that is playing now is the crossfade source; the slot about to be reused may still hold an older fade stream
    tfCanFade = tfXfWant && streamInfoPtr == &streamInfo[tfPrevIndex] && streamInfo[tfPrevIndex].loaded && streamInfo[tfPrevIndex].stream
                && tfMusicFadeMs > 0;
    if (tfXf.slot == currentStreamIndex) {
        tfXf.active   = false;
        tfXf.finished = false;
    }
#endif
#endif

    if (streamFile[currentStreamIndex].fileSize > 0)
        FreeMusInfo();

    FileInfo info;
    // TimeFlash: the ogg bytes of every period's tracks are kept in memory (see TimeFlash.cpp) so a swap does not read the file
    size_t tfCachedSize = 0;
    byte *tfCached      = TF_MusicCached(musicTracks[currentMusicTrack].fileName, &tfCachedSize);
    if (tfCached || LoadFile(musicTracks[currentMusicTrack].fileName, &info)) {
        StreamInfo *strmInfo = &streamInfo[currentStreamIndex];

        StreamFile *musFile = &streamFile[currentStreamIndex];
        musFile->filePos    = 0;
        if (tfCached) {
            musFile->fileSize                     = tfCachedSize;
            streamFile[currentStreamIndex].buffer = tfCached;
        }
        else {
            musFile->fileSize                     = info.vFileSize;
            streamFile[currentStreamIndex].buffer = (byte *)malloc(musFile->fileSize);

            FileRead(streamFile[currentStreamIndex].buffer, musFile->fileSize);
            CloseFile();
        }

        ov_callbacks callbacks;

        callbacks.read_func  = readVorbis;
        callbacks.seek_func  = seekVorbis;
        callbacks.tell_func  = tellVorbis;
        callbacks.close_func = closeVorbis;

        int error = ov_open_callbacks(musFile, &strmInfo->vorbisFile, NULL, 0, callbacks);
        if (error == 0) {
            strmInfo->vorbBitstream = -1;
            strmInfo->vorbisFile.vi = ov_info(&strmInfo->vorbisFile, -1);

#if !RETRO_USE_ORIGINAL_CODE
            tfLast.total = (long long)ov_pcm_total(&strmInfo->vorbisFile, -1);
            tfLast.loop  = musicTracks[currentMusicTrack].trackLoop ? musicTracks[currentMusicTrack].loopPoint : 0;
            tfLast.newSec = tfLast.total / (double)strmInfo->vorbisFile.vi->rate;
            if (tfSeekSec >= 0) {
                // start where the previous track was (see the comment at the top of this section)
                double ts       = MusNowMs();
                ogg_int64_t pos = TF_MusicMapPos(tfSeekSec, &strmInfo->vorbisFile, musicTracks[currentMusicTrack].trackLoop,
                                                 musicTracks[currentMusicTrack].loopPoint);
                if (pos > 0 && ov_pcm_seek(&strmInfo->vorbisFile, pos) == 0) {
                    tfLast.seeked     = true;
                    tfLast.seekedSmp  = pos;
                    tfLast.seekedSec  = pos / (double)strmInfo->vorbisFile.vi->rate;
                }
                tfLast.seekMs = MusNowMs() - ts;
            }
#endif

#if RETRO_USING_SDL2
            strmInfo->stream = SDL_NewAudioStream(AUDIO_S16, strmInfo->vorbisFile.vi->channels, (int)strmInfo->vorbisFile.vi->rate,
                                                  audioDeviceFormat.format, audioDeviceFormat.channels, audioDeviceFormat.freq);
            if (!strmInfo->stream) {
                PrintLog("Failed to create stream: %s", SDL_GetError());
            }
#endif

#if RETRO_USING_SDL1
            strmInfo->spec.format   = AUDIO_S16;
            strmInfo->spec.channels = strmInfo->vorbisFile.vi->channels;
            strmInfo->spec.freq     = (int)strmInfo->vorbisFile.vi->rate;
#endif

            musicStatus         = MUSIC_PLAYING;
            masterVolume        = MAX_VOLUME;
            trackID             = currentMusicTrack;
            strmInfo->trackLoop = musicTracks[currentMusicTrack].trackLoop;
            strmInfo->loopPoint = musicTracks[currentMusicTrack].loopPoint;
            strmInfo->loaded    = true;
#if !RETRO_USE_ORIGINAL_CODE
            StrCopy(tfCurFile, musicTracks[currentMusicTrack].fileName);
            if (tfSwapOn)
                printf("TF: music load: %s track %d starts at %lld smp (%.1f ms) fade=%d audio_frame=%lld\n", tfCurFile, currentMusicTrack, tfLast.seeked ? tfLast.seekedSmp : 0LL,
                       tfLast.seeked ? tfLast.seekedSec * 1000.0 : 0.0, tfCanFade ? 1 : 0, tfDumpFrames);
            if (tfCanFade) { // the old stream keeps playing underneath for the fade length
                tfXf.slot     = tfPrevIndex;
                tfXf.done     = 0;
                tfXf.total    = (long long)tfMusicFadeMs * audioDeviceFormat.freq / 1000;
                tfXf.eof      = false;
                tfXf.finished = false;
                tfXf.active   = tfXf.total > 0;
            }
            else
                tfGainA = tfGainB = 1.0f;
#endif
            streamFilePtr       = &streamFile[currentStreamIndex];
            streamInfoPtr       = &streamInfo[currentStreamIndex];
            currentMusicTrack   = -1;
        }
        else {
            musicStatus = MUSIC_STOPPED;
            PrintLog("Failed to load vorbis! error: %d", error);
            switch (error) {
                default: PrintLog("Vorbis open error: Unknown (%d)", error); break;
                case OV_EREAD: PrintLog("Vorbis open error: A read from media returned an error"); break;
                case OV_ENOTVORBIS: PrintLog("Vorbis open error: Bitstream does not contain any Vorbis data"); break;
                case OV_EVERSION: PrintLog("Vorbis open error: Vorbis version mismatch"); break;
                case OV_EBADHEADER: PrintLog("Vorbis open error: Invalid Vorbis bitstream header"); break;
                case OV_EFAULT: PrintLog("Vorbis open error: Internal logic fault; indicates a bug or heap / stack corruption"); break;
            }
        }
    }
    else {
        musicStatus = MUSIC_STOPPED;
    }
#if !RETRO_USE_ORIGINAL_CODE
    tfSeekSec     = -1;
    tfXfWant      = false;
    tfLast.loadMs = MusNowMs() - tfT0;
#endif
    UnlockAudioDevice();
}

void SetMusicTrack(char *filePath, byte trackID, bool loop, uint loopPoint)
{
    LockAudioDevice();
    TrackInfo *track = &musicTracks[trackID];
    StrCopy(track->fileName, "Data/Music/");
    StrAdd(track->fileName, filePath);
    track->trackLoop = loop;
    track->loopPoint = loopPoint;
    UnlockAudioDevice();
}
bool PlayMusic(int track)
{
    if (!audioEnabled)
        return false;

#if !RETRO_USE_ORIGINAL_CODE
    if (StrComp(musicTracks[track].fileName, "Data/Music/")) {
        StopMusic();
        return false;
    }
#endif

    if (musicTracks[track].fileName[0]) {
#if !RETRO_USE_ORIGINAL_CODE
        if (tfSwapLoading && tfMusicSync != TF_MUSIC_RESTART) {
            tfPendingTrack = track; // decided in TF_MusicSwapCommit once the swap has succeeded
            return true;
        }
        if (tfMusicSync != TF_MUSIC_RESTART) {
            LockAudioDevice();
            double now;
            if (track != 0 && trackID == 0 && musicStatus == MUSIC_PLAYING && TF_MusicNowSec(now)) {
                // a jingle starts over the stage track: remember where the stage track was
                tfResume.valid = true;
                tfResume.sec   = now;
                tfResume.ticks = SDL_GetTicks();
                tfJingleSwap   = false;
            }
            else if (track == 0 && tfJingleSwap && tfResume.valid && (trackID == 2 || trackID == 3)) {
                // the jingle ended after a swap happened during it: the stage track continues where it would be by now
                tfSeekSec = tfResume.sec + (SDL_GetTicks() - tfResume.ticks) / 1000.0;
                printf("TF: music: jingle (track %d) over after a swap, stage track resumes at %.0f ms\n", trackID, tfSeekSec * 1000.0);
            }
            if (track == 0) {
                tfResume.valid = false;
                tfJingleSwap   = false;
            }
            UnlockAudioDevice();
        }
#endif
        if (musicStatus != MUSIC_LOADING) {
            currentMusicTrack = track;
            musicStatus       = MUSIC_LOADING;
            LoadMusic();
            return true;
        }
        else {
            PrintLog("WARNING music tried to play while music was loading!");
        }
    }
    else {
        StopMusic();
    }
    return false;
}

#if !RETRO_USE_ORIGINAL_CODE
void TF_MusicSwapCommit()
{
    int track      = tfPendingTrack;
    tfPendingTrack = -1;
    if (track < 0 || tfMusicSync == TF_MUSIC_RESTART)
        return;
    double t0 = MusNowMs();
    AudioLock lock;
    bool playing = audioEnabled && (musicStatus == MUSIC_PLAYING || musicStatus == MUSIC_PAUSED) && streamInfoPtr && streamInfoPtr->loaded
                   && streamFilePtr && streamFilePtr->buffer;
    char oldFile[0x40];
    StrCopy(oldFile, tfCurFile);
    int oldTrack = trackID;
    double oldSec = 0;
    bool haveOld  = playing && TF_MusicNowSec(oldSec);
    long long oldSmp = haveOld ? (long long)(oldSec * streamInfoPtr->vorbisFile.vi->rate + 0.5) : 0;
    long long audioFrame = tfDumpFrames;
    if (playing && oldTrack != 0 && oldTrack != -1) {
        // a jingle is playing (invincibility, speed shoes, boss, game over...): leave it alone, whatever the arrival script asked for
        tfJingleSwap = true;
        printf("TF: music swap: jingle track %d (%s) at %.0f ms keeps playing, requested track %d ignored; stage track resumes in the new period after it audio_frame=%lld\n",
               oldTrack, oldFile, oldSec * 1000.0, track, audioFrame);
        return;
    }
    if (playing && track == 0 && !strcmp(oldFile, musicTracks[0].fileName)) {
        printf("TF: music swap: same file %s keeps playing at %.0f ms\n", oldFile, oldSec * 1000.0);
        return;
    }
    if (playing && track == 0 && haveOld) {
        tfSeekSec = oldSec;
        tfXfWant  = tfMusicSync == TF_MUSIC_CROSSFADE;
    }
    PlayMusic(track);
    double totalMs = MusNowMs() - t0;
    if (haveOld && track == 0)
        printf("TF: music swap: old=%s track %d pos=%.1f ms -> new=%s pos=%.1f ms (len %.0f ms, loop %u smp) mode=%s%s seek=%.3f ms load=%.3f ms total=%.3f ms audio_frame=%lld old_smp=%lld new_smp=%lld\n",
               oldFile, oldTrack, oldSec * 1000.0, tfCurFile, tfLast.seekedSec * 1000.0, tfLast.newSec * 1000.0, tfLast.loop,
               tfMusicSync == TF_MUSIC_CROSSFADE ? "crossfade" : "seek", tfLast.seeked ? "" : " (seek failed: restarted)", tfLast.seekMs, tfLast.loadMs,
               totalMs, audioFrame, oldSmp, tfLast.seekedSmp);
    else
        printf("TF: music swap: old=%s track %d -> new=%s track %d (no sync: %s) load=%.3f ms audio_frame=%lld\n", playing ? oldFile : "(none)", oldTrack,
               tfCurFile, track, playing ? "not the stage track" : "nothing was playing", tfLast.loadMs, audioFrame);
    fflush(stdout);
}
#endif

#if !RETRO_USE_ORIGINAL_CODE
// ---- live soundtrack switch (#28) ----
// The stage music is picked by the zone title card scripts (JP/... or US/... for the Present and the Futures, the Past is shared)
// when a stage loads, together with each track's loop point. To switch while an act is running, the loaded track names are
// swapped JP <-> US and the loop point of the other version is looked up in the same scripts (read once from the mod's text
// scripts, the files the engine itself parses), then the stage track restarts in the new version. Jingles keep playing; they
// end into the new stage track.
struct TFOstTrack {
    char name[0x40]; // relative to Data/Music/
    int loop;        // the script's third SetMusicTrack argument: 0 no loop, 1 loop from the start, > 1 loop point
};
static std::vector<TFOstTrack> tfOst;
static bool tfOstScanned = false;

static void TF_OstScan()
{
    tfOstScanned = true;
    static const char *files[] = { "TitleCards/R1_TitleCard.txt", "TitleCards/R2_TitleCard.txt", "TitleCards/R3_TitleCard.txt",
                                   "TitleCards/R4_TitleCard.txt", "TitleCards/R5_TitleCard.txt", "TitleCards/R6_TitleCard.txt",
                                   "TitleCards/R7_TitleCard.txt", "TitleCards/R8_TitleCard.txt", "TitleCards/R9_TitleCard.txt",
                                   "Global/StageSetup.txt",       "Global/ActFinish.txt",        "R7/Eggman.txt" };
    for (const char *f : files) {
        char path[0x80];
        snprintf(path, sizeof(path), "Data/Scripts/%s", f);
        FileInfo info;
        if (!LoadFile(path, &info))
            continue;
        size_t n  = info.vFileSize;
        char *buf = (char *)malloc(n + 1);
        if (!buf) {
            CloseFile();
            continue;
        }
        FileRead(buf, (int)n);
        CloseFile();
        buf[n]  = 0;
        char *p = buf;
        while ((p = strstr(p, "SetMusicTrack(\""))) {
            p += 15;
            char *q = strchr(p, '"');
            if (!q)
                break;
            // SetMusicTrack("file", track, loop): the track is often an alias (TRACK_BOSS), the loop is a number
            int loop = 0;
            const char *c1 = strchr(q + 1, ','), *c2 = c1 ? strchr(c1 + 1, ',') : NULL, *eol = strchr(q + 1, '\n');
            if (q - p < 0x3F && c2 && (!eol || c2 < eol) && sscanf(c2 + 1, " %d", &loop) == 1) {
                TFOstTrack t;
                memcpy(t.name, p, q - p);
                t.name[q - p] = 0;
                t.loop        = loop;
                tfOst.push_back(t);
            }
            p = q + 1;
        }
        free(buf);
    }
    printf("TF: soundtrack table: %d tracks from the title card scripts\n", (int)tfOst.size());
}

void TF_MusicSoundtrackSwap(int st)
{
    if (!tfOstScanned)
        TF_OstScan();
    const char *want = st ? "US/" : "JP/", *other = st ? "JP/" : "US/";
    int changed = 0;
    LockAudioDevice();
    for (int i = 0; i < TRACK_COUNT; ++i) {
        TrackInfo &t = musicTracks[i];
        if (strncmp(t.fileName, "Data/Music/", 11) || strncmp(t.fileName + 11, other, 3))
            continue;
        char name[0x40];
        snprintf(name, sizeof(name), "%s%s", want, t.fileName + 14);
        int loop = -1;
        for (auto &o : tfOst)
            if (!strcasecmp(o.name, name))
                loop = o.loop;
        if (loop < 0)
            continue; // no such version: keep the track
        snprintf(t.fileName, sizeof(t.fileName), "Data/Music/%s", name);
        t.trackLoop = loop > 0;
        t.loopPoint = loop > 1 ? loop : 0;
        ++changed;
    }
    bool restart = audioEnabled && trackID == 0 && musicStatus == MUSIC_PLAYING && strcmp(tfCurFile, musicTracks[0].fileName)
                   && musicTracks[0].fileName[11];
    if (restart)
        tfXfWant = tfMusicSync == TF_MUSIC_CROSSFADE; // a short fade instead of a hard cut (a different arrangement: from the start)
    UnlockAudioDevice();
    printf("TF: soundtrack switch to %s: %d track(s) renamed, stage track %s\n", st ? "US" : "JP", changed, restart ? musicTracks[0].fileName : "(not playing, unchanged)");
    if (restart)
        PlayMusic(0);
}
#endif

void LoadSfx(char *filePath, byte sfxID)
{
    if (!audioEnabled)
        return;

    FileInfo info;
    char fullPath[0x80];

    StrCopy(fullPath, "Data/SoundFX/");
    StrAdd(fullPath, filePath);

    if (LoadFile(fullPath, &info)) {
        byte *sfx = new byte[info.vFileSize];
        FileRead(sfx, info.vFileSize);
        CloseFile();

        LockAudioDevice();
#if RETRO_USING_SDL1 || RETRO_USING_SDL2
        SDL_RWops *src = SDL_RWFromMem(sfx, info.vFileSize);
        if (src == NULL) {
            PrintLog("Unable to open sfx: %s", info.fileName);
        }
        else {
            SDL_AudioSpec wav_spec;
            uint wav_length;
            byte *wav_buffer;
            SDL_AudioSpec *wav = SDL_LoadWAV_RW(src, 0, &wav_spec, &wav_buffer, &wav_length);

            SDL_RWclose(src);
            delete[] sfx;
            if (wav == NULL) {
                PrintLog("Unable to read sfx: %s", info.fileName);
            }
            else {
                SDL_AudioCVT convert;
                if (SDL_BuildAudioCVT(&convert, wav->format, wav->channels, wav->freq, audioDeviceFormat.format, audioDeviceFormat.channels,
                                      audioDeviceFormat.freq)
                    > 0) {
                    convert.buf = (byte *)malloc(wav_length * convert.len_mult);
                    convert.len = wav_length;
                    memcpy(convert.buf, wav_buffer, wav_length);
                    SDL_ConvertAudio(&convert);

                    StrCopy(sfxList[sfxID].name, filePath);
                    sfxList[sfxID].buffer = (Sint16 *)convert.buf;
                    sfxList[sfxID].length = convert.len_cvt / sizeof(Sint16);
                    sfxList[sfxID].loaded = true;
                    SDL_FreeWAV(wav_buffer);
                }
                else {
                    StrCopy(sfxList[sfxID].name, filePath);
                    sfxList[sfxID].buffer = (Sint16 *)wav_buffer;
                    sfxList[sfxID].length = wav_length / sizeof(Sint16);
                    sfxList[sfxID].loaded = true;
                }
            }
        }
#endif
        UnlockAudioDevice();
    }
}
#if !RETRO_USE_ORIGINAL_CODE
// test aid: RSDK_SFX_LOG=1 prints every sound effect that starts (e.g. the "tired" refusal sound of a time travel)
static bool TF_SfxLog()
{
    static int log = -1;
    if (log < 0)
        log = getenv("RSDK_SFX_LOG") && atoi(getenv("RSDK_SFX_LOG"));
    return log;
}
#endif
void PlaySfx(int sfx, bool loop)
{
#if !RETRO_USE_ORIGINAL_CODE
    if (tfMapCapturing) // level map (#26) drawing an object: silent
        return;
    if (TF_SfxLog() && sfx >= 0 && sfx < SFX_COUNT)
        printf("TF: sfx frame=%d id=%d %s %d ms%s\n", thFrame, sfx, sfxList[sfx].name,
               audioDeviceFormat.freq ? (int)(sfxList[sfx].length / 2 * 1000LL / audioDeviceFormat.freq) : 0, loop ? " loop" : "");
#endif
    LockAudioDevice();
    int sfxChannelID = nextChannelPos++;
    for (int c = 0; c < CHANNEL_COUNT; ++c) {
        if (sfxChannels[c].sfxID == sfx) {
            sfxChannelID = c;
            break;
        }
    }

    ChannelInfo *sfxInfo  = &sfxChannels[sfxChannelID];
    sfxInfo->sfxID        = sfx;
    sfxInfo->samplePtr    = sfxList[sfx].buffer;
    sfxInfo->sampleLength = sfxList[sfx].length;
    sfxInfo->loopSFX      = loop;
    sfxInfo->pan          = 0;
    if (nextChannelPos == CHANNEL_COUNT)
        nextChannelPos = 0;
    UnlockAudioDevice();
}
void SetSfxAttributes(int sfx, int loopCount, sbyte pan)
{
    // #29: scoped, the "wasn't found" return below (all four channels busy with other sounds) used to leave the device locked
    AudioLock lock;
    int sfxChannel = -1;
    for (int i = 0; i < CHANNEL_COUNT; ++i) {
        if (sfxChannels[i].sfxID == sfx || sfxChannels[i].sfxID == -1) {
            sfxChannel = i;
            break;
        }
    }
#if !RETRO_USE_ORIGINAL_CODE
    if (TF_SfxLog() && sfx >= 0 && sfx < SFX_COUNT)
        printf("TF: sfx attr frame=%d id=%d %s pan=%d channel=%d (channels: %d %d %d %d)\n", thFrame, sfx, sfxList[sfx].name, pan, sfxChannel,
               sfxChannels[0].sfxID, sfxChannels[1].sfxID, sfxChannels[2].sfxID, sfxChannels[3].sfxID);
#endif
    if (sfxChannel == -1)
        return; // wasn't found

    // TODO: is this right? should it play an sfx here? without this rings dont play any sfx so I assume it must be?
    ChannelInfo *sfxInfo  = &sfxChannels[sfxChannel];
    sfxInfo->samplePtr    = sfxList[sfx].buffer;
    sfxInfo->sampleLength = sfxList[sfx].length;
    sfxInfo->loopSFX      = loopCount == -1 ? sfxInfo->loopSFX : loopCount;
    sfxInfo->pan          = pan;
    sfxInfo->sfxID        = sfx;
}
