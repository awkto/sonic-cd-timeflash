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
    bool teleport; // `<frame> teleport <x> <y> <speed>`: test aid, puts Sonic at x,y (pixels) with that ground speed
    int tx, ty, tspeed;
    char gname[64]; // `<frame> global <name> <value>`: sets a script global (test aid, e.g. Transporter_Destroyed)
    int gval;
    bool isGlobal;
    bool isMusic; // `<frame> music <track>`: PlayMusic(track), e.g. 2 = invincibility jingle (test aid)
    bool isSfx;   // `<frame> sfx <id> [loop]`: PlaySfx(id, loop), e.g. to fill the four sound channels (test aid, #29)
    int audioLock; // `<frame> audiolock` / `<frame> audiounlock`: takes / releases the audio device lock (+1 / -1), to test the #29 watchdog
    bool isPValue; // `<frame> pvalue <index> <value>`: sets Player.ValueN of player 0 (0 = rings, 3 = speed shoes timer, 4 = invincibility timer)
    bool isObjs;   // `<frame> objs <name> [x1 x2]`: lists the live entities whose type name contains <name> (x in x1..x2 px; * = all)
    bool isGPrint; // `<frame> gprint <name>`: prints a script global
    bool isTfSet;  // `<frame> tfset soundtrack|spindash|tspeed|camera|tpool|tcycle|zoom|zoomcycle|jumpsound|jumpvolume|rules|noboss|noflightassist|gamemode <n>`: the live setting change the Android / web settings make (#28, #42, #44)
    bool isTInfo;  // `<frame> tinfo <x> <y>`: prints the 16x16 tile index (chunk definition) at pixel x,y of layer 0 (#40)
    bool isMap;    // `<frame> map`: level map self test (#26): open, every period, capture, render, close; timings + state hash
    bool isTile;   // `<frame> tile <cx> <cy> [chunk]`: prints (and with [chunk] first sets, like SetTileLayerEntry) a foreground layout entry
    bool isOValue; // `<frame> ovalue <entity> <index> <value>`: sets Object[entity].ValueN (#32: the special stage HUD timer / rings)
    int oent;
    bool isSpawn;  // `<frame> spawn <type name> <entity>`: makes Object[entity] that type, state 0, at the player (#72: R8 FadeScreen, the ending)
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
    // TimeFlash buttons (#27): pressed through their configured keyboard key (KeyPast/KeyPresent/KeyFuture = X / Y / B)
    static const char *tf[] = { "tfpast", "tfpresent", "tffuture" };
    for (int i = 0; i < 3; ++i)
        if (!strcasecmp(s, tf[i]))
            return 100 + i;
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
                {
                    char gn[64];
                    int gv;
                    if (line[0] != '#' && sscanf(line, "%d global %63s %d", &frame, gn, &gv) == 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isGlobal = true; t.gval = gv;
                        snprintf(t.gname, sizeof(t.gname), "%s", gn);
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char gn[64];
                    int gv;
                    if (line[0] != '#' && sscanf(line, "%d tfset %63s %d", &frame, gn, &gv) == 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isTfSet = true; t.gval = gv;
                        snprintf(t.gname, sizeof(t.gname), "%s", gn);
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int mt;
                    if (line[0] != '#' && sscanf(line, "%d music %d", &frame, &mt) == 2) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isMusic = true; t.tx = mt;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char al[16];
                    if (line[0] != '#' && sscanf(line, "%d %15s", &frame, al) == 2 && (!strcmp(al, "audiolock") || !strcmp(al, "audiounlock"))) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.audioLock = strcmp(al, "audiolock") ? -1 : 1;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int sid, sl = 0;
                    if (line[0] != '#' && sscanf(line, "%d sfx %d %d", &frame, &sid, &sl) >= 2) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isSfx = true; t.tx = sid; t.gval = sl;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int pi, pv;
                    if (line[0] != '#' && sscanf(line, "%d pvalue %d %d", &frame, &pi, &pv) == 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isPValue = true; t.tx = pi; t.gval = pv;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int oe, oi, ov;
                    if (line[0] != '#' && sscanf(line, "%d ovalue %d %d %d", &frame, &oe, &oi, &ov) == 4) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isOValue = true; t.oent = oe; t.tx = oi; t.gval = ov;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char sn[64];
                    int se;
                    if (line[0] != '#' && sscanf(line, "%d spawn %63s %d", &frame, sn, &se) == 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isSpawn = true; t.oent = se;
                        snprintf(t.gname, sizeof(t.gname), "%s", sn);
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int px, py;
                    if (line[0] != '#' && sscanf(line, "%d tinfo %d %d", &frame, &px, &py) == 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isTInfo = true; t.tx = px; t.ty = py;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char mw[16];
                    if (line[0] != '#' && sscanf(line, "%d %15s", &frame, mw) == 2 && !strcmp(mw, "map")) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isMap = true;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int cx, cy, cv = -1;
                    if (line[0] != '#' && sscanf(line, "%d tile %d %d %d", &frame, &cx, &cy, &cv) >= 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isTile = true; t.tx = cx; t.ty = cy; t.gval = cv;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char gn[64];
                    if (line[0] != '#' && sscanf(line, "%d gprint %63s", &frame, gn) == 2) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isGPrint = true;
                        snprintf(t.gname, sizeof(t.gname), "%s", gn);
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    char on[64];
                    int x1 = -100000, x2 = 100000;
                    if (line[0] != '#' && sscanf(line, "%d objs %63s %d %d", &frame, on, &x1, &x2) >= 2) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.isObjs = true; t.tx = x1; t.ty = x2;
                        snprintf(t.gname, sizeof(t.gname), "%s", on);
                        thEvents.push_back(t);
                        continue;
                    }
                }
                {
                    int tx, ty, ts = 0;
                    if (line[0] != '#' && sscanf(line, "%d teleport %d %d %d", &frame, &tx, &ty, &ts) >= 3) {
                        THEvent t = {};
                        t.frame = frame; t.button = -1; t.teleport = true; t.tx = tx; t.ty = ty; t.tspeed = ts;
                        thEvents.push_back(t);
                        continue;
                    }
                }
                if (line[0] == '#' || sscanf(line, "%d %127s %31s", &frame, name, dir) != 3)
                    continue;
                THEvent e = {};
                e.frame = frame;
                e.teleport = false;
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
        fprintf(o, "%sframe list pos stage gameMode stageMode px py xvel yvel gvel ent0type ent0state xscroll yscroll period rings pstate wtimer wdest ssh inv top tfsel tfarmed tfcredits tfflash soundtrack origctl angle cmode grav plane clock ptimer\n", thTraceFile ? "" : "TRACE ");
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
        if (e.isMap) {
            printf("TH: map frame=%d %s\n", thFrame, currentStageFolder);
            TF_MapSelfTest("");
        }
        else if (e.isObjs) {
            int n = 0;
            for (int i = 0; i < ENTITY_COUNT; ++i) {
                Entity &en = objectEntityList[i];
                int x      = en.XPos >> 16;
                if (en.type && (!strcmp(e.gname, "*") || strstr(typeNames[en.type], e.gname)) && x >= e.tx && x <= e.ty) {
                    printf("TH: objs frame=%d %s %s ent=%d x=%d y=%d state=%d prop=%d\n", thFrame, currentStageFolder, typeNames[en.type], i, x,
                           en.YPos >> 16, en.state, en.propertyValue);
                    if (getenv("RSDK_OBJ_VALUES")) // and its values (phase / timer checks, #37)
                        printf("TH: ovals frame=%d %s %s ent=%d %d %d %d %d %d %d %d %d rot=%d\n", thFrame, currentStageFolder, typeNames[en.type], i, en.values[0],
                               en.values[1], en.values[2], en.values[3], en.values[4], en.values[5], en.values[6], en.values[7], en.rotation);
                    ++n;
                }
            }
            printf("TH: objs frame=%d %s count %s %d\n", thFrame, currentStageFolder, e.gname, n);
        }
        else if (e.isTInfo) {
            int x = e.tx, y = e.ty;
            if (x >= 0 && y >= 0 && x < (stageLayouts[0].xsize << 7) && y < (stageLayouts[0].ysize << 7)) {
                int t = (stageLayouts[0].tiles[(x >> 7) + ((y >> 7) << 8)] << 6) + ((x & 0x7F) >> 4) + (((y & 0x7F) >> 4) << 3);
                printf("TH: tinfo frame=%d %s %d,%d=%d\n", thFrame, currentStageFolder, x, y, tiles128x128.tileIndex[t]);
            }
        }
        else if (e.isTile) {
            if (e.tx >= 0 && e.tx < TILELAYER_CHUNK_W && e.ty >= 0 && e.ty < TILELAYER_CHUNK_H) {
                ushort &c = stageLayouts[0].tiles[e.tx + TILELAYER_CHUNK_W * e.ty];
                if (e.gval >= 0)
                    c = (ushort)e.gval;
                printf("TH: tile frame=%d %s %d,%d=%d\n", thFrame, currentStageFolder, e.tx, e.ty, c);
            }
        }
        else if (e.isTfSet) {
            printf("TH: tfset %s %d\n", e.gname, e.gval);
            if (!strcmp(e.gname, "soundtrack"))
                TF_SetSoundtrack(e.gval);
            else if (!strcmp(e.gname, "spindash"))
                TF_SetSpindash(e.gval);
            else if (!strcmp(e.gname, "tspeed"))
                TF_TransSetSpeed(e.gval, true);
            else if (!strcmp(e.gname, "camera"))
                TF_SetCameraStyle(e.gval, true); // #42: 0 classic, 1 mania
            else if (!strcmp(e.gname, "tpool"))
                TF_TransSetPool((unsigned)e.gval); // #44: the Android / web choice (style bits)
            else if (!strcmp(e.gname, "tcycle"))
                TF_TransCycleStyle(e.gval); // F6 / 9 (1 = next, -1 = previous)
            else if (!strcmp(e.gname, "ffspeed"))
                TF_SetFastSpeed(e.gval); // #33
            else if (!strcmp(e.gname, "skipactend"))
                TF_SetSkipActEnd(e.gval); // #32
            else if (!strcmp(e.gname, "zoom"))
                TF_SetZoom(e.gval, true); // #52: 0 default, 1, 2
            else if (!strcmp(e.gname, "zoomcycle"))
                TF_ZoomCycle(e.gval); // the zoom key (1 = next, -1 = back)
            else if (!strcmp(e.gname, "jumpsound"))
                TF_SetJumpSound(e.gval); // #60: 0 cd, 1 classic, 2 hybrid
            else if (!strcmp(e.gname, "jumpvolume"))
                TF_SetJumpVolume(e.gval); // #69, #77: percent, any 1-100
            else if (!strcmp(e.gname, "rules"))
                TF_RulesFromBits(e.gval, true); // #73: bit 0 no boss, bit 1 no flight assist (the web page's Module.tfReq 500 + bits)
            else if (!strcmp(e.gname, "noboss"))
                TF_SetRules(e.gval != 0, tfNoFlightAssist, true); // #73
            else if (!strcmp(e.gname, "noflightassist"))
                TF_SetRules(tfNoBoss, e.gval != 0, true); // #73
            else if (!strcmp(e.gname, "gamemode"))
                TF_SetGameMode(e.gval, true); // the play mode, as F5 / the web page / the Android settings do (a save slot keeps its own)
        }
        else if (e.isGPrint) {
            printf("TH: gprint frame=%d %s %s=%d\n", thFrame, currentStageFolder, e.gname, TF_GetGlobal(e.gname));
        }
        else if (e.isMusic) {
            printf("TH: PlayMusic(%d)\n", e.tx);
            PlayMusic(e.tx);
        }
        else if (e.audioLock) {
            printf("TH: audio%s frame=%d\n", e.audioLock > 0 ? "lock" : "unlock", thFrame);
            if (e.audioLock > 0)
                LockAudioDevice();
            else
                UnlockAudioDevice();
        }
        else if (e.isSfx) {
            printf("TH: PlaySfx(%d, %d)\n", e.tx, e.gval);
            if (e.tx >= 0 && e.tx < SFX_COUNT)
                PlaySfx(e.tx, e.gval != 0);
        }
        else if (e.isSpawn) {
            int type = -1;
            for (int i = 1; i < OBJECT_COUNT; ++i)
                if (!strcmp(typeNames[i], e.gname))
                    type = i;
            if (type > 0 && e.oent >= 0 && e.oent < ENTITY_COUNT) {
                Entity &en = objectEntityList[e.oent];
                memset(&en, 0, sizeof(en));
                en.type = type;
                en.XPos = playerList[0].boundEntity->XPos;
                en.YPos = playerList[0].boundEntity->YPos;
                en.priority = PRIORITY_ACTIVE; en.drawOrder = 3;
                en.scale = 512;
            }
            printf("TH: spawn frame=%d %s %s ent=%d type=%d\n", thFrame, currentStageFolder, e.gname, e.oent, type);
        }
        else if (e.isOValue) {
            if (e.oent >= 0 && e.oent < ENTITY_COUNT && e.tx >= 0 && e.tx < 8) {
                objectEntityList[e.oent].values[e.tx] = e.gval;
                printf("TH: ovalue frame=%d ent=%d value%d=%d (%s)\n", thFrame, e.oent, e.tx, e.gval, typeNames[objectEntityList[e.oent].type]);
            }
        }
        else if (e.isPValue) {
            if (e.tx >= 0 && e.tx < 8)
                playerList[0].boundEntity->values[e.tx] = e.gval;
        }
        else if (e.isGlobal) {
            int id = TF_FindGlobal(e.gname);
            if (id >= 0)
                globalVariables[id] = e.gval;
            printf("TH: global %s = %d (%s)\n", e.gname, e.gval, id >= 0 ? "ok" : "NOT FOUND");
        }
        else if (e.teleport) {
            Player &p = playerList[0];
            p.XPos = e.tx << 16;
            p.YPos = e.ty << 16;
            p.speed = e.tspeed;
            p.XVelocity = e.tspeed;
            p.YVelocity = 0;
            // snap the camera too: BOUNDS-priority objects (posts) only run near it
            xScrollOffset = e.tx - SCREEN_CENTERX;
            yScrollOffset = e.ty - SCREEN_CENTERY;
            xScrollA = xScrollOffset; xScrollB = xScrollOffset + SCREEN_XSIZE; yScrollA = yScrollOffset; yScrollB = yScrollOffset + SCREEN_YSIZE;
            xBoundary1 = newXBoundary1; xBoundary2 = newXBoundary2; yBoundary1 = newYBoundary1; yBoundary2 = newYBoundary2;
            printf("TH: teleport to %d,%d speed=%d\n", e.tx, e.ty, e.tspeed);
        }
        else if (e.button >= 100) {
            int k = tfKeyMap[e.button - 100];
            if (k > 0 && k < SDL_NUM_SCANCODES)
                thInjected[k] = e.down;
        }
        else if (e.button >= 0) {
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
    // #36: while the front end is up, the shot is the UI layer over the frame buffer at RSDK_UI_SHOT_SCALE (default 3) x the game size
    unsigned char *ui = NULL;
    const char *us    = getenv("RSDK_UI_SHOT_SCALE");
    if (TFUI_CompositeShot(us && atoi(us) > 0 ? atoi(us) : 3, &w, &h, &ui)) {
        raw.reserve((size_t)(w * 3 + 1) * h);
        for (int y = 0; y < h; ++y) {
            raw.push_back(0);
            raw.insert(raw.end(), ui + (size_t)y * w * 3, ui + (size_t)(y + 1) * w * 3);
        }
    }
    else {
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
        fprintf(o, "%s%d %d %d %s %d %d %d %d %d %d %d %d %d %d %d %d %d %s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", thTraceFile ? "" : "TRACE ", thFrame, activeStageList, stageListPosition,
                currentStageFolder, Engine.gameMode, stageMode, p.XPos >> 16, p.YPos >> 16, p.XVelocity, p.YVelocity, p.speed, e0.type,
                e0.state, xScrollOffset, yScrollOffset, objectEntityList[24].propertyValue, p.boundEntity ? p.boundEntity->values[0] : 0,
                (e0.state >= 0 && e0.state < scriptFunctionCount) ? scriptFunctionList[e0.state].name : "-",
                TF_GetGlobal("Warp.Timer"), TF_GetGlobal("Warp.Destination"), p.boundEntity ? p.boundEntity->values[3] : 0, p.boundEntity ? p.boundEntity->values[4] : 0, playerList[0].topSpeed,
                TF_GetGlobal("TimeFlash.Select"), TF_GetGlobal("TimeFlash.Armed"), TF_GetGlobal("TimeFlash.Credits"),
                TF_GetGlobal("TimeFlash.Flash"), TF_GetGlobal("Options.Soundtrack"), TF_GetGlobal("Options.OriginalControls"),
                p.angle, p.collisionMode, p.gravity, p.collisionPlane, p.controlLock, p.timer);
    }
    if (const char *w = getenv("RSDK_WATCH_ENT")) { // test aid: print one entity (and the player's collision plane) every frame
        int we = atoi(w);
        if (we >= 0 && we < ENTITY_COUNT) {
            Entity &en = objectEntityList[we];
            printf("WATCH %d ent=%d type=%s state=%d prio=%d x=%d y=%d plane=%d | player plane=%d\n", thFrame, we, typeNames[en.type], en.state,
                   en.priority, en.XPos >> 16, en.YPos >> 16, en.values[1], playerList[0].collisionPlane);
        }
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
