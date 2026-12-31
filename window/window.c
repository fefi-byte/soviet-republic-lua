// window.c - TesmioLoader plugin window.dll (up to 1.6 fenster.dll, German for window): own windows in W&R (WRSR 1.2.0.9)
//
// Draws with the same engine parts as the game:
//   C3D_PANEL2D      exe+0xA08070  SetColor / SetDimensions / SetPosition (centre) / Draw(u0,v0,u1,v1,0,1)
//   C3D_FONTMANAGER  exe+0x9E0FC0  PrintLeft/CenterUnicode(font, x, y, ARGB, fmt, ...), PrintAllTexts("Basic")
//   C3D_MIDDLEPOINT  exe+0xA34D90  CreateManagedTexture(name), RenderingGetShader()
//   C3D_INPUT        exe+0xA9EC50  GetMouseSolid(), GetMouseLeftDown()
//   C3DAPI_TEXTURE   vtable+0x70 = SetTexture(stage, shaders)
// Own layer behind the game's last text output of a frame (PrintAllTexts, return address exe+0x34B1F1):
// above all windows of the game, below the mouse pointer.
// Mouse clicks on own windows are withheld from the game (GetMouse*Press/Down through the IAT).
//
// 0.2: elements (window with title/close/drag, text, button, image, check box, bar), mouse, demo window.
// 0.3: service "fenster" (window_api.h) for LuaApiWaR.dll, events, z-order (a clicked window comes to the front).
//
// Build: zig cc -target x86_64-windows-gnu -O2 -shared -o window.dll window.c -lkernel32
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <math.h>
#include <stdlib.h>
#include <stdarg.h>
#include "tesmio_api.h"

#define TAG "window"
#define VERSION "1.11"
#define LOG(...) H->log(TAG "  " __VA_ARGS__)
#define C3D "C3DDLL64.dll"

#define RVA_PANEL      0xA08070u
#define RVA_FONTMGR    0x9E0FC0u
#define RVA_MIDDLE     0xA34D90u
#define RVA_INPUT      0xA9EC50u
#define RVA_LAST_PAT   0x34B1F1u
#define RVA_CURSOR_PAT 0x345AEBu   // text pass right before the mouse pointer: draw here so that the pointer is on top

static const TsmHost* H;
static unsigned char* g_exe;

typedef struct { float r, g, b, a; } FCOL;
typedef struct { float x, y, z; } V3;
typedef unsigned long long U64;

// ---------------------------------------------------------------- engine
typedef void  (*t_Begin)(void*, const char*, char);
typedef void  (*t_End)(void*);
typedef void  (*t_Draw)(void*, float, float, float, float, float, char);
typedef void  (*t_Col)(void*, const FCOL*);
typedef void  (*t_Pos)(void*, const V3*);
typedef void  (*t_Dim)(void*, float, float);
typedef void  (*t_Print)(void*, void*, float, float, unsigned, const wchar_t*, ...);
typedef void  (*t_PAT)(void*, char*);
typedef void* (*t_CMT)(void*, const char*);
typedef void* (*t_GetShader)(void*);
typedef float (*t_FontSize)(void*);
typedef void  (*t_SetTex)(void*, unsigned, void*);
typedef V3*   (*t_Mouse)(void*, V3*);           // returned through a hidden pointer (MS x64, method)
typedef char  (*t_Bool)(void*);

typedef struct { int l, t, r, b; } IRECT;
typedef void (*t_P9)(void*, IRECT, float, float, float, float, float, float);
static t_P9 e_P9;
typedef float (*t_ClipOff)(void*); static t_ClipOff e_ClipOff;
static t_Begin e_Begin; static t_End e_End; static t_Draw e_Draw;
static t_Col e_Col; static t_Pos e_Pos; static t_Dim e_Dim; static t_Print e_PrintL, e_PrintC;
typedef unsigned (*t_TexW)(void*); static t_TexW e_TexW; typedef void (*t_TexLoad)(void*, const char*, int, int, int, int);
static t_CMT e_CMT; static t_GetShader e_Shader; static t_FontSize e_FontSize; static t_Mouse e_Mouse;
static t_PAT o_PAT; static t_Print o_GamePrintL;
typedef void (*t_Refresh)(void*, void*, void*); static t_Refresh o_Refresh;

static void* Sym(const char* n)
{
    void* p = (void*)GetProcAddress((HMODULE)H->engineModule, n);
    if (!p) LOG("missing engine export %s", n);
    return p;
}
static void* Panel(void)   { return g_exe + RVA_PANEL; }
static void* FontMgr(void) { return g_exe + RVA_FONTMGR; }
static void* Middle(void)  { return g_exe + RVA_MIDDLE; }
static void* Input(void)   { return g_exe + RVA_INPUT; }

// ---------------------------------------------------------------- fonts
// Names come from CreateManagedFontBitmap (ARIAL17, ARIAL22, ...). A font is only used
// after the game itself has written with it - then it is certainly loaded.
#define MAXFONT 32
typedef struct { void* f; char name[32]; float size; int usable; } FontInfo;
static FontInfo g_font[MAXFONT]; static int g_fonts;
static CRITICAL_SECTION g_fontLock;
static FontInfo* FontSlot(void* f)
{
    for (int i = 0; i < g_fonts; i++) if (g_font[i].f == f) return &g_font[i];
    if (g_fonts >= MAXFONT) return NULL;
    FontInfo* x = &g_font[g_fonts++]; memset(x, 0, sizeof *x); x->f = f; return x;
}
typedef void* (*t_CF)(void*, const char*); static t_CF o_CFB;
static void* d_CFB(void* mp, const char* n)
{
    void* f = o_CFB(mp, n);
    EnterCriticalSection(&g_fontLock);
    FontInfo* x = FontSlot(f);
    if (x) { snprintf(x->name, sizeof x->name, "%s", n && H->readablePtr(n, 1) ? n : "?"); x->usable = 0; }
    LeaveCriticalSection(&g_fontLock);
    return f;
}
static void d_GamePrintL(void* fm, void* f, float x, float y, unsigned c, const wchar_t* t, U64 a, U64 b, U64 cc, U64 d, U64 e, U64 g)
{
    o_GamePrintL(fm, f, x, y, c, t, a, b, cc, d, e, g);
    if (f) {
        EnterCriticalSection(&g_fontLock);
        FontInfo* fi = FontSlot(f);
        if (fi && !fi->usable) { fi->size = e_FontSize ? e_FontSize(f) : 0; fi->usable = fi->size > 4 && fi->size < 100;
            LOG("font usable: %s %p size %.1f", fi->name[0] ? fi->name : "?", f, fi->size); }
        LeaveCriticalSection(&g_fontLock);
    }
}
// The fonts the game writes with are in global pointers (found statically:
// mov rdx,[rip+X] before PrintLeft/Right/CenterUnicode). Read them in the running game and release them for use.
static const unsigned kFontRVA[] = { 0x9DF328u, 0x9DF330u, 0x9DF338u, 0x9DF340u, 0x9E0350u, 0x9E0368u, 0x9DEC90u };
// 0.9: the fonts are read from the game's global pointers on EVERY draw. Before that they were
// remembered once - after loading another save the game creates the fonts anew, and this plugin drew
// with the old, freed font -> crash in C3DDLL64+0x5814E at the next building window.
typedef struct { void* f; float size; int usable; } FontSlotLive;
static FontSlotLive g_live[sizeof kFontRVA / sizeof kFontRVA[0]];
static volatile int g_texStale;        // 1.5: the game has thrown its pictures away (another world), so the remembered ones are gone too
static void ActivateFonts(void)
{
    EnterCriticalSection(&g_fontLock);
    for (unsigned i = 0; i < sizeof kFontRVA / sizeof kFontRVA[0]; i++) {
        void* f = *(void**)(g_exe + kFontRVA[i]);
        if (f == g_live[i].f) continue;
        if (g_live[i].f) g_texStale = 1;
        g_live[i].f = f; g_live[i].usable = 0; g_live[i].size = 0;
        if (!f || !H->readablePtr(f, 16)) continue;
        g_live[i].size = e_FontSize(f); g_live[i].usable = g_live[i].size > 4 && g_live[i].size < 100;
        LOG("font from exe+%X: %p size %.1f%s", kFontRVA[i], f, g_live[i].size, g_live[i].usable ? "" : " (ignored)");
    }
    LeaveCriticalSection(&g_fontLock);
}
static int g_fontsUsable(void) { int n = 0; for (unsigned i = 0; i < sizeof kFontRVA / sizeof kFontRVA[0]; i++) n += g_live[i].usable; return n; }
static void* FontNear(float size)
{
    void* best = NULL; float bd = 1e9f;
    for (unsigned i = 0; i < sizeof kFontRVA / sizeof kFontRVA[0]; i++) {
        void* f = *(void**)(g_exe + kFontRVA[i]);
        if (!g_live[i].usable || f != g_live[i].f) continue;   // pointer changed since the last measurement: do not use
        float d = g_live[i].size - size; if (d < 0) d = -d;
        if (d < bd) { bd = d; best = f; }
    }
    return best;
}

