// layout.c - read and rearrange windows of the game (1.4), included by window.c
//
// The game knows no rows: every window is a sequence of draw calls (image, 9-part box, text) at fixed places, anew on every frame.
// While a watched window is being drawn (g_uact), these calls pass through here:
//   read:      every part is noted with its centre, image and text; at the end, parts with the same centre are joined to rows
//   rearrange: the rows of the previous frame tell which row a part belongs to; then it is moved, squeezed or left out
//   mouse:     during this time GetMouseSolid gives the game the position calculated back, so clicks and tooltips fit without single checks
// The entries come from Lua (layout.lua); the anchor is the icon or the text of a row, never a pixel position.
#define U_MAXEL  1600
#define U_MAXROW 200
#define U_MAXGAP 48
typedef struct { int role_; float x0, x1, y0, y1, cy; char tex[64]; wchar_t t[64]; int row, side; } UEl;      // role_ 1 image, 2 box, 3 text
typedef struct { float cy, x, ix, isz, bx0, bx1; char icon[64]; wchar_t text[6][64]; int nt, side; float top; } URow;  // screen pixels, without scrolling
typedef struct { int nr, nrow; float z; LayoutRule r[LAYOUT_MAX]; URow row[U_MAXROW]; } UCtx;
static UCtx g_uc[MAXWIN]; static float g_usides[MAXWIN];                                     // per window number (g_win)
volatile int g_uact;                                          // 1: draw calls pass through layout.c (also read by the text stubs)
static int g_ucap, g_uown, g_unr, g_une, g_urn; static float g_uz = 1;
static float g_uside;                                         // from here: right side column (text that does not lie on a row of the left)
static UEl g_ue[U_MAXEL]; static URow g_urow[U_MAXROW]; static LayoutRule g_ur[LAYOUT_MAX];
static struct { char hid, placed; float dx, cy, w; } g_um[U_MAXROW];
static struct { float b, amt, hid0; } g_ug[U_MAXGAP]; static int g_ugn;   // move everything from b (original) by amt; hid0..b is hidden
static struct { int on; float x, cy, w; int ref; } g_uo[LAYOUT_MAX];      // own parts: position
static float g_uhalf;                                        // half the height of a placed row, for the mouse
#define U_TOL (10.0f * g_uz)

