// containers.c - containers bought and carried without hand work (included by part_b.c, 0.19.0)
// The game sells containers that are already full at every customs house: price of the goods in them, the box itself is free. An open truck picks them up with
// "load vehicles", the workers of a container unloading facility empty them into its warehouse, and the empty box is gone. All of that is the game. Two things
// are missing there: nobody buys the next one, and distribution offices do not carry containers. Only that is added here:
//   container_supply{...}     buys full containers at a customs house, with the functions of its purchase window, as long as a facility is short of a good
//   container_orders(true)    the player ticks the goods in the window of the office, as for every other building: exe+0x82BE90 draws the boxes "Load" and "Unload" of a
//                             building with the list of goods it is given. For an unloading facility it gets the goods that are sold in containers as well.
//   the offices               a truck without work gets the route a player would give it: load at A, unload at B, home. From there on the game drives.
// The game has these functions for it:
//   exe+0x1E5840(world, building, &{ good, t, 0 }, t, type)   a full container appears in the storage for vehicles; false if there is no room
//   exe+0x31C090(world, &{ good, t, 0 }, list, 0, 0, 1, 0)    import statistics: world+0x113D0 dollars, +0x11400 rubles
//   exe+0x401750(-, type of truck, type of container)         does it fit?       exe+0x6F1700(vehicle, 0)   stands at its office without work
//   exe+0x6AFAC0(vehicle, building, -1, 0)                    one more stop at the end of the route      exe+0x124C10(half of an order)   frees its lists
// Container: a vehicle of kind 9. +0x3B8 its goods, +0x4A0 the vehicle that carries it, +0x4F0 the building it stands in.
// Vehicle: +0x488 what it carries, +0x638 orders (0x198 bytes: load +0x00, unload +0xC8), +0x680 stops, +0x698 the stop it is heading for, +0x508 pause.
// Half of an order: +0x00 on, +0x04 share, +0x08 goods, +0x28 do not wait, lists of what may be loaded: +0x38 +0x50 groups, +0x68 +0x80 goods in containers, +0x98 +0xB0 types.
// Office (kind 43): +0xC70 vehicles, +0xD38 its buildings: { +0x00 reachable, +0x08 building, +0x10 order as above }.
#include <stddef.h>
#define CT_MAX 256
#define CT_BOX 512
#ifndef CT_TEST
#define CT_CREATE(w, b, g, t, ty) (((unsigned long long (*)(void*, void*, void*, float, void*, KIT_MORE))(g_exe + 0x1E5840))(w, b, g, t, ty, KIT_0) & 0xFF)
#define CT_BOOK(w, g, list) ((void (*)(void*, void*, void*, float, char, float, char, KIT_MORE))(g_exe + 0x31C090))(w, g, list, 0, 0, 1, 0, KIT_0)
#define CT_FITS(truck, box) (((unsigned long long (*)(void*, void*, void*, void*, KIT_MORE))(g_exe + 0x401750))(0, truck, box, 0, KIT_0) & 0xFF)
#define CT_IDLE(v) (((unsigned long long (*)(void*, char, void*, void*, KIT_MORE))(g_exe + 0x6F1700))(v, 0, 0, 0, KIT_0) & 0xFF)
#define CT_STOP(v, b) (((unsigned long long (*)(void*, void*, int, char, KIT_MORE))(g_exe + 0x6AFAC0))(v, b, -1, 0, KIT_0) & 0xFF)
#define CT_CLEAR(half) ((void (*)(void*, void*, void*, void*, KIT_MORE))(g_exe + 0x124C10))(half, 0, 0, 0, KIT_0)
#define CT_READY() (L && !g_loadDir[0] && (RefreshSorted(), SameWorld()))                                                 // not while the next save is being loaded: the orders point to buildings
#endif
enum { CS_OK, CS_BUYING, CS_LIMIT, CS_ROOM, CS_YARD, CS_MONEY, CS_CUSTOMS, CS_CLOSED, CS_GOOD, CS_BUILDING, CS_GONE };
static const char* const kCtState[] = { "ok", "buying", "limit", "warehouse_full", "no_room_at_customs", "no_money", "no_customs_house", "border_closed", "not_sold", "under_construction", "gone" };
typedef struct {
    unsigned char *to, *from, *good; char size[96]; int border, max, lot; float amount;                                  // as ordered; border 3 west, 4 east
    int office, seen;                                                                                                    // made from the ticks in the window of an office, not by a script
    int state, bought, standing, coming, waiting, plan, reserve; float have, onway, room; double paid[2]; unsigned char *type, *at;          // as of the last look
} CtRule;
typedef struct { unsigned char *v, *good, *at, *to, *seen; float t; } CtBox;                                            // at: stands there; to: is carried or will be carried there; seen: an office has looked at it
static CtRule g_ct[CT_MAX]; static int g_nCt, g_ctOk, g_ctAll, g_ctTicks, g_ctWin; static CtBox g_ctBox[CT_BOX]; static int g_nCtBox;
#define CT_EACH(v, at) for (unsigned char** v = *(unsigned char***)(at), **v##e = *(unsigned char***)((at) + 8); v && v < v##e; ++v)
static int CtKind(unsigned char* b) { unsigned char* t = b ? *(unsigned char**)(b + B_TYPE) : 0; return t ? *(int*)(t + 0x368) : -1; }
static int CtDone(unsigned char* b) { return *(float*)(b + 0x604) >= 1; }
static unsigned char* CtVt(unsigned char* v) { return *(unsigned char**)(v + 0x1748); }
static unsigned char* CtStore(unsigned char* b)                        // the warehouse the workers of an unloading facility fill, 0 = this building unpacks nothing
{
    unsigned char *t = b ? *(unsigned char**)(b + B_TYPE) : 0, *a = *(unsigned char**)(b + 0x970), *e = *(unsigned char**)(b + 0x978); int i = t ? *(int*)(t + 0xC5C) : -1;
    return i >= 0 && a && a + (size_t)(i + 1) * 0xE0 <= e ? a + (size_t)i * 0xE0 : 0;
}
static unsigned char* CtYard(unsigned char* b, int cls)                // storage of a class, 10 = places for vehicles and containers
{ for (unsigned char *s = *(unsigned char**)(b + 0x970), *e = *(unsigned char**)(b + 0x978); s && s < e; s += 0xE0) if (*(int*)(s + 0x90) == cls) return s; return 0; }
static float CtDensity(const unsigned char* good, int cls) { return cls >= 0 && cls < 20 ? *(const float*)(good + 0xCC + cls * 0x20) : 0; }
static float CtLoad(const unsigned char* type, const unsigned char* good) { return CtDensity(good, *(const int*)(type + 0x8650)) * *(const float*)(type + 0x8654); }        // tonnes in a full one, as in the window
static unsigned char* CtSlot(unsigned char* s, const unsigned char* good, int list)
{ for (unsigned char *p = *(unsigned char**)(s + list), *e = *(unsigned char**)(s + list + 8); p && p < e; p += 16) if (*(unsigned char**)p == good) return p; return 0; }
// tonnes of the good in a warehouse, and how many it can take at most: what is free now and the limit the player has set
static float CtHave(unsigned char* s, unsigned char* good, float* room)
{
    int cls = *(int*)(s + 0x90); float cap = *(float*)(s + 0x8C), fill = 0, all = cap * CtDensity(good, cls), q; unsigned char *p = CtSlot(s, good, 0), *l = CtSlot(s, good, 0x18);
    for (unsigned char *x = *(unsigned char**)s, *e = *(unsigned char**)(s + 8); x && x < e; x += 16) if ((q = cap * CtDensity(*(unsigned char**)x, cls)) > 0) fill += *(float*)(x + 8) / q;
    float have = p ? *(float*)(p + 8) : 0, most = have + (fill < 1 ? 1 - fill : 0) * all; if (l && *(float*)(l + 12) > 0.1f && *(float*)(l + 8) * all < most) most = *(float*)(l + 8) * all;
    *room = p ? most : 0; return have;
}
static int CtFor(const unsigned char* type, unsigned char* good)       // may this container type be bought with this good now?
{
    int year = *(int*)(World() + 0x5BC), from = *(const int*)(type + 0x9BA0), to = *(const int*)(type + 0x9BA8), cls = *(const int*)(type + 0x8650);
    return *(const int*)(type + 0x2B8) == 9 && cls >= 0 && cls < 20 && year >= from && (year <= to || to <= 0) && good[0xC8] && CtLoad(type, good) > 0;
}
// how many of these containers go on this truck: the game answers for one, for more the floor area of its platforms is compared (0.95 as in the game)
static int CtOnTruck(unsigned char* truck, unsigned char* box)
{
    if (*(int*)(truck + 0x2B8) != 1 || !CT_FITS(truck, box)) return 0; int n = 0; float *d = (float*)(box + 0x338), l = (d[3] - d[0]) * 0.95f, b = (d[5] - d[2]) * 0.95f; if (!(l > 0.1f && b > 0.1f)) return 1;
    for (unsigned char *p = *(unsigned char**)(truck + 0x7C88), *e = *(unsigned char**)(truck + 0x7C90); p && p < e; p += 0x80) {
        float *q = (float*)(p + 0xC), x = q[3] - q[0], z = q[5] - q[2]; int n1 = (int)(x / l) * (int)(z / b), n2 = (int)(x / b) * (int)(z / l); n += n1 > n2 ? n1 : n2; }
    return n < 1 ? 1 : n > 12 ? 12 : n;
}
static unsigned char* CtHead(unsigned char* v) { unsigned char* h = *(unsigned char**)(v + 0x398); return h ? h : v; }                         // a wagon goes where its engine goes
// the order an office has for this building (load at +0, unload at +0xC8); 0 = it does not serve it that way
static unsigned char* CtServes(unsigned char* office, unsigned char* b, int unload)
{ CT_EACH(e, office + 0xD38) if (*e && **e && *(unsigned char**)(*e + 8) == b) { unsigned char* s = *(unsigned char**)(*e + 16); return s && s[unload ? 0xC8 : 0] ? s : 0; } return 0; }
static int CtTakes(unsigned char* b, unsigned char* type) { unsigned char* s = CtStore(b); return s && *(int*)(s + 0x90) == *(int*)(type + 0x8650); }              // does it unpack this type?