// ---------------------------------------------------------------- textures
typedef struct { char name[96]; void* tex; int w, h; } TexInfo;
#define MAXTEX 128
static TexInfo g_tex[MAXTEX]; static int g_ntex;
static TexInfo* Tex(const char* name)
{
    for (int i = 0; i < g_ntex; i++) if (!strcmp(g_tex[i].name, name)) return &g_tex[i];
    if (g_ntex >= MAXTEX) return NULL;
    TexInfo* t = &g_tex[g_ntex++];
    snprintf(t->name, sizeof t->name, "%s", name);
    t->tex = e_CMT(Middle(), name);
    // 1.2: pictures the game has not loaded itself are only registered (width 0) - load them like the game: vtable[2](tex, name, 0, 0, 1, 0)
    if (t->tex && e_TexW && !e_TexW(t->tex)) { ((t_TexLoad)(*(void***)t->tex)[2])(t->tex, name, 0, 0, 1, 0); if (!e_TexW(t->tex)) LOG("texture %s could not be loaded", name); }
    // pixel size from the PNG file (for the 9-patch); DDS/unknown -> 64
    t->w = t->h = 64;
    char path[MAX_PATH]; GetModuleFileNameA((HMODULE)H->exeModule, path, sizeof path);
    char* s = strrchr(path, '\\'); if (s) *s = 0;
    char fn[MAX_PATH]; snprintf(fn, sizeof fn, "%s\\media_soviet\\%s", path, name);
    for (char* p = fn; *p; p++) if (*p == '/') *p = '\\';
    FILE* f = fopen(fn, "rb");
    if (f) { unsigned char b[24]; if (fread(b, 1, 24, f) == 24 && b[1] == 'P') { t->w = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19]; t->h = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23]; } fclose(f); }
    LOG("texture %s -> %p (%dx%d)", name, t->tex, t->w, t->h);
    return t;
}
static void Bind(TexInfo* t)
{
    if (!t || !t->tex) return;
    void** vt = *(void***)t->tex;
    ((t_SetTex)vt[0x70 / 8])(t->tex, 0, e_Shader(Middle()));
}
// rectangle (x,y,w,h in screen pixels) with texture section u0..u1, v0..v1
static void QuadUV(float x, float y, float w, float h, float u0, float v0, float u1, float v1, FCOL c)
{
    if (w <= 0 || h <= 0) return;
    e_Col(Panel(), &c);
    e_Dim(Panel(), w, h);
    __attribute__((aligned(16))) float p[4] = { x + w * 0.5f, y + h * 0.5f, 0, 0 };
    e_Pos(Panel(), (const V3*)p);
    e_Draw(Panel(), u0, v0, u1, v1, 0, 1);
}
static void Quad(TexInfo* t, float x, float y, float w, float h, FCOL c) { Bind(t); QuadUV(x, y, w, h, 0, 0, 1, 1, c); }
// 9-patch: borders l,t,r,b in texture pixels (same size on the screen)
static void Nine(TexInfo* t, float x, float y, float w, float h, int l, int tp, int r, int b, FCOL c)
{
    if (!t) return;
    Bind(t);
    float tw = (float)t->w, th = (float)t->h;
    float xs[4] = { x, x + l, x + w - r, x + w }, ys[4] = { y, y + tp, y + h - b, y + h };
    float us[4] = { 0, l / tw, 1 - r / tw, 1 }, vs[4] = { 0, tp / th, 1 - b / th, 1 };
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++)
        QuadUV(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], us[i], vs[j], us[i + 1], vs[j + 1], c);
}

// Like the game: blanksquare.png with DrawFrom9Patch(rect, 24, 24, 0.25, 0.75, 0.25, 0.75)
static void GameBox(float x, float y, float w, float h, FCOL c)
{
    TexInfo* t = Tex("editor/blanksquare.png"); if (!t || !e_P9) return;
    Bind(t); e_Col(Panel(), &c);
    IRECT r = { (int)x, (int)y, (int)(x + w), (int)(y + h) };
    e_P9(Panel(), r, 24, 24, 0.25f, 0.75f, 0.25f, 0.75f);
}

// ---------------------------------------------------------------- elements
#include "window_api.h"
typedef struct { FensterElem d; int hover, down; } Elem;
#define MAXELEM 256
typedef struct {
    int used, visible; char id[32]; unsigned serial;
    wchar_t title[96];
    float x, y, w, h;
    int closable, dragging; float dragDX, dragDY;
    int closeHover;
    int attached; unsigned char* wnd; unsigned char* building; int lastSeen;   // appendix of a building window
    Elem e[MAXELEM]; int n;
} Win;
#define MAXWIN 32
static Win g_win[MAXWIN];
static int g_order[MAXWIN], g_norder;       // drawing order, last = top
static unsigned g_serial;
static CRITICAL_SECTION g_lock;
#define TITLE_H 36.0f
static float g_screenW = 1920, g_screenH = 1080;
#define PAD 12.0f

// events for Lua (ring buffer)
#define MAXEV 256
static FensterEvent g_ev[MAXEV]; static int g_evHead, g_evTail;
static void PushEvD(int kind, int win, int elem, float value, unsigned long long data)
{
    int n = (g_evTail + 1) % MAXEV; if (n == g_evHead) return;   // full: discard
    FensterEvent* e = &g_ev[g_evTail]; e->kind = kind; e->win = win; e->elem = elem; e->value = value; e->serial = g_win[win].serial; e->data = data;
    g_evTail = n;
}
static void PushEv(int kind, int win, int elem, float value) { PushEvD(kind, win, elem, value, 0); }

// input of the current frame
static float g_mx, g_my; static int g_ldown, g_lprev, g_lpress, g_lrel;
static volatile LONG g_mouseOverUs;   // the mouse is over one of our free windows
static volatile LONG g_realL, g_realR;  // buttons as they really are (the game may be shown "up", see d_Refresh)
#define MOUSE_BYTES 0x300               // C3D_INPUT: left down, left press, right down, right press

static FCOL Col(unsigned argb) { FCOL c = { ((argb >> 16) & 255) / 255.f, ((argb >> 8) & 255) / 255.f, (argb & 255) / 255.f, ((argb >> 24) & 255) / 255.f }; return c; }
static int In(float x, float y, float w, float h) { return g_mx >= x && g_mx < x + w && g_my >= y && g_my < y + h; }

typedef struct { void* font; float x, y; unsigned col; wchar_t s[128]; int center; } TextCmd;
#define MAXTXT 1024
static TextCmd g_txt[MAXTXT]; static int g_ntxt;
static void Text(float x, float y, float size, unsigned col, const wchar_t* s, int center)
{
    if (g_ntxt >= MAXTXT || !s || !s[0]) return;
    EnterCriticalSection(&g_fontLock); void* f = FontNear(size); LeaveCriticalSection(&g_fontLock); if (!f) return;
    TextCmd* t = &g_txt[g_ntxt++];
    t->font = f; t->x = x; t->y = y; t->col = col; t->center = center;
    wcsncpy(t->s, s, 127); t->s[127] = 0;
}

// print the collected texts now
static void PrintTexts(void)
{
    for (int i = 0; i < g_ntxt; i++) {
        TextCmd* t = &g_txt[i];
        if (t->center) e_PrintC(FontMgr(), t->font, t->x - g_screenW * 0.5f, t->y, t->col, L"%ls", t->s);
        else e_PrintL(FontMgr(), t->font, t->x, t->y, t->col, L"%ls", t->s);
    }
    g_ntxt = 0;
    o_PAT(FontMgr(), "Basic");
}

// the topmost visible window at this point (or the one being dragged), -1 = none (g_lock held)
static int TopWindow(float x, float y)
{
    for (int k = g_norder - 1; k >= 0; k--) { Win* w = &g_win[g_order[k]];
        if (w->used && !w->attached && w->visible && (w->dragging || (x >= w->x && x < w->x + w->w && y >= w->y - 10 && y < w->y + w->h + 4))) return g_order[k]; }
    return -1;
}
static int MouseOverWindow(void)
{
    if (!TryEnterCriticalSection(&g_lock)) return g_mouseOverUs;
    __attribute__((aligned(16))) float m[16] = { 0 }; e_Mouse(Input(), (V3*)m);
    int o = TopWindow(m[0], m[1]) >= 0;
    LeaveCriticalSection(&g_lock); return o;
}

// draw one window and evaluate the mouse (drawing thread, g_lock held)
// hit: the mouse is over this window and it is on top (gets the click)
static float DoElems(int wi, float ox, float oy, int hit, int* pressp);
static void DoWindow(int wi, int hit, int* raise)
{
    Win* w = &g_win[wi];
    FCOL white = { 1, 1, 1, 1 };
    float cx = w->x + w->w - 34, cy = w->y + 6;
    int press = hit && g_lpress;
    w->closeHover = hit && w->closable && In(cx, cy, 24, 24);
    if (press) {
        *raise = wi;
        if (w->closeHover) { w->visible = 0; PushEv(FEV_CLOSE, wi, -1, 0); return; }
        if (In(w->x, w->y, w->w, TITLE_H)) { w->dragging = 1; w->dragDX = g_mx - w->x; w->dragDY = g_my - w->y; press = 0; }
    }
    if (w->dragging) { if (g_ldown) { w->x = g_mx - w->dragDX; w->y = g_my - w->dragDY; } else w->dragging = 0; }

    // background: window texture of the game in 9 parts (the title bar keeps its height)
    Nine(Tex("editor/window_medium.png"), w->x - 26, w->y - 46, w->w + 52, w->h + 74, 30, 90, 34, 30, white);
    if (w->closable) Quad(Tex("editor/window_close.png"), cx, cy, 24, 24, w->closeHover ? (FCOL){ 1, 0.75f, 0.75f, 1 } : white);
    Text(w->x + 8, w->y + 4, 22, 0xFFFFFFFF, w->title, 0);

    DoElems(wi, w->x + PAD, w->y + TITLE_H + 10, hit, &press);
}