// ---------------------------------------------------------------- image name of the texture bound last
typedef const char* (*t_TexName)(void*); static t_TexName e_TexName; static t_SetTex o_SetTexV; static void* g_ulast;
static void d_SetTexV(void* tex, unsigned stage, void* sh) { if (!stage) g_ulast = tex; o_SetTexV(tex, stage, sh); }
static void UHookTex(void)                                    // table of the texture class, as soon as there is a texture
{
    static int ready_; if (ready_ || !g_ntex || !g_tex[0].tex) return; ready_ = 1;
    void** vt = *(void***)g_tex[0].tex; DWORD old; if (!VirtualProtect(&vt[0x70 / 8], 8, PAGE_READWRITE, &old)) return;
    o_SetTexV = (t_SetTex)vt[0x70 / 8]; vt[0x70 / 8] = (void*)d_SetTexV; VirtualProtect(&vt[0x70 / 8], 8, old, &old);
}
static void UTexName(char* o, int n)
{
    o[0] = 0; const char* s = g_ulast && e_TexName ? e_TexName(g_ulast) : 0; if (!s) return;
    for (const char* p = s; *p; ++p) if (!_strnicmp(p, "media_soviet", 12) && (p[12] == '/' || p[12] == '\\')) s = p + 13;
    snprintf(o, n, "%s", s); for (char* p = o; *p; ++p) if (*p == '\\') *p = '/';
}
static int UGeneric(const char* t)                            // frames, areas, controls: not the icon of a row
{
    static const char* k[] = { "blank", "white", "window_", "scrollbar", "checkbox", "button_", "bottommenu", "progress", "_area", 0 }; char l[64]; int i = 0;
    for (; t[i] && i < 63; ++i) l[i] = t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]; l[i] = 0;
    if (!l[0]) return 1; for (i = 0; k[i]; ++i) if (strstr(l, k[i])) return 1; return 0;
}
static void URec(int role_, float x0, float x1, float y0, float y1, const wchar_t* t)
{
    if (!g_ucap || g_une >= U_MAXEL) return; UEl* e = &g_ue[g_une++]; e->role_ = role_; e->x0 = x0; e->x1 = x1; e->y0 = y0; e->y1 = y1; e->cy = (y0 + y1) * 0.5f; e->row = -1;
    e->t[0] = 0; e->tex[0] = 0; if (t) WText(e->t, t, 64); else UTexName(e->tex, sizeof e->tex);
}
// ---------------------------------------------------------------- build rows
static int UCmp(const void* a, const void* b) { if ((*(UEl* const*)a)->side != (*(UEl* const*)b)->side) return (*(UEl* const*)a)->side - (*(UEl* const*)b)->side; float x = (*(UEl* const*)a)->cy, y = (*(UEl* const*)b)->cy; return x < y ? -1 : x > y ? 1 : (*(UEl* const*)a) < (*(UEl* const*)b) ? -1 : 1; }
static int UGroup(URow* out)
{
    // Side column: the residential window has three lines with their own spacing on the right; they form own rows (side) and stay together
    static UEl* s[U_MAXEL]; int n = 0, nr = 0; float z = g_uz, links = 1e9f; for (int i = 0; i < g_une; ++i) if (g_ue[i].role_ == 3 && g_ue[i].t[0] && g_ue[i].x0 < links) links = g_ue[i].x0;
    g_uside = links + 330 * z; for (int i = 0; i < g_une; ++i) g_ue[i].side = 0;
    for (int i = 0; i < g_une; ++i) { UEl* e = &g_ue[i]; if (e->role_ != 3 || e->x0 < g_uside) continue; int side_ = 1; for (int k = 0; k < g_une && side_; ++k) { UEl* q = &g_ue[k]; if (q->x0 < g_uside && fabsf(q->cy - e->cy) < 3 * z && (q->role_ == 3 ? q->t[0] != 0 : q->y1 - q->y0 < 90 * z && q->y1 - q->y0 > 6 * z && q->x1 - q->x0 > 6 * z)) side_ = 0; } e->side = side_; }
    // if a line of the side column happens to lie on a row of the left, it still belongs to its neighbours
    for (int q = 0; q < 3; ++q) for (int i = 0; i < g_une; ++i) { UEl* e = &g_ue[i]; if (e->role_ != 3 || e->side || e->x0 < g_uside) continue; for (int k = 0; k < g_une; ++k) if (g_ue[k].side && fabsf(g_ue[k].cy - e->cy) < 26 * z && fabsf(g_ue[k].x0 - e->x0) < 90 * z) { e->side = 1; break; } }
    for (int i = 0; i < g_une; ++i) { UEl* e = &g_ue[i]; float h = e->y1 - e->y0, w = e->x1 - e->x0;
        if (e->role_ != 3 && (h > 90 * z || h < 4 || w < 4)) continue; if (e->role_ == 3 && !e->t[0]) continue; s[n++] = e; }
    qsort(s, n, sizeof *s, UCmp);
    for (int i = 0; i < n && nr < U_MAXROW; ) {
        float a = s[i]->cy, sum = 0; int j = i; while (j < n && s[j]->side == s[i]->side && s[j]->cy - a <= U_TOL) sum += s[j++]->cy;
        URow* r = &out[nr]; memset(r, 0, sizeof *r); r->cy = sum / (j - i); r->x = 1e9f; r->side = s[i]->side; UEl* first = 0;
        for (int k = i; k < j; ++k) if (s[k]->x0 < r->x) r->x = s[k]->x0;
        // icon and texts in the order of the game, bar = widest box
        for (int k = i; k < j; ++k) if (s[k]->role_ != 3 && !UGeneric(s[k]->tex) && (!first || s[k]->x0 < first->x0)) first = s[k];
        if (first) { snprintf(r->icon, sizeof r->icon, "%s", first->tex); r->ix = (first->x0 + first->x1) * 0.5f; r->isz = first->x1 - first->x0; r->cy = first->cy; }
        for (int k = i; k < j; ++k) if (s[k]->role_ == 2 && s[k]->x1 - s[k]->x0 > 100 * z && s[k]->x1 - s[k]->x0 > r->bx1 - r->bx0) { r->bx0 = s[k]->x0; r->bx1 = s[k]->x1; r->cy = s[k]->cy; }
        for (int q = 0; q < 6; ++q) { UEl* b = 0; for (int k = i; k < j; ++k) if (s[k]->role_ == 3 && s[k]->row != -2 && (!b || s[k]->x0 < b->x0)) b = s[k]; if (!b) break; b->row = -2; wcscpy(r->text[r->nt++], b->t); }
        ++nr; i = j;
    }
    float top = 0; for (int i = 0; i < nr; ++i) if (out[i].side) { if (!i || !out[i - 1].side || out[i].cy - out[i - 1].cy > 32 * z) top = out[i].cy; out[i].top = top; }
    // sort by height, side column in between
    for (int i = 1; i < nr; ++i) for (int k = i; k > 0 && out[k].cy < out[k - 1].cy; --k) { URow q = out[k]; out[k] = out[k - 1]; out[k - 1] = q; }
    return nr;
}
static int UWStarts(const wchar_t* t, const wchar_t* a)       // same beginning, ignoring case, spaces and dashes in front
{
    while (*t == L' ' || *t == L'-') ++t; while (*a == L' ' || *a == L'-') ++a; if (!*a) return 0;
    for (; *a; ++a, ++t) if (towlower(*a) != towlower(*t)) return 0; return 1;
}
static int UFind(const URow* row, int n, const char* icon, const wchar_t* text, int nth)
{
    if (nth < 1) nth = 1;
    for (int i = 0; i < n; ++i) { int ok = 0;
        if (icon[0]) ok = !_stricmp(row[i].icon, icon); else for (int k = 0; k < row[i].nt; ++k) ok |= UWStarts(row[i].text[k], text);
        if (ok && !--nth) return i; }
    return -1;
}
static int UNext(int i, int d) { int k = i + d; while (k >= 0 && k < g_urn && g_urow[k].side != g_urow[i].side) k += d; return k >= 0 && k < g_urn ? k : -1; }     // neighbouring row of the same column
static float UPitch(int i) { float z = g_uz; int a = UNext(i, 1), b = UNext(i, -1); float p = a >= 0 ? g_urow[a].cy - g_urow[i].cy : b >= 0 ? g_urow[i].cy - g_urow[b].cy : 24 * z; return p < 16 * z ? 16 * z : p > 36 * z ? 36 * z : p; }
static float UShift(float y) { float s = 0; for (int i = 0; i < g_ugn; ++i) if (y > g_ug[i].b) s += g_ug[i].amt; return s; }
static int URowOf(float cy, int side_) { int b = -1; float d = U_TOL * 1.2f; for (int i = 0; i < g_urn; ++i) { if (g_urow[i].side != side_) continue; float q = fabsf(g_urow[i].cy - cy); if (q < d) { d = q; b = i; } } return b; }
static int UGapCmp(const void* a, const void* b) { float x = *(const float*)a, y = *(const float*)b; return x < y ? -1 : x > y; }
// apply the rules to the rows of the previous frame
static void UResolve(void)
{
    float z = g_uz; memset(g_um, 0, sizeof g_um); memset(g_uo, 0, sizeof g_uo); g_ugn = 0; g_uhalf = 18 * z;
    for (int i = 0; i < g_unr; ++i) { LayoutRule* r = &g_ur[i]; if (r->role_ == LR_NONE) continue; int a = UFind(g_urow, g_urn, r->aicon, r->atext, r->anth); if (a < 0) continue;
        if (r->role_ == LR_REMOVE) {
            int b = r->bicon[0] || r->btext[0] ? UFind(g_urow, g_urn, r->bicon, r->btext, r->bnth) : a; if (b < a) b = a;
            for (int k = a; k <= b; ++k) if (g_urow[k].side == g_urow[a].side) g_um[k].hid = 1;
            if (g_ugn < U_MAXGAP) { int nb = UNext(b, 1); float next = nb >= 0 ? g_urow[nb].cy : g_urow[b].cy + UPitch(b); g_ug[g_ugn].b = g_urow[b].cy + U_TOL * 0.6f; g_ug[g_ugn].hid0 = g_urow[a].cy - U_TOL; g_ug[g_ugn++].amt = g_urow[a].cy - next; }
        } else if (r->role_ == LR_INSERT && g_ugn < U_MAXGAP) {
            int t = r->after ? a : UNext(a, -1); float b = t >= 0 ? g_urow[t].cy + U_TOL * 0.6f : g_urow[0].cy - U_TOL;
            g_ug[g_ugn].b = b; g_ug[g_ugn].hid0 = b; g_ug[g_ugn++].amt = r->h * z;
        } }
    // sort gaps by position (same position: the order of the rules stays, insertion sort)
    for (int i = 1; i < g_ugn; ++i) for (int k = i; k > 0 && g_ug[k].b < g_ug[k - 1].b; --k) { float t[3]; memcpy(t, &g_ug[k], sizeof t); g_ug[k] = g_ug[k - 1]; memcpy(&g_ug[k - 1], t, sizeof t); }
    int nPlace = 0; static float ys[LAYOUT_MAX + 1];
    for (int i = 0; i < g_unr; ++i) { LayoutRule* r = &g_ur[i]; int a = UFind(g_urow, g_urn, r->aicon, r->atext, r->anth);
        if (r->role_ == LR_PLACE || r->role_ == LR_OWN) {
            int ref = UFind(g_urow, g_urn, r->bicon, r->btext, r->bnth); if (ref < 0) continue; float cy = g_urow[ref].cy + UShift(g_urow[ref].cy) + r->y * z; ys[nPlace++] = cy;
            if (r->role_ == LR_OWN) { g_uo[i].on = 1; g_uo[i].ref = ref; g_uo[i].x = r->x * z; g_uo[i].cy = cy; g_uo[i].w = r->w * z; }
            else if (a >= 0) { g_um[a].placed = 1; g_um[a].dx = r->x * z; g_um[a].cy = cy; g_um[a].w = r->w * z; }
        } else if (r->role_ == LR_INSERT && a >= 0) {
            int t = r->after ? a : UNext(a, -1); float b = t >= 0 ? g_urow[t].cy + U_TOL * 0.6f : g_urow[0].cy - U_TOL, needs_ = 0; int sameRow = 0;
            for (int k = 0; k < i; ++k) { LayoutRule* q = &g_ur[k]; if (q->role_ != LR_INSERT) continue; int c = UFind(g_urow, g_urn, q->aicon, q->atext, q->anth); if (c >= 0 && (q->after ? c : UNext(c, -1)) == t) sameRow += (int)(q->h * z + 0.5f); }
            for (int k = 0; k < g_ugn; ++k) if (g_ug[k].b < b) needs_ += g_ug[k].amt;
            float top = t >= 0 ? g_urow[t].cy + UPitch(t) * 0.5f : g_urow[0].cy - UPitch(0) * 0.5f;
            g_uo[i].on = 1; g_uo[i].ref = a; g_uo[i].x = r->x * z; g_uo[i].cy = top + needs_ + sameRow + r->h * z * 0.5f; g_uo[i].w = r->w * z;
        } }
    if (nPlace > 1) { qsort(ys, nPlace, sizeof *ys, UGapCmp); for (int i = 1; i < nPlace; ++i) { float d = ys[i] - ys[i - 1]; if (d > 1 && d * 0.5f < g_uhalf) g_uhalf = d * 0.5f; } }
}
// ---------------------------------------------------------------- move a part; 0 = do not draw
static float UBarX(int r, float x)                            // squeeze bars, the borders (10 units) keep their width
{
    float a = g_urow[r].bx0, b = g_urow[r].bx1, m = 10 * g_uz, nw = g_um[r].w, d = nw - (b - a); if (nw <= 0 || b <= a) return x + g_um[r].dx;
    if (x <= a + m) return x + g_um[r].dx; if (x >= b - m) return x + g_um[r].dx + d;
    return a + g_um[r].dx + m + (x - a - m) * (nw - 2 * m) / (b - a - 2 * m);
}
static int UMap(float* x0, float* x1, float* y0, float* y1, int text)      // text: 0 area, 1 left-aligned, 2 right-aligned, 3 centred
{
    if (!g_unr) return 1; float h = *y1 - *y0, cy = (*y0 + *y1) * 0.5f;
    if (!text && h > 90 * g_uz) { *y0 += UShift(*y0); *y1 += UShift(*y1); return 1; }
    int side_ = 0; if (text && *x0 >= g_uside) { int a = URowOf(cy, 0), b = URowOf(cy, 1); side_ = b >= 0 && (a < 0 || fabsf(g_urow[b].cy - cy) + 1 < fabsf(g_urow[a].cy - cy) || g_urow[a].x >= g_uside); }
    int r = URowOf(cy, side_); if (r >= 0 && g_um[r].hid) return 0;
    if (r >= 0 && side_ && !g_um[r].placed) { float s = UShift(g_urow[r].top); *y0 += s; *y1 += s; return 1; }
    if (r < 0) for (int i = 0; i < g_ugn; ++i) if (g_ug[i].amt < 0 && cy > g_ug[i].hid0 && cy <= g_ug[i].b) return 0;
    if (r < 0 || !g_um[r].placed) { float s = UShift(r >= 0 ? g_urow[r].cy : cy); *y0 += s; *y1 += s; return 1; }
    float dy = g_um[r].cy - g_urow[r].cy, m = 10 * g_uz; *y0 += dy; *y1 += dy; int im = g_urow[r].bx1 > g_urow[r].bx0 && *x0 >= g_urow[r].bx0 - 1 && *x1 <= g_urow[r].bx1 + 1;
    if (!im) { float d = *x0 > g_urow[r].bx1 && g_um[r].w > 0 && g_urow[r].bx1 > 0 ? g_um[r].w - (g_urow[r].bx1 - g_urow[r].bx0) : 0; *x0 += g_um[r].dx + d; *x1 += g_um[r].dx + d; return 1; }
    if (text == 1) { float v = UBarX(r, *x0 - m) + m - *x0; *x0 += v; *x1 += v; } else if (text == 2) { float v = UBarX(r, *x1 + m) - m - *x1; *x0 += v; *x1 += v; }
    else { *x0 = UBarX(r, *x0); *x1 = UBarX(r, *x1); } return 1;
}
#define U_POSX (*(float*)(g_exe + 0xA08300))
#define U_POSY (*(float*)(g_exe + 0xA08304))
#define U_DIMX (*(float*)(g_exe + 0xA082F8))
static t_Draw o_UDraw; static int g_ovRec; static void OvSee(void);
static void d_Draw(void* p, float a, float b, float c, float d, float e, char f)
{
    if (g_ovRec) OvSee();
    if (!g_uact || g_uown) { o_UDraw(p, a, b, c, d, e, f); return; }
    float x = U_POSX, y = U_POSY, w = U_DIMX, h = *(float*)(g_exe + 0xA082FC), x0 = x - w * 0.5f, x1 = x + w * 0.5f, y0 = y - h * 0.5f, y1 = y + h * 0.5f;
    URec(1, x0, x1, y0, y1, 0); if (!UMap(&x0, &x1, &y0, &y1, 0)) return;
    U_POSX = (x0 + x1) * 0.5f; U_POSY = (y0 + y1) * 0.5f; U_DIMX = x1 - x0; *(float*)(g_exe + 0xA082FC) = y1 - y0;
    o_UDraw(p, a, b, c, d, e, f); U_POSX = x; U_POSY = y; U_DIMX = w; *(float*)(g_exe + 0xA082FC) = h;
}
static int URect(IRECT* r)
{
    float x0 = (float)r->l, x1 = (float)r->r, y0 = (float)r->t, y1 = (float)r->b; URec(2, x0, x1, y0, y1, 0); if (!UMap(&x0, &x1, &y0, &y1, 0)) return 0;
    r->l = (int)floorf(x0 + 0.5f); r->r = (int)floorf(x1 + 0.5f); r->t = (int)floorf(y0 + 0.5f); r->b = (int)floorf(y1 + 0.5f); return 1;
}
#define U_AN (g_uact && !g_uown)
static t_P9 o_UP9, o_UN9; typedef void (*t_P3)(void*, IRECT, float, float, float, float); typedef void (*t_N3)(void*, IRECT, float, float, char); static t_P3 o_UP3; static t_N3 o_UN3h, o_UN3v;
static void d_P9(void* p, IRECT r, float a, float b, float c, float d, float e, float f) { if (U_AN && !URect(&r)) return; o_UP9(p, r, a, b, c, d, e, f); }
static void d_N9(void* p, IRECT r, float a, float b, float c, float d, float e, float f) { if (U_AN && !URect(&r)) return; o_UN9(p, r, a, b, c, d, e, f); }
static void d_P3(void* p, IRECT r, float a, float b, float c, float d) { if (U_AN && !URect(&r)) return; o_UP3(p, r, a, b, c, d); }
static void d_N3h(void* p, IRECT r, float a, float b, char c) { if (U_AN && !URect(&r)) return; o_UN3h(p, r, a, b, c); }
static void d_N3v(void* p, IRECT r, float a, float b, char c) { if (U_AN && !URect(&r)) return; o_UN3v(p, r, a, b, c); }
// ---------------------------------------------------------------- text: these functions take any number of arguments. A C detour would have to copy them
// (crashes in earlier versions); the assembler stub only changes x and y in the registers and jumps on.
typedef struct { void* fm, *font; unsigned long long r8, r9; float x[6][4]; } UPrint;
void* o_UPrL, *o_UPrR, *o_UPrC, *o_UPrN;
int umb_print(UPrint* p, int align_)                              // how: 1 left, 2 right, 3 centred, 5 left without arguments
{
    if (g_uown) return 1; char* sp = (char*)p + 0x88; float x = p->x[2][0], y = p->x[3][0], W = (float)*(int*)(g_exe + 0x9E0374), sz = e_FontSize ? e_FontSize(p->font) : 14, off = align_ == 2 ? W : align_ == 3 ? W * 0.5f : 0; int role_ = align_ == 5 ? 1 : align_;
    float x0 = x + off, x1 = x0, y0 = y, y1 = y + 1.1f * sz;
    if (g_ucap) { wchar_t t[128]; const wchar_t* f = *(const wchar_t**)(sp + 0x30); t[0] = 0; if (f) { if (align_ == 5) WText(t, f, 128); else { _vsnwprintf(t, 127, f, (va_list)(sp + 0x38)); t[127] = 0; } }
        size_t l = wcslen(t); while (l && t[l - 1] == L' ') t[--l] = 0; URec(3, x0, x1, y0, y1, t); }
    if (!UMap(&x0, &x1, &y0, &y1, role_)) return 0;
    p->x[2][0] = x0 - off; p->x[3][0] = y0; memcpy(&p->r8, &p->x[2][0], 4); memcpy(&p->r9, &p->x[3][0], 4); return 1;
}
#define USTUB(name, orig, align_) __asm__(".globl " name "\n" name ":\n" \
    " cmpl $0, g_uact(%rip)\n jne 1f\n jmp *" orig "(%rip)\n1: subq $0xA8, %rsp\n" \
    " movq %rcx, 0x20(%rsp)\n movq %rdx, 0x28(%rsp)\n movq %r8, 0x30(%rsp)\n movq %r9, 0x38(%rsp)\n" \
    " movaps %xmm0, 0x40(%rsp)\n movaps %xmm1, 0x50(%rsp)\n movaps %xmm2, 0x60(%rsp)\n movaps %xmm3, 0x70(%rsp)\n movaps %xmm4, 0x80(%rsp)\n movaps %xmm5, 0x90(%rsp)\n" \
    " leaq 0x20(%rsp), %rcx\n movl $" align_ ", %edx\n call umb_print\n" \
    " movq 0x20(%rsp), %rcx\n movq 0x28(%rsp), %rdx\n movq 0x30(%rsp), %r8\n movq 0x38(%rsp), %r9\n" \
    " movaps 0x40(%rsp), %xmm0\n movaps 0x50(%rsp), %xmm1\n movaps 0x60(%rsp), %xmm2\n movaps 0x70(%rsp), %xmm3\n movaps 0x80(%rsp), %xmm4\n movaps 0x90(%rsp), %xmm5\n" \
    " addq $0xA8, %rsp\n testl %eax, %eax\n je 2f\n jmp *" orig "(%rip)\n2: ret\n")
