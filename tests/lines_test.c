// lines_test.c - production lines (lines.c): turns by share, a waiting line does not slow down the others, idle rest, amounts of the window
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/lines.c"
static int bad; static void ok(int c, const char* t) { printf("%s %s\n", c ? "ok    " : "WRONG ", t); bad += !c; }
static void line(LineSet* s, const char* n, const char* o, float to, const char* i, float ti) { Line* l = &s->l[s->n++]; memset(l, 0, sizeof *l); strcpy(l->name, n); strcpy(l->o[0].res, o); l->o[0].t = to; l->nO = 1; strcpy(l->i[0].res, i); l->i[0].t = ti; l->nI = 1; }
int main(void)
{
    LineSet* s = &g_lnSet[0]; line(s, "food", "food", 4, "plants", 16); line(s, "fabric", "fabric", 1, "plants", 8); line(s, "clothes", "clothes", 0.5f, "fabric", 2);
    LineB x; memset(&x, 0, sizeof x); x.s = s;
    float a[LN_LINES] = { 0.6f, 0.2f, 0.2f }; LineShares(&x, a); int n[4] = { 0 }, longest = 0, wait = 0;
    for (int i = 0; i < 100000; ++i) { int k = LinePick(&x); ++n[k + 1]; if (k == 1) wait = 0; else if (++wait > longest) longest = wait; }
    ok(n[0] == 0 && abs(n[1] - 60000) < 5 && abs(n[2] - 20000) < 5 && abs(n[3] - 20000) < 5, "60 / 20 / 20: turns by share, never idle"); ok(longest <= 7, "a line with 20 % never waits longer than a few steps");
    ok(fabsf(LineAmount(&x, 0, "plants", 1) - 11.2f) < 1e-3f && fabsf(LineAmount(&x, 1, "food", 1) - 2.4f) < 1e-3f && LineAmount(&x, 1, "steel", 1) == 0, "average amounts for the window");
    // the clothes have no fabric: food and fabric get exactly what their shares promise
    double made[3] = { 0 }; for (int i = 0; i < 60000; ++i) { int k = LinePick(&x); float r = k == 2 ? 0 : 0.8f; if (k >= 0) made[k] += LineAmount(&x, 1, s->l[k].o[0].res, 0) * r / 60000; LineRate(&x, r); }
    ok(fabs(made[0] - 4 * 0.6 * 0.8) < 1e-3 && fabs(made[1] - 0.16) < 1e-3 && made[2] == 0, "a line without raw material does not stop the others");
    ok(fabsf(x.rate[0] - 0.8f) < 1e-3f && fabsf(x.rate[1] - 0.8f) < 1e-3f && x.rate[2] < 1e-6f, "productivity is kept per line");
    float b[LN_LINES] = { 0.3f, 0.2f }; LineShares(&x, b); memset(n, 0, sizeof n); for (int i = 0; i < 10000; ++i) ++n[LinePick(&x) + 1];
    ok(abs(n[0] - 5000) < 5 && abs(n[1] - 3000) < 5 && abs(n[2] - 2000) < 5 && !n[3], "half of the workers without a line: half of the steps idle"); ok(x.rate[2] == 0, "a line that is switched off has no productivity");
    float c[LN_LINES] = { 3, 1, -5 }; LineShares(&x, c); ok(fabsf(x.share[0] - 0.75f) < 1e-6f && fabsf(x.share[1] - 0.25f) < 1e-6f && x.share[2] == 0, "more than 100 % is scaled down, negative is 0");
    float z[LN_LINES] = { 0 }; LineShares(&x, z); int idle = 1; for (int i = 0; i < 100; ++i) if (LinePick(&x) != -1) idle = 0; ok(idle && LineAmount(&x, 1, "food", 0) == 0, "no shares: nothing is made");
    float d[LN_LINES] = { 1.0f / 3, 1.0f / 3, 1.0f / 3 }; LineShares(&x, d); memset(n, 0, sizeof n); for (int i = 0; i < 300000; ++i) ++n[LinePick(&x) + 1]; ok(n[0] == 0 && abs(n[1] - 100000) < 50 && abs(n[2] - 100000) < 50, "three thirds: no idle steps from rounding");
    puts(bad ? "FAILED" : "lines: all passed"); return bad;
}