// draw the elements of a window from (ox, oy); returns the lower edge
static float DoElems(int wi, float ox, float oy, int hit, int* pressp)
{
    Win* w = &g_win[wi];
    FCOL white = { 1, 1, 1, 1 };
    int press = *pressp; float bottom = oy;
    for (int i = 0; i < w->n; i++) {
        Elem* el = &w->e[i]; FensterElem* e = &el->d;
        if (!e->visible) continue;
        float x = ox + e->x, y = oy + e->y;
        if (y + e->h > bottom) bottom = y + e->h;
        int hov = hit && In(x, y, e->w, e->h);
        switch (e->type) {
        case FE_TEXT:
            Text(x, y, e->size, e->color, e->text, 0); break;
        case FE_BUTTON: {
            el->hover = hov;
            if (hov && press) { el->down = 1; press = 0; }
            if (el->down && g_lrel) { if (hov) PushEv(FEV_CLICK, wi, i, 0); el->down = 0; }
            FCOL c = el->down && hov ? (FCOL){ 0.78f, 0.72f, 0.64f, 1 } : hov ? (FCOL){ 1.0f, 0.93f, 0.80f, 1 } : white;
            GameBox(x, y, e->w, e->h, c);
            Text(x + e->w * 0.5f, y + (e->h - e->size) * 0.5f - 2, e->size, e->color, e->text, 1);
            break; }
        case FE_IMAGE:
            if (e->tex[0]) Quad(Tex(e->tex), x, y, e->w, e->h, Col(e->color)); break;
        case FE_CHECK:
            hov = hit && In(x, y, e->w > 0 ? e->w : e->h + 8 + e->size * 0.55f * (float)wcslen(e->text), e->h);
            el->hover = hov;
            if (hov && press) { e->value = e->value > 0.5f ? 0.f : 1.f; PushEv(FEV_CHANGE, wi, i, e->value); press = 0; }
            Quad(Tex(e->value > 0.5f ? "editor/checkbox_on.png" : "editor/checkbox_off.png"), x, y, e->h, e->h, white);
            Text(x + e->h + 8, y + (e->h - e->size) * 0.5f - 2, e->size, e->color, e->text, 0);
            break;
        case FE_BAR: {
            // like the production bar in the building window: box + tinted white area
            GameBox(x, y, e->w, e->h, white);
            float v = e->value < 0 ? 0 : e->value > 1 ? 1 : e->value;
            if (v > 0) Quad(Tex("editor/white.png"), x + 4, y + 4, (e->w - 8) * v, e->h - 8, Col(e->barColor));
            Text(x + e->w * 0.5f, y + (e->h - e->size) * 0.5f - 2, e->size, e->color, e->text, 1);
            break; }
        }
    }
    *pressp = press;
    return bottom;
}

// ---------------------------------------------------------------- service for other plugins (LuaApiWaR.dll)
static int OK(int w) { return w >= 0 && w < MAXWIN && g_win[w].used; }
static void OrderRemove(int w) { int k = 0; for (int i = 0; i < g_norder; i++) if (g_order[i] != w) g_order[k++] = g_order[i]; g_norder = k; }
static void OrderTop(int w) { OrderRemove(w); g_order[g_norder++] = w; }
static void WText(wchar_t* d, const wchar_t* s, int n) { if (!s) { d[0] = 0; return; } wcsncpy(d, s, n - 1); d[n - 1] = 0; }

