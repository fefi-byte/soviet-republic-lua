# window.dll without Lua

`window.dll` draws windows in the style of the game and collects the clicks. It is a TesmioLoader plugin of its own and does not need `LuaApiWaR.dll`. Another plugin gets its functions through the loader:

```c
#include "tesmio_api.h"
#include "window_api.h"                      // from the folder window/
static const FensterApi* W; static int win, button;

int TsmPluginStart(void)                     // not in TsmPluginInit: window.dll may be loaded after you
{
    W = (const FensterApi*)H->consume(FENSTER_SERVICE, FENSTER_VERSION);
    if (!W) return 0;                        // window.dll is not installed or switched off
    win = W->window("my_plugin", L"My window", 200, 200, 400, 160, 1);
    FensterElem e = { 0 }; e.visible = 1; e.color = 0xFF202020;
    e.type = FE_TEXT; e.size = 18; wcscpy(e.text, L"Hello"); W->add(win, &e);
    e.type = FE_BUTTON; e.y = 40; e.w = 160; e.h = 36; wcscpy(e.text, L"Click"); button = W->add(win, &e);
    return 0;
}
```

- `FE_TEXT`, `FE_BUTTON`, `FE_IMAGE`, `FE_CHECK`, `FE_BAR`: see `window_api.h`. Coordinates are pixels, elements count from the content of the window.
- All functions may be called from any thread. Windows can be moved and closed by the player; clicks on them do not reach the game.
- **Clicks:** `poll()` hands out every event once. When the Lua API runs as well, it fetches them - then use `get()` for check boxes and `visible()` for a closed window, and do not call `poll()` yourself. Events for several plugins at the same time are not possible yet.
- **Versions:** `window.dll` answers to the version you ask for (3 to 7 in 1.11). Ask for the one your header has and fall back to an older one if you can do without the new functions; the table only ever grows at the end.
- `needs`, `needReasons` and `needGoods` belong to the Lua API: it hands over the needs of the citizens, `window.dll` draws them into the windows and overlays of the game.
- "Fenster" is German for window; the names in the header and of the service stay as they are.
