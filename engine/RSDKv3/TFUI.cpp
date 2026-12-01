// TimeFlash UI toolkit (issue #36): see TFUI.hpp.
#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <math.h>
#include <unordered_map>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../dependencies/all/stb/stb_truetype.h"
#include "TFFontData.h"

// ---- fonts ----
struct TFFont {
    stbtt_fontinfo info;
    bool ok;
    int ascent, descent, lineGap, capH;
};
static TFFont tfFonts[TF_FONT_COUNT];
static bool tfFontsInit = false;

static void TFUI_InitFonts()
{
    if (tfFontsInit)
        return;
    tfFontsInit                = true;
    const unsigned char *d[3] = { tfFontInterMedium, tfFontInterSemiBold, tfFontInterExtraBoldItalic };
    for (int i = 0; i < TF_FONT_COUNT; ++i) {
        TFFont &f = tfFonts[i];
        f.ok      = stbtt_InitFont(&f.info, d[i], stbtt_GetFontOffsetForIndex(d[i], 0)) != 0;
        if (!f.ok) {
            printf("TF: ui: font %d failed to load\n", i);
            continue;
        }
        stbtt_GetFontVMetrics(&f.info, &f.ascent, &f.descent, &f.lineGap);
        int x0, y0, x1, y1;
        if (stbtt_GetCodepointBox(&f.info, 'H', &x0, &y0, &x1, &y1))
            f.capH = y1;
        else
            f.capH = (int)(f.ascent * 0.7f);
    }
}

struct TFGlyph {
    int w, h, xoff, yoff;
    std::vector<unsigned char> bmp;
};
static std::unordered_map<unsigned long long, TFGlyph> tfGlyphs;

static const TFGlyph &TFUI_Glyph(int font, int px, int cp, int sub)
{
    unsigned long long key = ((unsigned long long)font << 48) | ((unsigned long long)px << 32) | ((unsigned long long)cp << 4) | sub;
    auto it                = tfGlyphs.find(key);
    if (it != tfGlyphs.end())
        return it->second;
    if (tfGlyphs.size() > 4000) // a lot of sizes went by (window resized many times): start over
        tfGlyphs.clear();
    TFGlyph &g = tfGlyphs[key];
    TFFont &f  = tfFonts[font];
    float sc   = stbtt_ScaleForMappingEmToPixels(&f.info, (float)px);
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBoxSubpixel(&f.info, cp, sc, sc, sub * 0.25f, 0, &x0, &y0, &x1, &y1);
    g.w    = x1 - x0;
    g.h    = y1 - y0;
    g.xoff = x0;
    g.yoff = y0;
    if (g.w > 0 && g.h > 0) {
        g.bmp.resize((size_t)g.w * g.h);
        stbtt_MakeCodepointBitmapSubpixel(&f.info, g.bmp.data(), g.w, g.h, g.w, sc, sc, sub * 0.25f, 0, cp);
    }
    else {
        g.w = g.h = 0;
    }
    return g;
}

static int TFUI_NextCP(const char *&s)
{
    unsigned char c = (unsigned char)*s;
    if (!c)
        return 0;
    if (c < 0x80) {
        ++s;
        return c;
    }
    int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    int cp = n == 1 ? (c & 0x1F) : n == 2 ? (c & 0x0F) : (c & 0x07);
    ++s;
    for (int i = 0; i < n; ++i) {
        if ((*s & 0xC0) != 0x80)
            return '?';
        cp = (cp << 6) | (*s & 0x3F);
        ++s;
    }
    return n ? cp : '?';
}

// ---- pixels ----
static inline uint32_t ToCanvas(uint32_t rgb) { return 0xFF000000u | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF); }

static inline void Blend(uint32_t *d, uint32_t c, int a) // c canvas order, a 0..256
{
    if (a <= 0)
        return;
    if (a >= 256) {
        *d = c;
        return;
    }
    uint32_t s = *d;
    int r = s & 0xFF, g = (s >> 8) & 0xFF, b = (s >> 16) & 0xFF;
    int cr = c & 0xFF, cg = (c >> 8) & 0xFF, cb = (c >> 16) & 0xFF;
    int da = s >> 24;
    if (da < 255) { // a see-through canvas (the pause panel): "over" with straight alpha
        int sa = a * 255 >> 8;
        int oa = sa + (da * (255 - sa) + 127) / 255;
        if (oa <= 0)
            return;
        int wd = da * (255 - sa) / 255;
        r = (cr * sa + r * wd) / oa;
        g = (cg * sa + g * wd) / oa;
        b = (cb * sa + b * wd) / oa;
        *d = ((uint32_t)oa << 24) | (b << 16) | (g << 8) | r;
        return;
    }
    r += ((cr - r) * a) >> 8;
    g += ((cg - g) * a) >> 8;
    b += ((cb - b) * a) >> 8;
    *d = 0xFF000000u | (b << 16) | (g << 8) | r;
}