// goods ticked in one half of an order; nothing ticked = all, as everywhere in the game
static int CtTicked(unsigned char* half, unsigned char* good) { SVec* g = (SVec*)(half + 8); if (g->b == g->e) return 1; for (unsigned char* p = g->b; p < g->e; p += 16) if (*(unsigned char**)p == good) return 1; return 0; }
// ---- what is where
static void CtLook(void)
{
    unsigned char* w = World(); g_nCtBox = 0;
    CT_EACH(v, w + 0x128C8) {
        if (!*v || !CtVt(*v) || *(int*)(CtVt(*v) + 0x2B8) != 9 || g_nCtBox == CT_BOX) continue;
        CtBox* c = &g_ctBox[g_nCtBox++]; memset(c, 0, sizeof *c); c->v = *v; c->at = *(unsigned char**)(*v + 0x4F0);
        for (unsigned char *p = *(unsigned char**)(*v + 0x3B8), *e = *(unsigned char**)(*v + 0x3C0); p && p < e; p += 16) if (*(float*)(p + 8) > 0.001f) { c->good = *(unsigned char**)p; c->t = *(float*)(p + 8); break; }
        unsigned char* by = *(unsigned char**)(*v + 0x4A0); if (by) { c->at = 0; CT_EACH(r, CtHead(by) + 0x680) if (*r && CtStore(*r)) { c->to = *r; break; } }
        else if (c->at && CtStore(c->at)) c->to = c->at;
    }
}
// ---- buying, exactly like a click in the purchase window of the customs house
static int CtBuy(CtRule* r, unsigned char* house, unsigned char* type)
{
    unsigned char *w = World(), g[32] = { 0 }, g2[32]; int west = *(int*)(house + 0x9EC) == 3; float t = CtLoad(type, r->good); double price = (double)(t * *(float*)(r->good + (west ? 0x58 : 0x5C))), *cash = (double*)(w + (west ? 0x5A8 : 0x5B0));
    if (!w[west ? 0x13741 : 0x13739]) return CS_CLOSED; if (*(int*)(w + 0x5A0) == 0 && price > 0 && *cash < price) return CS_MONEY;
    *(unsigned char**)g = r->good; *(float*)(g + 8) = t; memcpy(g2, g, sizeof g); if (!CT_CREATE(w, house, g, t, type)) return CS_YARD;
    if (*(int*)(w + 0x5A0) == 0) *cash -= price; CT_BOOK(w, g2, w + (west ? 0x113D0 : 0x11400)); r->paid[!west] += price; ++r->bought;
#ifdef CT_LOG
    LOG("containers: bought %s with %.2f t of %s for %.2f %s", (char*)type, t, (char*)r->good, price, west ? "dollars" : "rubles");
#endif
    return CS_BUYING;
}
static int CtHouse(unsigned char* b, CtRule* r)                        // a customs house where this can be bought
{
    if (CtKind(b) != 20 || *(int*)(*(unsigned char**)(b + B_TYPE) + 0x36C) == 31 || !CtDone(b) || (r->border && *(int*)(b + 0x9EC) != r->border) || !CtYard(b, 10)) return 0; unsigned char* s = CtStore(r->to); int cls = s ? *(int*)(s + 0x90) : 0;
    for (unsigned char *x = *(unsigned char**)(b + 0x970), *e = *(unsigned char**)(b + 0x978); x && x < e; x += 0xE0) if (*(int*)(x + 0x90) == cls && CtSlot(x, r->good, 0)) return 1; return 0;
}
static unsigned char* CtSource(CtRule* r)                              // the one ordered, else that of an office for this facility, else the nearest
{
    if (r->from) return IsBuilding(r->from) && CtHouse(r->from, r) ? r->from : 0; unsigned char **b, *best = 0; int n = Buildings(&b); float x, z, x2, z2, d = 0; if (!Pos(r->to, &x, &z)) return 0;
    for (int pass = 0; pass < 2 && !best; ++pass) for (int i = 0; i < n; ++i) {
        if (!b[i] || !CtHouse(b[i], r) || !Pos(b[i], &x2, &z2)) continue; if (!pass) { int ok = 0; for (int k = 0; k < n && !ok; ++k) ok = CtKind(b[k]) == 43 && CtServes(b[k], b[i], 0) && CtServes(b[k], r->to, 1); if (!ok) continue; }
        float q = (x - x2) * (x - x2) + (z - z2) * (z - z2); if (!best || q < d) best = b[i], d = q; }
    return best;
}
// The size with which the trucks of the offices bring the most; without such an office the 20' container (or the biggest there is).
static unsigned char* CtType(CtRule* r, unsigned char* house, int* lot)
{
    unsigned char *t, *best = 0, **b; int nt = VehList(&t), n = Buildings(&b), cls; float top = 0; unsigned char* s = CtStore(r->to); if (!s) return 0; cls = *(int*)(s + 0x90); *lot = 1;
    for (int i = 0; i < nt; ++i) {
        unsigned char* y = t + (size_t)i * VT_SIZE; if (*(int*)(y + 0x8650) != cls || !CtFor(y, r->good) || (r->size[0] && !KitName(r->size, y))) continue; float sum = 0, cap = *(float*)(y + 0x8654); int most = 0;
        for (int k = 0; k < n; ++k) if (CtKind(b[k]) == 43 && CtServes(b[k], house, 0) && CtServes(b[k], r->to, 1)) CT_EACH(v, b[k] + 0xC70) if (*v && CtVt(*v)) { int q = CtOnTruck(CtVt(*v), y); sum += q * cap; if (q > most) most = q; }
        float score = sum > 0 ? 1000 + sum + cap * 0.01f : strstr((char*)y, "_20") ? 999 : cap; if (score > top) top = score, best = y, *lot = most ? most : 1; }
    if (r->lot) *lot = r->lot; return best;
}
static void CtClaim(CtRule* r)                                         // what belongs to this order: first for all orders, so that none buys what is there already
{
    r->have = r->onway = r->room = 0; r->standing = r->coming = r->waiting = 0; r->at = r->type = 0; r->plan = 1; if (!IsBuilding(r->to)) { r->state = CS_GONE; return; }
    unsigned char *s = CtStore(r->to), *house; if (!s || !CtDone(r->to)) { r->state = CS_BUILDING; return; } if (r->state == CS_GONE || r->state == CS_BUILDING) r->state = CS_OK;
    r->have = CtHave(s, r->good, &r->room); for (int i = 0; i < g_nCtBox; ++i) { CtBox* c = &g_ctBox[i]; if (c->to == r->to && c->good == r->good) { r->onway += c->t; if (c->at) ++r->standing; else ++r->coming; } }
    r->at = house = CtSource(r); r->type = house ? CtType(r, house, &r->plan) : 0;
    for (int i = 0; i < g_nCtBox && house; ++i) { CtBox* c = &g_ctBox[i];                               // full ones at the customs house: ours as long as we are short
        if (!c->to && c->at == house && c->good == r->good && *(int*)(CtVt(c->v) + 0x8650) == *(int*)(s + 0x90) && r->have + r->onway < r->amount) { c->to = r->to; r->onway += c->t; ++r->waiting; } }
}
static void CtShop(CtRule* r, int moving)
{
    if (r->state == CS_GONE || r->state == CS_BUILDING) return; if (!r->at) { r->state = CS_CUSTOMS; return; } if (!r->type) { r->state = CS_GOOD; return; } if (r->have + r->onway >= r->amount) { r->state = CS_OK; return; } if (!moving) return;
    unsigned char* yard = CtYard(r->to, 10); int places = yard ? (int)*(float*)(yard + 0x8C) : 0, all = r->reserve, own = r->standing + r->coming + r->waiting; float one = CtLoad(r->type, r->good); r->state = CS_OK;
    for (int i = 0; i < g_nCtBox; ++i) all += g_ctBox[i].to == r->to;                                                       // of every good: more than it has places for would only queue up
    int share = 0; for (int i = 0; i < g_nCt; ++i) { CtRule* o = &g_ct[i]; share += o->to == r->to && o->state != CS_GONE && o->state != CS_BUILDING && (o->have + o->onway < o->amount || o->standing + o->coming + o->waiting > 0); }
    share = share > 1 ? (places + share - 1) / share : places; if (share < r->plan) share = r->plan;                         // several goods: each gets its part of the places, so that a slow one does not block the others
    Cache* k = GetCache(r->at); if (k && k->customsClosed) { r->state = CS_CLOSED; return; }
    for (int i = 0; i < r->plan; ++i) {
        int st = all >= places || own >= share || (r->max && own >= r->max) ? CS_LIMIT : r->have + r->onway + one > r->room + 0.01f ? CS_ROOM : CtBuy(r, r->at, r->type); if (st != CS_BUYING) { if (!i) r->state = st; return; }
        r->state = st; r->onway += one; ++r->waiting; ++own; ++all; for (int j = 0; j < g_nCt; ++j) if (g_ct[j].to == r->to) ++g_ct[j].reserve; }
}
// ---- the offices
static int CtSend(unsigned char* office, unsigned char* v, unsigned char* a, unsigned char* b, unsigned char* good, unsigned char* type)          // a = 0: it already carries them
{
    unsigned char **o = (unsigned char**)(v + 0x638), *stop[3] = { a, b, office }, *vehicles = Resource("vehicles"); if (!vehicles) return 0;
    *(unsigned char**)(v + 0x688) = *(unsigned char**)(v + 0x680); for (unsigned char* q = o[0]; q && q < o[1]; q += 0x198) { CT_CLEAR(q + 0xC8); CT_CLEAR(q); } o[1] = o[0];
    for (int i = a ? 0 : 1; i < 3; ++i) {
        if (!CT_STOP(v, stop[i]) || o[1] - o[0] < 0x198) { if (i == 2) continue; *(unsigned char**)(v + 0x688) = *(unsigned char**)(v + 0x680); o[1] = o[0]; return 0; }
        unsigned char* q = o[1] - 0x198; for (int h = 0; h < 2; ++h) { unsigned char* x = q + h * 0xC8; static const int kList[] = { 0x08, 0x38, 0x50, 0x68, 0x80, 0x98, 0xB0 }; x[0] = 0; *(float*)(x + 4) = 1; for (int k = 0; k < 7; ++k) *(unsigned char**)(x + kList[k] + 8) = *(unsigned char**)(x + kList[k]); }
        *(unsigned char**)(q + 0x190) = 0; if (i == 0) { q[0] = 1; SlotPush((SVec*)(q + 8), vehicles); KIT_PUSH(q + 0x98, &type); if (good) KIT_PUSH(q + 0x68, &good); }
        if (i == 1) { q[0xC8] = 1; q[0xC8 + 0x28] = 0; }                                                                    // waits until the containers are off
    }
    *(int*)(v + 0x698) = 0; *(float*)(v + 0x508) = 0.5f;
#ifdef CT_LOG
    LOG("containers: %s goes from %s to %s, %s", (char*)CtVt(v), a ? TName(TypeOf(a)) : "home", TName(TypeOf(b)), good ? (char*)good : "-");
#endif
    return 1;
}
static int CtFree(unsigned char* office, unsigned char* v)             // a truck with a platform that stands at home without work and without goods
{
    unsigned char* t = CtVt(v); if (!t || *(int*)(t + 0x2B8) != 1 || *(unsigned char**)(t + 0x7C90) - *(unsigned char**)(t + 0x7C88) < 0x80 || *(unsigned char**)(v + 0x4F8) != office || *(void**)(v + 0xC80) || v[0xD59] || *(float*)(v + 0x508) > 0) return 0;
    for (unsigned char *p = *(unsigned char**)(v + 0x3B8), *e = *(unsigned char**)(v + 0x3C0); p && p < e; p += 16) if (*(float*)(p + 8) > 0.01f) return 0;
    return CT_IDLE(v) != 0;
}
static int CtSentFor(unsigned char* a, unsigned char* type, unsigned char* good)                                              // places on trucks of all offices that have not loaded these at a yet
{
    unsigned char** b; int n = 0, nb = Buildings(&b);
    for (int i = 0; i < nb; ++i) if (CtKind(b[i]) == 43) CT_EACH(v, b[i] + 0xC70) {
        unsigned char **r = *v ? *(unsigned char***)(*v + 0x680) : 0, *o, ***x; if (!r || *(unsigned char***)(*v + 0x688) - r < 2 || r[0] != a || *(int*)(*v + 0x698) != 0) continue;
        o = *(unsigned char**)(*v + 0x638); if (!o || *(unsigned char**)(*v + 0x640) - o < 0x198) continue; x = (unsigned char***)(o + 0x98); if (x[1] - x[0] != 1 || x[0][0] != type) continue;
        x = (unsigned char***)(o + 0x68); if ((x[1] > x[0] ? x[0][0] : 0) != good) continue; int q = CtOnTruck(CtVt(*v), type) - (int)(*(unsigned char***)(*v + 0x490) - *(unsigned char***)(*v + 0x488)); if (q > 0) n += q; }
    return n;
}
static void CtOffice(unsigned char* o)
{
    unsigned char* idle[64]; int n = 0; CT_EACH(v, o + 0xC70) if (*v && n < 64 && CtFree(o, *v)) idle[n++] = *v; if (!n) return;
    for (int i = 0; i < n; ++i) {                                      // came home with containers, for example because the facility has been demolished
        unsigned char** c = *(unsigned char***)(idle[i] + 0x488); if (*(unsigned char***)(idle[i] + 0x490) <= c || !*c) continue; unsigned char* v = idle[i]; idle[i] = 0; int own = *(int*)(CtVt(*c) + 0x2B8) == 9;
        if (own) CT_EACH(e, o + 0xD38) if (*e && **e && CtServes(o, *(unsigned char**)(*e + 8), 1) && CtTakes(*(unsigned char**)(*e + 8), CtVt(*c))) { CtSend(o, v, 0, *(unsigned char**)(*e + 8), 0, 0); break; } }
    CT_EACH(e, o + 0xD38) {
        unsigned char* a = *e && **e ? *(unsigned char**)(*e + 8) : 0; if (!a || !CtServes(o, a, 0)) continue;
        CT_EACH(f, o + 0xD38) {
            unsigned char* b = *f && **f ? *(unsigned char**)(*f + 8) : 0; if (!b || b == a || !CtServes(o, b, 1)) continue; int sell = CtKind(b) == 20 && CtKind(a) != 20, full = 0, n1 = 0; if (!sell && !CtStore(b)) continue;
            unsigned char* y = sell ? 0 : CtYard(b, 10); for (int i = 0; i < g_nCtBox; ++i) full += g_ctBox[i].to == b; int places = y ? (int)*(float*)(y + 0x8C) : 99;
            for (int i = 0; i < g_nCtBox; ++i) {                       // each size with each good is a load of its own
                CtBox* c = &g_ctBox[i]; unsigned char* type = CtVt(c->v); if (c->at != a || c->seen == a || *(int*)(c->v + 0x4C0) > 0) continue; int mine = c->to == b, wait = 0;
                if (!mine && (c->to || !g_ctAll || full >= places || !(sell || (CtTakes(b, type) && CtTicked(CtServes(o, b, 1) + 0xC8, c->good))))) continue;
                for (int k = i; k < g_nCtBox; ++k) { CtBox* d = &g_ctBox[k]; if (d->at == a && d->to == c->to && CtVt(d->v) == type && d->good == c->good) d->seen = a, ++wait; }
                wait -= CtSentFor(a, type, c->good);
                for (int k = 0; k < n && wait > 0; ++k) { int q = idle[k] ? CtOnTruck(CtVt(idle[k]), type) : 0; if (q && CtSend(o, idle[k], a, b, c->good, type)) { wait -= q; idle[k] = 0; ++n1; } } }
            if (!n1) for (int i = 0; i < g_nCtBox; ++i) if (g_ctBox[i].seen == a) g_ctBox[i].seen = 0;                       // nobody could carry them: perhaps another target or office can
        }
    }
}
static unsigned char* g_ctSold[64]; static volatile int g_nCtSold;     // goods that are sold in containers now, for the window; it draws on another thread, so the list is only ever filled up
static void CtSold(void)
{
    static int year; int y = *(int*)(World() + 0x5BC); if (y == year && g_nCtSold) return; year = y; unsigned char *t, *r; int nt = VehList(&t), nr = Resources(&r), n = 0;
    for (int k = 0; k < nr && n < 64; ++k) { unsigned char* g = r + (size_t)k * R_STRIDE; if (!g[0xC8]) continue; for (int i = 0; i < nt; ++i) { unsigned char* ty = t + (size_t)i * VT_SIZE; if (*(int*)(ty + 0x2B8) == 9 && CtFor(ty, g)) { g_ctSold[n++] = g; break; } } } g_nCtSold = n;
}
// ---- orders made with the window of an office: customs house = source, unloading facility = target, goods ticked there, "storage percent" as usual.
// Nothing ticked is everything, as in the rest of the game: every good that is sold in containers. An office only buys what it can carry: it needs an open truck.
// Goods for containers ticked at the customs house (an office with covered trucks as well) narrow it down, as they do for loose goods. The percent count for
// the limit the player has set for a good in the window of the facility; without a limit the goods share the warehouse.
static int CtFlat(unsigned char* o)                                    // a truck with a platform in this office?
{ CT_EACH(v, o + 0xC70) { unsigned char* t = *v ? CtVt(*v) : 0; if (t && *(int*)(t + 0x2B8) == 1 && *(unsigned char**)(t + 0x7C90) - *(unsigned char**)(t + 0x7C88) >= 0x80) return 1; } return 0; }
static int CtIs(unsigned char* good) { for (int i = 0; i < g_nCtSold; ++i) if (g_ctSold[i] == good) return 1; return 0; }
static int CtMayLoad(unsigned char* load, unsigned char* good)
{ SVec* g = (SVec*)(load + 8); int any = 0; for (unsigned char* p = g->b; p < g->e; p += 16) { if (*(unsigned char**)p == good) return 1; any |= CtIs(*(unsigned char**)p); } return !any; }
static void CtTicks(void)
{
    for (int i = 0; i < g_nCt; ++i) g_ct[i].seen = 0; unsigned char** b; int n = g_ctTicks ? Buildings(&b) : 0;
    for (int i = 0; i < n; ++i) { unsigned char* o = b[i]; if (CtKind(o) != 43 || !CtDone(o) || !CtFlat(o)) continue;
        CT_EACH(f, o + 0xD38) {
            unsigned char *to = *f && **f ? *(unsigned char**)(*f + 8) : 0, *u = to ? CtServes(o, to, 1) : 0, *s = u ? CtStore(to) : 0, *good[64], *from[64]; int k = 0; if (!s || !CtDone(to)) continue; u += 0xC8;
            for (int j = 0; j < g_nCtSold; ++j) {                      // which goods, and from which customs house of this office
                CtRule q; memset(&q, 0, sizeof q); q.to = to; q.good = g_ctSold[j]; if (!CtSlot(s, q.good, 0) || !CtTicked(u, q.good)) continue; from[k] = 0;
                CT_EACH(e, o + 0xD38) { unsigned char *a = *e && **e ? *(unsigned char**)(*e + 8) : 0, *l = a && a != to && CtKind(a) == 20 ? CtServes(o, a, 0) : 0; if (l && !from[k] && CtHouse(a, &q) && CtMayLoad(l, q.good)) from[k] = a; }
                if (from[k]) good[k++] = q.good; }
            for (int j = 0; j < k; ++j) {
                unsigned char* l = CtSlot(s, good[j], 0x18); float all = *(float*)(s + 0x8C) * CtDensity(good[j], *(int*)(s + 0x90)), t = *(float*)(u + 4) * (l && *(float*)(l + 12) > 0.1f ? *(float*)(l + 8) * all : all / k); if (!(t > 0)) continue;
                int x = 0; while (x < g_nCt && (g_ct[x].to != to || g_ct[x].good != good[j])) ++x;
                if (x < g_nCt) { CtRule* r = &g_ct[x]; if (!r->office) continue; if (!r->seen || t > r->amount) r->amount = t, r->from = from[j]; r->seen = 1; }                                     // a script goes first
                else if (g_nCt < CT_MAX) { CtRule* r = &g_ct[g_nCt++]; memset(r, 0, sizeof *r); r->to = to; r->good = good[j]; r->from = from[j]; r->amount = t; r->office = r->seen = 1; r->state = CS_BUYING; } } } }
    for (int i = 0; i < g_nCt;) if (g_ct[i].office && !g_ct[i].seen) { memmove(g_ct + i, g_ct + i + 1, (g_nCt - i - 1) * sizeof *g_ct); --g_nCt; } else ++i;
}
// the list of goods for the box of a building in the window of an office: with an open truck there, an unloading facility offers what comes in containers
static int CtShown(unsigned char* unload, SVec* given, SVec* out, unsigned char** buf, int max)
{
    if (!g_ctTicks || !unload || !given) return 0; unsigned char **b, *o = 0, *to = 0; int n = Buildings(&b), k = 0;
    for (int i = 0; i < n && !to; ++i) if (CtKind(b[i]) == 43) CT_EACH(e, b[i] + 0xD38) if (*e && *(unsigned char**)(*e + 16) + 0xC8 == unload) { o = b[i]; to = *(unsigned char**)(*e + 8); break; }
    if (!to || !CtStore(to) || !CtFlat(o)) return 0; unsigned char* s = CtStore(to);
    for (unsigned char** p = (unsigned char**)given->b; p < (unsigned char**)given->e && k < max; ++p) buf[k++] = *p;
    for (int i = 0; i < g_nCtSold && k < max; ++i) { int j = 0; while (j < k && buf[j] != g_ctSold[i]) ++j; if (j == k && CtSlot(s, g_ctSold[i], 0)) buf[k++] = g_ctSold[i]; }
    out->b = (unsigned char*)buf; out->e = out->c = (unsigned char*)(buf + k); return k;
}
static void CtTick(void)                                               // outside of the game's own loops, every 1.5 seconds
{
    static DWORD last; static float clock = -1; if (!g_ctOk || (!g_nCt && !g_ctAll && !g_ctTicks) || GetTickCount() - last < 1500) return; last = GetTickCount(); if (!CT_READY()) return; unsigned char* w = World(); float now = *(float*)(w + 0x5C4); int moving = clock >= 0 && now != clock; clock = now;
    if (g_ctTicks) CtSold(); CtTicks(); CtLook(); for (int i = 0; i < g_nCt; ++i) { g_ct[i].reserve = 0; CtClaim(&g_ct[i]); } static unsigned char done[CT_MAX]; memset(done, 0, sizeof done);
    for (int k = 0; k < g_nCt; ++k) { int j = -1; float low = 0;       // what is shortest compared with its target first: the places are few, the last goods of the list shall get their turn as well
        for (int i = 0; i < g_nCt; ++i) { float q = g_ct[i].amount > 0 ? (g_ct[i].have + g_ct[i].onway) / g_ct[i].amount : 0; if (!done[i] && (j < 0 || q < low)) j = i, low = q; } done[j] = 1; CtShop(&g_ct[j], moving); } if (!moving) return;
    unsigned char** b; int n = Buildings(&b); for (int i = 0; i < n; ++i) if (b[i] && CtKind(b[i]) == 43 && CtDone(b[i])) CtOffice(b[i]);
}
// ---- Lua
static const char* CtText(lua_State* s, int t, const char* k) { lua_getfield(s, t, k); const char* v = lua_type(s, -1) == LUA_TSTRING ? lua_tostring(s, -1) : 0; lua_pop(s, 1); return v; }
// container_supply{ to =, good =, amount =, from =, size =, lot =, max = } -> true, or nil and the reason. Not saved, scripts call it again on loading. amount = 0 takes it back.
static int l_container_supply(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); CtRule q; memset(&q, 0, sizeof q); lua_getfield(s, 1, "to"); if (lua_isnil(s, -1)) return luaL_error(s, "container_supply: to = a building expected"); q.to = ToB(s, -1); lua_pop(s, 1);
    const char *g = CtText(s, 1, "good"), *z = CtText(s, 1, "size"), *f = CtText(s, 1, "from"); if (!g || !(q.good = Resource(g))) return luaL_error(s, "container_supply: good = name of a good expected");
    lua_getfield(s, 1, "amount"); q.amount = (float)luaL_checknumber(s, -1); if (!(q.amount >= 0)) return luaL_error(s, "container_supply: amount = tonnes expected");
    lua_getfield(s, 1, "max"); q.max = (int)luaL_optinteger(s, -1, 0); lua_getfield(s, 1, "lot"); q.lot = (int)luaL_optinteger(s, -1, 0); if (q.max < 0 || q.lot < 0 || q.lot > 20) return luaL_error(s, "container_supply: max = 1 or more, lot = 1 to 20 expected"); lua_pop(s, 3);
    if (z) { if (!z[0] || strlen(z) > 95) return luaL_error(s, "container_supply: size = part of the name of a container type expected"); strcpy(q.size, z); }
    if (f) { if (!strcmp(f, "west")) q.border = 3; else if (!strcmp(f, "east")) q.border = 4; else return luaL_error(s, "container_supply: from = \"east\", \"west\" or a customs house expected"); }
    else { lua_getfield(s, 1, "from"); if (!lua_isnil(s, -1)) { q.from = ToB(s, -1); if (CtKind(q.from) != 20) return luaL_error(s, "container_supply: from is no customs house"); } lua_pop(s, 1); }
    if (!g_ctOk) { lua_pushnil(s); lua_pushstring(s, "not available in this version of the game"); return 2; }
    int i = 0; while (i < g_nCt && (g_ct[i].to != q.to || g_ct[i].good != q.good)) ++i;
    if (q.amount == 0) { if (i < g_nCt) { memmove(g_ct + i, g_ct + i + 1, (g_nCt - i - 1) * sizeof *g_ct); --g_nCt; } lua_pushboolean(s, 1); return 1; }
    unsigned char* t = *(unsigned char**)(q.to + B_TYPE); if (!t || *(int*)(t + 0xC5C) < 0) { lua_pushnil(s); lua_pushstring(s, "this building does not unload containers"); return 2; }
    unsigned char* st = CtStore(q.to); int hit = 0, nt = VehSync() ? VehList(&t) : 0;
    for (int k = 0; k < nt && !hit; ++k) { unsigned char* y = t + (size_t)k * VT_SIZE; hit = st && *(int*)(y + 0x8650) == *(int*)(st + 0x90) && CtFor(y, q.good) && (!q.size[0] || KitName(q.size, y)); }
    if (!hit) { lua_pushnil(s); lua_pushstring(s, "no container with this good for this building"); return 2; }
    if (i == CT_MAX) { lua_pushnil(s); lua_pushstring(s, "at most 256 orders"); return 2; }
    if (i < g_nCt) memcpy(&q.state, &g_ct[i].state, sizeof q - offsetof(CtRule, state)); else ++g_nCt, q.state = CS_BUYING; g_ct[i] = q; lua_pushboolean(s, 1); return 1;
}
#define CT_NUM(k, v) (lua_pushnumber(s, (double)(v)), lua_setfield(s, -2, k))
#define CT_INT(k, v) (lua_pushinteger(s, v), lua_setfield(s, -2, k))
// container_supplies([building]) -> list of { building =, good =, amount =, have =, coming_tonnes =, standing =, on_the_way =, at_customs =, size =, customs =, state =, bought =, paid_usd =, paid_rub = }
static int l_container_supplies(lua_State* s)
{
    unsigned char* only = lua_isnoneornil(s, 1) ? 0 : ToB(s, 1); lua_newtable(s); int n = 0;
    for (int i = 0; i < g_nCt; ++i) { CtRule* r = &g_ct[i]; if (only && r->to != only) continue; lua_newtable(s); if (IsBuilding(r->to)) { PushB(s, r->to); lua_setfield(s, -2, "building"); }
        lua_pushstring(s, (char*)r->good); lua_setfield(s, -2, "good"); CT_NUM("amount", r->amount); CT_NUM("have", r->have); CT_NUM("coming_tonnes", r->onway); CT_INT("standing", r->standing); CT_INT("on_the_way", r->coming); CT_INT("at_customs", r->waiting);
        if (r->type) { lua_pushstring(s, (char*)r->type); lua_setfield(s, -2, "size"); } if (r->at) { PushB(s, r->at); lua_setfield(s, -2, "customs"); }
        lua_pushstring(s, kCtState[r->state]); lua_setfield(s, -2, "state"); lua_pushstring(s, r->office ? "office" : "script"); lua_setfield(s, -2, "by"); CT_INT("bought", r->bought); CT_NUM("paid_usd", r->paid[0]); CT_NUM("paid_rub", r->paid[1]); lua_rawseti(s, -2, ++n); }
    return 1;
}
// container_offers([good]) -> list of { size =, text =, good =, tonnes =, usd =, rub = }: what the customs houses sell in containers now
static int l_container_offers(lua_State* s)
{
    const char* g = luaL_optstring(s, 1, 0); unsigned char *t, *r; int nt = VehSync() ? VehList(&t) : 0, nr = Resources(&r), n = 0; lua_newtable(s);
    for (int i = 0; i < nt; ++i) for (int k = 0; k < nr; ++k) { unsigned char *y = t + (size_t)i * VT_SIZE, *x = r + (size_t)k * R_STRIDE; if ((g && _stricmp((char*)x, g)) || !CtFor(y, x)) continue; float q = CtLoad(y, x);
        lua_newtable(s); lua_pushstring(s, (char*)y); lua_setfield(s, -2, "size"); CT_INT("text", *(int*)(y + 0x280)); lua_pushstring(s, (char*)x); lua_setfield(s, -2, "good"); CT_NUM("tonnes", q); CT_NUM("usd", q * *(float*)(x + 0x58)); CT_NUM("rub", q * *(float*)(x + 0x5C)); lua_rawseti(s, -2, ++n); }
    return 1;
}
// container_offices(true): distribution offices carry containers between all of their buildings, also those bought by hand and those for export
static int l_container_offices(lua_State* s) { if (!lua_isnoneornil(s, 1)) g_ctAll = lua_toboolean(s, 1); if (!g_ctOk) { lua_pushnil(s); lua_pushstring(s, "not available in this version of the game"); return 2; } lua_pushboolean(s, g_ctAll); return 1; }
// container_orders(true): the player orders with the ticks and the percent in the window of a distribution office, no script needed for the single good
static int l_container_orders(lua_State* s) { if (!lua_isnoneornil(s, 1)) g_ctTicks = lua_toboolean(s, 1); if (!g_ctOk || !g_ctWin) { lua_pushnil(s); lua_pushstring(s, "not available in this version of the game"); return 2; } lua_pushboolean(s, g_ctTicks); return 1; }
// container_facility(building) -> "unload", "load" or nil: what its workers do with containers
static int l_container_facility(lua_State* s)
{ unsigned char* t = *(unsigned char**)(ToB(s, 1) + B_TYPE); if (t && *(int*)(t + 0xC5C) >= 0) lua_pushstring(s, "unload"); else if (t && *(int*)(t + 0xC58) >= 0) lua_pushstring(s, "load"); else lua_pushnil(s); return 1; }
static void CtReset(void) { g_nCt = 0; g_ctAll = g_ctTicks = 0; g_nCtSold = 0; g_nCtBox = 0; }
#ifndef CT_TEST
typedef float (*t_CtBoxes)(void*, float, float, unsigned char*, unsigned char*, void*, SVec*, char, char, char, void*, char); static t_CtBoxes g_origCtBoxes;
static float CtBoxesDetour(void* w, float x, float y, unsigned char* load, unsigned char* unload, void* p, SVec* goods, char a, char b, char c, void* q, char d)
{ static unsigned char* buf[128]; SVec v; return g_origCtBoxes(w, x, y, load, unload, p, CtShown(unload, goods, &v, buf, 128) ? &v : goods, a, b, c, q, d); }
static void CtInstall(void)
{
    static const unsigned char sBoxes[27] = { 0x48,0x8B,0xC4, 0x48,0x89,0x48,0x08, 0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0x68,0xD1, 0x48,0x81,0xEC,0xD0,0x00,0x00,0x00 };
    static const unsigned char sMake[21] = { 0x48,0x89,0x5C,0x24,0x10, 0x4C,0x89,0x44,0x24,0x18, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57 }, sBook[15] = { 0x48,0x89,0x5C,0x24,0x08, 0x48,0x89,0x74,0x24,0x10, 0x57, 0x48,0x83,0xEC,0x30 },
        sFits[14] = { 0x48,0x8B,0xC4, 0x55, 0x57, 0x41,0x54, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0x68 }, sIdle[16] = { 0x40,0x53, 0x48,0x83,0xEC,0x20, 0x4C,0x8B,0x99,0xF8,0x04,0x00,0x00, 0x0F,0xB6,0xDA },
        sStop[23] = { 0x48,0x89,0x54,0x24,0x10, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x81,0xEC,0xE0,0x01,0x00,0x00 },
        sClear[22] = { 0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0xD9, 0x33,0xFF, 0x48,0x8B,0x89,0xB0,0x00,0x00,0x00 },
        sPush[14] = { 0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0x41,0x08 };
    g_ctOk = GvSig(0x1E5840, sMake, sizeof sMake) && GvSig(0x31C090, sBook, sizeof sBook) && GvSig(0x401750, sFits, sizeof sFits) && GvSig(0x6F1700, sIdle, sizeof sIdle)
        && GvSig(0x6AFAC0, sStop, sizeof sStop) && GvSig(0x124C10, sClear, sizeof sClear) && GvSig(0x54960, sPush, sizeof sPush);
    g_ctWin = g_ctOk && GvSig(0x82BE90, sBoxes, sizeof sBoxes) && H->installInlineHook(g_exe + 0x82BE90, (void*)CtBoxesDetour, (void**)&g_origCtBoxes, sBoxes, sizeof sBoxes, "lua goods in the window of an office");
    LOG("containers: %s%s", g_ctOk ? "available" : "NOT available", g_ctOk && !g_ctWin ? ", but not in the window of the offices" : "");
}
#endif
