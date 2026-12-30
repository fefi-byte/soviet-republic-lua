// ghosts.c - a bug of the game: buildings of a missing mod stay in the lists of the secret police (included by part_b.c, 0.18.0)
// When a save is loaded without a mod it used, the game deletes the buildings of that mod ("Missing workshop item(s)"). The offices of the secret police keep
// them in the list of the buildings they watch (+0xF90). A few seconds later one of them looks for work there (exe+0x194540, read at 0x19467F): crash.
// After loading, everything that is not a building of the world any more is taken out of these lists. In a sound save there is nothing to find: every entry of
// every list at +0xF90 (police, construction offices, technical services) is a building.
static int GhostCmp(const void* a, const void* b) { unsigned char *x = *(unsigned char**)a, *y = *(unsigned char**)b; return x < y ? -1 : x > y; }
static int GhostLists(void)
{
    unsigned char **b, **t; int n = Buildings(&b), gone = 0; if (n < 1 || !(t = malloc(n * sizeof *t))) return 0;
    memcpy(t, b, n * sizeof *t); qsort(t, n, sizeof *t, GhostCmp);
    for (int i = 0; i < n; ++i) {
        unsigned char** l = (unsigned char**)(t[i] + 0xF90); if (!rd(l, 16) || !l[0] || l[1] <= l[0] || (l[1] - l[0]) % 8 || !rd(l[0], l[1] - l[0])) continue;
        unsigned char **p = (unsigned char**)l[0], **e = (unsigned char**)l[1], **x = p; for (; p < e; ++p) if (bsearch(p, t, n, sizeof *t, GhostCmp)) *x++ = *p; else ++gone;
        l[1] = (unsigned char*)x; }
    free(t); if (gone) LOG("buildings of a missing mod: %d taken out of the lists of the police", gone);
    return gone;
}