uint32_t TFUI_Mix(uint32_t a, uint32_t b, float t)
{
    if (t <= 0)
        return a;
    if (t >= 1)
        return b;
    int ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    int br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    return TF_RGB((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t));
}

void TFUI_ClipReset(TFCanvas *c)
{
    c->cx0 = 0;
    c->cy0 = 0;
    c->cx1 = c->w;
    c->cy1 = c->h;
}

void TFUI_Clip(TFCanvas *c, float x, float y, float w, float h)
{
    c->cx0 = (int)fmaxf(0, floorf(x * c->s));
    c->cy0 = (int)fmaxf(0, floorf(y * c->s));
    c->cx1 = (int)fminf((float)c->w, ceilf((x + w) * c->s));
    c->cy1 = (int)fminf((float)c->h, ceilf((y + h) * c->s));
}

void TFUI_Fill(TFCanvas *c, uint32_t rgb)
{
    uint32_t v = ToCanvas(rgb);
    for (int y = c->cy0; y < c->cy1; ++y) {
        uint32_t *row = c->px + (size_t)y * c->w;
        for (int x = c->cx0; x < c->cx1; ++x) row[x] = v;
    }
}

// coverage of [p0, p1) (pixel coords, float) over the pixel [i, i+1)
static inline float SpanCov(float p0, float p1, int i)
{
    float a = fmaxf(p0, (float)i), b = fminf(p1, (float)i + 1);
    return b > a ? b - a : 0;
}

void TFUI_Rect(TFCanvas *c, float x, float y, float w, float h, uint32_t rgb, float a)
{
    if (a <= 0 || w <= 0 || h <= 0)
        return;
    float X0 = x * c->s, Y0 = y * c->s, X1 = (x + w) * c->s, Y1 = (y + h) * c->s;
    int ix0 = (int)fmaxf((float)c->cx0, floorf(X0)), ix1 = (int)fminf((float)c->cx1, ceilf(X1));
    int iy0 = (int)fmaxf((float)c->cy0, floorf(Y0)), iy1 = (int)fminf((float)c->cy1, ceilf(Y1));
    uint32_t v = ToCanvas(rgb);
    for (int py = iy0; py < iy1; ++py) {
        float cy        = SpanCov(Y0, Y1, py);
        uint32_t *row   = c->px + (size_t)py * c->w;
        int full        = (int)(a * cy * 256);
        for (int px = ix0; px < ix1; ++px) {
            float cx = (px >= X0 && px + 1 <= X1) ? 1.f : SpanCov(X0, X1, px);
            Blend(&row[px], v, cx >= 1.f ? full : (int)(a * cy * cx * 256));
        }
    }
}

void TFUI_VGradient(TFCanvas *c, float x, float y, float w, float h, uint32_t top, uint32_t bottom, float a)
{
    float Y0 = y * c->s, Y1 = (y + h) * c->s;
    int iy0 = (int)fmaxf((float)c->cy0, floorf(Y0)), iy1 = (int)fminf((float)c->cy1, ceilf(Y1));
    for (int py = iy0; py < iy1; ++py) {
        float t = (py + 0.5f - Y0) / fmaxf(1.f, Y1 - Y0);
        TFCanvas row = *c;
        row.cy0 = py;
        row.cy1 = py + 1;
        TFUI_Rect(&row, x, y, w, h, TFUI_Mix(top, bottom, t), a);
    }
}

void TFUI_HGradient(TFCanvas *c, float x, float y, float w, float h, uint32_t left, uint32_t right, float aLeft, float aRight)
{
    float X0 = x * c->s, X1 = (x + w) * c->s, Y0 = y * c->s, Y1 = (y + h) * c->s;
    int ix0 = (int)fmaxf((float)c->cx0, floorf(X0)), ix1 = (int)fminf((float)c->cx1, ceilf(X1));
    int iy0 = (int)fmaxf((float)c->cy0, floorf(Y0)), iy1 = (int)fminf((float)c->cy1, ceilf(Y1));
    for (int px = ix0; px < ix1; ++px) {
        float t   = (px + 0.5f - X0) / fmaxf(1.f, X1 - X0);
        float cx  = SpanCov(X0, X1, px);
        uint32_t v = ToCanvas(TFUI_Mix(left, right, t));
        float a   = aLeft + (aRight - aLeft) * t;
        for (int py = iy0; py < iy1; ++py) Blend(&c->px[(size_t)py * c->w + px], v, (int)(a * cx * SpanCov(Y0, Y1, py) * 256));
    }
}

