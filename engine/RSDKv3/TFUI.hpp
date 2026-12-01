#ifndef TFUI_H
#define TFUI_H

// TimeFlash in-engine UI toolkit (issue #36): a small immediate-mode software rasterizer for the front end.
//
// The game renders at SCREEN_XSIZE x SCREEN_YSIZE (about 424x240) and is scaled up when it is presented. The UI is NOT drawn
// into that small frame buffer: it is drawn into its own 32-bit canvas at the size the game picture has on screen (window /
// canvas pixels, capped), and that canvas is put on top of the scaled game picture at present time (FlipScreen):
//   - SDL_Renderer path (web, Android, the release desktop builds): one streaming texture, SDL_RenderCopy over the game
//   - OpenGL path (the dev desktop build): one texture on the same full-view quad as the game
// Layout is in game ("virtual") pixels, 0..SCREEN_XSIZE x 0..SCREEN_YSIZE, so it lines up with the game picture and the
// touch / mouse coordinates; the canvas scale (pixels per virtual pixel, usually 2-5) only decides how sharp it is.
// Text is Inter (SIL OFL 1.1, engine/dependencies/all/inter), rasterized with stb_truetype at the real pixel size (no
// scaling of pre-baked glyphs), shapes are drawn with analytic anti-aliasing.
// The test harness screenshot composites the same canvas over the frame buffer (TFUI_CompositeShot).

#if !RETRO_USE_ORIGINAL_CODE

#include <stdint.h>

struct TFCanvas {
    uint32_t *px; // 0xAABBGGRR (bytes R, G, B, A in memory = GL_RGBA / SDL_PIXELFORMAT_ABGR8888), always opaque
    int w, h;     // pixels
    float s;      // pixels per virtual (game) pixel
    float vw, vh; // virtual size (SCREEN_XSIZE, SCREEN_YSIZE)
    // clip rectangle (pixels)
    int cx0, cy0, cx1, cy1;
};

enum { TF_FONT_BODY, TF_FONT_BOLD, TF_FONT_LOGO, TF_FONT_COUNT };
enum { TF_ALIGN_LEFT, TF_ALIGN_CENTER, TF_ALIGN_RIGHT };

// colours are 0xRRGGBB
#define TF_RGB(r, g, b) ((uint32_t)(((r) << 16) | ((g) << 8) | (b)))
uint32_t TFUI_Mix(uint32_t a, uint32_t b, float t);

void TFUI_Clip(TFCanvas *c, float x, float y, float w, float h); // virtual units; TFUI_ClipReset to undo
void TFUI_ClipReset(TFCanvas *c);
void TFUI_Fill(TFCanvas *c, uint32_t rgb);
void TFUI_Rect(TFCanvas *c, float x, float y, float w, float h, uint32_t rgb, float a);
void TFUI_VGradient(TFCanvas *c, float x, float y, float w, float h, uint32_t top, uint32_t bottom, float a);
void TFUI_HGradient(TFCanvas *c, float x, float y, float w, float h, uint32_t left, uint32_t right, float aLeft, float aRight);
// rounded rectangle, filled; with stroke > 0 only a ring of that width (virtual px) inside the edge
void TFUI_RoundRect(TFCanvas *c, float x, float y, float w, float h, float r, uint32_t rgb, float a, float stroke = 0);
void TFUI_Circle(TFCanvas *c, float cx, float cy, float r, uint32_t rgb, float a, float stroke = 0);
// soft radial glow (alpha falls off to 0 at r)
void TFUI_Glow(TFCanvas *c, float cx, float cy, float rx, float ry, uint32_t rgb, float a);

// Text. size = em size in virtual px, y = baseline. tracking = extra space between letters, in em.
float TFUI_TextWidth(int font, float size, const char *utf8, float tracking = 0);
float TFUI_Text(TFCanvas *c, int font, float size, float x, float y, const char *utf8, uint32_t rgb, float a, int align = TF_ALIGN_LEFT,
                float tracking = 0);
// vertical gradient across the cap height (logo)
float TFUI_TextGrad(TFCanvas *c, int font, float size, float x, float y, const char *utf8, uint32_t top, uint32_t mid, uint32_t bottom, float a,
                    int align = TF_ALIGN_LEFT, float tracking = 0);
float TFUI_CapHeight(int font, float size);
// greedy word wrap into lines no wider than maxW; returns the line count, lines written to out (each up to 0x80 chars)
int TFUI_Wrap(int font, float size, const char *utf8, float maxW, char out[][0x80], int maxLines);

// ---- presentation ----
// The canvas the front end draws into, sized for an output of pw x ph pixels showing the whole game picture.
// Returns NULL when nothing is to be drawn (no UI visible).
TFCanvas *TFUI_Render(int pw, int ph);
bool TFUI_Visible(); // the front end or the pause status panel (TFPause.cpp) is shown
float TFUI_Alpha(); // overall opacity of the UI layer (0..1)
// harness screenshot: composites the UI over the frame buffer at `scale` x the game size. Returns false = no UI shown.
bool TFUI_CompositeShot(int scale, int *w, int *h, unsigned char **rgb);

#endif
#endif
