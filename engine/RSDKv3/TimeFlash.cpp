#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <stdlib.h>

bool tfDebugSwap       = false;
bool tfDebugSwapConfig = false;
bool tfSwapPending     = false;

static struct {
    int xScrollOffset, yScrollOffset, xScrollA, xScrollB, yScrollA, yScrollB, yScrollMove;
    int cameraShakeX, cameraShakeY, cameraAdjustY;
    int screenXPos, screenYPos, lookPos, trackScroll;
    int frameCounter;
    int lw, lh, yb2, nyb2, xb2;
    char folder[64];
} tfCarry;

static int FindGlobal(const char *name)
{
    for (int v = 0; v < globalVariablesCount; ++v)
        if (StrComp(name, globalVariableNames[v]))
            return v;
    return -1;
}

void TF_InitSettings()
{
    tfDebugSwap = tfDebugSwapConfig;
    const char *e = getenv("RSDK_DEBUG_SWAP");
    if (e)
        tfDebugSwap = atoi(e) != 0;
    if (tfDebugSwap)
        printf("TF: debug swap enabled (F1-F4 = Present/Past/Good Future/Bad Future)\n");
}

void TF_HotkeyRequest(int request)
{
    // only while a stage is running normally
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_NORMAL)
        return;
    int id = FindGlobal("TimeFlash.Request");
    if (id >= 0)
        globalVariables[id] = request;
}

void TF_OnLoadStage()
{
    int id = FindGlobal("TimeFlash.Active");
    if (id >= 0 && globalVariables[id] != 0 && Engine.gameMode == ENGINE_MAINGAME)
        tfSwapPending = true;
}

void TF_SaveCarryState()
{
    Player &p = playerList[0];
    tfCarry.xScrollOffset = xScrollOffset;
    tfCarry.yScrollOffset = yScrollOffset;
    tfCarry.xScrollA      = xScrollA;
    tfCarry.xScrollB      = xScrollB;
    tfCarry.yScrollA      = yScrollA;
    tfCarry.yScrollB      = yScrollB;
    tfCarry.yScrollMove   = yScrollMove;
    tfCarry.cameraShakeX  = cameraShakeX;
    tfCarry.cameraShakeY  = cameraShakeY;
    tfCarry.cameraAdjustY = cameraAdjustY;
    tfCarry.screenXPos    = p.screenXPos;
    tfCarry.screenYPos    = p.screenYPos;
    tfCarry.lookPos       = p.lookPos;
    tfCarry.trackScroll   = p.trackScroll;
    tfCarry.frameCounter  = frameCounter;
    tfCarry.lw = stageLayouts[0].xsize; tfCarry.lh = stageLayouts[0].ysize; tfCarry.yb2 = yBoundary2; tfCarry.nyb2 = newYBoundary2; tfCarry.xb2 = xBoundary2;
    StrCopy(tfCarry.folder, currentStageFolder);
}

void TF_RestoreCarryState()
{
    Player &p     = playerList[0];
    xScrollOffset = tfCarry.xScrollOffset;
    yScrollOffset = tfCarry.yScrollOffset;
    xScrollA      = tfCarry.xScrollA;
    xScrollB      = tfCarry.xScrollB;
    yScrollA      = tfCarry.yScrollA;
    yScrollB      = tfCarry.yScrollB;
    yScrollMove   = tfCarry.yScrollMove;
    cameraShakeX  = tfCarry.cameraShakeX;
    cameraShakeY  = tfCarry.cameraShakeY;
    cameraAdjustY = tfCarry.cameraAdjustY;
    p.screenXPos  = tfCarry.screenXPos;
    p.screenYPos  = tfCarry.screenYPos;
    p.lookPos     = tfCarry.lookPos;
    p.trackScroll = tfCarry.trackScroll;
    frameCounter  = tfCarry.frameCounter; // sub-second part of the stage timer
}

void TF_LogLoad()
{
    if (!tfDebugSwap && !thActive)
        return;
    printf("TF: loaded %s list=%d pos=%d layout0=%dx%d (x128 px: %dx%d) start player=%d,%d\n", currentStageFolder, activeStageList, stageListPosition,
           stageLayouts[0].xsize, stageLayouts[0].ysize, stageLayouts[0].xsize * 128, stageLayouts[0].ysize * 128, playerList[0].XPos >> 16,
           playerList[0].YPos >> 16);
    fflush(stdout);
}

void TF_LogSwap(double ms)
{
    printf("TF: swap frame=%d list=%d pos=%d stage=%s load=%.2f ms\n", thFrame, activeStageList, stageListPosition, currentStageFolder, ms);
    printf("TF:   from %s: layout0 %dx%d, yBoundary2 %d newY2 %d xBoundary2 %d\n", tfCarry.folder, tfCarry.lw, tfCarry.lh, tfCarry.yb2, tfCarry.nyb2, tfCarry.xb2);
    printf("TF:   to layout0 %dx%d chunks, bounds x %d..%d y %d..%d (new %d..%d %d..%d), player %d,%d\n", stageLayouts[0].xsize, stageLayouts[0].ysize, xBoundary1, xBoundary2, yBoundary1,
           yBoundary2, newXBoundary1, newXBoundary2, newYBoundary1, newYBoundary2, playerList[0].XPos >> 16, playerList[0].YPos >> 16);
    fflush(stdout);
}

#endif