// signed distance (pixels) from p to a rounded box with centre (bx, by), half size (hx, hy), corner radius r
static inline float BoxSDF(float px, float py, float bx, float by, float hx, float hy, float r)
{
    float qx = fabsf(px - bx) - (hx - r), qy = fabsf(py - by) - (hy - r);
    float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}

void TFUI_RoundRect(TFCanvas *c, float x, float y, float w, float h, float r, uint32_t rgb, float a, float stroke)
{
    if (a <= 0 || w <= 0 || h <= 0)
        return;
    float s  = c->s;
    float X0 = x * s, Y0 = y * s, X1 = (x + w) * s, Y1 = (y + h) * s;
    float R  = fminf(r * s, fminf(X1 - X0, Y1 - Y0) * 0.5f);
    float T  = stroke * s;
    float bx = (X0 + X1) * 0.5f, by = (Y0 + Y1) * 0.5f, hx = (X1 - X0) * 0.5f, hy = (Y1 - Y0) * 0.5f;
    int ix0 = (int)fmaxf((float)c->cx0, floorf(X0)), ix1 = (int)fminf((float)c->cx1, ceilf(X1));
    int iy0 = (int)fmaxf((float)c->cy0, floorf(Y0)), iy1 = (int)fminf((float)c->cy1, ceilf(Y1));
    uint32_t v = ToCanvas(rgb);
    int A      = (int)(a * 256);
    for (int py = iy0; py < iy1; ++py) {
        uint32_t *row = c->px + (size_t)py * c->w;
        float yc      = py + 0.5f;
        // rows clear of the corners and of the top / bottom edge: only the left / right edge pixels need the distance
        bool straight = yc > Y0 + R + 1 && yc < Y1 - R - 1 && (T <= 0 || (yc > Y0 + T + 1 && yc < Y1 - T - 1));
        if (straight) {
            int e = (int)ceilf((T > 0 ? T : 0) + 1.5f);
            int l1 = (int)fminf((float)ix1, floorf(X0) + e), r0 = (int)fmaxf((float)ix0, ceilf(X1) - e);
            for (int px = ix0; px < l1; ++px) {
                float d   = BoxSDF(px + 0.5f, yc, bx, by, hx, hy, R);
                float cov = fminf(fmaxf(0.5f - d, 0), 1);
                if (T > 0)
                    cov -= fminf(fmaxf(0.5f - (d + T), 0), 1);
                Blend(&row[px], v, (int)(A * cov));
            }
            if (T <= 0)
                for (int px = l1 > ix0 ? l1 : ix0; px < r0; ++px) Blend(&row[px], v, A);
            for (int px = r0 > l1 ? r0 : l1; px < ix1; ++px) {
                float d   = BoxSDF(px + 0.5f, yc, bx, by, hx, hy, R);
                float cov = fminf(fmaxf(0.5f - d, 0), 1);
                if (T > 0)
                    cov -= fminf(fmaxf(0.5f - (d + T), 0), 1);
                Blend(&row[px], v, (int)(A * cov));
            }
            continue;
        }
        for (int px = ix0; px < ix1; ++px) {
            float d   = BoxSDF(px + 0.5f, yc, bx, by, hx, hy, R);
            float cov = fminf(fmaxf(0.5f - d, 0), 1);
            if (T > 0)
                cov -= fminf(fmaxf(0.5f - (d + T), 0), 1);
            if (cov > 0)
                Blend(&row[px], v, (int)(A * cov));
        }
    }
}

void TFUI_Circle(TFCanvas *c, float cx, float cy, float r, uint32_t rgb, float a, float stroke)
{
    TFUI_RoundRect(c, cx - r, cy - r, r * 2, r * 2, r, rgb, a, stroke);
}

void TFUI_Glow(TFCanvas *c, float cx, float cy, float rx, float ry, uint32_t rgb, float a)
{
    float s = c->s, CX = cx * s, CY = cy * s, RX = rx * s, RY = ry * s;
    int ix0 = (int)fmaxf((float)c->cx0, floorf(CX - RX)), ix1 = (int)fminf((float)c->cx1, ceilf(CX + RX));
    int iy0 = (int)fmaxf((float)c->cy0, floorf(CY - RY)), iy1 = (int)fminf((float)c->cy1, ceilf(CY + RY));
    uint32_t v = ToCanvas(rgb);
    for (int py = iy0; py < iy1; ++py) {
        float dy      = (py + 0.5f - CY) / RY;
        uint32_t *row = c->px + (size_t)py * c->w;
        for (int px = ix0; px < ix1; ++px) {
            float dx = (px + 0.5f - CX) / RX;
            float d2 = dx * dx + dy * dy;
            if (d2 >= 1)
                continue;
            float f = 1 - d2;
            Blend(&row[px], v, (int)(a * f * f * 256));
        }
    }
}

