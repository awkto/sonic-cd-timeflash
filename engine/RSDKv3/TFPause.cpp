#include "RetroEngine.hpp"

// TimeFlash pause status panel (issue #67): while the game's own pause menu is open in a zone stage, a card on the left of the
// screen (the menu covers the right) shows where you are and what is left to do there:
//  - zone and act
//  - the time period you are in (HUD.CurrentTimePeriod, entity 24's property value)
//  - acts 1 and 2: whether the machine in the Past (Transporter_Destroyed, it decides the Good Future) and the Metal Sonic hologram
//    (MetalSonic_Destroyed) are destroyed; the scripts clear both at the end of every act
//  - the time stones collected (SpecialStage.TimeStones, 7 bits)
// It is drawn on the UI layer (TFUI.cpp) over the scaled game picture, on a see-through canvas, so the paused game and the menu
// are untouched (no script, entity or frame buffer changes; the harness trace is the same as without it).

#if !RETRO_USE_ORIGINAL_CODE

#define P_SURFACE TF_RGB(0x12, 0x15, 0x2b)
#define P_LINE    TF_RGB(0x30, 0x35, 0x5c)
#define P_INK     TF_RGB(0xf0, 0xf1, 0xfa)
#define P_DIM     TF_RGB(0x96, 0x9b, 0xbe)
#define P_FAINT   TF_RGB(0x6c, 0x71, 0x99)
#define P_ACCENT  TF_RGB(0xff, 0xc4, 0x29)
#define P_GOOD    TF_RGB(0x6b, 0xe2, 0x9a)
#define P_BAD     TF_RGB(0xff, 0x6b, 0x6b)
#define P_BLUE    TF_RGB(0x4d, 0x8d, 0xff)

static const char *tfPauseZones[7] = { "Palmtree Panic",  "Collision Chaos",   "Tidal Tempest",   "Quartz Quadrant",
                                       "Wacky Workbench", "Stardust Speedway", "Metallic Madness" };

// zone index 0-6 and act 1-3 of a zone stage folder (R11A .. R83D), else false
static bool TF_PauseStage(int *zone, int *act)
{
    const char *f = currentStageFolder;
    if (f[0] != 'R' || f[1] < '1' || f[1] > '8' || f[1] == '2' || f[2] < '1' || f[2] > '3' || f[3] < 'A' || f[3] > 'D' || f[4])
        return false;
    *zone = f[1] == '1' ? 0 : f[1] - '2';
    *act  = f[2] - '0';
    return true;
}

// the pause menu (entity 9, "Pause Menu") is coming in or shown; out: 0..1 opacity and the menu's left edge (screen px)
static bool TF_PauseMenuOpen(float *alpha, float *menuX)
{
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_PAUSED || activeStageList != STAGELIST_REGULAR)
        return false;
    int zone, act;
    if (!TF_PauseStage(&zone, &act))
        return false;
    Entity &m = objectEntityList[9];
    if (!StrComp(typeNames[m.type], "PauseMenu"))
        return false;
    float a = 0;
    switch (m.state) {
        case 1: // sliding in: Value0 timer up to the property value (12-15)
            a = m.propertyValue > 0 ? 0.6f * m.values[0] / m.propertyValue : 0;
            break;
        case 2: a = 0.6f + 0.4f * m.alpha / 255.f; break; // the buttons fade in
        case 3:
        case 4: a = 1; break; // controls, a choice flashing
        default: return false;  // resuming (slides out) or leaving the stage
    }
    *alpha = a < 0 ? 0 : a > 1 ? 1 : a;
    *menuX = (float)m.XPos; // the script keeps screen px here, not 16.16
    return true;
}

bool tfPausePanelOff = false; // the Android app draws its own pause panel (nativeSetPausePanel)

bool TF_PauseInfoVisible()
{
    float a, x;
    return !tfPausePanelOff && TF_PauseMenuOpen(&a, &x);
}

// The pause state for a host app's own panel (the Android app's pause screen): out[0] = 1 while the game's pause menu is coming
// in or shown, [1] zone 0-6, [2] act 1-3, [3] period (0 Present, 1 Past, 2 Good Future, 3 Bad Future), [4] time stone bits,
// [5] the Past's machine destroyed, [6] the Metal Sonic hologram destroyed, [7] the menu state (3 = waiting for a choice),
// [8] the highlighted button (0 continue, 1 restart, 2 exit)
void TF_PauseState(int *out)
{
    float a, x;
    int zone = 0, act = 0;
    for (int i = 0; i < 9; ++i) out[i] = 0;
    if (!TF_PauseMenuOpen(&a, &x) || !TF_PauseStage(&zone, &act))
        return;
    Entity &m = objectEntityList[9];
    int period = objectEntityList[24].propertyValue;
    out[0] = 1;
    out[1] = zone;
    out[2] = act;
    out[3] = period >= 0 && period <= 3 ? period : 0;
    int bits = TF_GetGlobal("SpecialStage.TimeStones");
    out[4] = bits < 0 ? 0 : bits & 0x7F;
    out[5] = TF_GetGlobal("Transporter_Destroyed") == 1;
    out[6] = TF_GetGlobal("MetalSonic_Destroyed") == 1;
    out[7] = m.state;
    out[8] = m.values[1];
}

