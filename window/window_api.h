// window_api.h - service "fenster" (TesmioLoader provide/consume): own windows for other plugins (LuaApiWaR.dll).
//
// All functions are thread-safe (game tick, pause thread, drawing thread). window.dll draws
// on every frame; clicks are collected and fetched with poll().
// Coordinates: windows in screen pixels (top left), elements relative to the content of the window
// (below the title bar, with padding).
#ifndef FENSTER_API_H
#define FENSTER_API_H

#define FENSTER_SERVICE "fenster"
#define FENSTER_VERSION 7u         // window.dll also registers as 3, 4, 5 and 6 (same start of the table)

enum { FE_TEXT = 1, FE_BUTTON, FE_IMAGE, FE_CHECK, FE_BAR };

typedef struct FensterElem {
    int      type;              // FE_*
    char     id[32];
    float    x, y, w, h;
    wchar_t  text[128];
    float    size;              // font size in px (nearest font of the game)
    unsigned color;             // text colour or image tint, ARGB
    char     tex[96];           // FE_IMAGE: texture below media_soviet, e.g. "editor/window_eye.png"
    float    value;             // FE_CHECK 0/1, FE_BAR 0..1
    unsigned barColor;          // FE_BAR: fill colour ARGB
    int      visible;
} FensterElem;

// fields for set()
enum { FM_POS = 1, FM_SIZE = 2, FM_TEXT = 4, FM_FONT = 8, FM_COLOR = 16, FM_TEX = 32, FM_VALUE = 64, FM_BARCOLOR = 128, FM_VISIBLE = 256 };

enum { FEV_CLICK = 1, FEV_CHANGE, FEV_CLOSE, FEV_BWOPEN, FEV_BWCLOSE, FEV_GWOPEN };
typedef struct FensterEvent {
    int   kind;                 // FEV_*
    int   win, elem;            // elem = -1 for FEV_CLOSE
    float value;                // FEV_CHANGE: new value
    unsigned serial;            // serial number of the window (to recognise outdated events after a rebuild)
    unsigned long long data;    // FEV_BWOPEN: pointer to the building
} FensterEvent;
// FEV_BWOPEN: a building window of the game shows a (different) building. `win` is then an
// attached window: add/set/get as usual, the elements appear at the bottom of the building window
// (coordinates relative to its content column, without y = next line). FEV_BWCLOSE: closed again.

// v4: own needs (LuaApiWaR.dll) - window.dll draws icon and value into the citizen window, the residential window and the
// population overview. Values 0..1, below 0 = show nothing. Called on the drawing thread.
typedef struct NeedsView {
    int  (*count)(void);
    int  (*active)(int k);
    const char*    (*icon)(int k);          // texture below media_soviet
    const wchar_t* (*title)(int k);
    float (*person)(int k, void* person);
    float (*list)(int k, void* vec);        // average over a list of persons of the game (vector)
    float (*all)(int k);                    // average over all citizens
} NeedsView;

// v5: read and rearrange windows of the game (layout.c). FEV_GWOPEN: a named window has opened, elem = number for windowName().
// Units: window units of the game (screen pixels / scale). window.dll finds rows by their icon or the beginning of a text.
#define LAYOUT_MAX 64
#define LAYOUT_CLICK 1000      // 1.9: LR_INSERT with value -2 is a button, a click comes as FEV_CLICK with elem = LAYOUT_CLICK + number of the rule
enum { LR_NONE = 0, LR_PLACE, LR_INSERT, LR_REMOVE, LR_OWN };
typedef struct LayoutRow { float y, x, bar; char icon[64]; wchar_t text[6][64]; int ntext; } LayoutRow;     // bar = width of the bar, 0 = none
typedef struct LayoutRule {
    int   role_;                              // LR_*
    char  aicon[64]; wchar_t atext[64]; int anth;      // the row in question (INSERT: anchor, REMOVE: first)
    char  bicon[64]; wchar_t btext[64]; int bnth;      // PLACE/OWN: row from which y counts; REMOVE: last (empty = only the first)
    int   after;                            // INSERT: 1 after, 0 before the anchor
    float x, y, w, h;                       // w: bar width (0 = as in the original), h: height (INSERT)
    char  icon[96]; wchar_t text[128]; wchar_t title[64];
    float value, size; unsigned color;      // value 0..1 = bar, -1 = line of text, -2 = button (1.9)
} LayoutRule;

typedef struct FensterApi {
    // create a window; if the id exists, it is emptied and filled anew. Returns the window number or -1
    int  (*window)(const char* id, const wchar_t* title, float x, float y, float w, float h, int closable);
    void (*remove)(int win);
    void (*show)(int win, int visible);
    int  (*visible)(int win);
    void (*title)(int win, const wchar_t* title);
    void (*rect)(int win, float x, float y, float w, float h);       // negative width/height = unchanged
    void (*getRect)(int win, float* x, float* y, float* w, float* h);
    unsigned (*serial)(int win);
    int  (*find)(const char* id);                                    // window number of the id or -1
    int  (*add)(int win, const FensterElem* e);                      // element number or -1
    void (*set)(int win, int elem, const FensterElem* e, unsigned mask);
    int  (*get)(int win, int elem, FensterElem* out);
    int  (*findElem)(int win, const char* id);
    void (*clearAll)(void);                                          // remove all windows (scripts are reloaded)
    int  (*poll)(FensterEvent* ev);                                  // 1 = event delivered
    // building whose window the game is drawing right now (only on the drawing thread during the content), otherwise 0
    void* (*drawingBuilding)(void);
    // v3: open the game's research tree (like the button "Research tree" in the university window), on the next frame
    void (*openResearchTree)(void);
    // v4
    void (*needs)(const NeedsView* v);
    // v5
    const char* (*windowName)(int k);
    int  (*rows)(int win, LayoutRow* out, int max);
    void (*layout)(int win, const LayoutRule* r, int n);
    void (*layoutValue)(int win, int rule, float v);
    // v6: own needs in the list "Reasons for decrease" of the happiness tooltip. fn: 1 = there is something to show, loss in percent per case
    void (*needReasons)(int (*fn)(int k, const wchar_t** text, float* percent, int* cases));
    // v7: the good that satisfies a need (record of the game), for the page "access to goods" of the overlay window
    void (*needGoods)(void* (*fn)(int k));
} FensterApi;

#endif
