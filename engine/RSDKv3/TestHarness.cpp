#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <vector>
#include <string>
#include <set>
#include <stdlib.h>

bool thActive = false;
int thFrame   = 0;

static bool thTurbo        = false;
static int thFixedFps      = 0;
static int thExitFrame     = -1;
static std::set<int> thShotFrames;
static std::string thShotDir;
static FILE *thTraceFile   = NULL;
static bool thTraceStdout  = false;

struct THEvent {
    int frame;
    int button;   // InputButtons index, or -1 for a raw scancode
    int scancode; // SDL scancode (raw keys only)
    bool down;
};
static std::vector<THEvent> thEvents;
static size_t thNextEvent = 0;
static byte thInjected[SDL_NUM_SCANCODES]; // scancodes currently held by the script
static unsigned long long thNextTick = 0;

static int ButtonFromName(const char *s)
{
    static const char *names[] = { "up", "down", "left", "right", "a", "b", "c", "start" };
    for (int i = 0; i < 8; ++i)
        if (!strcasecmp(s, names[i]))
            return i;
    return -1;
}

unsigned TH_Seed()
{
    const char *s = getenv("RSDK_SEED");
    if (s)
        return (unsigned)atoi(s);
    return thActive ? 1u : (unsigned)time(NULL);
}

void TH_Init()
{
    const char *fps = getenv("RSDK_FIXED_FPS"), *turbo = getenv("RSDK_TURBO"), *exitf = getenv("RSDK_EXIT_FRAME");
    const char *input = getenv("RSDK_INPUT"), *shots = getenv("RSDK_SHOT_FRAMES"), *trace = getenv("RSDK_TRACE");
    const char *shotDir = getenv("RSDK_SHOT_DIR");

    thActive = fps || turbo || exitf || input || shots || trace;
    if (!thActive)
        return;
    srand(TH_Seed());

    if (fps)
        thFixedFps = atoi(fps);
    if (turbo && atoi(turbo))
        thTurbo = true;
    if (exitf)
        thExitFrame = atoi(exitf);
    if (shotDir)
        thShotDir = shotDir;

    if (shots) {
        const char *p = shots;
        while (*p) {
            thShotFrames.insert(atoi(p));
            while (*p && *p != ',') ++p;
            if (*p == ',') ++p;
        }
        if (thShotDir.empty())
            thShotDir = ".";
    }

    if (trace) {
        if (!strcmp(trace, "1"))
            thTraceStdout = true;
        else if (strcmp(trace, "0"))
            thTraceFile = fopen(trace, "w");
    }

    if (input) {
        FILE *f = fopen(input, "r");
        if (!f) {
            printf("TH: cannot open RSDK_INPUT %s\n", input);
        }
        else {
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                char name[128], dir[32];
                int frame;
                if (line[0] == '#' || sscanf(line, "%d %127s %31s", &frame, name, dir) != 3)
                    continue;
                THEvent e;
                e.frame = frame;
                e.down  = !strcasecmp(dir, "down");
                e.button = ButtonFromName(name);
                e.scancode = 0;
                if (e.button < 0) {
                    SDL_Scancode sc = SDL_GetScancodeFromName(name);
                    // SDL names with spaces cannot be written in the file: short aliases for the modifier keys
                    if (!strcasecmp(name, "LShift")) sc = SDL_SCANCODE_LSHIFT;
                    if (!strcasecmp(name, "RShift")) sc = SDL_SCANCODE_RSHIFT;
                    if (!strcasecmp(name, "LCtrl")) sc = SDL_SCANCODE_LCTRL;
                    if (sc == SDL_SCANCODE_UNKNOWN) {
                        printf("TH: unknown key '%s' in input file\n", name);
                        continue;
                    }
                    e.scancode = sc;
                }
                thEvents.push_back(e);
            }
            fclose(f);
            // stable sort by frame keeps same-frame ordering from the file
            for (size_t i = 1; i < thEvents.size(); ++i)
                for (size_t j = i; j > 0 && thEvents[j - 1].frame > thEvents[j].frame; --j)
                    std::swap(thEvents[j - 1], thEvents[j]);
        }
    }

    if (thTraceStdout || thTraceFile) {
        FILE *o = thTraceFile ? thTraceFile : stdout;
        fprintf(o, "%sframe list pos stage gameMode stageMode px py xvel yvel gvel ent0type ent0state xscroll yscroll period rings pstate\n", thTraceFile ? "" : "TRACE ");
    }
    printf("TH: active fps=%d turbo=%d exit=%d events=%d shots=%d\n", thFixedFps, (int)thTurbo, thExitFrame, (int)thEvents.size(),
           (int)thShotFrames.size());
    fflush(stdout);
}

bool TH_Paced() { return thActive && (thTurbo || thFixedFps > 0); }

bool TH_Pace()
{
    if (!thActive || thTurbo || thFixedFps <= 0)
        return false;
    unsigned long long now = SDL_GetPerformanceCounter(), step = SDL_GetPerformanceFrequency() / thFixedFps;
    if (thNextTick == 0)
        thNextTick = now;
    if (now < thNextTick) {
        SDL_Delay(1);
        return true;
    }
    thNextTick += step;
    if (now > thNextTick + step * 5) // fell behind (e.g. stage load): don't try to catch up
        thNextTick = now + step;
    return false;
}