USTUB("umb_printL", "o_UPrL", "1"); USTUB("umb_printR", "o_UPrR", "2"); USTUB("umb_printC", "o_UPrC", "3"); USTUB("umb_printN", "o_UPrN", "5");
void umb_printL(void*, void*, float, float, unsigned, const wchar_t*, ...); void umb_printC(void*, void*, float, float, unsigned, const wchar_t*, ...); void umb_printR(void); void umb_printN(void);
// ---------------------------------------------------------------- calculate the mouse back
static void UMouse(float* mx, float* my)
{
    if (!g_unr) return; float sc = e_ClipOff ? e_ClipOff(Panel()) : 0, x = *mx, y = *my - sc; float z = g_uz;
    for (int i = 0; i < g_urn; ++i) if (g_um[i].placed) { URow* r = &g_urow[i]; float l = r->x + g_um[i].dx - 4, rr = (r->bx1 > r->bx0 ? r->bx0 + (g_um[i].w > 0 ? g_um[i].w : r->bx1 - r->bx0) : r->x + 480 * z) + g_um[i].dx + 4;
        if (fabsf(y - g_um[i].cy) <= g_uhalf && x >= l && x <= rr) { *mx = x - g_um[i].dx; *my = y - g_um[i].cy + r->cy + sc; return; } }
    float s = 0;
    for (int i = 0; i < g_ugn; ++i) { float b = g_ug[i].b + s, a = g_ug[i].amt; if (a >= 0) { if (y > b + a) s += a; else if (y > b) { *my = -10000; return; } else break; }
        else { if (y > g_ug[i].hid0 + s) s += a; else break; } }
    y -= s;
    for (int i = 0; i < g_urn; ++i) if (g_um[i].placed && fabsf(y - g_urow[i].cy) <= 18 * z) { *my = -10000; return; }      // nothing is left there
    *my = y + sc;
}
static t_Mouse o_UMouse, o_UMouseZ;
static V3* d_UMouse(void* in, V3* o) { V3* r = o_UMouse(in, o); if (U_AN) UMouse(&r->x, &r->y); return r; }
static V3* d_UMouseZ(void* in, V3* o) { V3* r = o_UMouseZ(in, o); if (U_AN) UMouse(&r->x, &r->y); return r; }
// ---------------------------------------------------------------- start and end of a window. win < 0: new window, read only
static float g_ugap;
static void UBegin(int win)
{
    g_uz = *(float*)(g_exe + 0x9DC08C); int manyParts = g_une > 500; g_une = 0; g_unr = 0; g_urn = 0; g_ugn = 0; g_ugap = 0; static unsigned n; ++n;
    EnterCriticalSection(&g_lock);
    if (win >= 0 && OK(win)) { UCtx* c = &g_uc[win]; g_unr = c->nr; g_urn = c->nrow; memcpy(g_ur, c->r, sizeof *g_ur * c->nr); memcpy(g_urow, c->row, sizeof *g_urow * c->nrow); g_uside = g_usides[win]; if (c->z != g_uz) g_urn = 0; }
    LeaveCriticalSection(&g_lock);
    g_ucap = win < 0 || !g_urn || n % 30 == 0 || (g_unr && (!manyParts || n % 5 == 0));      // do not sort long lists (800 parts) anew on every frame
    if (g_unr) UResolve(); for (int i = 0; i < g_ugn; ++i) g_ugap += g_ug[i].amt; g_uact = 1;
}
static void UStore(int win) { if (g_ucap && OK(win)) { UCtx* c = &g_uc[win]; c->z = g_uz; LARGE_INTEGER a, b, f; QueryPerformanceCounter(&a); c->nrow = UGroup(c->row); QueryPerformanceCounter(&b); g_usides[win] = g_uside;
    static int reported; if (reported < 6 && g_une) { ++reported; QueryPerformanceFrequency(&f); LOG("layout: %d parts -> %d rows in %.2f ms", g_une, c->nrow, (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart); } } }       // g_lock held
// draw own bars and rows (the panel is in BeginDraw)
static void UOwn(int win)
{
    if (!g_unr) return; g_uown = 1; unsigned char* world = g_exe + 0xA1EF20; float z = g_uz; FCOL white = { 1, 1, 1, 1 };
    for (int i = 0; i < g_unr; ++i) { LayoutRule* r = &g_ur[i]; if (!g_uo[i].on) continue; URow* q = &g_urow[g_uo[i].ref]; float cy = g_uo[i].cy, dx = g_uo[i].x; int bar = r->value >= 0;
        int gb = q->bx1 > q->bx0; float bx = gb ? q->bx0 : q->x + 50 * z, bw = g_uo[i].w > 0 ? g_uo[i].w : gb ? q->bx1 - q->bx0 : 300 * z;
        if (r->value <= -2) {                                     // 1.9: button. A click is sent as FEV_CLICK with elem = 1000 + number of the rule
            static int downWin = -1, downRule; float w = g_uo[i].w > 0 ? g_uo[i].w : 200 * z, h = r->h * z - 6 * z, x = q->x + dx, y = cy - h * 0.5f, my = g_my - (e_ClipOff ? e_ClipOff(Panel()) : 0), sz = r->size * z;
            int hov = !g_mouseOverUs && g_mx >= x && g_mx < x + w && my >= y && my < y + h, mine = downWin == win && downRule == i;
            if (hov && g_lpress) { downWin = win; downRule = i; mine = 1; }
            if (mine && g_lrel) { if (hov) PushEv(FEV_CLICK, win, LAYOUT_CLICK + i, 0); downWin = -1; mine = 0; }
            FCOL c = mine && hov ? (FCOL){ 0.78f, 0.72f, 0.64f, 1 } : hov ? (FCOL){ 1.0f, 0.93f, 0.80f, 1 } : white;
            GameBox(x, y, w, h, c); Text(x + w * 0.5f, y + (h - sz) * 0.5f - 2 * z, sz, r->color, r->text, 1); continue;
        }
        if (bar) {
            float is = q->isz > 0 && gb ? q->isz : 40 * z, ix = q->isz > 0 && gb ? q->ix : q->x + is * 0.5f;
            if (r->icon[0]) { Bind(Tex(r->icon)); QuadUV(ix + dx - is * 0.5f, cy - is * 0.5f, is, is, 0, 0, 1, 1, white);
                if (r->title[0] && e_Coll) { __attribute__((aligned(16))) float m[16] = { 0 }; e_Mouse(Input(), (V3*)m); if (e_Coll(Panel(), (V3*)m, 1, 1)) { wchar_t t[96]; _snwprintf(t, 95, L"%ls: %d %%", r->title, (int)(r->value * 100 + 0.5f)); t[95] = 0; wcscpy((wchar_t*)(world + 0xD640), t); } } }
            ((void (*)(void*, float, float, float, float))(g_exe + 0x72E9F0))(world, bx + dx, cy, bw, r->value);
        } else {
            float x = q->x + dx, sz = r->size * z, is = 1.7f * sz; if (r->icon[0]) { Bind(Tex(r->icon)); QuadUV(x, cy - is * 0.5f, is, is, 0, 0, 1, 1, white); x += is + 6 * z; }
            EnterCriticalSection(&g_fontLock); void* f = FontNear(sz); LeaveCriticalSection(&g_fontLock); if (f && r->text[0]) e_PrintL(FontMgr(), f, x, cy - 0.55f * e_FontSize(f), r->color, L"%ls", r->text);
        } }
    g_uown = 0;
}
// ---------------------------------------------------------------- named windows: windows of the left bar, names as in the game (dispatcher exe+0x33D5xx).
// All get the world in rcx, some up to three more pointers; nothing is returned. The lower edge is in world+0xAE88 afterwards.
static const struct { const char* name; unsigned rva; int sig; unsigned char s[21]; } kNamed[] = {
    { "population",     0x365F10u, 19, { 0x48,0x8B,0xC4,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0xD8,0xFE,0xFF,0xFF } },
    { "population",     0x36A0E0u, 15, { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20 } },
    { "storage",        0x35E640u, 14, { 0x48,0x8B,0xC4,0x55,0x56,0x41,0x54,0x48,0x8D,0xA8,0x88,0xFE,0xFF,0xFF } },
    { "trade",          0x392C20u, 14, { 0x48,0x8B,0xC4,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57 } },
    { "trade",          0x380930u, 21, { 0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xAC,0x24,0xC8,0xE5,0xFF,0xFF } },
    { "list",           0x36C200u, 18, { 0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xAC,0x24,0x00,0xED,0xFF,0xFF } },
    { "lines",          0x377700u, 19, { 0x48,0x8B,0xC4,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0xC8,0xFC,0xFF,0xFF } },
    { "infrastructure", 0x3B4CE0u, 15, { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20 } } };
#define N_NAMED ((int)(sizeof kNamed / sizeof kNamed[0]))
typedef void (*t_Named)(void*, void*, void*, unsigned long long); static t_Named o_Named[8];
static void NamedWindow(int k, unsigned char* w, void* b, void* c, unsigned long long d)
{
    char id[40]; snprintf(id, sizeof id, "window:%s", kNamed[k].name); int win = -1, fresh_v = 0; if (!g_drawStarted || g_uact) { o_Named[k](w, b, c, d); return; }
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAXWIN; i++) if (g_win[i].used && g_win[i].attached == 2 && !strcmp(g_win[i].id, id)) win = i;
    if (win < 0) for (int i = 0; i < MAXWIN && win < 0; i++) if (!g_win[i].used) { Win* v = &g_win[i]; memset(v, 0, sizeof *v); v->used = v->visible = 1; v->attached = 2; v->serial = ++g_serial; strcpy(v->id, id); memset(&g_uc[i], 0, sizeof g_uc[i]); win = i; fresh_v = 1; }
    if (win >= 0) { if (g_frameNo - g_win[win].lastSeen > 10) fresh_v = 1; g_win[win].lastSeen = g_frameNo; }
    LeaveCriticalSection(&g_lock);
    if (win < 0) { o_Named[k](w, b, c, d); return; }
    UBegin(win); if (fresh_v) g_ucap = 1;
    o_Named[k](w, b, c, d); g_uact = 0;
    g_ntxt = 0; UOwn(win); PrintTexts(); g_ntxt = 0; if (g_ugap != 0) *(float*)(w + 0xAE88) += g_ugap;
    EnterCriticalSection(&g_lock); UStore(win); if (fresh_v && OK(win)) PushEvD(FEV_GWOPEN, win, k, 0, 0); LeaveCriticalSection(&g_lock);
}
#define UN(i) static void d_Named##i(void* w, void* b, void* c, unsigned long long d) { NamedWindow(i, (unsigned char*)w, b, c, d); }
UN(0) UN(1) UN(2) UN(3) UN(4) UN(5) UN(6) UN(7)
static const t_Named d_Named[8] = { d_Named0, d_Named1, d_Named2, d_Named3, d_Named4, d_Named5, d_Named6, d_Named7 };
static const char* api_windowName(int k) { return k >= 0 && k < N_NAMED ? kNamed[k].name : 0; }
static int api_rows(int win, LayoutRow* out, int max)
{
    int n = 0; EnterCriticalSection(&g_lock);
    if (OK(win)) { UCtx* c = &g_uc[win]; float z = c->z > 0 ? c->z : 1;
        for (; n < c->nrow && n < max; ++n) { URow* r = &c->row[n]; LayoutRow* o = &out[n]; memset(o, 0, sizeof *o); o->y = (r->cy - c->row[0].cy) / z; o->x = (r->x - c->row[0].x) / z; o->bar = (r->bx1 - r->bx0) / z;
            memcpy(o->icon, r->icon, sizeof o->icon); memcpy(o->text, r->text, sizeof o->text); o->ntext = r->nt; } }
    LeaveCriticalSection(&g_lock); return n;
}
static void api_layout(int win, const LayoutRule* r, int n)
{
    EnterCriticalSection(&g_lock); if (OK(win)) { UCtx* c = &g_uc[win]; if (n > LAYOUT_MAX) n = LAYOUT_MAX; memcpy(c->r, r, sizeof *r * n); c->nr = n; } LeaveCriticalSection(&g_lock);
}
static void api_layoutValue(int win, int i, float v) { EnterCriticalSection(&g_lock); if (OK(win) && i >= 0 && i < g_uc[win].nr) g_uc[win].r[i].value = v; LeaveCriticalSection(&g_lock); }
static int UInstall(void)
{
    int ok = 1; e_TexName = (t_TexName)Sym("?GetTextureFileName@C3DAPI_TEXTURE@@QEAAPEADXZ");
#define UIAT(sym, det, orig) ok &= H->patchIat(H->exeModule, C3D, sym, (void*)(det), (void**)&(orig), "fenster layout") ? 1 : 0
    UIAT("?Draw@C3D_PANEL2D@@QEAAXMMMMM_N@Z", d_Draw, o_UDraw); UIAT("?DrawFrom9Patch@C3D_PANEL2D@@QEAAXUC3DRECT@@MMMMMM@Z", d_P9, o_UP9);
    UIAT("?DrawFromNew9Patch@C3D_PANEL2D@@QEAAXUC3DRECT@@MMMMMM@Z", d_N9, o_UN9); UIAT("?DrawFrom3Patch@C3D_PANEL2D@@QEAAXUC3DRECT@@MMMM@Z", d_P3, o_UP3);
    UIAT("?DrawFromNew3PatchHorizontal@C3D_PANEL2D@@QEAAXUC3DRECT@@MM_N@Z", d_N3h, o_UN3h); UIAT("?DrawFromNew3PatchVertical@C3D_PANEL2D@@QEAAXUC3DRECT@@MM_N@Z", d_N3v, o_UN3v);
    UIAT("?PrintLeftUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ", umb_printL, o_UPrL); UIAT("?PrintRightUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ", umb_printR, o_UPrR);
    UIAT("?PrintCenterUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ", umb_printC, o_UPrC); UIAT("?PrintLeftUnicodeNoArg@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_W@Z", umb_printN, o_UPrN);
    UIAT("?GetMouseSolid@C3D_INPUT@@QEAA?AVC3DVECTOR3@@XZ", d_UMouse, o_UMouse); UIAT("?GetMouseSolidWithInvZoom@C3D_INPUT@@QEAA?AVC3DVECTOR3@@XZ", d_UMouseZ, o_UMouseZ);
#undef UIAT
    if (!ok) { LOG("layout: hooks failed - windows of the game stay as they are"); return 0; }
    for (int i = 0; i < N_NAMED; i++) if (!H->installInlineHook(g_exe + kNamed[i].rva, (void*)d_Named[i], (void**)&o_Named[i], kNamed[i].s, kNamed[i].sig, kNamed[i].name)) LOG("layout: window '%s' not hooked", kNamed[i].name);
    LOG("layout: windows of the game can be read and rearranged"); return 1;
}