static int api_find(const char* id)
{
    int r = -1; EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && !strcmp(g_win[i].id, id)) { r = i; break; }
    LeaveCriticalSection(&g_lock); return r;
}
static int api_window(const char* id, const wchar_t* title, float x, float y, float w, float h, int closable)
{
    EnterCriticalSection(&g_lock);
    int k = -1;
    for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && !strcmp(g_win[i].id, id ? id : "")) { k = i; break; }
    if (k < 0) for (int i = 0; i < MAXWIN; i++) if (!g_win[i].used) { k = i; break; }
    if (k >= 0) {
        Win* v = &g_win[k]; memset(v, 0, sizeof *v);
        v->used = v->visible = 1; v->closable = closable; v->serial = ++g_serial;
        snprintf(v->id, sizeof v->id, "%s", id ? id : "");
        WText(v->title, title, 96); v->x = x; v->y = y; v->w = w; v->h = h;
        OrderTop(k);
    }
    LeaveCriticalSection(&g_lock);
    return k;
}
static void api_remove(int w) { EnterCriticalSection(&g_lock); if (OK(w)) { g_win[w].used = 0; OrderRemove(w); } LeaveCriticalSection(&g_lock); }
static void api_show(int w, int v) { EnterCriticalSection(&g_lock); if (OK(w)) { g_win[w].visible = v; if (v) OrderTop(w); } LeaveCriticalSection(&g_lock); }
static int  api_visible(int w) { int r; EnterCriticalSection(&g_lock); r = OK(w) && g_win[w].visible; LeaveCriticalSection(&g_lock); return r; }
static void api_title(int w, const wchar_t* t) { EnterCriticalSection(&g_lock); if (OK(w)) WText(g_win[w].title, t, 96); LeaveCriticalSection(&g_lock); }
static void api_rect(int w, float x, float y, float ww, float hh)
{
    EnterCriticalSection(&g_lock);
    if (OK(w)) { Win* v = &g_win[w]; v->x = x; v->y = y; if (ww >= 0) v->w = ww; if (hh >= 0) v->h = hh; }
    LeaveCriticalSection(&g_lock);
}
static void api_getRect(int w, float* x, float* y, float* ww, float* hh)
{
    EnterCriticalSection(&g_lock);
    if (OK(w)) { Win* v = &g_win[w]; *x = v->x; *y = v->y; *ww = v->w; *hh = v->h; }
    LeaveCriticalSection(&g_lock);
}
static unsigned api_serial(int w) { unsigned r = 0; EnterCriticalSection(&g_lock); if (OK(w)) r = g_win[w].serial; LeaveCriticalSection(&g_lock); return r; }
static int api_add(int w, const FensterElem* e)
{
    int r = -1; EnterCriticalSection(&g_lock);
    if (OK(w) && g_win[w].n < MAXELEM) { r = g_win[w].n++; memset(&g_win[w].e[r], 0, sizeof(Elem)); g_win[w].e[r].d = *e; }
    LeaveCriticalSection(&g_lock); return r;
}
static void api_set(int w, int i, const FensterElem* s, unsigned m)
{
    EnterCriticalSection(&g_lock);
    if (OK(w) && i >= 0 && i < g_win[w].n) {
        FensterElem* d = &g_win[w].e[i].d;
        if (m & FM_POS) { d->x = s->x; d->y = s->y; }
        if (m & FM_SIZE) { d->w = s->w; d->h = s->h; }
        if (m & FM_TEXT) memcpy(d->text, s->text, sizeof d->text);
        if (m & FM_FONT) d->size = s->size;
        if (m & FM_COLOR) d->color = s->color;
        if (m & FM_TEX) memcpy(d->tex, s->tex, sizeof d->tex);
        if (m & FM_VALUE) d->value = s->value;
        if (m & FM_BARCOLOR) d->barColor = s->barColor;
        if (m & FM_VISIBLE) d->visible = s->visible;
    }
    LeaveCriticalSection(&g_lock);
}
static int api_get(int w, int i, FensterElem* o)
{
    int r = 0; EnterCriticalSection(&g_lock);
    if (OK(w) && i >= 0 && i < g_win[w].n) { *o = g_win[w].e[i].d; r = 1; }
    LeaveCriticalSection(&g_lock); return r;
}
static int api_findElem(int w, const char* id)
{
    int r = -1; EnterCriticalSection(&g_lock);
    if (OK(w)) for (int i = 0; i < g_win[w].n; i++) if (!strcmp(g_win[w].e[i].d.id, id)) { r = i; break; }
    LeaveCriticalSection(&g_lock); return r;
}
static void api_clearAll(void)
{
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAXWIN; i++) g_win[i].used = 0;
    g_norder = 0; g_evHead = g_evTail = 0; g_texStale = 1;
    LeaveCriticalSection(&g_lock);
}
static int api_poll(FensterEvent* ev)
{
    int r = 0; EnterCriticalSection(&g_lock);
    if (g_evHead != g_evTail) { *ev = g_ev[g_evHead]; g_evHead = (g_evHead + 1) % MAXEV; r = 1; }
    LeaveCriticalSection(&g_lock); return r;
}
static volatile unsigned char* g_drawingBuilding;
static void* api_drawingBuilding(void) { return (void*)g_drawingBuilding; }
// v3: open the research tree. The university's button (exe+76A764) does: world+0x11850 = 0; OpenWindow(world, 4, 0, 4, 0, 0x22, 0, 0, 0)
// (exe+7242F0). Done in the drawing pass of the next frame, as in the game itself.
static volatile LONG g_wantTree;
static void api_openResearchTree(void) { InterlockedExchange(&g_wantTree, 1); }
typedef void* (*t_OpenWin)(void* world, int type, void* p, int a, int b, int c, int d, void* e, void* f);
static void DoOpenTree(void)
{
    if (!InterlockedExchange(&g_wantTree, 0)) return;
    unsigned char* w = g_exe + 0xA1EF20;
    if (!H->readablePtr(w + 0x11850, 8)) return;
    *(unsigned long long*)(w + 0x11850) = 0;
    ((t_OpenWin)(g_exe + 0x7242F0))(w, 4, 0, 4, 0, 0x22, 0, 0, 0);
    LOG("research tree opened");
}
static int g_frameNo; static int g_drawStarted; typedef char (*t_Coll)(void*, const V3*, float, float); static t_Coll e_Coll;
#include "layout.c"
// ---------------------------------------------------------------- 1.2: own needs in the game's windows (data: LuaApiWaR.dll, NeedsView)
// 1. Citizen window (exe+0x7F91D0): 10 icons in rows of 4 -> ours on the free places 11, 12, ... Hook after the loop (0x7FEC32).
// 2. Residential window (exe+0x79E790): one row with 9 icons + crime. One own need: spacing a little tighter (0x7A17D5),
//    ours after it (0x7A1A32). Several: ours in a second row.
// Since 1.4 the population overview comes from Lua (LuaApiWaR.dll, layout.lua) through layout.c.
static const NeedsView* g_nv; static float* g_nK;   // near the exe: [0] icon spacing in the residential window
#define GF(rva) (*(float*)(g_exe + (rva)))
static int NvCount(void) { int n = g_nv ? g_nv->count() : 0, c = 0; for (int k = 0; k < n; k++) c += g_nv->active(k); return c; }
static void HapStep(void);
static void NvStep(void)                                       // every frame before the game's windows
{
    HapStep();
    if (!g_nK) return; int n = NvCount(), crime = *(int*)(g_exe + 0xA1EF20 + 0x608) != 0;
    g_nK[0] = n != 1 ? 60.0f : crime ? 540.0f / 10 : 515.0f / 9;
    static int loadedN; for (; g_nv && loadedN < g_nv->count(); loadedN++) Tex(g_nv->icon(loadedN));
}
static void NvIcon(int k, float x, float y, float size)
{
    FCOL white = { 1, 1, 1, 1 }; Bind(Tex(g_nv->icon(k))); e_Col(Panel(), &white); e_Dim(Panel(), size, size);
    __attribute__((aligned(16))) float p[4] = { x, y, 0, 0 }; e_Pos(Panel(), (const V3*)p);
}
static void NvHint(unsigned char* world, int k, float v)       // tooltip at the mouse pointer, set the way the game does
{
    __attribute__((aligned(16))) float m[16] = { 0 }; d_UMouse(Input(), (V3*)m);
    if (e_Coll && e_Coll(Panel(), (V3*)m, 1, 1)) { wchar_t t[96]; _snwprintf(t, 95, L"%ls: %d %%", g_nv->title(k), (int)(v * 100 + 0.5f)); t[95] = 0; wcscpy((wchar_t*)(world + 0xD640), t); }
}
// citizen window: x0 = left edge, y = top of the 3rd row, measure_v != 0: only calculate the space; returns the new y
static float NvPerson(unsigned char* world, unsigned char* person, void* font, float* x0, float y, void* measure_v, float size, float row)
{
    if (!g_nv) return y; float z = GF(0x9DC08C); int n = g_nv->count(), i = 10;
    for (int k = 0; k < n; k++) {
        if (!g_nv->active(k)) continue; float v = g_nv->person(k, person); if (v < 0) continue;
        if (i >= 12 && i % 4 == 0) y += row * 1.2f;
        float x = *x0 + (i % 4) * 80.0f * z;
        NvIcon(k, x + 17 * z, y + 5 * z, size * z); d_Draw(Panel(), 0, 0, 1, 1, 0, 1);
        if (!measure_v) umb_printL(FontMgr(), font, x + size * z, y, 0xFF000000, L"%d%%", (int)(v * 100));
        i++;
    }
    return y;
}
static float NvHouse(unsigned char* world, unsigned char* wnd, float x0, float y)
{
    if (!g_nv || !g_nK) return y; float z = GF(0x9DC08C); int crime = *(int*)(world + 0x608) != 0, n = g_nv->count(), na = NvCount(), i = crime ? 10 : 9, je = 10;
    if (na > 1) { i = 0; y += 66 * z; } else if (!crime) x0 += 25 * z;
    float step = (na > 1 && na > je ? 540.0f / (na - 1) : g_nK[0]) * z;
    for (int k = 0; k < n; k++) {
        if (!g_nv->active(k)) continue; float x = x0 + step * i++, v = g_nv->list(k, world + 0x12888); if (v < 0) continue;
        NvIcon(k, x, y, 50 * z); if (wnd[0x20]) NvHint(world, k, v); d_Draw(Panel(), 0, 0, 1, 1, 0, 1);
        umb_printC(FontMgr(), *(void**)(g_exe + 0x9DF330), x - *(int*)(g_exe + 0x9E0374) * 0.5f, y + 25 * z, 0xFF000000, L"%d%%", (int)(v * 100 + 0.5f));
    }
    return y;
}
// 4. Happiness tooltip of the top bar (exe+0xA5230): 8 values in two columns, the change, the reasons for a decrease. Ours in more rows below the 8
//    (exe+0xA565B: xmm6 = y of the last row), our reasons after those of the game. The frame is drawn before by the caller: exe+0x345A07 makes it taller.
static int* g_hapExtra; static int (*g_nvReason)(int, const wchar_t**, float*, int*);
static int HapGameReasons(unsigned char* w)
{
    int n = 0; for (int i = 0; i < 23; ++i) { int c = *(int*)(w + 0x10C14 + 4 * i); if (c > 0 && *(float*)(w + 0x10BB8 + 4 * i) * 100.0f / c > 0.09f) ++n; } return n;
}
static int HapOwnReasons(const wchar_t** t, float* p, int* c, int max)
{
    int n = 0; if (g_nv && g_nvReason) for (int k = 0; k < g_nv->count() && n < max; ++k) if (g_nv->active(k) && g_nvReason(k, &t[n], &p[n], &c[n]) && t[n] && t[n][0]) ++n; return n;
}
static void HapStep(void)                                      // every frame: additional height of the frame in pixels
{
    if (!g_hapExtra) return; unsigned char* w = g_exe + 0xA1EF20; float z = GF(0x9DC08C); const wchar_t* t[8]; float p[8]; int c[8];
    int rows = (NvCount() + 1) / 2, own = g_drawStarted ? HapOwnReasons(t, p, c, 8) : 0;
    *g_hapExtra = g_drawStarted ? (int)((rows * 50 + own * 20 + (own && !HapGameReasons(w) ? 40 : 0)) * z) : 0;
}
static float TextW(void* font, const wchar_t* s)
{
    __attribute__((aligned(16))) int r[8] = { 0 }; ((void* (*)(void*, int*, float, float, const wchar_t*, ...))(*(void***)font)[5])(font, r, 0, 0, L"%ls", s); return (float)r[2];
}
static float HapCells(unsigned char* w, const int* rc, float y)
{
    if (!g_hapExtra || !*g_hapExtra || g_texStale) return y;
    float z = GF(0x9DC08C), x0 = (float)rc[0]; int n = g_nv->count(), i = 0, rows = (NvCount() + 1) / 2;
    for (int k = 0; k < n; ++k) { if (!g_nv->active(k)) continue; float v = g_nv->all(k); TexInfo* t = Tex(g_nv->icon(k)); int col = i & 1, row = i / 2 + 1; ++i; if (!t || !t->tex) continue;
        ((void (*)(void*, float, float, void*, const wchar_t*, float))(g_exe + 0xA3FE0))(w, x0 + (col ? 270 : 60) * z, y + row * 50 * z, t->tex, g_nv->title(k), v < 0 ? 0 : v); }
    y += rows * 50 * z;
    const wchar_t* t[8]; float p[8]; int c[8]; int own = HapOwnReasons(t, p, c, 8), game = HapGameReasons(w); if (!own) return y;
    void *f = *(void**)(g_exe + 0x9DF330), *fh = *(void**)(g_exe + 0x9DF338), *lang = g_exe + 0x9E15A0; typedef const wchar_t* (*t_GS)(void*, int); t_GS gs = (t_GS)Sym("?GetString@C3D_LANGUAGE@@QEAAPEA_WH@Z"); if (!gs || !f || !fh) return y;
    float x = x0 + 20 * z, q = y + 100 * z, wide = 0;          // 60 to the line "change", 40 to the heading
    if (!game) e_PrintL(FontMgr(), fh, x, q, 0xFFAA0000, L"%ls:", gs(lang, 0xD2F1));
    for (int j = 0; j < 23; ++j) { int m = *(int*)(w + 0x10C14 + 4 * j); if (m > 0 && *(float*)(w + 0x10BB8 + 4 * j) * 100.0f / m > 0.09f) { float b = TextW(f, gs(lang, 0xD30F + j)); if (b > wide) wide = b; } }
    if (!game) for (int j = 0; j < own; ++j) { float b = TextW(f, t[j]); if (b > wide) wide = b; }
    q += 5 * z + game * 20 * z;
    for (int j = 0; j < own; ++j) { q += 20 * z; wchar_t a[24], b[24]; _snwprintf(a, 23, L"-%.1f%%", p[j]); a[23] = 0; _snwprintf(b, 23, L"(%dx)", c[j]); b[23] = 0; float xv = x + wide + 20 * z;
        e_PrintL(FontMgr(), f, x, q, 0xFF000000, L"%ls", t[j]); e_PrintL(FontMgr(), f, xv, q, 0xFFAA0000, L"%ls", a); e_PrintL(FontMgr(), f, xv + TextW(f, a) + 10 * z, q, 0xFFAAAAAA, L"%ls", b); }
    return y;
}
static void api_needs(const NeedsView* v) { g_nv = v; }
static void api_needReasons(int (*fn)(int, const wchar_t**, float*, int*)) { g_nvReason = fn; }
#define BB(...) do { static const unsigned char q[] = { __VA_ARGS__ }; memcpy(c + k, q, sizeof q); k += (int)sizeof q; } while (0)
#define REL(t) do { long long r = (unsigned char*)(t) - (st + k + 4); if (r != (int)r) ok = 0; int r4 = (int)r; memcpy(c + k, &r4, 4); k += 4; } while (0)
#define CALL(f) do { BB(0x48,0xB8); unsigned long long a = (unsigned long long)(f); memcpy(c + k, &a, 8); k += 8; BB(0xFF,0xD0); } while (0)
static int g_uok;
#include "overlay.c"
static void PatchNeeds(void)
{
    static const struct { unsigned rva; int n; unsigned char s[9]; } S[3] = {
        { 0x7A17D5, 9, { 0x41,0x0F,0x28,0xC0,0xF3,0x41,0x0F,0x59,0xC7 } }, { 0x7A1A32, 5, { 0xF3,0x0F,0x10,0x45,0xC8 } },
        { 0x7FEC32, 5, { 0x80,0x7C,0x24,0x60,0x00 } } };
    for (int i = 0; i < 3; i++) if (!H->readablePtr(g_exe + S[i].rva, S[i].n) || memcmp(g_exe + S[i].rva, S[i].s, S[i].n)) { LOG("needs: signature mismatch at exe+%X - not shown in the game's windows", S[i].rva); return; }
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x7A0000, 640); DWORD old; int ok = 1;
    if (!m || !VirtualProtect(m, 640, PAGE_EXECUTE_READWRITE, &old)) { LOG("needs: no memory near the exe"); return; }
    float* K = (float*)m; K[0] = 60; g_nK = K; unsigned char c[640], *st = m; int k = 0, at[3]; memset(c, 0xCC, sizeof c);
    // 0: spacing of the icons in the residential window
    k = 16; at[0] = k; BB(0x41,0x0F,0x28,0xC0); BB(0xF3,0x0F,0x59,0x05); REL(&K[0]); BB(0xE9); REL(g_exe + 0x7A17DE);
    // 1: our icons in the residential window: rdi world, rbx window, [rbp-38] x, [rbp-80] y
    k = 64; at[1] = k; BB(0x48,0x89,0xF9, 0x48,0x89,0xDA, 0xF3,0x0F,0x10,0x55,0xC8, 0xF3,0x0F,0x10,0x5D,0x80, 0x48,0x83,0xEC,0x20); CALL(NvHouse);
    BB(0x48,0x83,0xC4,0x20, 0xF3,0x0F,0x11,0x45,0x80, 0xF3,0x0F,0x10,0x45,0xC8, 0xE9); REL(g_exe + 0x7A1A37);      // take over y for what follows
    // 2: citizen window: r12 world, r15 person, r13 font, [rbp-78] &x, xmm9 y, [rsp+70] measure, xmm12 icon size, xmm13 row height
    k = 160; at[2] = k; BB(0x4C,0x89,0xE1, 0x4C,0x89,0xFA, 0x4D,0x89,0xE8, 0x4C,0x8B,0x4D,0x88, 0x48,0x8B,0x44,0x24,0x70, 0x48,0x83,0xEC,0x40,
        0xF3,0x44,0x0F,0x11,0x4C,0x24,0x20, 0x48,0x89,0x44,0x24,0x28, 0xF3,0x44,0x0F,0x11,0x64,0x24,0x30, 0xF3,0x44,0x0F,0x11,0x6C,0x24,0x38); CALL(NvPerson);
    BB(0x48,0x83,0xC4,0x40, 0x44,0x0F,0x28,0xC8, 0x80,0x7C,0x24,0x60,0x00, 0xE9); REL(g_exe + 0x7FEC37);
    if (!ok || k > 640) { LOG("needs: memory too far from the exe"); g_nK = 0; return; }
    memcpy(m + 16, c + 16, 640 - 16); FlushInstructionCache(GetCurrentProcess(), m, 640);
    for (int i = 0; i < 3; i++) {
        unsigned char* site = g_exe + S[i].rva; unsigned char j[9]; memset(j, 0x90, 9); int r = (int)((m + at[i]) - (site + 5)); j[0] = 0xE9; memcpy(j + 1, &r, 4);
        if (!VirtualProtect(site, S[i].n, PAGE_EXECUTE_READWRITE, &old)) continue; memcpy(site, j, S[i].n); VirtualProtect(site, S[i].n, old, &old); FlushInstructionCache(GetCurrentProcess(), site, S[i].n);
    }
    LOG("needs: shown in citizen window and residential window");
}
static void PatchHappy(void)
{
    static const unsigned char sA[11] = { 0x44,0x0F,0x28,0xC7, 0x48,0x8B,0x87,0xD0,0x17,0x01,0x00 }, sB[9] = { 0x0F,0x28,0x45,0x90, 0x66,0x0F,0x7F,0x45,0x20 }, sC[8] = { 0x48,0x8B,0xC4,0x55,0x56,0x57,0x41,0x54 };
    unsigned char *a = g_exe + 0xA565B, *b = g_exe + 0x345A07; DWORD old; int ok = 1, k = 0;
    if (!H->readablePtr(a, 11) || memcmp(a, sA, 11) || !H->readablePtr(b, 9) || memcmp(b, sB, 9) || memcmp(g_exe + 0xA5230, sC, 8)) { LOG("needs: happiness tooltip looks different - not shown there"); return; }
    unsigned char *st = (unsigned char*)H->allocNear(g_exe + 0x200000, 160), c[160]; if (!st || !VirtualProtect(st, 160, PAGE_EXECUTE_READWRITE, &old)) { LOG("needs: no memory near the exe (tooltip)"); return; }
    memset(c, 0xCC, sizeof c); memset(c, 0, 16);                                               // [0] additional height
    k = 16; BB(0x48,0x89,0xF9, 0x48,0x89,0xDA, 0x0F,0x28,0xD6); CALL(HapCells); BB(0x0F,0x28,0xF0);              // rdi world, rbx frame, xmm6 y
    memcpy(c + k, sA, 11); k += 11; BB(0xE9); REL(a + 11);
    int at = k = (k + 15) & ~15; BB(0x8B,0x05); REL(st); BB(0x01,0x45,0x9C);                      // add [rbp-64h] (lower edge), height
    memcpy(c + k, sB, 9); k += 9; BB(0xE9); REL(b + 9);
    if (!ok || k > 160) { LOG("needs: memory too far from the exe (tooltip)"); return; }
    memcpy(st, c, 160); FlushInstructionCache(GetCurrentProcess(), st, 160); g_hapExtra = (int*)st;
    const struct { unsigned char *p, *t; int n; } J[2] = { { a, st + 16, 11 }, { b, st + at, 9 } };
    for (int i = 0; i < 2; ++i) { unsigned char j[11]; memset(j, 0x90, 11); int r = (int)(J[i].t - (J[i].p + 5)); j[0] = 0xE9; memcpy(j + 1, &r, 4);
        if (!VirtualProtect(J[i].p, J[i].n, PAGE_EXECUTE_READWRITE, &old)) continue; memcpy(J[i].p, j, J[i].n); VirtualProtect(J[i].p, J[i].n, old, &old); FlushInstructionCache(GetCurrentProcess(), J[i].p, J[i].n); }
    LOG("needs: shown in the happiness tooltip");
}
#undef BB
#undef REL
#undef CALL
static const FensterApi kApi = { api_window, api_remove, api_show, api_visible, api_title, api_rect, api_getRect, api_serial,
                                 api_find, api_add, api_set, api_get, api_findElem, api_clearAll, api_poll, api_drawingBuilding, api_openResearchTree, api_needs, api_windowName, api_rows, api_layout, api_layoutValue, api_needReasons, api_needGoods };

