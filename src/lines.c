// lines.c - several production lines in one factory (0.18.0), core. Included by part_a.c and by tests/lines_test.c; the Lua side is lines_lua.c.
// The game calculates a factory as one recipe: if one raw material is missing, everything stops. With factory_lines{} each factory step belongs to one
// line only, all other goods of the recipe are 0 in it. How often a line gets its turn is its share of the workers, so a line that waits for its raw
// material only loses its own turns. Shares below 100 % in total leave the rest of the factory idle.
#define LN_SETS 16
#define LN_LINES 32
#define LN_GOODS 6
#define LN_BUILD 256
typedef struct { char res[32]; float t; } LnGood;                                                   // t = tonnes per day with the whole factory on this line
typedef struct { char name[32]; int nO, nI; LnGood o[LN_GOODS], i[LN_GOODS]; } Line;
typedef struct { char type[64]; int n; Line l[LN_LINES]; } LineSet;
typedef struct { unsigned char* b; unsigned hash; LineSet* s; float share[LN_LINES], credit[LN_LINES + 1], rate[LN_LINES]; int now; unsigned feed; float clock; } LineB;   // credit[LN_LINES] = idle part
static LineSet g_lnSet[LN_SETS]; static int g_nLnSet; static LineB g_lnB[LN_BUILD]; static int g_nLnB;

// next line in turn, -1 = this step is idle. Every line saves up its share, the richest one is served and pays 1.
static int LinePick(LineB* x)
{
    float sum = 0; int best = LN_LINES; for (int i = 0; i < x->s->n; ++i) { sum += x->share[i]; x->credit[i] += x->share[i]; }
    if (sum <= 0) return x->now = -1;
    x->credit[LN_LINES] += sum < 1 ? 1 - sum : 0; if (sum > 0.9999f) x->credit[LN_LINES] = -1;     // rounding must not make a full factory idle
    for (int i = 0; i < x->s->n; ++i) if (x->share[i] > 0 && x->credit[i] > x->credit[best]) best = i;
    x->credit[best] -= 1; return x->now = best == LN_LINES ? -1 : best;
}
static float LineGood(const Line* l, int out, const char* res)
{
    const LnGood* g = out ? l->o : l->i; for (int i = 0, n = out ? l->nO : l->nI; i < n; ++i) if (!strcmp(g[i].res, res)) return g[i].t;
    return 0;
}
// tonnes per day of a good: in the current step (avg = 0), or on average over all lines, as the window shows it (avg = 1)
static float LineAmount(const LineB* x, int out, const char* res, int avg)
{
    if (!avg) return x->now < 0 ? 0 : LineGood(&x->s->l[x->now], out, res);
    float t = 0; for (int i = 0; i < x->s->n; ++i) if (x->share[i] > 0) t += x->share[i] * LineGood(&x->s->l[i], out, res);
    return t;
}
static void LineRate(LineB* x, float rate) { if (x->now >= 0) x->rate[x->now] += (rate - x->rate[x->now]) * 0.1f; }          // productivity in its own turns, smoothed
// shares that are not negative and not more than 1 in total
static void LineShares(LineB* x, const float* want)
{
    float sum = 0; for (int i = 0; i < LN_LINES; ++i) { x->share[i] = i < x->s->n && want[i] > 0 ? want[i] : 0; sum += x->share[i]; }
    if (sum > 1) for (int i = 0; i < LN_LINES; ++i) x->share[i] /= sum;
    for (int i = 0; i <= LN_LINES; ++i) x->credit[i] = 0;
    for (int i = 0; i < LN_LINES; ++i) if (x->share[i] <= 0) x->rate[i] = 0;
}
static void LinesReset(void) { g_nLnSet = g_nLnB = 0; memset(g_lnB, 0, sizeof g_lnB); }
