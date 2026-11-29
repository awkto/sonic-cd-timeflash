// TimeFlash camera style (issue #42): [TimeFlash] CameraStyle=classic|mania
//
// classic = the 2011 Sonic CD camera, untouched (Scene.cpp SetPlayerScreenPosition / ...CDStyle / ...HLocked).
// mania   = the vertical follow of Sonic Mania's Camera object (Sonic-Mania-Decompilation, SonicMania/Objects/Global/Camera.c
//           Camera_State_FollowXY / Camera_LateUpdate / Camera_SetCameraBounds, Player.c Player_Gravity_True/False,
//           Player_Action_Jump, Player_State_LookUp/Crouch), ported rule for rule:
//   - the camera has its own world position (16.16) that follows Sonic through a vertical window of +-offset px;
//   - in the air (Mania: Player_Gravity_True / Player_Action_Jump) offset = 32 px, so jumps and short drops do not move it;
//   - on the ground the window shrinks by 1/8 a frame (Camera_LateUpdate: offset -= offset >> 3), so after a landing the
//     camera eases back over about 20 frames instead of CD's 6 px a frame pull, and on the ground it ends up locked again;
//   - it moves at most 24 px a frame (Camera->centerBounds.y; CD: 16);
//   - Sonic's focus row is screen centre - 16 (Camera_Create centerY), the same row as CD's SCREEN_SCROLL_UP;
//   - looking up / down is added to the screen position, not to the follow target (lookPos), up to 96 px both ways
//     (CD looks up 112 px, so the script's value is capped at -96 here; the 60-frame delay and 2 px steps are the same);
//   - the boundaries clamp only the picture, not the camera position, so the camera does not lag after a boundary
//     (Mania's boundaries move a few px a frame; a time travel switches CD's at once, so here the picture moves at most
//     24 px a frame unless the camera itself moved more).
// Kept from CD on purpose: the boundary movement (newYBoundary* lerps, level and boss scripts depend on them), the X axis
// (CAMERASTYLE_FOLLOW is the same rule as Mania's X follow: +-8 px window, 16 px a frame; the Sega CD style's look-ahead
// EXTENDED camera stays as the Spindash setting picks it), Screen.CameraEnabled = false (locked camera, cutscenes) and
// cameraAdjustY (the rolling offset, Mania's adjustY). Only zone stages (STAGELIST_REGULAR) use it: menus, title, special
// stages and the presentation stages keep the classic camera.
// Not in Mania: a safety net that keeps Sonic on screen when he moves more than 24 px a frame for a while (a teleport, the
// time travel spawn fix moving him, fast tubes); it never acts in normal running and jumping.

#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

int tfCameraStyle            = TF_CAM_CLASSIC;
char tfCameraStyleCfg[0x20]  = "classic";
int tfCameraOffsetY          = 0, tfCameraOffsetYCfg = 0;
static const char *tfCameraNames[TF_CAM_COUNT] = { "classic", "mania" };

#define TF_MANIA_AIR_OFFSET (32 << 16) // Player_Gravity_True: camera->offset.y = 0x200000
#define TF_MANIA_MAX_STEP   (24 << 16) // Camera->centerBounds.y = TO_FIXED(24)
#define TF_MANIA_LOOK_MAX   96         // Player_State_LookUp / Crouch: lookPos.y within -96..96

static struct {
    bool valid;
    int y;     // camera position (world, 16.16), Mania's camera->position.y
    int off;   // vertical window (16.16), camera->offset.y
    int lastA; // yScrollA this code wrote last frame; anything else means someone else moved the screen
} tfCam;

const char *TF_CameraStyleName(int style) { return style >= 0 && style < TF_CAM_COUNT ? tfCameraNames[style] : "?"; }

int TF_CameraStyleFromName(const char *name)
{
    if (!name || !*name)
        return -1;
    for (int s = 0; s < TF_CAM_COUNT; ++s)
        if (!strcasecmp(name, tfCameraNames[s]))
            return s;
    if (name[0] >= '0' && name[0] <= '9' && !name[1] && atoi(name) < TF_CAM_COUNT)
        return atoi(name);
    return -1;
}

void TF_CameraInitSettings()
{
    const char *e = getenv("RSDK_TF_CAMERA");
    int s         = TF_CameraStyleFromName(e && *e ? e : tfCameraStyleCfg);
    tfCameraStyle = s >= 0 ? s : TF_CAM_CLASSIC;
    tfCameraOffsetY = tfCameraOffsetYCfg;
    if ((e = getenv("RSDK_TF_CAMERA_OFFSETY")) && *e)
        tfCameraOffsetY = atoi(e);
    if (tfCameraOffsetY < -64)
        tfCameraOffsetY = -64;
    if (tfCameraOffsetY > 64)
        tfCameraOffsetY = 64;
    tfCam.valid = false;
    printf("TF: camera style %s", TF_CameraStyleName(tfCameraStyle));
    if (tfCameraOffsetY)
        printf(" (focus %+d px)", tfCameraOffsetY);
    printf("\n");
}

