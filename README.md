# WRSR Lua

Lua 5.4 for **Workers & Resources: Soviet Republic 1.2.0.9**. Your scripts run the republic, comrade: recipes, prices, wear, citizens, weather, the calendar. A plugin for **TesmioLoader 0.4.6** (API 4). Current version: **0.19.2**.

```lua
-- plugins/lua/mods/mymod/main.lua
on_month(function()
  if world.month == 12 then
    rule{ target = "price", resource = "clothes", mul = 1.5, days = 90 }
    notify("Winter", "Clothes cost 50 % more at the customs house for 90 days")
  end
end)
```

Save the file, load your republic, done.

| Start here | |
|---|---|
| [Getting started](docs/Getting_Started.md) | from the first line to a complete mod, with pictures. No Lua needed beforehand |
| [Cookbook](docs/Cookbook.md) | short scripts to copy for "I want to ..." |
| [Reference](docs/WRSR_Lua_Docs.md) | every function and field |
| [Examples](examples) | longer scripts and small mods |

![Settings window with one tab per mod](docs/images/settings.png)

## What it can do

| Area | What you get | Reference |
|---|---|---|
| **Factories** | productivity, recipe in and out, machine and building wear per type, good, building, education or city/area. No free tonnes: output never exceeds input | [4](docs/WRSR_Lua_Docs.md#4-rules) |
| **Production lines** \*\* | one factory, several goods, each line with its own share of the workers | [9.1](docs/WRSR_Lua_Docs.md#91-several-lines-in-one-factory-factory_lines) |
| **Trade** | rouble and dollar prices, fixed prices, inflation, goods that only one border trades | [4](docs/WRSR_Lua_Docs.md#4-rules), [6](docs/WRSR_Lua_Docs.md#6-actions) |
| **Goods** | your own goods with price, storage and look, no `resources.ini` to edit | [8.1](docs/WRSR_Lua_Docs.md#81-goods-resource_add) |
| **Citizens** | your own needs with shops, shown in all windows; happiness by supply | [8.2](docs/WRSR_Lua_Docs.md#82-needs-of-the-citizens-need_add), [10.2](docs/WRSR_Lua_Docs.md#102-happiness-by-supply-happiness_model) |
| **Research** | your own research in the tree, tied to a building, paid in material | [8.3](docs/WRSR_Lua_Docs.md#83-research-research_add), [10.7](docs/WRSR_Lua_Docs.md#107-research-and-labs) |
| **Construction kits** \*\* | buildings that need a kit from the customs house on their site; the construction offices bring it | [9.2](docs/WRSR_Lua_Docs.md#92-construction-kits-construction_kit) |
| **Containers** \*\* | distribution offices buy full containers at the customs house and bring them to an unloading facility | [9.3](docs/WRSR_Lua_Docs.md#93-containers-container_orders-container_supply) |
| **Water** \* | a treatment plant that supplies everything around it, no pipes | [9.4](docs/WRSR_Lua_Docs.md#94-waterworks-without-pipes-water_supply) |
| **Service vans** \* | your own service offices that send vans to other buildings | [9.5](docs/WRSR_Lua_Docs.md#95-service-vehicles-service_) |
| **Dozens of single numbers** \* | births, aging, life expectancy, escapes, crime, sickness, fuel, heating, food, clothes, construction speed, tourists ... | [10.1](docs/WRSR_Lua_Docs.md#101-single-numbers-game_value) |
| **Vehicles** \* | speed, capacity, power, fuel, wear, cost, years per type or kind | [10.3](docs/WRSR_Lua_Docs.md#103-vehicle-types-vehicle_set) |
| **Events** \* | epidemics, price jumps, earthquakes: how often, refuse them, start your own | [10.4](docs/WRSR_Lua_Docs.md#104-events-of-the-game) |
| **Weather** \* | rain, snow, temperature on command | [10.5](docs/WRSR_Lua_Docs.md#105-weather) |
| **Calendar** \* | longer days, only the date slows down, trucks and workers keep their pace | [10.6](docs/WRSR_Lua_Docs.md#106-calendar) |
| **Windows** | your own windows, rows in building windows, rearranging the game's windows | [11](docs/WRSR_Lua_Docs.md#11-windows) |
| **For modders** | settings (F8) with a tab per mod, data saved with the game, live console, reload when a script changes, mods straight from workshop items | [3.1](docs/WRSR_Lua_Docs.md#31-your-own-mod), [7](docs/WRSR_Lua_Docs.md#7-saving-with-the-game), [12](docs/WRSR_Lua_Docs.md#12-console-and-testing) |

\*\* **ATTENTION: still largely untested.** So far only Claude (AI) has tried parts of it in the game, I have not yet. Copy your save first.

\* **Tried in the game by Claude (AI) only, not yet by me.** The rest I have played with in normal games. Who has tried what in detail: [13.2](docs/WRSR_Lua_Docs.md#132-what-has-been-tested). Reports are welcome.

It also fixes some vanilla bugs: a crash some time after bulldozing technical services, a crash after loading a save without a mod whose buildings the secret police watched, health research without effect, car owners losing loyalty, the car dealer picking the wrong applicant, free buildings without power and heat until you reload.

## Known trouble

Make a copy of your saves before you try new scripts.

**By design**
- **Game 1.2.0.9 only.** On any other build the plugin stays off. After a game patch: wait for an update.
- **Own goods stay in the save.** Without the mod the game crashes while loading that save. The plugin warns you and names the missing good.
- **Everything else can go.** Rules, prices, needs and settings end with the mod. Own buildings are bulldozed by the game on loading, as with any workshop building.
- At most 6 own needs, 5 effects each.
- The shops of the game do not sell own goods. You need a shop of your own with a shelf for them.

**Longer calendar days (`calendar_stretch`)**
- Citizens and vehicles age more *per calendar year*, because a year holds more playing time. Per hour played nothing changes.
- Fires and the game's own events still roll once per calendar day, so you see fewer per hour played.
- Another calendar mod (Calendar Synchronizer) always wins, ours then keeps its hands off.
- Loans are kept at their old pace as well, but nobody has watched one being paid back yet.

**Together with other plugins**
- **Exhaust Filters:** its `scrubber.dll` is not loaded, the Lua API runs the filter workshop. "failed to load" in the log is fine.
- **Two plugins on the same spot:** the second one is refused. Look for `NOT` or `hook FAILED` in `tesmioloader.log`.
- `window.dll` hands every click to one plugin only, see [`docs/window.md`](docs/window.md).

**Small stuff**
- Rows added to a building window can jump to the top edge of the screen while "Really demolish this building?" is open.
- Buildings keep their staff sliders when a mod changes the number of jobs. Raise them by hand.
- Most texts of the plugin are in German and English, all other languages get English.

**Not tried by anybody:** own 3D loads, closing every kind of trade with `customs`, snow slowing down trucks, events of campaign scripts, containers by train or ship, trains, ships and aircraft on their own. More in [13.2](docs/WRSR_Lua_Docs.md#132-what-has-been-tested).

Found something? Open an issue with `tesmioloader.log`, your version and what you did.

## Install

**With Steam:** subscribe to [WaR:SR Lua API](https://steamcommunity.com/sharedfiles/filedetails/?id=3867908479), then step 2. Your own scripts still go to the folders of step 4.

**By hand:** The [release](https://github.com/fefi-byte/soviet-republic-lua/releases) holds the API and nothing else: `LuaApiWaR.dll`, `window.dll` and the licences. No buildings, no goods, no scripts. The version is in its name, older ones are in the [changelog](docs/Changelog.md).

1. Copy `LuaApiWaR.dll` and `window.dll` to `tesmioloader/plugins/`.
2. `tesmioloader.ini`, section `[plugins]`: `LuaApiWaR=1` and `window=1`. For own goods also `resources=1`.
3. Coming from 0.9 or older: delete `lua.dll` and `fenster.dll`.
4. Scripts go to `plugins/lua/`, mods to `plugins/lua/mods/<name>/main.lua`. Messages are in `tesmioloader.log`, prefix `lua`.

## Build

Needs [Zig](https://ziglang.org) (`pip install ziglang`) and Python 3, on Linux or Windows (Git Bash).

```
./build.sh          # -> build/LuaApiWaR.dll, build/window.dll
tests/run.sh        # checks that work without the game (Linux)
```

## What is where

| Folder | Content |
|---|---|
| `src/` | the plugin: core `part_a.c`, Lua functions `part_b.c`, one file per area, Lua 5.4.7 unchanged in `src/lua` |
| `window/` | `window.dll`, draws the windows. Other plugins can use it without Lua |
| `examples/` | scripts and small mods to copy, [list](docs/WRSR_Lua_Docs.md#14-examples) |
| `tools/` | `package.py` packs the release |
| `docs/` | getting started, cookbook, reference, [changelog](docs/Changelog.md), [`window.dll` for C](docs/window.md) |
| `tests/` | checks without the game: `tests/run.sh` |

## Licence

GPL-3.0 (see `LICENSE`), because it is built against the header of TesmioLoader. Lua in `src/lua` is MIT, see the end of `src/lua/lua.h`. A fan project, not connected with 3Division or Hooded Horse.
