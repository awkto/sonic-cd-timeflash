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

void TF_LogSwap(double ms)
{
    printf("TF: swap frame=%d list=%d pos=%d stage=%s load=%.2f ms\n", thFrame, activeStageList, stageListPosition, currentStageFolder, ms);
    fflush(stdout);
}

#endif