void TH_BeginFrame()
{
    if (!thActive)
        return;
    while (thNextEvent < thEvents.size() && thEvents[thNextEvent].frame <= thFrame) {
        const THEvent &e = thEvents[thNextEvent++];
        if (e.button >= 0) {
            thInjected[inputDevice[e.button].keyMappings] = e.down;
        }
        else {
            thInjected[e.scancode] = e.down;
            // Also deliver a real SDL key event so event-driven hotkeys (F1-F4, ESC, ...) see it
            SDL_Event ev;
            memset(&ev, 0, sizeof(ev));
            ev.type                 = e.down ? SDL_KEYDOWN : SDL_KEYUP;
            ev.key.state            = e.down ? SDL_PRESSED : SDL_RELEASED;
            ev.key.keysym.scancode  = (SDL_Scancode)e.scancode;
            ev.key.keysym.sym       = SDL_GetKeyFromScancode((SDL_Scancode)e.scancode);
            // modifiers held by the script (e.g. "LShift down" then "F1 down" = Shift+F1)
            ev.key.keysym.mod = (thInjected[SDL_SCANCODE_LSHIFT] ? KMOD_LSHIFT : 0) | (thInjected[SDL_SCANCODE_RSHIFT] ? KMOD_RSHIFT : 0)
                                | (thInjected[SDL_SCANCODE_LCTRL] ? KMOD_LCTRL : 0);
            SDL_PushEvent(&ev);
        }
    }
}

const byte *TH_KeyState(const byte *real, int length)
{
    if (!thActive || thEvents.empty())
        return real;
    static byte merged[SDL_NUM_SCANCODES];
    if (length > SDL_NUM_SCANCODES)
        length = SDL_NUM_SCANCODES;
    // scripted runs ignore the physical keyboard so results are reproducible
    memcpy(merged, thInjected, length);
    return merged;
}

static unsigned CRC32(const byte *d, size_t n, unsigned crc = 0)
{
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) {
        crc ^= d[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (-(int)(crc & 1)));
    }
    return ~crc;
}

static void PutBE(std::vector<byte> &v, unsigned x)
{
    v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x);
}

static void PngChunk(FILE *f, const char *type, const std::vector<byte> &data)
{
    std::vector<byte> buf(type, type + 4);
    buf.insert(buf.end(), data.begin(), data.end());
    std::vector<byte> len;
    PutBE(len, (unsigned)data.size());
    fwrite(len.data(), 1, 4, f);
    fwrite(buf.data(), 1, buf.size(), f);
    std::vector<byte> crc;
    PutBE(crc, CRC32(buf.data(), buf.size()));
    fwrite(crc.data(), 1, 4, f);
}

static void WriteShot(int frame)
{
    if (renderType != RENDER_SW || !Engine.frameBuffer) {
        printf("TH: screenshots need the software renderer (HardwareRenderer=false)\n");
        return;
    }
    int w = SCREEN_XSIZE, h = SCREEN_YSIZE;
    std::vector<byte> raw;
    raw.reserve((size_t)(w * 3 + 1) * h);
    for (int y = 0; y < h; ++y) {
        raw.push_back(0); // filter none
        const ushort *row = &Engine.frameBuffer[y * GFX_LINESIZE];
        for (int x = 0; x < w; ++x) {
            ushort p = row[x]; // RGB565
            byte r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
            raw.push_back((r << 3) | (r >> 2));
            raw.push_back((g << 2) | (g >> 4));
            raw.push_back((b << 3) | (b >> 2));
        }
    }
    // zlib stream made of stored (uncompressed) deflate blocks
    std::vector<byte> z = { 0x78, 0x01 };
    size_t pos = 0;
    unsigned a = 1, bsum = 0;
    for (size_t i = 0; i < raw.size(); ++i) { a = (a + raw[i]) % 65521; bsum = (bsum + a) % 65521; }
    while (pos < raw.size()) {
        size_t n = raw.size() - pos;
        if (n > 65535) n = 65535;
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(n & 255); z.push_back(n >> 8);
        z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    PutBE(z, (bsum << 16) | a);

    char path[512];
    snprintf(path, sizeof(path), "%s/frame%05d.png", thShotDir.c_str(), frame);
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("TH: cannot write %s\n", path);
        return;
    }
    static const byte sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    fwrite(sig, 1, 8, f);
    std::vector<byte> ihdr;
    PutBE(ihdr, w); PutBE(ihdr, h);
    ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    PngChunk(f, "IHDR", ihdr);
    PngChunk(f, "IDAT", z);
    PngChunk(f, "IEND", std::vector<byte>());
    fclose(f);
    printf("TH: screenshot %s\n", path);
}

void TH_EndFrame()
{
    if (!thActive)
        return;
    if (thTraceStdout || thTraceFile) {
        FILE *o = thTraceFile ? thTraceFile : stdout;
        Player &p = playerList[0];
        Entity &e0 = objectEntityList[0];
        fprintf(o, "%s%d %d %d %s %d %d %d %d %d %d %d %d %d %d %d %d %d %s\n", thTraceFile ? "" : "TRACE ", thFrame, activeStageList, stageListPosition,
                currentStageFolder, Engine.gameMode, stageMode, p.XPos >> 16, p.YPos >> 16, p.XVelocity, p.YVelocity, p.speed, e0.type,
                e0.state, xScrollOffset, yScrollOffset, objectEntityList[24].propertyValue, p.values[0],
                (e0.state >= 0 && e0.state < scriptFunctionCount) ? scriptFunctionList[e0.state].name : "-");
    }
    if (thShotFrames.count(thFrame))
        WriteShot(thFrame);
}

bool TH_ShouldExit()
{
    if (!thActive)
        return false;
    ++thFrame;
    return thExitFrame >= 0 && thFrame >= thExitFrame;
}

void TH_Shutdown()
{
    if (thTraceFile) {
        fclose(thTraceFile);
        thTraceFile = NULL;
    }
    fflush(stdout);
}

#endif