// Picks a pause menu button as if it was highlighted and confirmed with A (PauseMenu.txt, PAUSEMENU_CONTROLS -> CONFIRMED):
// 0 continue, 1 restart, 2 exit. Only while the menu waits for a choice; from the engine thread.
bool TF_PauseSelect(int button)
{
    float a, x;
    if (button < 0 || button > 2 || !TF_PauseMenuOpen(&a, &x))
        return false;
    Entity &m = objectEntityList[9];
    if (m.state != 3)
        return false;
    m.values[1] = button; // SelectedButton
    m.values[0] = 0;      // Timer
    m.alpha     = 248;
    m.state     = 4;      // PAUSEMENU_CONFIRMED
    PlaySfx(27, false);   // SFX_G_SELECT
    printf("TF: pause menu: button %d picked by the app\n", button);
    return true;
}

// While the host app shows its own pause screen (tfPausePanelOff) the game's pause menu stays on as the pause logic, but its list
// is hidden: of its draw calls only the PAUSE title (frame 4, on its bar at y 202), the bars and the white wash are kept, so the
// frozen game picture shows with the PAUSE title (the paused stage is not redrawn, the frame buffer keeps the last game frame).
// Called by the script draw opcodes for entity 9; rectW / rectH: a DrawRect's size, rectW -1 for a sprite.
bool TF_PauseDrawHidden(int frame, int rectW, int rectH)
{
    // (also while it slides out after a choice: the stage runs again by then)
    if (!tfPausePanelOff || objectLoop != 9 || Engine.gameMode != ENGINE_MAINGAME || activeStageList != STAGELIST_REGULAR)
        return false;
    int zone, act;
    if (!TF_PauseStage(&zone, &act) || !StrComp(typeNames[objectEntityList[9].type], "PauseMenu"))
        return false;
    if (rectW >= 0)
        return rectW == 128 && rectH >= 200; // the black column behind the list (the white wash and the title bars stay)
    return frame != 4;       // the list's backdrop, buttons and Sonic cursor
}

// ... and nothing may drive the hidden list: keys and touches never reach it; Start (a gamepad or keyboard) resumes as Continue
// would. Before the paused objects run (Scene.cpp, STAGEMODE_PAUSED).
void TF_PauseFilterInput()
{
    float a, x;
    if (!tfPausePanelOff || !TF_PauseMenuOpen(&a, &x))
        return;
    bool start = keyPress.start;
    keyPress   = InputData();
    keyDown    = InputData();
    touches    = 0;
    if (start && objectEntityList[9].state == 3)
        TF_PauseSelect(0);
}

float TF_PauseInfoAlpha()
{
    float a = 0, x;
    TF_PauseMenuOpen(&a, &x);
    return a;
}

static void TF_PauseRow(TFCanvas *c, float x, float y, float w, const char *label, const char *sub, const char *value, uint32_t col, float a)
{
    TFUI_Text(c, TF_FONT_BOLD, 7.2f, x, y, label, P_INK, a);
    if (sub)
        TFUI_Text(c, TF_FONT_BODY, 5.6f, x, y + 8, sub, P_FAINT, a);
    float vw = TFUI_TextWidth(TF_FONT_BOLD, 6.4f, value, 0.02f) + 10;
    TFUI_RoundRect(c, x + w - vw, y - 7.5f, vw, 10.5f, 5.25f, col, a * 0.16f);
    TFUI_RoundRect(c, x + w - vw, y - 7.5f, vw, 10.5f, 5.25f, col, a * 0.6f, 0.5f);
    TFUI_Text(c, TF_FONT_BOLD, 6.4f, x + w - vw * 0.5f, y + 0.3f, value, col, a, TF_ALIGN_CENTER, 0.02f);
}