// ---------------------------------------------------------------- 1.1: research tree (window kind 0x22)
// The tree (exe+0x837310 -> 0x835230) is redrawn every frame; the game prints each year ($YEAR) five times, also for
// researches outside the window. Hook at exe+0x8366BE (test ecx,ecx / jle): years only if the node is near the screen.
// y of the node = xmm11, scrolling exe+0xA0E7BC, screen height exe+0x9E0370. lua.ini [lua]: tree_years = 0 switches it off.
#define RVA_TREE_YEAR 0x8366BEu
#define RVA_TREE_SKIP 0x83683Fu
static void PatchTreeYears(void)
{
    static const unsigned char sig[8] = { 0x85,0xC9, 0x0F,0x8E,0x79,0x01,0x00,0x00 };
    unsigned char* site = g_exe + RVA_TREE_YEAR; if (!H->configInt("lua.ini", "lua", "tree_years", 1)) { LOG("research tree: years not touched (lua.ini)"); return; }
    if (!H->readablePtr(site, 8) || memcmp(site, sig, 8)) { LOG("research tree: signature mismatch - not patched"); return; }
    unsigned char* st = (unsigned char*)H->allocNear(site, 128); DWORD old; unsigned char c[128]; int k = 0;
    if (!st || !VirtualProtect(st, 128, PAGE_EXECUTE_READWRITE, &old)) return;
    float* K = (float*)(st + 96); K[0] = -300.0f; K[1] = 300.0f;               // margin at the top and bottom (generous for big fonts)
#define BB(...) do { static const unsigned char q[] = { __VA_ARGS__ }; memcpy(c + k, q, sizeof q); k += (int)sizeof q; } while (0)
#define REL(t) do { int r = (int)((unsigned char*)(t) - (st + k + 4)); memcpy(c + k, &r, 4); k += 4; } while (0)
    BB(0x85,0xC9); BB(0x0F,0x8E); REL(g_exe + RVA_TREE_SKIP);                  // test ecx,ecx / jle: no year
    BB(0x41,0x0F,0x28,0xC3);                                                  // movaps xmm0, xmm11
    BB(0xF3,0x0F,0x58,0x05); REL(g_exe + 0xA0E7BC);                            // addss  xmm0, [scrolling]
    BB(0x0F,0x2F,0x05); REL(&K[0]); BB(0x0F,0x82); REL(g_exe + RVA_TREE_SKIP); // comiss xmm0, [-300] / jb
    BB(0xF3,0x0F,0x5C,0x05); REL(&K[1]);                                       // subss  xmm0, 300
    BB(0xF3,0x0F,0x2A,0x0D); REL(g_exe + 0x9E0370);                            // cvtsi2ss xmm1, [height]
    BB(0x0F,0x2F,0xC1); BB(0x0F,0x87); REL(g_exe + RVA_TREE_SKIP);             // comiss xmm0, xmm1 / ja
    BB(0xE9); REL(g_exe + 0x8366C6);                                           // go on as in the original
#undef BB
#undef REL
    if (k > 96) { LOG("research tree: stub too long"); return; }
    memcpy(st, c, k); FlushInstructionCache(GetCurrentProcess(), st, 128);
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) return;
    int rel = (int)(st - (site + 5)); unsigned char j[8] = { 0xE9, 0,0,0,0, 0x90,0x90,0x90 }; memcpy(j + 1, &rel, 4); memcpy(site, j, 8);
    VirtualProtect(site, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 8);
    LOG("research tree: years only drawn near the screen");
}
// measurement: time for the content of the tree window and between frames, one line every 5 s, at most 40 lines per start
static double TreeMs(void) { static double f; LARGE_INTEGER a; if (!f) { QueryPerformanceFrequency(&a); f = 1000.0 / (double)a.QuadPart; } QueryPerformanceCounter(&a); return (double)a.QuadPart * f; }
static double g_treeT0;
static void TreeStart(void) { g_treeT0 = TreeMs(); }
static void TreeEnd(void)
{
    static double needs_, sinceT, sum, mx, bsum, bmx; static int n, bn, nLines; double t = TreeMs(), d = t - g_treeT0;
    if (!g_treeT0) return; g_treeT0 = 0;
    if (t - needs_ > 1000) { sinceT = t; sum = mx = bsum = bmx = 0; n = bn = 0; }       // window opened again
    else { double b = t - needs_; bsum += b; ++bn; if (b > bmx) bmx = b; }
    needs_ = t; sum += d; ++n; if (d > mx) mx = d;
    if (t - sinceT >= 5000 && bn && nLines < 40) {
        ++nLines; LOG("research tree: %.2f ms per frame (max %.2f), frames every %.1f ms (max %.1f), %d frames", sum / n, mx, bsum / bn, bmx, n);
        sinceT = t; sum = mx = bsum = bmx = 0; n = bn = 0;
    }
}
// ---------------------------------------------------------------- building windows of the game
// The content of a building window is drawn by exe+0x71F8E0; all panel builders (e.g. 0x7D74D0(world, wnd))
// meet at exe+0x72138d: EndDraw, PrintAllTexts (return address 0x7213AE), rbx = window object.
// Window object: +0x04 x, +0x08 y, +0x28/+0x2C offset (scrolling), +0x240 building, +0x250 lower edge
// of the content (written by the panel builder at the end; we extend it by our rows).
#define RVA_BW_PAT   0x7213AEu
#define RVA_DPI      0x9DC08Cu
#define RVA_BW_C1    0x951EB4u
#define W_WX 0x04
#define W_WY 0x08
#define W_OX 0x28
#define W_OY 0x2C
#define W_BUILDING 0x240
#define W_BOTTOM 0x250
unsigned long long g_patRbx;        // set by fenster_pat_entry (rbx of the caller)
static int g_frameNo;
static int g_bwLogged;
static void BuildingWindowFrame(unsigned char* wnd)
{
    if (!wnd || !H->readablePtr(wnd, W_BOTTOM + 4)) return;
    unsigned char* b = *(unsigned char**)(wnd + W_BUILDING);
    if (!b) return;
    float wx = *(float*)(wnd + W_WX), wy = *(float*)(wnd + W_WY), oxs = *(float*)(wnd + W_OX), oys = *(float*)(wnd + W_OY);
    float bottom = *(float*)(wnd + W_BOTTOM);
    float dpi = *(float*)(g_exe + RVA_DPI), c1 = *(float*)(g_exe + RVA_BW_C1);
    if (g_bwLogged < 3) { g_bwLogged++; LOG("building window %p building %p: x=%.1f y=%.1f ox=%.1f oy=%.1f bottom=%.1f dpi=%.3f c1=%.1f",
        wnd, b, wx, wy, oxs, oys, bottom, dpi, c1); }

    EnterCriticalSection(&g_lock);
    // find the attached window for this window of the game
    int k = -1;
    for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && g_win[i].attached && g_win[i].wnd == wnd) { k = i; break; }
    if (k >= 0 && g_win[k].building != b) {                 // another building in the same window
        PushEv(FEV_BWCLOSE, k, -1, 0); g_win[k].used = 0; k = -1;
    }
    if (k < 0) {
        for (int i = 0; i < MAXWIN; i++) if (!g_win[i].used) { k = i; break; }
        if (k < 0) { LeaveCriticalSection(&g_lock); return; }
        Win* v = &g_win[k]; memset(v, 0, sizeof *v);
        v->used = 1; v->visible = 1; v->attached = 1; v->wnd = wnd; v->building = b; v->serial = ++g_serial;
        snprintf(v->id, sizeof v->id, "bw:%p", (void*)wnd);
        memset(&g_uc[k], 0, sizeof g_uc[k]); g_unr = 0;
        PushEvD(FEV_BWOPEN, k, -1, 0, (unsigned long long)b);
    }
    Win* w = &g_win[k]; w->lastSeen = g_frameNo;
    UStore(k);                                              // 1.4: remember the rows of this frame, draw own parts
    if (g_unr) { e_Begin(Panel(), NULL, 0); g_ntxt = 0; UOwn(k); e_End(Panel()); o_PAT(FontMgr(), "Basic"); PrintTexts(); g_ntxt = 0; bottom += g_ugap; *(float*)(wnd + W_BOTTOM) = bottom; }
    if (w->n > 0 && w->visible) {
        g_ntxt = 0;
        float ox = wx + oxs + 16.0f, oy = bottom + 6;   // x = centre + offset(-half the width) + margin
        int hit = !g_mouseOverUs, press = hit && g_lpress;  // a free window may lie on top
        // scrolling: the panel shifts by this amount while drawing -> shift the mouse for the hit test as well
        float scroll = e_ClipOff ? e_ClipOff(Panel()) : 0;
        float savedY = g_my; g_my = g_my - scroll;   // scroll is negative when scrolled down
        e_Begin(Panel(), NULL, 0);
        float nb = DoElems(k, ox, oy, hit, &press);
        e_End(Panel());
        g_my = savedY;
        PrintTexts();                                       // now, still with the clipping of the window
        *(float*)(wnd + W_BOTTOM) = nb + 8;                 // the window grows by our rows
    }
    LeaveCriticalSection(&g_lock);
}
// attached windows whose game window is no longer drawn -> close
static void ExpireBuildingWindows(void)
{
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && g_win[i].attached == 1 && g_frameNo - g_win[i].lastSeen > 10) {
        PushEv(FEV_BWCLOSE, i, -1, 0); g_win[i].used = 0; }
    LeaveCriticalSection(&g_lock);
}