// ---- text ----
static float TFUI_Scale(int font, float pxSize) { return stbtt_ScaleForMappingEmToPixels(&tfFonts[font].info, pxSize); }

float TFUI_CapHeight(int font, float size)
{
    TFUI_InitFonts();
    if (!tfFonts[font].ok)
        return size * 0.7f;
    return tfFonts[font].capH * TFUI_Scale(font, size);
}

float TFUI_TextWidth(int font, float size, const char *s, float tracking)
{
    TFUI_InitFonts();
    if (!tfFonts[font].ok || !s)
        return 0;
    TFFont &f = tfFonts[font];
    float sc  = TFUI_Scale(font, size);
    float w   = 0;
    int prev  = 0, n = 0;
    for (int cp; (cp = TFUI_NextCP(s));) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, cp, &adv, &lsb);
        if (prev)
            w += stbtt_GetCodepointKernAdvance(&f.info, prev, cp) * sc;
        w += adv * sc + tracking * size;
        prev = cp;
        ++n;
    }
    if (n)
        w -= tracking * size;
    return w;
}

static float TFUI_TextImpl(TFCanvas *c, int font, float size, float x, float y, const char *s, uint32_t top, uint32_t mid, uint32_t bottom, bool grad,
                           float a, int align, float tracking)
{
    TFUI_InitFonts();
    if (!tfFonts[font].ok || !s || a <= 0)
        return 0;
    float w = TFUI_TextWidth(font, size, s, tracking);
    if (align == TF_ALIGN_CENTER)
        x -= w * 0.5f;
    else if (align == TF_ALIGN_RIGHT)
        x -= w;
    TFFont &f   = tfFonts[font];
    int pxSize  = (int)lroundf(size * c->s);
    if (pxSize < 4)
        pxSize = 4;
    float scPx  = stbtt_ScaleForMappingEmToPixels(&f.info, (float)pxSize);
    float pen   = x * c->s;
    int base    = (int)lroundf(y * c->s);
    float capPx = f.capH * scPx;
    uint32_t vt = ToCanvas(top);
    int A       = (int)(a * 256);
    int prev    = 0;
    for (int cp; (cp = TFUI_NextCP(s));) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, cp, &adv, &lsb);
        if (prev)
            pen += stbtt_GetCodepointKernAdvance(&f.info, prev, cp) * scPx;
        int ipen = (int)floorf(pen);
        int sub  = (int)((pen - ipen) * 4) & 3;
        const TFGlyph &g = TFUI_Glyph(font, pxSize, cp, sub);
        for (int gy = 0; gy < g.h; ++gy) {
            int py = base + g.yoff + gy;
            if (py < c->cy0 || py >= c->cy1)
                continue;
            uint32_t v = vt;
            if (grad) { // top -> mid at half the cap height -> bottom at the baseline
                float t = (py - (base - capPx)) / fmaxf(1.f, capPx);
                v       = ToCanvas(t < 0.5f ? TFUI_Mix(top, mid, t * 2) : TFUI_Mix(mid, bottom, (t - 0.5f) * 2));
            }
            uint32_t *row          = c->px + (size_t)py * c->w;
            const unsigned char *b = &g.bmp[(size_t)gy * g.w];
            for (int gx = 0; gx < g.w; ++gx) {
                int px = ipen + g.xoff + gx;
                if (px < c->cx0 || px >= c->cx1 || !b[gx])
                    continue;
                Blend(&row[px], v, (A * (b[gx] + (b[gx] >> 7))) >> 8);
            }
        }
        pen += adv * scPx + tracking * size * c->s;
        prev = cp;
    }
    return w;
}

float TFUI_Text(TFCanvas *c, int font, float size, float x, float y, const char *s, uint32_t rgb, float a, int align, float tracking)
{
    return TFUI_TextImpl(c, font, size, x, y, s, rgb, rgb, rgb, false, a, align, tracking);
}

float TFUI_TextGrad(TFCanvas *c, int font, float size, float x, float y, const char *s, uint32_t top, uint32_t mid, uint32_t bottom, float a, int align,
                    float tracking)
{
    return TFUI_TextImpl(c, font, size, x, y, s, top, mid, bottom, true, a, align, tracking);
}

