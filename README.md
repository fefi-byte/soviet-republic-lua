# WRSR Lua

Lua 5.4 scripting for **Workers & Resources: Soviet Republic 1.2.0.9** (64 bit), as a plugin for **TesmioLoader 0.4.6** (API 4).


What scripts can do:

- **Rules:** change production, consumption, prices, productivity, wear ... for chosen buildings, goods and periods
- **Events:** day, month, year, load, research done, building started/finished, building window opened
- **New content:** goods (`resource_add`), needs of the citizens (`need_add`), research (`research_add`)
- **Citizens:** happiness from supply with a fixed sum of points (`happiness_model`)
- **Windows:** own windows (`ui`), extra rows in building windows, reading and rearranging the game's windows (`on_window`)
- **Settings** in the game (F8) with a tab for every mod, data saved with the game, live console, automatic reload when a script changes

The full reference is in [`docs/WRSR_Lua_Docs.md`](docs/WRSR_Lua_Docs.md).

```lua
-- plugins/lua/mods/mymod/main.lua
on_month(function()
  if world.month == 12 then
    rule{ target = "price", resource = "clothes", mul = 1.5, days = 90 }
    notify("Winter", "Clothes are 50 % more expensive for 90 days")
  end
end)
```

## Folders

| Folder | Content |
|---|---|
| `src/` | `LuaApiWaR.dll`: core (`part_a.c`), Lua functions (`part_b.c`), windows (`ui.c`), needs (`needs.c`), happiness (`happy.c`), goods (`resadd.c`), Lua parts compiled into the DLL (`*.lua`), Lua 5.4.7 (`src/lua`, unchanged) |
| `window/` | `window.dll`: draws the windows; without it everything except windows works. It does not need Lua: other plugins can use it directly, see [`docs/window.md`](docs/window.md) |
| `examples/` | single scripts, complete mods (`examples/mods`), research (`examples/research`) |
| `docs/` | reference |
| `tools/` | scripts that make the workshop items for the examples from the models of your own game installation |

## Build

Needs [Zig](https://ziglang.org) as C compiler (`pip install ziglang`) and Python 3, on Linux or Windows (Git Bash).

```
./build.sh          # -> build/LuaApiWaR.dll, build/window.dll
```

## Install

Ready-made files: [releases](https://github.com/fefi-byte/soviet-republic-lua/releases). Unpack the archive, then see `INSTALL.txt`. If you built it yourself:

1. Copy `LuaApiWaR.dll` and `window.dll` to `tesmioloader/plugins/`, and set `LuaApiWaR=1` and `window=1` under `[plugins]` in `tesmioloader.ini`. Own goods also need `resources=1`.
2. Put scripts into `plugins/lua/`, mods into `plugins/lua/mods/<name>/main.lua`.
3. Messages and errors are in `tesmioloader.log`, prefix `lua`.

## Examples

| Example | Shows |
|---|---|
| `bad_harvest.lua` | a rule with a time limit |
| `education.lua`, `education_bonus.lua` | productivity by the education of the workers |
| `experience.lua` | yield that grows month by month, saved |
| `licence.lua` | a monthly fee, production stops without it |
| `research_labs.lua` | research that needs material |
| `electronics_leaps.lua` | technology leaps by research or year |
| `world_events.lua` | random world events with prices and production |
| `game_events.lua` | the game's own epidemics and price jumps under your rules |
| `long_game.lua` | slower aging, wear and prices, vehicle types for long games |
| `one_border_good.lua` | a good that only one border trades |
| `ui_demo.lua`, `ui_building_window.lua`, `ui_replace_text.lua` | own windows, rows in building windows, replaced texts |
| `research/example.lua` | own research |
| `mods/example_mod` | structure of a mod: settings, several files, own research |
| `mods/furniture` | a complete own need: good, pictures, shop, settings |
| `mods/books` | the shortest own need |
| `mods/supply` | happiness by supply (`happiness_model`) |
| `mods/weather` | rain, snow, snowstorm and temperature from the settings window |
| `mods/waterworks` | a treatment plant that supplies the buildings around it (`water_supply`) |
| `mods/rearrange_windows` | rearranging a window of the game |

The free small waterworks (pump, treatment and distribution in one building, for `mods/waterworks`) has its own model, made by `tools/starter_models.py`; `tools/starter_buildings.py` builds the workshop item without the game (needs `pip install numpy`). The furniture factory and shop for `mods/furniture` are made from models of the game and are therefore not in this repo; build them from your own installation:

```
python3 tools/furniture_buildings.py "<game folder>" "<game folder>/media_soviet/workshop_wip"
```

(needs `pip install pillow`)

## W&R++

W&R++ is a set of mods for this plugin. Service vehicles (`service_*`) and the control of the mod Exhaust Filters are part of the plugin (`src/filter_workshop.c`).

## Licence

GPL-3.0 (see `LICENSE`), because it is built against the header of TesmioLoader (`tesmio_api.h`, GPL-3.0). Lua in `src/lua` is under the MIT licence, see the end of `src/lua/lua.h`.