void TF_SetCameraStyle(int style, bool notify)
{
    if (style < 0 || style >= TF_CAM_COUNT)
        return;
    tfCameraStyle = style;
    StrCopy(tfCameraStyleCfg, tfCameraNames[style]);
    tfCam.valid = false; // the mania camera starts from the picture as it is (no jump)
    printf("TF: camera style %s\n", tfCameraNames[style]);
    if (notify)
        TF_Notice(style == TF_CAM_MANIA ? "CAMERA: MANIA" : "CAMERA: CLASSIC");
}

void TF_CameraReset() { tfCam.valid = false; } // #52: the screen size changed

// start of every stage load: a normal load (next act, death, restart) starts the camera afresh; a time travel keeps it
// (the swap restores yScrollA from the carry, so the position, the window and the unclamped part carry over)
void TF_CameraStageLoad()
{
    if (!tfSwapLoading)
        tfCam.valid = false;
}

// The vertical half of the player camera. Returns false when the classic code should run.
bool TF_CameraManiaY(Player *player)
{
    if (tfCameraStyle != TF_CAM_MANIA || activeStageList != STAGELIST_REGULAR) {
        tfCam.valid = false;
        return false;
    }

    const int focus = SCREEN_SCROLL_UP + tfCameraOffsetY; // Camera_Create: centerY = ScreenInfo->center.y - 16
    if (player->lookPos < -TF_MANIA_LOOK_MAX)
        player->lookPos = -TF_MANIA_LOOK_MAX;
    if (player->lookPos > TF_MANIA_LOOK_MAX)
        player->lookPos = TF_MANIA_LOOK_MAX;
    int target = player->YPos + cameraAdjustY * 0x10000; // CD's rolling offset (Mania: target->position.y - adjustY)

    bool resync = !tfCam.valid || yScrollA != tfCam.lastA;
    if (resync) {
        // first frame, or a script / teleport / stage start moved the screen: take the picture as it is if Sonic is on it,
        // else centre on him
        int y = (yScrollA + focus - player->lookPos) * 0x10000;
        int rel = (target - y) >> 16;
        tfCam.y     = rel < -focus || rel > SCREEN_YSIZE - focus ? target : y;
        tfCam.off   = TF_MANIA_AIR_OFFSET;
        tfCam.valid = true;
    }

    int y0 = tfCam.y;

    // Player_Gravity_True / Player_Action_Jump: in the air the window is 32 px. CD's TrackScroll is exactly "in the air"
    // (Player_HandleAirMovement, jump, hurt) and also what scripted objects (3D ramp, launcher) set for this purpose.
    if (player->trackScroll)
        tfCam.off = TF_MANIA_AIR_OFFSET;

    // Camera_State_FollowXY, Y part
    if (target > tfCam.y + tfCam.off) {
        int d = target - tfCam.y - tfCam.off;
        tfCam.y += d > TF_MANIA_MAX_STEP ? TF_MANIA_MAX_STEP : d;
    }
    else if (target < tfCam.y - tfCam.off) {
        int d = target + tfCam.off - tfCam.y;
        tfCam.y += d < -TF_MANIA_MAX_STEP ? -TF_MANIA_MAX_STEP : d;
    }

    // safety net (not Mania): Sonic's centre stays at least 32 px inside the screen (looking up / down not counted)
    {
        int lo = (32 - focus) * 0x10000, hi = (SCREEN_YSIZE - 32 - focus) * 0x10000;
        if (target - tfCam.y < lo)
            tfCam.y = target - lo;
        if (target - tfCam.y > hi)
            tfCam.y = target - hi;
    }

    // Camera_LateUpdate: on the ground the window shrinks back to 0
    if (!player->trackScroll)
        tfCam.off -= tfCam.off >> 3;

    // Camera_SetCameraBounds: the picture, clamped to the boundaries, then the shake
    int sy = (tfCam.y >> 16) + player->lookPos - focus;
    // A time travel switches the boundaries at once (Mania's move a few px a frame), so a camera that was held by the old
    // period's boundary would jump to where it really is. The picture moves at most as fast as the camera (24 px a frame,
    // more only when the safety net moved it), then the new boundaries apply.
    if (!resync) {
        int step = abs(tfCam.y - y0) >> 16;
        if (step < (TF_MANIA_MAX_STEP >> 16) + 2) // + look up / down
            step = (TF_MANIA_MAX_STEP >> 16) + 2;
        if (sy > tfCam.lastA + step)
            sy = tfCam.lastA + step;
        if (sy < tfCam.lastA - step)
            sy = tfCam.lastA - step;
    }
    if (sy < yBoundary1)
        sy = yBoundary1;
    if (sy + SCREEN_YSIZE > yBoundary2)
        sy = yBoundary2 - SCREEN_YSIZE;
    yScrollA    = sy;
    yScrollB    = sy + SCREEN_YSIZE;
    tfCam.lastA = sy;
    // the classic code's ground ease starts from the current picture if the style is switched back (it recomputes
    // yScrollMove from screenYPos when it sees 32)
    yScrollMove        = 32;
    yScrollOffset      = sy + cameraShakeY;
    player->screenYPos = (player->YPos >> 16) - yScrollOffset;
    return true;
}

#endif