// demo window (window.ini: [fenster] demo=1), without Lua
static void DemoInit(void)
{
    int w = api_window("demo", L"Window demo (window.dll)", 140, 200, 460, 230, 1);
    FensterElem e; memset(&e, 0, sizeof e); e.visible = 1; e.color = 0xFF202020; e.size = 20;
    e.type = FE_TEXT; wcscpy(e.text, L"window.dll is running. Lua: ui.window{...}"); api_add(w, &e);
    e.type = FE_BUTTON; e.y = 50; e.w = 160; e.h = 38; e.size = 18; wcscpy(e.text, L"Button"); strcpy(e.id, "button"); api_add(w, &e);
}

// ---------------------------------------------------------------- frame
static int g_ready, g_first = 1;
static BOOL CALLBACK FindGameWnd(HWND w, LPARAM lp)
{
    DWORD pid; GetWindowThreadProcessId(w, &pid);
    // InternalGetWindowText sends no message to the window's thread (GetWindowText would deadlock here)
    typedef int (WINAPI *t_IGWT)(HWND, LPWSTR, int);
    static t_IGWT igwt; if (!igwt) igwt = (t_IGWT)GetProcAddress(GetModuleHandleA("user32.dll"), "InternalGetWindowText");
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && igwt) { wchar_t t[64]; igwt(w, t, 64); if (wcsstr(t, L"Workers")) { *(HWND*)lp = w; return FALSE; } }
    return TRUE;
}
static void ScreenSize(void)
{
    HWND w = NULL; EnumWindows(FindGameWnd, (LPARAM)&w);
    RECT r; if (w && GetClientRect(w, &r) && r.right > 0) { g_screenW = (float)r.right; g_screenH = (float)r.bottom; }
}
static void Frame(void)
{
    g_uact = 0; g_frameNo++; ExpireBuildingWindows(); NvStep(); UHookTex();
    static int sz; if ((sz & 255) == 0) ScreenSize();
    ActivateFonts();   // every frame: loading another save creates the fonts anew
    if (g_texStale) { g_texStale = 0; if (g_ntex) LOG("pictures are fetched again"); g_ntex = 0; g_ulast = 0; }
    sz++;
    // C3DVECTOR3 can be bigger than 12 bytes -> generous buffer for the return value
    __attribute__((aligned(16))) float mbuf[16] = { 0 }; e_Mouse(Input(), (V3*)mbuf); g_mx = mbuf[0]; g_my = mbuf[1];
    g_ldown = g_realL;
    g_lpress = g_ldown && !g_lprev; g_lrel = !g_ldown && g_lprev; g_lprev = g_ldown;

    EnterCriticalSection(&g_lock);
    g_ntxt = 0;
    // the topmost visible window under the mouse (or the one being dragged) gets the mouse
    int top = TopWindow(g_mx, g_my), raise = -1;
    for (int k = 0; k < g_norder; k++) {
        int wi = g_order[k]; Win* w = &g_win[wi]; if (!w->used || !w->visible || w->attached) continue;
        e_Begin(Panel(), NULL, 0);
        DoWindow(wi, wi == top, &raise);
        e_End(Panel());
        PrintTexts();                                       // window by window, or the text of a covered window shines through
    }
    if (raise >= 0) OrderTop(raise);
    LeaveCriticalSection(&g_lock);
    InterlockedExchange(&g_mouseOverUs, top >= 0);
    DoOpenTree();
    if (g_first) { g_first = 0; LOG("first frame drawn (fonts %d usable, mouse %.0f/%.0f)", g_fontsUsable(), g_mx, g_my); }
}