int TFUI_Wrap(int font, float size, const char *s, float maxW, char out[][0x80], int maxLines)
{
    int n = 0;
    char line[0x80] = "";
    const char *p = s;
    while (*p && n < maxLines) {
        while (*p == ' ') ++p;
        const char *e = p;
        while (*e && *e != ' ') ++e;
        char word[0x80];
        int wl = (int)(e - p) < 0x7F ? (int)(e - p) : 0x7F;
        memcpy(word, p, wl);
        word[wl] = 0;
        char trial[0x100];
        snprintf(trial, sizeof(trial), "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && TFUI_TextWidth(font, size, trial) > maxW) {
            snprintf(out[n++], 0x80, "%s", line);
            snprintf(line, sizeof(line), "%s", word);
        }
        else {
            snprintf(line, sizeof(line), "%s", trial);
        }
        p = e;
    }
    if (line[0] && n < maxLines)
        snprintf(out[n++], 0x80, "%s", line);
    return n;
}

// ---- presentation ----
bool TF_FrontVisible();
float TF_FrontAlpha();
void TF_FrontDraw(TFCanvas *c);
bool TF_PauseInfoVisible();
float TF_PauseInfoAlpha();
void TF_PauseInfoDraw(TFCanvas *c);

bool TFUI_Visible() { return TF_FrontVisible() || TF_PauseInfoVisible(); }

static TFCanvas tfCanvas;
static std::vector<uint32_t> tfCanvasPx;

TFCanvas *TFUI_Render(int pw, int ph)
{
    bool front = TF_FrontVisible();
    if (!front && !TF_PauseInfoVisible())
        return NULL;
    // cap the canvas so a 4K window does not cost a 4K software render every frame; the GPU scales the rest
    float s = fminf((float)pw / SCREEN_XSIZE, (float)ph / SCREEN_YSIZE);
    if (s > 6)
        s = 6;
    if (s < 1)
        s = 1;
    if (const char *e = getenv("RSDK_UI_SCALE"))
        if (atof(e) > 0)
            s = (float)atof(e);
    int w = (int)lroundf(SCREEN_XSIZE * s), h = (int)lroundf(SCREEN_YSIZE * s);
    if ((size_t)w * h > tfCanvasPx.size())
        tfCanvasPx.resize((size_t)w * h);
    tfCanvas.px = tfCanvasPx.data();
    tfCanvas.w  = w;
    tfCanvas.h  = h;
    tfCanvas.s  = s;
    tfCanvas.vw = (float)SCREEN_XSIZE;
    tfCanvas.vh = (float)SCREEN_YSIZE;
    TFUI_ClipReset(&tfCanvas);
    if (front) {
        TF_FrontDraw(&tfCanvas);
    }
    else {
        memset(tfCanvas.px, 0, (size_t)w * h * 4); // see-through: only the panel covers the game
        TF_PauseInfoDraw(&tfCanvas);
    }
    TFUI_ClipReset(&tfCanvas);
    return &tfCanvas;
}

float TFUI_Alpha() { return TF_FrontVisible() ? TF_FrontAlpha() : TF_PauseInfoAlpha(); }

bool TFUI_CompositeShot(int scale, int *pw, int *ph, unsigned char **out)
{
    if (renderType != RENDER_SW || !Engine.frameBuffer)
        return false;
    TFCanvas *c = TFUI_Render(SCREEN_XSIZE * scale, SCREEN_YSIZE * scale);
    if (!c)
        return false;
    float a = TFUI_Alpha();
    int w = c->w, h = c->h;
    static std::vector<unsigned char> buf;
    buf.resize((size_t)w * h * 3);
    for (int y = 0; y < h; ++y) {
        const ushort *src = &Engine.frameBuffer[(int)(y / c->s) * GFX_LINESIZE];
        for (int x = 0; x < w; ++x) {
            ushort p = src[(int)(x / c->s)];
            int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
            r = (r << 3) | (r >> 2);
            g = (g << 2) | (g >> 4);
            b = (b << 3) | (b >> 2);
            uint32_t u = c->px[(size_t)y * w + x];
            int ur = u & 0xFF, ug = (u >> 8) & 0xFF, ub = (u >> 16) & 0xFF;
            float pa = a * (u >> 24) / 255.f; // per-pixel alpha (the pause panel's canvas is see-through)
            unsigned char *o = &buf[((size_t)y * w + x) * 3];
            o[0] = (unsigned char)(r + (ur - r) * pa);
            o[1] = (unsigned char)(g + (ug - g) * pa);
            o[2] = (unsigned char)(b + (ub - b) * pa);
        }
    }
    *pw  = w;
    *ph  = h;
    *out = buf.data();
    return true;
}

#endif