void TF_PauseInfoDraw(TFCanvas *c)
{
    float a, menuX;
    int zone, act;
    if (!TF_PauseMenuOpen(&a, &menuX) || !TF_PauseStage(&zone, &act))
        return;
    a = 1; // the layer's alpha (TF_PauseInfoAlpha) does the fade

    // the menu's layout is 240 lines, centred on a taller (zoomed) screen; its bottom strip is at 202
    float oy = (c->vh - 240) * 0.5f;
    float right = fminf(menuX, c->vw - 128) - 10;
    float x = 10, w = fminf(right - x, 250), y = oy + 16, h = 138;
    if (w < 150)
        return;
    x = (right - w) * 0.5f + 5; // centred in the space left of the menu
    TFUI_RoundRect(c, x, y, w, h, 8, P_SURFACE, a * 0.92f);
    TFUI_RoundRect(c, x, y, w, h, 8, P_LINE, a, 0.6f);

    float px = x + 12, pw = w - 24, cy = y + 15;
    TFUI_Text(c, TF_FONT_BOLD, 5.6f, px, cy, "STATUS", P_FAINT, a, TF_ALIGN_LEFT, 0.14f);
    // zone and act
    cy += 17;
    TFUI_Text(c, TF_FONT_BOLD, 13, px, cy, tfPauseZones[zone], P_INK, a);
    char actStr[0x10];
    snprintf(actStr, sizeof(actStr), "ACT %d", act);
    float aw = TFUI_TextWidth(TF_FONT_BOLD, 6.4f, actStr, 0.08f) + 12;
    TFUI_RoundRect(c, px + pw - aw, cy - 10, aw, 12, 6, P_ACCENT, a * 0.18f);
    TFUI_RoundRect(c, px + pw - aw, cy - 10, aw, 12, 6, P_ACCENT, a * 0.7f, 0.5f);
    TFUI_Text(c, TF_FONT_BOLD, 6.4f, px + pw - aw * 0.5f, cy - 1.6f, actStr, P_ACCENT, a, TF_ALIGN_CENTER, 0.08f);

    // time period
    static const char *periodNames[4]  = { "Present", "Past", "Good Future", "Bad Future" };
    static const uint32_t periodCol[4] = { P_BLUE, P_ACCENT, P_GOOD, P_BAD };
    int period = objectEntityList[24].propertyValue;
    if (period < 0 || period > 3)
        period = 0;
    cy += 20;
    TF_PauseRow(c, px, cy, pw, "Time period", NULL, periodNames[period], periodCol[period], a);

    TFUI_Rect(c, px, cy + 8, pw, 0.6f, P_LINE, a);
    // the Past's machine and the Metal Sonic hologram (acts 1 and 2 only)
    int machine = TF_GetGlobal("Transporter_Destroyed"), holo = TF_GetGlobal("MetalSonic_Destroyed");
    cy += 22;
    if (act == 3) {
        TF_PauseRow(c, px, cy, pw, "Robot machine", "In the Past of acts 1 and 2", "None in act 3", P_FAINT, a);
        cy += 21;
        TF_PauseRow(c, px, cy, pw, "Metal Sonic hologram", "In the Past of acts 1 and 2", "None in act 3", P_FAINT, a);
    }
    else {
        TF_PauseRow(c, px, cy, pw, "Robot machine", "In the Past; destroy it for a Good Future", machine == 1 ? "Destroyed" : "Still running",
                    machine == 1 ? P_GOOD : P_BAD, a);
        cy += 21;
        TF_PauseRow(c, px, cy, pw, "Metal Sonic hologram", "In the Past", holo == 1 ? "Destroyed" : "Still there", holo == 1 ? P_GOOD : P_BAD,
                    a);
    }

    TFUI_Rect(c, px, cy + 13, pw, 0.6f, P_LINE, a);
    // time stones
    int bits = TF_GetGlobal("SpecialStage.TimeStones");
    if (bits < 0)
        bits = 0;
    int n = 0;
    for (int i = 0; i < 7; ++i) n += (bits >> i) & 1;
    cy += 28;
    TFUI_Text(c, TF_FONT_BOLD, 7.2f, px, cy, "Time stones", P_INK, a);
    static const uint32_t stoneCol[7] = { TF_RGB(0x5d, 0xa8, 0xff), TF_RGB(0x6b, 0xe2, 0x9a), TF_RGB(0xff, 0xe0, 0x4d), TF_RGB(0xff, 0x8c, 0x1a),
                                          TF_RGB(0xff, 0x6b, 0x9a), TF_RGB(0xc8, 0x9c, 0xff), TF_RGB(0xe8, 0xec, 0xff) };
    char cnt[0x10];
    snprintf(cnt, sizeof(cnt), "%d / 7", n);
    float cw = TFUI_TextWidth(TF_FONT_BOLD, 6.6f, cnt);
    TFUI_Text(c, TF_FONT_BOLD, 6.6f, px + pw, cy, cnt, n ? P_INK : P_FAINT, a, TF_ALIGN_RIGHT);
    float sx = px + pw - cw - 8 - 6 * 10.5f;
    for (int i = 0; i < 7; ++i) {
        float gx = sx + i * 10.5f - 4, gy = cy - 2.5f;
        if ((bits >> i) & 1)
            TFUI_Circle(c, gx, gy, 3.6f, stoneCol[i], a);
        else
            TFUI_Circle(c, gx, gy, 3.4f, P_FAINT, a * 0.8f, 0.6f);
    }
}

#endif