// entry in assembler: save rbx of the caller before C code touches it
__asm__(".globl fenster_pat_entry\n"
        "fenster_pat_entry:\n"
        "    movq %rbx, g_patRbx(%rip)\n"
        "    jmp d_PAT\n");
void fenster_pat_entry(void* fm, char* s);
static int g_drawStarted;
void d_PAT(void* fm, char* s)
{
    unsigned long long rbx = g_patRbx;
    o_PAT(fm, s);
    unsigned char* ra = (unsigned char*)__builtin_return_address(0);
    if (ra == g_exe + 0x720105u) {          // frame done, now comes the content of the building window (rbx = window)
        unsigned char* w = (unsigned char*)rbx;
        g_drawingBuilding = (w && H->readablePtr(w + W_BUILDING, 8)) ? *(unsigned char**)(w + W_BUILDING) : 0;
        if (w && H->readablePtr(w + 0x34, 4) && *(int*)(w + 0x34) == 0x22) TreeStart();
        if (g_uok && g_drawingBuilding && g_drawStarted) { int k = -1; EnterCriticalSection(&g_lock);
            for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && g_win[i].attached == 1 && g_win[i].wnd == w && g_win[i].building == g_drawingBuilding) k = i;
            LeaveCriticalSection(&g_lock); UBegin(k); }
        return;
    }
    if (ra == g_exe + RVA_BW_PAT) {
        g_uact = 0; g_drawingBuilding = 0;
        TreeEnd();
        if (g_drawStarted) BuildingWindowFrame((unsigned char*)rbx);
        return;
    }
    unsigned char* ra2 = (unsigned char*)__builtin_return_address(0);
    static int drawnBeforeCursor;
    if (g_ready && ra2 == g_exe + RVA_CURSOR_PAT) {
        static DWORD first; static int started;
        if (!first) first = GetTickCount();
        if (!started && GetTickCount() - first < 3000) return;
        if (!started) { started = 1; g_drawStarted = 1; LOG("drawing before the mouse cursor (exe+%X)", RVA_CURSOR_PAT); }
        Frame(); drawnBeforeCursor = 1;
        return;
    }
    if (g_ready && ra2 == g_exe + RVA_LAST_PAT && drawnBeforeCursor) { drawnBeforeCursor = 0; return; }   // already drawn
    if (g_ready && ra2 == g_exe + RVA_LAST_PAT) {
        // draw only 3 s after the first HUD frame (right after loading the game is still loading things)
        static DWORD first; static int started;
        if (!first) { first = GetTickCount(); LOG("first HUD frame (thread %lu) - drawing starts in 3 s", GetCurrentThreadId()); }
        if (!started && GetTickCount() - first < 3000) return;
        if (!started) { started = 1; g_drawStarted = 1; LOG("drawing starts now"); }
        Frame();
    }
}

// The game mostly reads the mouse buttons straight from its input object (more than 1100 places in the exe), not through
// GetMouseLeftPress and the like. So the bytes are cleared right after the game has read the mouse (RefreshData).
// A press belongs to whoever was under the mouse when it began, until the button is released: a window that closes on
// the press does not hand the rest of the click to the building behind it, and a drag begun in the world goes on.
static volatile unsigned char* g_overByte;
static int g_left, g_right;                                 // 0 = up, 1 = held for the game, 2 = held for us
static void d_Refresh(void* in, void* wnd, void* timer)
{
    unsigned char* m = (unsigned char*)in + MOUSE_BYTES;
    if (in == Input()) { m[0] = (unsigned char)g_realL; m[2] = (unsigned char)g_realR; }   // so that the game sees the change up -> down
    o_Refresh(in, wnd, timer);
    if (in != Input()) return;
    g_realL = m[0] ? 1 : 0; g_realR = m[2] ? 1 : 0;
    if (!g_ready || !g_drawStarted) return;
    int over = MouseOverWindow();
    g_left  = !g_realL ? 0 : g_left  ? g_left  : over ? 2 : 1;
    g_right = !g_realR ? 0 : g_right ? g_right : over ? 2 : 1;
    if (g_left == 2)  m[0] = m[1] = 0;
    if (g_right == 2) m[2] = m[3] = 0;
    if (g_overByte) *g_overByte = g_left == 2 || g_right == 2 || (over && g_left != 1 && g_right != 1);
}
// World+0xFEE = "the mouse is over a window": the game clears it at the start of each frame (exe+337885), its own windows
// set it, and about 100 places look at it before they outline, pick or place something. We clear it to our state instead.
#define RVA_OVER_CLEAR 0x337885u
static void PatchOver(void)
{
    static const unsigned char sig[8] = { 0x41,0xC6,0x86,0xEE,0x0F,0,0,0 };                         // mov byte [r14+0FEEh], 0
    unsigned char* site = g_exe + RVA_OVER_CLEAR; unsigned char* st; DWORD old;
    if (!H->readablePtr(site, 8) || memcmp(site, sig, 8) || !(st = H->allocNear(site, 64)) || !VirtualProtect(st, 64, PAGE_EXECUTE_READWRITE, &old)) {
        LOG("mouse over a window: not patched, buildings behind our windows stay outlined"); return; }
    static const unsigned char c[17] = { 0x50, 0x0F,0xB6,0x05,0x28,0,0,0, 0x41,0x88,0x86,0xEE,0x0F,0,0, 0x58, 0xE9 };   // push rax; movzx eax, [st+30h]; mov [r14+0FEEh], al; pop rax; jmp back
    memset(st, 0, 64); memcpy(st, c, 17); int d = (int)((site + 8) - (st + 21)); memcpy(st + 17, &d, 4); FlushInstructionCache(GetCurrentProcess(), st, 64);
    unsigned char j[8] = { 0xE9,0,0,0,0,0x90,0x90,0x90 }; d = (int)(st - (site + 5)); memcpy(j + 1, &d, 4);
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(site, j, 8); VirtualProtect(site, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 8);
    g_overByte = st + 0x30;
}

// ---------------------------------------------------------------- plugin
// ---------------------------------------------------------------- 0.7: university window by role
// Role by student places ($CITIZEN_ABLE_SERVE = building type+0xA24; parser exe+129E4B writes rbp+0x24D4, kind rbp+0x1E18 = type+0x368):
//   0  = lab:                no student part, research part visible
//   >0 = normal university:  student part visible, research part hidden
// University window = function exe+768B90, building in r15, world in r14.
//  A) exe+76A13F: loyalty of the employees (call exe+7749B0), then loyalty of students (call exe+774EA0),
//     "Prefer students", "Students in auditorium", "Students waiting ..." up to exe+76A6A3 (start of the research part;
//     the game itself jumps there when nobody is waiting). After that it only needs rdi = [rbp-0x30] (window object)
//     and xmm7 = [rsp+0x60] (y).
//  B) exe+76A6A3: cmp byte [r14+0x1450B],0 / je exe+76A7DF (research off -> skip the part).
#define RVA_UNI_STUD 0x76A13Fu
#define RVA_UNI_RES  0x76A6A3u
static int PatchJmp(unsigned char* site, int len, const unsigned char* c, int k)
{
    unsigned char* st = H->allocNear(site, 128); if (!st) return 0;
    DWORD old;
    if (!VirtualProtect(st, k, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(st, c, k); FlushInstructionCache(GetCurrentProcess(), st, k);
    if (!VirtualProtect(site, len, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 5; i < len; ++i) site[i] = 0x90;
    int rel = (int)(st - (site + 5)); memcpy(site + 1, &rel, 4); site[0] = 0xE9;
    VirtualProtect(site, len, old, &old); FlushInstructionCache(GetCurrentProcess(), site, len);
    return 1;
}
#define B(x) c[k++] = (unsigned char)(x)
#define Q(v) do { unsigned long long _v = (unsigned long long)(v); memcpy(c + k, &_v, 8); k += 8; } while (0)
#define ABSJ(v) do { B(0xFF); B(0x25); B(0); B(0); B(0); B(0); Q(v); } while (0)
static void PatchUniWindow(void)
{
    static const unsigned char sigA[21] = { 0x4d,0x8b,0xcd, 0x4c,0x8d,0x44,0x24,0x60, 0x48,0x8d,0x54,0x24,0x64, 0x49,0x8b,0xce, 0xe8,0x5c,0xa8,0x00,0x00 };
    static const unsigned char sigB[14] = { 0x41,0x80,0xbe,0x0b,0x45,0x01,0x00,0x00, 0x0f,0x84,0x2e,0x01,0x00,0x00 };
    unsigned char* a = g_exe + RVA_UNI_STUD; unsigned char* b = g_exe + RVA_UNI_RES;
    if (!H->readablePtr(a, 21) || memcmp(a, sigA, 21) || !H->readablePtr(b, 14) || memcmp(b, sigB, 14)) {
        LOG("uni window: signature mismatch - not patched"); return; }
    unsigned char c[112]; int k = 0;
    // A: lab (0xA24 == 0) -> skip loyalty and student part
    B(0x49); B(0x8B); B(0x87); B(0x18); B(0x03); B(0); B(0);   // mov rax, [r15+0x318]
    B(0x48); B(0x85); B(0xC0);                                // test rax, rax
    B(0x74); B(33);                                           // jz orig (45)
    B(0x83); B(0xB8); B(0x24); B(0x0A); B(0); B(0); B(0);      // cmp dword [rax+0xA24], 0
    B(0x75); B(24);                                           // jne orig (45)
    B(0x48); B(0x8B); B(0x7D); B(0xD0);                       // mov rdi, [rbp-0x30]
    B(0xF3); B(0x0F); B(0x10); B(0x7C); B(0x24); B(0x60);      // movss xmm7, [rsp+0x60]
    ABSJ(g_exe + RVA_UNI_RES);                                // go on with the research part
    memcpy(c + k, sigA, 16); k += 16;                         // orig: mov r9,r13 / lea r8 / lea rdx / mov rcx,r14
    B(0xFF); B(0x15); B(2); B(0); B(0); B(0); B(0xEB); B(8); Q(g_exe + 0x7749B0);   // call exe+7749B0 (loyalty of employees)
    ABSJ(g_exe + 0x76A154);                                   // back (loyalty of students and so on)
    if (k != 91 || !PatchJmp(a, 21, c, k)) { LOG("uni window: patch A failed (%d)", k); return; }
    // 1.0: universities do research again (lua.ini [lua]: uni_research = 0 hides their research part as up to 0.9)
    if (H->configInt("lua.ini", "lua", "uni_research", 1)) { LOG("uni window: labs (no student places) without student part, universities with research"); return; }
    // B: normal university (0xA24 != 0) -> skip the research part
    k = 0;
    B(0x49); B(0x8B); B(0x87); B(0x18); B(0x03); B(0); B(0);   // mov rax, [r15+0x318]
    B(0x48); B(0x85); B(0xC0);                                // test rax, rax
    B(0x74); B(23);                                           // jz orig (35)
    B(0x83); B(0xB8); B(0x24); B(0x0A); B(0); B(0); B(0);      // cmp dword [rax+0xA24], 0
    B(0x74); B(14);                                           // je orig (35)  -> lab: normal
    ABSJ(g_exe + 0x76A7DF);                                   // normal university: no research part
    memcpy(c + k, sigB, 8); k += 8;                           // orig: cmp byte [r14+0x1450B], 0
    B(0x75); B(14);                                           // jne next (+14)
    ABSJ(g_exe + 0x76A7DF);                                   // research off
    ABSJ(g_exe + 0x76A6B1);                                   // next
    if (k != 73 || !PatchJmp(b, 14, c, k)) { LOG("uni window: patch B failed (%d)", k); return; }
    LOG("uni window: labs (no student places) without student part, universities without research part");
}
#undef B
#undef Q
#undef ABSJ

__declspec(dllexport) unsigned TsmPluginApiVersion(void) { return TSM_API_VERSION; }
__declspec(dllexport) int TsmPluginInit(const TsmHost* host, TsmPluginInfo* info)
{
    H = host; g_exe = host->exeBase; info->name = "window"; info->version = VERSION;
    if (GetModuleHandleA("fenster.dll")) { LOG("the old fenster.dll is still in the plugins folder and running - please delete it. window.dll (%s) stays off", VERSION); return 1; }     // name up to 1.6
    {   // several workshop items may bring this file - only the first one runs
        char n[64]; snprintf(n, sizeof n, "Local\\wrsr-fenster-%lu", (unsigned long)GetCurrentProcessId());
        if (CreateMutexA(0, 0, n) && GetLastError() == ERROR_ALREADY_EXISTS) { LOG("another window.dll is already running - this one (%s) stays off", VERSION); return 1; }
    }
    InitializeCriticalSection(&g_lock); InitializeCriticalSection(&g_fontLock);
    H->provide(FENSTER_SERVICE, FENSTER_VERSION, &kApi); H->provide(FENSTER_SERVICE, 6u, &kApi); H->provide(FENSTER_SERVICE, 5u, &kApi); H->provide(FENSTER_SERVICE, 4u, &kApi); H->provide(FENSTER_SERVICE, 3u, &kApi);     // older LuaApiWaR.dll
    return 0;
}
#define IAT(sym, det, orig, label) ok &= H->patchIat(H->exeModule, C3D, sym, (void*)(det), (void**)&(orig), label) ? 1 : 0
__declspec(dllexport) int TsmPluginStart(void)
{
    e_Begin  = (t_Begin)Sym("?BeginDraw@C3D_PANEL2D@@QEAAXPEBD_N@Z");
    e_End    = (t_End)Sym("?EndDraw@C3D_PANEL2D@@QEAAXXZ");
    e_Draw   = (t_Draw)Sym("?Draw@C3D_PANEL2D@@QEAAXMMMMM_N@Z");
    e_P9     = (t_P9)Sym("?DrawFrom9Patch@C3D_PANEL2D@@QEAAXUC3DRECT@@MMMMMM@Z");
    e_ClipOff = (t_ClipOff)Sym("?GetClipHeightOffsetRealWithZoom@C3D_PANEL2D@@QEAAMXZ");
    e_Col    = (t_Col)Sym("?SetColor@C3D_PANEL2D@@QEAAXAEBVC3DFCOLOR@@@Z");
    e_Pos    = (t_Pos)Sym("?SetPosition@C3D_PANEL2D@@QEAAXAEBVC3DVECTOR3@@@Z");
    e_Dim    = (t_Dim)Sym("?SetDimensions@C3D_PANEL2D@@QEAAXMM@Z");
    e_PrintL = (t_Print)Sym("?PrintLeftUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ");
    e_PrintC = (t_Print)Sym("?PrintCenterUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ");
    e_CMT    = (t_CMT)Sym("?CreateManagedTexture@C3D_MIDDLEPOINT@@QEAAPEAVC3DAPI_TEXTURE@@PEBD@Z");
    e_TexW   = (t_TexW)Sym("?GetTextureWidth@C3DAPI_TEXTURE@@QEAAIXZ");
    e_Shader = (t_GetShader)Sym("?RenderingGetShader@C3D_MIDDLEPOINT@@QEAAPEAVC3DAPI_SHADERS@@XZ");
    e_FontSize = (t_FontSize)Sym("?GetSize@C3D_FONT@@QEAAMXZ");
    e_Mouse  = (t_Mouse)Sym("?GetMouseSolid@C3D_INPUT@@QEAA?AVC3DVECTOR3@@XZ");
    if (!e_Begin || !e_End || !e_Draw || !e_Col || !e_Pos || !e_Dim || !e_PrintL || !e_PrintC || !e_CMT || !e_Shader || !e_Mouse) return 1;

    int ok = 1;
    IAT("?PrintAllTexts@C3D_FONTMANAGER@@QEAAXPEAD@Z", fenster_pat_entry, o_PAT, "fenster frame end");
    IAT("?RefreshData@C3D_INPUT@@QEAAXPEAUHWND__@@PEAVC3D_TIMER@@@Z", d_Refresh, o_Refresh, "fenster mouse");
    if (!ok) { LOG("hooks failed"); return 1; }
    if (H->configInt("window.ini", "window", "demo", 0)) DemoInit();
    g_ready = 1;
    PatchUniWindow(); PatchOver();
    PatchTreeYears();
    e_Coll = (t_Coll)Sym("?Collision@C3D_PANEL2D@@QEAA_NVC3DVECTOR3@@MM@Z"); PatchNeeds(); PatchHappy(); g_uok = UInstall(); PatchOverlay();
    LOG("ready - service \"%s\" v%u, drawing after exe+%X", FENSTER_SERVICE, FENSTER_VERSION, RVA_LAST_PAT);
    return 0;
}
