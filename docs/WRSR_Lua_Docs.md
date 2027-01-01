# WRSR Lua - Reference

Lua 5.4 for Workers & Resources: Soviet Republic 1.2.0.9, as the TesmioLoader plugin `LuaApiWaR` (version 0.19.2).

**New here?** [Getting started](Getting_Started.md) leads from the first line to a complete mod, the [Cookbook](Cookbook.md) has short scripts for "I want to ...". What can go wrong: [Known trouble](../README.md#known-trouble). Looking for one function: [A to Z](#16-all-functions-from-a-to-z).

## Contents

- **1** [Setup](#1-setup)
- **2** [How it works](#2-how-it-works)
- **3** [Scripts and events](#3-scripts-and-events)
  - 3.1 [Your own mod](#31-your-own-mod)
  - 3.2 [Mods in the Steam workshop](#32-mods-in-the-steam-workshop)
  - 3.3 [Settings window (F8)](#33-settings-window-f8)
  - 3.4 [Keys](#34-keys)
- **4** [Rules](#4-rules)
  - 4.1 [Targets](#41-targets)
  - 4.2 [Selection](#42-selection)
  - 4.3 [Change](#43-change)
  - 4.4 [Duration and saving](#44-duration-and-saving)
  - 4.5 [Mass cap](#45-mass-cap)
  - 4.6 [Tags](#46-tags)
  - 4.7 [When do changes apply?](#47-when-do-changes-apply)
- **5** [Reading the game](#5-reading-the-game)
  - 5.1 [`world`](#51-world)
  - 5.2 [Buildings](#52-buildings)
  - 5.3 [Goods](#53-goods)
  - 5.4 [Statistics](#54-statistics)
  - 5.5 [Research](#55-research)
  - 5.6 [Loans and texts](#56-loans-and-texts)
- **6** [Actions](#6-actions)
- **7** [Saving with the game](#7-saving-with-the-game)
- **8** [Your own content](#8-your-own-content)
  - 8.1 [Goods (`resource_add`)](#81-goods-resource_add)
  - 8.2 [Needs of the citizens (`need_add`)](#82-needs-of-the-citizens-need_add)
  - 8.3 [Research (`research_add`)](#83-research-research_add)
  - 8.4 [Buildings and vehicles](#84-buildings-and-vehicles)
- **9** [Production and supply](#9-production-and-supply)
  - 9.1 [Several lines in one factory (`factory_lines`)](#91-several-lines-in-one-factory-factory_lines)
  - 9.2 [Construction kits (`construction_kit`)](#92-construction-kits-construction_kit)
  - 9.3 [Containers (`container_orders`, `container_supply`)](#93-containers-container_orders-container_supply)
  - 9.4 [Waterworks without pipes (`water_supply`)](#94-waterworks-without-pipes-water_supply)
  - 9.5 [Service vehicles (`service_*`)](#95-service-vehicles-service_)
- **10** [The game's own numbers](#10-the-games-own-numbers)
  - 10.1 [Single numbers (`game_value`)](#101-single-numbers-game_value)
  - 10.2 [Happiness by supply (`happiness_model`)](#102-happiness-by-supply-happiness_model)
  - 10.3 [Vehicle types (`vehicle_set`)](#103-vehicle-types-vehicle_set)
  - 10.4 [Events of the game](#104-events-of-the-game)
  - 10.5 [Weather](#105-weather)
  - 10.6 [Calendar](#106-calendar)
  - 10.7 [Research and labs](#107-research-and-labs)
  - 10.8 [Bugs of the game that are fixed](#108-bugs-of-the-game-that-are-fixed)
- **11** [Windows](#11-windows)
  - 11.1 [Your own windows (`ui.window`)](#111-your-own-windows-uiwindow)
  - 11.2 [Rows in building windows](#112-rows-in-building-windows)
  - 11.3 [Replace texts of the game](#113-replace-texts-of-the-game)
  - 11.4 [Read and rearrange the game's own windows](#114-read-and-rearrange-the-games-own-windows)
- **12** [Console and testing](#12-console-and-testing)
  - 12.1 [Console](#121-console)
  - 12.2 [For tests only](#122-for-tests-only)
- **13** [Limits](#13-limits)
  - 13.1 [Performance](#131-performance)
  - 13.2 [What has been tested](#132-what-has-been-tested)
- **14** [Examples](#14-examples)
- **15** [Building kinds](#15-building-kinds)
- **16** [All functions from A to Z](#16-all-functions-from-a-to-z)

---

## 1. Setup

| File / folder | Purpose |
|---|---|
| `tesmioloader/plugins/LuaApiWaR.dll` | the plugin |
| `tesmioloader.ini` → `[plugins] LuaApiWaR=1` (and `window=1`) | switch it on |
| `plugins/lua.ini` (optional) | `[lua] time_limit_ms = 200` |
| `plugins/lua/*.lua` | your scripts; run in alphabetical order whenever a save is loaded |
| `plugins/lua/examples/` | examples, **not** loaded automatically |
| `plugins/lua/console/` | live console ([12.1](#121-console)) |

Messages and errors go to `tesmioloader.log`, prefix `lua`.

`plugins/lua` is always the one in the folder of the TesmioLoader, also when the plugin itself comes from a workshop item.

**Coming from 0.9 or older:** `lua.dll` is now `LuaApiWaR.dll`, `fenster.dll` is now `window.dll`. Delete the two old files; as long as they are there, they run and the new ones stay off. The folder `plugins/lua`, scripts and saves stay as they are.

A mod that needs a certain version asks for it at the top of `main.lua`:

```lua
if not (api_version and api_version("0.19")) then
  on_load(function() notify("My mod", "Please update the Lua API (0.19 or newer).") end)
  return
end
```

`api_version("0.19")` is true from this version on, `api_version()` returns the version as text.

## 2. How it works

```
Lua scripts   ->   Lua API   ->   C core (LuaApiWaR.dll)   ->   game
```

- **Lua decides *what* applies**: rules, numbers, decisions. Lua only runs on events (day, month, year, load, …) and in the console.
- **C applies it**: in every production step, for every building, from a cache. Lua is never called per building or per tick.
- On every load a fresh Lua state is created: saved data is restored → scripts run → `on_load`.

## 3. Scripts and events

A script runs once from top to bottom when a save is loaded. It creates rules and registers functions for events:

| Function | Called |
|---|---|
| `on_load(fn)` | after a save was loaded and all scripts ran |
| `on_day(fn)` | on every new game day |
| `on_month(fn)`, `on_year(fn)` | on a change of the month or year (after `on_day`) |
| `on_building_built(fn(building))` | when a building is finished (free ones: when placed; checked about once per second) |
| `on_construction_started(fn(building))` | when a building site is placed. Sites that were already in the save are not reported |
| `on_research_done(fn(research))` | when a research reaches 100 % |
| `on_game_event(fn(event))` | before an epidemic, a price jump or an earthquake of the game begins; can change or refuse it ([10.4](#104-events-of-the-game)) |
| `on_weather(fn(event))` | when rain or snow begins or ends ([10.5](#105-weather)) |
| `on_day_length(fn)` | `world.day_length` is known after loading (about a second later) or has changed ([10.6](#106-calendar)) |
| `on_building_window(fn(building, win))` | when the window of a building opens ([11.2](#112-rows-in-building-windows)) |
| `on_window(name, fn(win))` | when a panel of the left bar opens ([11.4](#114-read-and-rearrange-the-games-own-windows)) |
| `on_key(key, fn)` | when a key is pressed ([3.4](#34-keys)) |

```lua
on_month(function()
  print("New month:", world.month, world.year)
end)
```

- Every call is protected: an error goes to the log, the game keeps running.
- Time limit: one call may take at most `time_limit_ms` (default 200 ms), then it is aborted.
- A `pcall` in the script does not extend the time limit: once it is exceeded, the whole call ends.
- Lua libraries: `string`, `table`, `math`, `utf8`, `coroutine`. Not available: `io`, `os`, `debug`, `require`, `dofile`, `loadfile`, `string.dump`, `__gc` in metatables. `load` only takes text, no bytecode.

### 3.1 Your own mod

One folder per mod, nothing gets mixed up:

```
plugins/lua/mods/my_mod/main.lua          runs after the scripts in plugins/lua
plugins/lua/mods/my_mod/anything.lua      more files, loaded with include("anything")
plugins/lua/mods/my_mod/research/*.lua    own researches (section 8.3)
plugins/lua/mods/my_mod/resources/*.lua   own goods (section 8.1)
plugins/lua/mods/my_mod/media_soviet/...  own pictures and models (.png .dds .nmf .mtl), used when the game does not find the file
plugins/lua/mods/my_mod/media_soviet/research/research.ini   a whole research tree of your own instead of that of the game (only one mod)
```

- Folder name: letters, digits, `_` and `-`. A `_` at the beginning switches the mod off.
- Without a `main.lua` the folder is ignored, its goods and researches too. One line with a comment is enough.
- Every mod has its own global names and its own `data` (saved with the game). Everything from this documentation is available as usual.
- `include("file")` runs another file of the mod once and returns what it returns. `MOD` is the folder name, `log` and `print` add it to the line.
- What `main.lua` returns is available to later mods as `mods.my_mod` (mods run in alphabetical order).
- Saving a file reloads all scripts after about a second. New researches appear when a save is loaded.

Complete example: `examples/mods/example_mod`.

### 3.2 Mods in the Steam workshop

A workshop item has the usual layout of the game; the Lua mod is an additional folder in it. Nothing is copied: the game loads the buildings, the Lua API runs the scripts from there.

```
<item>/workshopconfig.ini         $ITEM_TYPE WORKSHOP_ITEMTYPE_BUILDING, one line $OBJECT_BUILDING per building folder
<item>/previewimage.png
<item>/my_building/building.ini, renderconfig.ini, model ...
<item>/plugins/lua/mods/my_mod/main.lua ...
```

- Without buildings the item is of the type `WORKSHOP_ITEMTYPE_SCRIPT`. Name the Lua API as a required item.
- **Before it is published** the item lies in `media_soviet/workshop_wip/<number>/`, like any item of your own; the Lua API looks there too. The game itself asks Steam for the subscribed items: buildings of an item copied by hand into `workshop/content/784150` are not loaded.
- The number of the item is part of the type name of a building (`3856890137/my_building`), also in saves. Scripts use the end only: `type = "my_building"`, `water_supply{ type = "/my_building" }`, `research_only("wr_", "/my_lab")`, `show_storage("/my_lab|/my_second_lab")`.
- A mod of the same name in `tesmioloader/plugins/lua/mods` goes first, then `workshop_wip`, then the subscribed items.
- Players switch a single mod off in `plugins/lua.ini`: `[mods]`, `my_mod = 0`.

### 3.3 Settings window (F8)

The key can be changed in `lua.ini`: `[lua] settings_key=F8`.

Every mod with a `settings{}` has its own tab in the window. Only the entries of this mod are on it.

```lua
S = settings{ title = "My mod",                                                                 -- text of the tab
  { heading = "Prices" },
  { id = "events", title = "Random events", default = true },                                   -- switch
  { id = "price",  title = "Extra price", default = 50, min = 0, max = 200, step = 10, unit = "%" },   -- number
  { id = "level",  title = "Level", choices = { "easy", "hard" }, names = { "Easy", "Hard" }, default = "easy" },
  { text = function() return "Trucks sold: " .. (data.sold or 0) end },                         -- line of text
  { button = "Open my window", on_click = function() show_my_window() end },
}
if S.events then ... end          -- S.<id> is always the current value
```

| Entry | Meaning |
|---|---|
| `id`, `title`, `default` ... | a value, saved with the game. `on_change = function(value) end` runs when the player changes it, `help` is a small line below |
| `heading` | heading between the entries |
| `text` | a line of up to 90 characters, or a function that returns it: called when the page is drawn, after a button and once a day. `color = "#B02020"` |
| `button`, `on_click` | does something at once; also with `help` |

- `title`, `help`, `unit`, `names`, `heading`, `text` and `button` may be `{ de = "...", en = "..." }`. One `settings{}` per mod; a page that is too long gets a button "Next".
- **Several folders, one tab**: `settings{ tab = "my_main_mod", title = "Part two", ... }` puts the entries below those of the mod `my_main_mod`. Without that mod they get a tab of their own.
- `ui.open_settings()` opens and closes the window, `ui.open_settings("my_mod")` opens the tab of this mod.

![Settings window with one tab per mod](images/settings.png)

This tab is from `examples/tutorial/factory_of_the_month`.

### 3.4 Keys

`on_key("F6", function() ... end)` - F1-F12, A-Z, 0-9, SPACE, TAB, HOME, END, INSERT, DELETE, PAGEUP, PAGEDOWN, only while the game is in front. The game uses F1-F4, F7 (frames per second) and F11, F8 opens the settings; free are F5, F6, F9, F10 and F12; letters also react while the player types a name.

## 4. Rules

```lua
local id = rule{ target = ..., <selection>, <change>, days = ..., source = "...", save = ... }
remove(id)        -- end a rule
rules()           -- list of all active rules
factors(b)        -- what the rules currently do to building b
```

`factors(b).sources` lists the factor on productivity by `source` of the rules, `factors(b).education` the average education they were chosen by (it is looked at once per 60 units of game time; `b.education` is the value of this moment). `factors(b).details` is the list of every single factor: `{ target, source, mul, resource }`.

**Examples:**

```lua
rule{ target = "productivity", type = "fabric_factory", mul = 1.25, source = "New looms" }                    -- one type of factory
rule{ target = "input", resource = "eletric", kind = 6, mul = 0.8, source = "Saving power" }                  -- all factories: less electricity
rule{ target = "price", resource = "steel", currency = "rub", set = 900, source = "State contract" }          -- a fixed price
rule{ target = "living_quality", kind = 2, area = "St.Anton", add = 0.05, source = "Green city" }             -- the flats of one city
rule{ target = "production", kind = 6, resource = "alcohol", set = 0, days = 30, source = "Dry month" }       -- stop, for 30 days
```

### 4.1 Targets

| target | Acts on |
|---|---|
| `productivity` | productivity (0..1, as in the window). Every building with workers |
| `production` | `set = 0` stops a factory (rate 0, workers stay) |
| `output`, `input` | amounts of the recipe (tonnes per day at 100 %) |
| `price` | market price of this good only. `set` fixes the price, factors of other rules do not change it |
| `base_price` | base price, runs through every production chain. Only raw goods have one (oil, raw iron, bauxite, wood, ...); made goods have 0. Crops are priced by a special rule and ignore it |
| `inflation` | how strongly the game moves base prices (drift, random walk, trade balance), every 4 to 5 days: `mul = 2` doubles each move, `set = 0` freezes, `mul = -1` reverses. At most x2 / x0.5 each time |
| `living_quality` | living quality of a building. In homes it caps happiness at quality x 1.5 / 1.2 / 1.0 by the setting "citizens' reactions". Read it with `b.living_quality`, the value without rules with `b.living_quality_base` |
| `machine_wear`, `building_wear` | how fast machines or the building wear out (factor) |
| `research` | research progress gained per day |
| `customs` | `set = 0` closes a customs house |
| `status_text` | replaces "no problems" in the building window with `text` |

`production`, `output` and `input` work in **factories** (building kind 6). `customs` is experimental: the customs house stops working, but not every kind of trade has been watched.

### 4.2 Selection

All fields are optional. With several all of them must match.

| Field | Meaning |
|---|---|
| `resource = "fabric"` | `output`/`input`: only this resource of the recipe; `base_price`/`price`: this resource; others: buildings that produce it |
| `type = "fabric_factory"` | building type; `"licence_factory"` also matches `"9100000610/licence_factory"`, and so does `"/licence_factory"` |
| `kind = 6` | building kind ([15](#15-building-kinds)) |
| `building = "Building 279"` | buildings with this name (names are not unique!) – or a key `"type@x,z"` (from `b.key`) for exactly one building |
| `education_below = 1` | average education of the workers present below 1 |
| `education_min = 2` | average education at least 2 |
| `area = "St.Anton"` or `area = b.area_key` | only buildings of this city/area. Use the key: players can rename areas |
| `border = "west"` / `"east"` | customs houses of that border |
| `currency = "rub"` / `"usd"` | prices: only this currency (default both) |
| `tag = "full_shift"` | buildings with this tag ([4.6](#46-tags)) |
| `research = "steel_production"` | research: only this research |
| `category = 2` | research: only this category |

For `research`, the building selections (`type`, `kind`, `building`, education) refer to the building doing the research.

### 4.3 Change

| Field | Effect |
|---|---|
| `mul = 0.5` | factor |
| `add = 2` | addition (after the factor) |
| `set = 10` | fixed value (replaces everything before) |
| `text = "..."` | `status_text` only |

Several matching rules are applied in the order they were created; factors multiply (×0.7 and ×0.8 → ×0.56).

### 4.4 Duration and saving

| Field | Effect |
|---|---|
| `days = 365` | the rule works for 365 game days, today included |
| `save = true` | the rule is saved with the game |

Without `save`, a rule is **only saved if it has a duration**. Rules a script creates itself while loading should not be saved – otherwise they exist twice after the next load.

### 4.5 Mass cap

Always on.

After all `output`/`input` rules a factory may not put out more tonnes than it takes in. Electricity and heat do not count. Recipes that already put out more than they take in in the original game keep their original ratio – the rules just cannot push them further. If the rules would exceed the limit, the inputs are raised until it fits exactly. `mass_cap(false)` switches it off until the next script reload; `debug_counts().mass_capped` counts the capped factory steps. `mass_cap(true, 0.9)`: the output may be at most 0.9 times the input.

### 4.6 Tags

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

- `building_tag(b, "name", true|false)` tags a building, `building_tag(b, "name")` asks for it, `tag_count("name")` counts, `tag_prune()` drops tags of demolished buildings (call it daily). Up to 32 names.
- A rule with `tag = "name"` acts on every tagged building: one rule per effect instead of one rule per building.
- Tags are not saved and are cleared when scripts reload. Set them again in `on_load`.

```lua
rule{ target = "productivity", tag = "full_shift", mul = 1.1, source = "Full shift" }
on_day(function()
  for _, b in ipairs(buildings{ kind = 6 }) do building_tag(b, "full_shift", b.workers >= b.workers_needed) end
end)
```

### 4.7 When do changes apply?

At the next production step. The cache is rebuilt on every rule change, on every new game day and after 60 units of game time (so the workforce's education is updated daily, also with longer calendar days).

## 5. Reading the game

### 5.1 `world`

| Field | Meaning |
|---|---|
| `world.year`, `world.month` (1–12), `world.day` (1–365) | date |
| `world.date` | running day number (year × 365 + day), for comparisons |
| `world.citizens` | inhabitants with their children, without tourists. Counted by the game every few seconds, 0 right after loading |
| `world.usd`, `world.rub` | balances |
| `world.building_count`, `world.citizen_count` | counts |
| `world.day_length` | how many times as long as in the original game a calendar day is ([10.6](#106-calendar)) |
| `world.settings` | game settings: `realistic`, `research`, `traffic` (0/1) and `electricity_level`, `water_management`, `waste_management`, `maintenance`, `seasons`, `day_night`, `worker_demands_level`, `events`, `fires`, `pollution`, `vehicle_lock`, `education_level`, `crime` (0 = off, higher = level). The names are those of the game's script language |

### 5.2 Buildings

```lua
local list = buildings{ type = "fabric_factory" }   -- also: kind =, resource =, name =, border =
local c = buildings{ kind = 6, area = "St.Anton" }     -- factories of one city/area
local b = building("Building 279")                   -- by name (first match) or by key "type@x,z"
```

| Field | Meaning |
|---|---|
| `b.name`, `b.type`, `b.kind` | name, type name, building kind |
| `b.key` | stable key (type@position), survives save/load |
| `b.productivity` | current rate 0..1 |
| `b.efficiency` | average of the last 10 steps (shown in the window) |
| `b.area`, `b.area_key` | name of the city/area it belongs to, and its key (position, survives save/load and renaming) |
| `b.under_construction` | still a building site |
| `b.demolished` | the order to demolish it has been given |
| `b.workers`, `b.worker_limit`, `b.professional_limit` | workers present, sliders for workers and professionals |
| `b.workers_needed`, `b.professionals_needed` | values of the building type |
| `b.education` | average education of the workers present (0..3) |
| `b.building_wear` | building wear 0..1 |
| `b.machine_wear` | as shown in the window, 0..1; `b.machine_life` = remaining machine life |
| `b.border` | `"west"` / `"east"` for customs houses |
| `b.storage` | table resource → tonnes |
| `b.storages` | list of the building's storages: `{ capacity, used, goods = { resource = t } }` |
| `b.output`, `b.input` | recipe of the type (t/day at 100 %) |
| `b.x`, `b.z` | position |
| `b.display` | name as in the game's window |
| `b.work_area` | working range of an office in metres, set by the player |
| `b.connected`, `b.connected_storage` | buildings joined to `b` by a finished factory connection from which `b` may take (one-way connections count), and the goods in them without their import storages |
| `b.data` | own table for this building, saved with the game |

**Names are not unique:** several buildings can be called “Building 279”, and the game renumbers them on load. Use `b.key` for anything that must stick to one building.

```lua
for _, b in ipairs(buildings{ kind = 6 }) do                                   -- all factories
  if b.workers == 0 and not b.under_construction then log(b.display .. " in " .. b.area .. " is empty") end
  if (b.storage.steel or 0) > 10 then log(b.display .. " has more than 10 t of steel") end
end
```

A building object checks on every access that the building still exists (error “building no longer exists”).

`building_types("pattern")` lists the names of all loaded building types that contain the pattern, `areas()` all cities and areas: `{ key, name, x, z, buildings }`.

### 5.3 Goods

```lua
resource("steel")  --> { name, title, price_usd, price_rub, list_usd, list_rub, base_usd, base_rub }
resources()        --> list of all names
produced("fabric") --> tonnes made by all factories since the save was loaded
produced()         --> { fabric = 12.5, ... }
consumed(b)        --> { steel = 3.2, ... } tonnes this building has used up since the save was loaded
```

`title` is the name in the language of the player, `list_*` the price list in the window of the customs house. The names come from the game, spelling mistakes included: `eletric`, `eletronics`.

### 5.4 Statistics

```lua
stats(30) --> { days, born, dead, escaped, immigrants_soviet, immigrants_africa,
                vehicles_import_usd, vehicles_import_rub, vehicles_export_usd, vehicles_export_rub,
                produced = { fabric = 175.9, ... } }   -- sums over the last N days of the game's own statistics (today included)
```

`stats(30, 1)` leaves out today. `citizens_status_avg(index)` returns average and number of the citizens, `index` as in `citizens_status_add` ([6](#6-actions)).

### 5.5 Research

```lua
research("steel_production") --> { name, progress (0..1), cost, category, year, building }
research_list()              --> list of all research
research_set("refinery_project", 1) --> true if found; sets the progress (0 to 1, 1 = done)
```

Setting a research to 1 unlocks what it unlocks (buildings, production) at the next game tick – confirmed with the refinery in a 1970 game. The game keeps an unlock once it has seen it: setting the progress back to 0 does not lock the building again in the running game.

### 5.6 Loans and texts

```lua
loans() --> list of { interest, penalty_interest, currency, days_left, duration, amount, debt, paid }
```

`game_text(id)` returns a text of the game in the current language.

## 6. Actions

From events, callbacks and the console, also while the game is paused:

| Function | Effect |
|---|---|
| `notify(title, text, picture)` | message in the top bar; `picture` optional, e.g. `"notification/gov_industry.png"` |
| `log(text)` | a line in `tesmioloader.log`. `print(...)` does the same, in the console it is the answer |
| `book{ usd = -100000, rub = 0, category = "vehicle_import" }` | changes the money; with `category` also in the finance statistics. Known: `vehicle_import`, `vehicle_export` |
| `take(b, { steel = 0.1, chemicals = 0.05 })` | takes from the storage of the building, all or nothing; returns `true` or `false` |
| `put(b, { fabric = 1 })` | puts into the storage, up to its capacity; returns what did not fit |
| `take_connected(b, { steel = 2 })` | takes up to that much from the buildings in `b.connected`, returns what was really taken |
| `change_base_price{ resource = "plants", mul = 1.15, currency = "rub" }` | **permanent** change of a base price (without `resource` all); for inflation or a currency reform |
| `customs_only("special_parts", "west")` | the good is only traded at this border (`"west"`, `"east"`, `"both"` = everywhere, `nil` takes it back); trucks skip it at the other one. `customs_stats()` counts what was changed |
| `citizens_status_add(index, delta [, min, max])` | changes a value of every resident: 0 happiness, 1 food, 2 health, 3 loyalty, 4 alcohol, 5 culture, 6 sport, 7 religion, 8 clothes, 9 electronics (level 0..3: radio, TV, computer); returns the number of citizens |
| `uneducated_work(on [, min_age = 16])` | citizens with education 0 from this age on look for work; normally they only look for a school. Off again on every reload until a script switches it on |

```lua
on_building_window(function(b, win)                          -- a button that sells 1 t of steel from this building
  if (b.storage.steel or 0) < 1 then return end
  win:button{ text = "Sell 1 t of steel", w = 200, on_click = function()
    if take(b, { steel = 1 }) then
      book{ rub = resource("steel").price_rub }
      notify("Sold", "1 t of steel for " .. math.floor(resource("steel").price_rub) .. " roubles.")
    end
  end }
end)
```

## 7. Saving with the game

- `data` is a table for the whole republic, `b.data` one per building.
- Content: numbers, strings, booleans and tables of those (no functions, no building objects).
- When the game saves (autosave too), the plugin writes `lua.save.lua` into the save folder (`media_soviet/save/<name>/`), together with every rule with `save = true` or a duration. Compressed saves (`.zip`) contain the file as well.
- Tables are written by value. A reference from a table back to itself or to a table around it becomes `nil` (the log says so). More than 64 MB are not saved.
- On load the file of the loaded save is read. Without it, the data starts empty.
- A save loaded without the plugin simply ignores the file.

```lua
data.experience = data.experience or {}
data.experience.fabric = (data.experience.fabric or 0) + 1
```

## 8. Your own content

### 8.1 Goods (`resource_add`)

One file per good in `plugins/lua/resources/` or `plugins/lua/mods/<mod>/resources/`. Needs `resources.dll` (`resources=1` in tesmioloader.ini). `resources.ini` stays untouched.

```lua
-- mods/books/resources/books.lua
resource_add{
  name  = "books",                              -- small letters, digits, _ ; used in building.ini and in all Lua commands
  title = { de = "Bücher", en = "Books" },
  like  = "eletronics",                           -- copy this good of the game (transport, storage size, market) ...
  -- transport = "covered",                       -- ... or build one from scratch: covered, open, gravel, oil, cement, cooler, livestock, concrete, general, nuclear1, nuclear2
  kind  = "consumer",                             -- a label, see below
  price = { rub = 900, usd = 300 },               -- only for goods nobody produces; otherwise the game calculates the price from the recipe
}
```

| Field | What |
|---|---|
| `kind` | group of the good: `raw`, `goods`, `consumer` (food, clothes), `parts` (components), `electronics`. The game hardly uses it, it does not make citizens buy the good (that is `need_add`) and does not change the transport. Other mods can read it with `resource_added()` |
| `icon` | good of the game whose picture is used while there is none of your own. Own picture: 48 x 48 PNG `media_soviet/resources/<name>.png` in the mod folder |
| `customs` | `"both"` (default), `"west"`, `"east"`, or `false` = do not touch the customs houses |
| `cargo` | `"none"`, `"open"`, `"bulk"`, `"auto"`; own models of the load, see the TesmioLoader documentation of resources.ini |
| `fields` | any further line of a `[custom:]` section, e.g. `{ family = "none" }` |

- The file runs twice: when the game starts (the good is created) and after loading (name, customs, price). Put nothing else into it. **New or changed goods need a restart of the game.**
- **What is still missing:** the two lines of `need_add` and `resource_add` make the good, its price, the demand and everything in the windows. Somebody has to sell it: `$PRODUCTION books 0.01` and `$CONSUMPTION` in the building.ini of a factory, `$STORAGE_SPECIAL RESOURCE_TRANSPORT_COVERED 30 books` for a shelf in a shop of your own. The shops of the game have no shelf for it.
- Older saves work with new goods, also when their order changes. A save made with the good needs it from then on: without it the game crashes while loading. LuaApiWaR.dll says so beforehand and names the missing goods.
- A good that is also in `resources.ini` is taken from there.
- In a save from before the good existed the price list of the trade window shows 0 until the next day begins: it shows the prices of the daily statistics. The price itself is right at once.

**How much fits in?** (Tried by Claude only.) Goods are counted in tonnes only. What differs is how many tonnes fit into one unit of space: `fields = { class = "covered, 0.6" }` (way of transport, tonnes per unit). It counts for storages, trucks, wagons and containers: a warehouse with 100 units holds 60 t of this good.

| Tonnes per unit | Goods of the game |
|---|---|
| 0.25 to 0.35 | plastics, chemicals, electronics |
| 0.5 | food, clothes, alcohol, meat |
| 0.7 to 0.8 | fabric, crops |
| 1 | steel, wood, coal, oil |

More than 1 works, but then a truck carries more than its payload. How much a citizen buys at once is `amount` in `need_add`, in tonnes.

**From scratch, without `like`** (tried by Claude only): give `transport` instead, the rest is the same. The good gets the usual figures of the game for this way of transport (storage takes 0.5 t per unit for covered, electronics 0.35) and a neutral market. `icon` borrows a picture as long as there is none of your own.

```lua
resource_add{
  name = "books", title = { de = "Bücher", en = "Books" },
  transport = "covered", kind = "consumer", icon = "fabric",
  price = { rub = 900, usd = 300 },
  fields = { class = "general" },             -- cable cars too
}
```

`resource_added()` returns all goods made this way, also those of other mods: a list of `{ name = "books", kind = "consumer", title = { de = ..., en = ... } }`. With it a mod can treat them like the goods of the game, for example every consumer good.

### 8.2 Needs of the citizens (`need_add`)

A good that citizens buy, with its own level per citizen. The game treats it like clothes: it is on the citizen's shopping list, any shop that has the good on its shelf sells it, its purchase is listed under "Current demands" in the citizen window. (The line "... were unable to get ..." in the residential building only exists for food, in the original too.)

```lua
need_add{
  id = "furniture",  resource = "furniture",                     -- the good must exist (resources.ini or a good of the game)
  title = { de = "Möbel", en = "Furniture" },  icon = "editor/status_furniture.png",   -- PNG 100 x 100 in media_soviet (vfs)
  missing = { de = "Keine Möbel bekommen", en = "Unable to get furniture" },         -- line in the list "Reasons for decrease"; without it one is made from the title
  amount = 0.020,       -- tonnes per purchase and adult, +25 % for each child
  gain   = 0.5,         -- one purchase raises the level by this much (level 0..1)
  decay  = 0.007,       -- loss per round (3.6 days)
  want   = 0.7,         -- below this level the citizen goes shopping ...
  chance = 0.35,        -- ... with this probability per round
  start  = 0.6,         -- level of citizens without one (random +-0.15)
  low    = 0.3,         -- below this level happiness drops ...
  weight = 1,           -- share of the comfort points, only with happiness_model (section 10.2)
  living_quality = { -0.05, 0.10 },   -- living quality of the home by the average level of its residents: empty -5 %, level 0.5 unchanged, full +10 %
  unhappy = 0.012,      -- ... by up to this much per round (times the "citizens' reactions" setting: 0.5 / 1 / 1.3)
  effects = { happiness = { 0.05, 0.004 } },               -- { gain on a purchase, loss on a failed trip }; happiness, food, health, loyalty,
}                                                          -- alcohol, culture, sport, religion, clothes, electronics; at most 5
```

| Function | What |
|---|---|
| `need_add{...}` | registers the need; call it in every load (like rules, needs are not remembered). At most 6 needs, each with its own good |
| `need_set(id, {...})` | changes any of the fields while the game runs; `active = false` freezes the need and removes it from the windows |
| `need_info(id[, building])` | `level`, `citizens`, and since loading `wished`, `buyers`, `missed`, `full` (list already had 7 entries), `bought` (tonnes); `available` = the good exists. With a building: level of the people there and `living_quality`, the change by it (0.05 = +5 %) |
| `need_list()` | the active needs: list of `{ id, title, icon }` |

- **Shown by itself**, nothing to do in the script: citizen window, residential building, population overview, the happiness tooltip in the top bar (value, and trips in vain of today and yesterday under "Reasons for decrease") and the window "Show overlays": level per home under the preferences of the citizens, stock of the shops under the access to goods (the overlays were tried by Claude only).
- Levels are saved as `needs.bin` in the save folder. Children take over the level of their parents. Tourists, prisoners and orphans have no need of their own.
- A shop needs a shelf for the good: `$STORAGE_SPECIAL RESOURCE_TRANSPORT_COVERED 30 furniture` in the building.ini of a `$TYPE_SHOP`.
- Create the good itself with `resource_add` ([8.1](#81-goods-resource_add)).
- Example: `examples/mods/books`. Factory and shop are workshop buildings of your own, they are not part of the API.

### 8.3 Research (`research_add`)

Put a file into `plugins/lua/research/` (any name ending in `.lua`). Several mods can bring their own files, nothing is overwritten.

```lua
research_add{
  name        = "my_rolling_mill",          -- letters, digits, _ ; must be unique
  title       = { de = "Neue Walztechnik", en = "New rolling technology" },   -- or just "text"
  description = { de = "+5 % Stahl.", en = "+5 % steel." },
  category    = "technical",                -- technical, medical, soviet, space
  cost        = 1500,                       -- workdays
  after       = "steel_production",         -- one name or a list; all of them must be finished
  material    = { steel = 60, mcomponents = 20 },   -- tonnes in total, used up while researching
  rules       = { target = "output", resource = "steel", mul = 1.05 },        -- one rule or a list
}
```

Only `name`, `title` and `cost` are required.

| Field | Meaning |
|---|---|
| `year` | not available before this year |
| `place` | `"academy"`, or the beginning of a building type such as `"university_technical"`. Default: universities; with `material` the academy, because universities have no storage. The academy is a workshop building (9100000700) that is **not** part of this plugin: without it give your own research building with storage in `place`, otherwise no building offers the research (the log says so) |
| `unlocks` | `"workshop number/folder"` of a building (or a list) that stays locked until the research is done |
| `icon` | name of another research whose picture is used. Your own picture: `media_soviet/research/<name>.png` in the vfs folder |
| `active` | function: runs when the research is finished and again after every loading (for effects) |
| `done` | function: runs once at the moment it is finished (for messages, rewards) |

- The files run twice: once while the game builds the research tree (only `research_add`, `log` and basic Lua exist there, no buildings, no `on_day`), and again after loading. Put everything else into `active` / `done`, or behind `if WR_LIVE then ... end`.
- New or changed researches appear when a save is loaded. Mistakes are written to `tesmioloader.log` (prefix `lua  research`), only the faulty entry is skipped.
- The game gets a merged copy (`plugins/lua/research/_merged.ini`), the original `research.ini` is never changed. Do not rename a research later: saves remember the progress by name.
- Example: `examples/research/example.lua`.
- Order, material and labs for researches that are in a `research.ini`: [10.7](#107-research-and-labs).

### 8.4 Buildings and vehicles

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

Buildings and vehicles come from a workshop item ([3.2](#32-mods-in-the-steam-workshop)). These calls help with what their `.ini` files cannot do. `type` is always the end of the type name, so the number of the item does not matter. Call them in every load.

| Call | What it does |
|---|---|
| `building_title("/my_hut", "Holzhaus")`, `vehicle_title("/my_truck", "Lastwagen")` | name in the language of the player. `$NAME_STR` knows one language only: put the English name there. Returns the number of types |
| `research_free("/my_factory" [, research])` | the building does not wait for a research of the game, see below |
| `cesspit{ type = "/my_hut" }` | needs no sewer, its waste water seeps away. It still needs fresh water. At most 8 types |
| `show_storage("/my_lab")` | shows the storages of a research building in its window |
| `hide_city_stats("/my_hall")` | a town hall of your own (kind 39) keeps staff and power in its window, but not the statistics |
| `factory_lines`, `construction_kit`, `water_supply`, `service_register` | see [chapter 9](#9-production-and-supply) |

**A building of yours is locked although you never asked for it?** The game ties buildings to a research by what they do: everything that makes `mcomponents`, `chemicals`, `ecomponents` or `prefabpanels`, for example, and many kinds of buildings. `research_free("/my_factory")` takes your building out of these lists, `research_free("/my_factory", "engineering_init")` only out of this one. The call belongs into a file in `research/` ([8.3](#83-research-research_add)), not into `main.lua`.

**The other way round:** `unlocks` in `research_add`, or a line `$WR_UNLOCK_BUILDING <end of type name>` in a `research.ini`, locks your building until a research is done.

## 9. Production and supply

### 9.1 Several lines in one factory (`factory_lines`)

> **ATTENTION: still largely untested.** So far only Claude (AI) has tried parts of it in the game, I have not yet. Copy your save first.

For the game a factory is one recipe: if one raw material is missing, everything stops. With lines each product runs on its own, and you decide how the workers are shared out.

```lua
factory_lines{ type = "improvised_factory", lines = {                      -- tonnes per day with all workers on this line
  food    = { output = { food = 2.0 },    input = { plants = 8.0 } },
  fabric  = { output = { fabric = 0.8 },  input = { plants = 6.4 } },
  clothes = { output = { clothes = 0.4 }, input = { fabric = 1.2 } },
} }
on_load(function()
  for _, b in ipairs(buildings{ type = "improvised_factory" }) do line_shares(b, b.data.shares or { food = 0.6, fabric = 0.2, clothes = 0.2 }) end
end)
```

| Function | What |
|---|---|
| `factory_lines{ type =, lines = }` | lines of a factory type, in every load. Calling it again changes them, for example after a research; the shares stay. At most 32 lines, 6 goods each way |
| `line_shares(b, { food = 0.6 })` | shares of the workers. More than 1 in total is scaled down, the rest below 1 stands idle. Without shares the factory makes nothing. `line_shares(b)` returns them |
| `line_info(b)` | per line `share`, `rate` (productivity while it works), `state` (`"runs"`, `"missing"`, `"full"`, `"idle"`, `"off"`), `good` (what is missing or full), `output` and `input` in tonnes per day |

- Every good needs its line in the `building.ini` (`$PRODUCTION`, `$CONSUMPTION`) and a storage. The amounts there no longer count.
- What one line makes and another one uses moves from the export storage to the import storage by itself.
- The shares are not saved: keep them in `b.data`.
- Rules (`output`, `input`, `productivity`) and the mass cap work on top.
- The factory window shows only the goods of the lines in use, and only warns about those.
- Example with sliders: `examples/factory_lines.lua`.

### 9.2 Construction kits (`construction_kit`)

> **ATTENTION: still largely untested.** So far only Claude (AI) has tried parts of it in the game, I have not yet. Copy your save first.

Buildings that cannot be built without a kit: a crate somebody has to buy, store and drive to the site. The kit is an ordinary **vehicle** of your mod, not a good, so a save stays usable without the mod.

```lua
construction_kit{ type = "/my_hut", vehicle = "/my_kit" }                    -- one kit
construction_kit{ type = "/my_school", vehicle = "/my_kit", count = 2 }      -- two of them
```

| Field | Meaning |
|---|---|
| `type` | part of the name of the building type, `"=name"` for exactly one. The first rule that fits counts |
| `vehicle` | part of the name of the vehicle type, `"=name"` for exactly one |
| `count` | kits per building, 1 if not given, at most 20; 0 takes the rule back |
| `fetch` | `true` (as if not given): the offices get kits out of a storage by themselves; `"customs"`: out of a customs house too; `false`: no |

It returns `true`, or `nil` and the reason. Not saved: call it in the script, it runs again on loading. At most 32 rules.

**What happens**
1. The player buys kits at a customs house (in the list of the tower cranes). With `fetch = "customs"` that is all; otherwise an open truck moves them: *load vehicles* at the customs house, *unload vehicles* at a storage for vehicles or at a construction office.
2. Somebody places the building. Workers and material come as usual, but the work does not begin before all kits are there. Nothing is used up while it waits.
3. A construction office of this site brings a kit with one of its open trucks. If none of them has a spare one, it fetches the nearest one from a storage, straight to the site.
4. While kits are missing, no crane and no excavator is sent there. Other sites never get a kit.
5. The building is finished: its kits are gone.

`construction_kits(b)` returns `{ need =, there =, coming =, vehicle =, why = }` for a site that needs kits, otherwise `nil`. `why` says why a kit is missing (`nil` = all there or on the way):

| `why` | Meaning |
|---|---|
| `"no_office"` | no construction office is assigned to the site |
| `"no_kit"` | no kit is standing where it may be taken from (`fetch`) |
| `"no_truck"` | none of the offices has an open truck |
| `"truck_too_small"` | the open trucks of the offices cannot carry the kit, or no vehicles at all |
| `"by_hand"` | `fetch` is off and no office owns a kit |
| `"old_offices"` | an old save with the old construction offices, they fetch nothing |
| `"waiting"` | nothing is missing, the next truck without work takes it |

An office whose places for vehicles are all taken fetches a kit too, one with a free place comes first.

```lua
on_building_window(function(b, win)
  local k = construction_kits(b)
  if k and k.there < k.need then win:text{ text = "Waiting for kits: " .. k.there .. " of " .. k.need .. " here, " .. k.coming .. " on the way" } end
end)
```

**The vehicle** (`script.ini` of a workshop item of the type `WORKSHOP_ITEMTYPE_VEHICLE`):

```
$TYPE VEHICLETYPE_ROAD
$NAME_STR "Construction kit"
$COST_RUB 2600
$SKILL_CONSTRUCTION_CRANE 20
$MOVEMENT_SPEED 0
$MOVEMENT_POWER_KW 1
$MOVEMENT_EMPTY_WEIGHT 1.5
$AVAILABLE 1850 3000
```

The game works out the price from the material of the vehicle, not from `$COST_RUB`: `vehicle_set("/my_kit", { cost = 0.5 })` halves it.

**Keep the kit light.** A truck carries it if its payload times 1.1 is at least the weight of the kit, if its bed is big enough, and if it can carry vehicles at all (trucks with wooden sides often cannot). A kit of 4 t needs a truck for 3.7 t and more, a kit of 1.5 t also goes on the small trucks of the early years.

**The building** (`building.ini`): one phase that needs a crane, no groundworks, and one `$COST_WORK_VEHICLE_STATION` per kit.

```
$COST_WORK SOVIET_CONSTRUCTION_BOARDS_LAYING 1.0
$COST_WORK_BUILDING_ALL
$COST_WORK_VEHICLE_STATION 5.1 0 7.0 -6.3 0 7.0
$COST_RESOURCE workers 20
```

- A storage of your own needs no code: `$TYPE_STORAGE`, `$SUBTYPE_SPACE_FOR_VEHICLES`, `$STORAGE RESOURCE_TRANSPORT_VEHICLES 60`.
- The office needs an open truck of its own. A kit is counted as a vehicle of the office from the moment it is fetched until the building is finished, even if all places are taken.
- A kit replaces cranes and material, not the workers.
- Sites paid with money wait for their kits as well, and offices do not serve such sites. Offer these buildings for construction offices only.
- Old saves without the new logic of the construction offices: kits are not fetched from storages, bring them to the office.
- **Without the mod** the game deletes the kits, wherever they are, says so once and goes on. **Without the plugin** the buildings need no kits, and a kit works like a tower crane.

### 9.3 Containers (`container_orders`, `container_supply`)

> **ATTENTION: still largely untested.** So far only Claude (AI) has tried parts of it in the game, I have not yet. Copy your save first.

**The short way: no window of your own**

```lua
container_orders(true)        -- the player orders in the window of a distribution office, as for every other building
container_offices(true)       -- the offices carry full containers
```

In the window of a distribution office the player adds a customs house (*load*) and a container unloading facility (*unload*). With an open truck in the office the box of the facility now offers the goods that are sold in containers. **Ticked goods are bought** in full containers and brought until the *storage percent* are reached. Nothing ticked means everything that is sold in containers, as in the rest of the game. An office without an open truck buys nothing. If the player has set *Limit amount* for a good in the window of the facility, the percent count for that limit; without limits the goods share the warehouse; a limit of 0 % leaves a good out. Which currency is paid depends on the customs house the player has chosen. All of it is kept in the save by the game itself.

**The long way: orders of a script** (`container_supply`)

Keeps a container unloading facility supplied with a good: buys full containers at a customs house and lets the trucks of a distribution office bring them.

```lua
container_supply{ to = hall, good = "food", amount = 100 }                       -- hall: a building that unloads containers
container_supply{ to = hall, good = "clothes", amount = 20, from = "east", size = "covered_20", max = 6 }
container_supply{ to = hall, good = "food", amount = 0 }                         -- takes it back
```

**What the game does by itself, and what it does not** (measured in 1.2.0.9)
- Every customs house sells full containers in its purchase window, filter *Containers*: 10', 20' and 40', each with one of the covered goods. The price is the price of the goods, the box is free. Empty ones are not for sale, there is no container for open goods or liquids. The research *Container standards* is not asked for there, it unlocks the two facilities.
- An open truck on a line of the player takes them along with *load vehicles* at the customs house and *unload* at the facility. Container wagons and ships should do the same (read from the code, not tried).
- The 60 workers of the unloading facility empty them into its warehouse. The box is gone after that, so nothing has to be taken back. From there the goods go on by factory connection, forklift or distribution office.
- Nobody buys the next container, and distribution offices do not carry containers (the game says so in its own help). These two things are what `container_supply` adds. Nothing appears in a warehouse by itself.

| Field | Meaning |
|---|---|
| `to` | the building. It has to unload containers: `container_facility(b) == "unload"` |
| `good` | name of the good. One order per building and good, calling it again changes it |
| `amount` | tonnes that have to be in its warehouse. If there is less, counting everything on its way, containers are bought. 0 takes the order back |
| `from` | `"east"`, `"west"` or a customs house. Not given: the customs house that a distribution office of this facility has as a source, otherwise the nearest one |
| `size` | part of the name of the container type (`"covered_10"`, `"_20"`, `"_40"`), `"=name"` for exactly one. Not given: the size with which the trucks of the offices carry most, without an office 20' |
| `lot` | containers bought at a time. Not given: as many as fit on one truck |
| `max` | containers of this order that are not unloaded yet, at most |

It returns `true`, or `nil` and the reason. Not saved: call it in the script, it runs again on loading. At most 256 orders. An order of a script goes before the ticks of an office for the same building and good. Containers and trucks on their way are part of the save as always.

**The trucks.** The player gives a distribution office the customs house as a source (*load*) and the facility as a target (*unload*); the list of goods of the facility stays empty there, that is right. Its open trucks then fetch the containers: customs house, facility, home. The office goes on with its other work, a truck takes what comes first. Without such an office the containers wait at the customs house for a line of the player.

**What stops the buying:** enough is there or on its way (`"ok"`), as many containers on their way or not unloaded as the facility has places, or `max` (`"limit"`; with several goods each gets its share of the places), no room in the warehouse (`"warehouse_full"`; the limit of the player for this good counts), no room at the customs house (`"no_room_at_customs"`), `"no_money"`, imports stopped or the customs house closed by a rule (`"border_closed"`), `"no_customs_house"`, `"not_sold"`, `"under_construction"`, `"gone"`. While the game is paused nothing is bought.

| Call | Result |
|---|---|
| `container_supplies([b])` | list of orders: `building`, `good`, `amount`, `have` (tonnes in the warehouse), `coming_tonnes`, `standing` (containers at the facility), `on_the_way`, `at_customs`, `size`, `customs`, `state`, `bought`, `paid_usd`, `paid_rub` (since loading), `by` (`"office"` = ticked in an office, `"script"`) |
| `container_offers([good])` | what the customs houses sell in containers now: `{ size =, text =, good =, tonnes =, usd =, rub = }`, `text` is the number of the name for `game_text` |
| `container_facility(b)` | `"unload"`, `"load"` or `nil` |
| `container_offices(true)` | distribution offices carry **all** containers between their buildings, not only those of an order: bought by hand at the customs house, or from a loading facility to the customs house for export. With goods ticked at the unloading facility only these. Off after loading, call it in the script |
| `container_orders(true)` | see above. Off after loading, call it in the script |

- Example with a button in the window of the facility and a list of all goods: `examples/container_supply.lua`.
- A nuclear power plant or a fuel plant unpacks containers too. It gets expensive nuclear fuel only if the player enters it as a target.
- Price and import statistics are those of the purchase window. Selling a full container at a customs house pays for the goods, not for the box.
- Only road offices send trucks. Rail offices do not carry containers.
- An open truck of an office that still has other cargo on it does not go. The game leaves such trucks standing, too.
- **Without the plugin** nothing is bought any more. Containers stay where they are, a truck that is on its way finishes its trip, and the containers left at the customs house can be fetched by a line.

### 9.4 Waterworks without pipes (`water_supply`)

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

```lua
water_supply{ type = "/free_waterworks", raw_quality = 0.9 }     -- type: end of the building type; returns false if not available
```

For buildings with `$TYPE_WATER_TREATMENT`. For the game they stay normal treatment plants – window, workers, power, chemicals, productivity. In addition:

- the storage for raw water is always full (a well of its own; `raw_quality` = share of clean water in it)
- clean water goes to all buildings within 250 m, as from a water substation; no pipes, pump or substation needed
- the water button “show connections” in the building window shows the supplied buildings with their distance, and the waterworks appears at the buildings it reaches

Pipes still work: the plant can give water to normal substations. `water_supply_info()` → list of `{ building, supplied = number of buildings, raw, clean, dirty }` (m³ in the storages).

The building is a workshop building of your own with `$TYPE_WATER_TREATMENT`, it is not part of the API. Buildings without a sewer: `cesspit` in [8.4](#84-buildings-and-vehicles).

### 9.5 Service vehicles (`service_*`)

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

A service building sends a van with workers to other buildings. The van is real, the effect is up to the script. The building is a repair office (kind 108); take `building.ini` of a repair office of the game as a model.

```lua
service_register("/tool_service")                       -- all repair offices whose type name ends like this; no ordinary repairs any more
local id, why = service_job{ office = b, target = factory, res = { steel = 0.2 }, workers = 2 }
if not id then log(why) end                             -- "no service vehicle yet", "already running", "not a service building" ...
service_state(id)                                       -- "running", "done", "lost" or nil
service_running(b)                                      -- number of running jobs of this office
```

- A van drives to the target and works there for about one day. `done` = it was there and has worked.
- The vans do not load such small amounts: the script books the material with `take` when the job begins and gives it back with `put` if the job is lost.
- Jobs are not saved. After loading the script starts them again; keep your own state in `data`.
- `b.work_area` is the range of the office in metres, set by the player in its window.

**Exhaust Filters:** when this mod (workshop item 3856890137) is subscribed, the Lua API controls its filter workshop and does not let `scrubber.dll` load. Building, settings (`scrubber.ini`) and filter states stay the same.

## 10. The game's own numbers

### 10.1 Single numbers (`game_value`)

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

`game_value(name [, value])` changes a number in a formula the game calculates itself. No value of a citizen is written. Without a value it returns the current one, `nil` if the place in the exe was not found; `game_value()` returns all. Everything is reset when the scripts reload, so set it in `on_load`.

| Name | Neutral | Meaning |
|---|---|---|
| `sickness` | 1 | frequency of random illness |
| `epidemics`, `price_events`, `earthquakes` | 1 | frequency of the events of the game, 0 = never ([10.4](#104-events-of-the-game)) |
| `hospital_healing` | 1 | healing of the seriously ill in hospital (0.25 per day up to 40 % health) |
| `police_speed` | 1 | speed of police investigations |
| `crime` | 1 | share of crime rolls that take place (0..1) |
| `tourists` | 1 | tourists per arrival at the customs house |
| `monument_loyalty` | 0 | points added to the loyalty limit of monuments |
| `broadcast_loyalty` | 0 | points added to the loyalty limit of radio and TV |
| `sport_health` | 1 | health gained by sport |
| `sport_penalty` | 1 | penalties for missed sport |
| `clothes_wear`, `electronics_wear` | 1 | how fast clothes and electronics of the citizens wear out (clothes: 1 point per round of about 3.6 days) |
| `food_use`, `meat_use`, `clothes_use`, `electronics_use`, `alcohol_use` | 1 | amount a citizen buys each time. What it does to the citizen stays the same; if the shops run short the usual penalties follow |
| `home_electricity`, `home_water` | 1 | electricity (light, radio, television) and water of residents at home |
| `building_electricity` | 1 | electricity for lighting and staff in all other buildings. Electricity of a production is an input: `rule{ target = "input", resource = "eletric", mul = 0.8 }` |
| `heating` | 1 | heat used by the buildings. If heat was short, a lower value also makes it warmer |
| `fuel_use` | 1 | fuel consumption of all vehicles, trains, ships and aircraft; the windows of the game show the new value |
| `vehicle_wear` | 1 | how fast vehicles wear out: 0.5 = they last twice as long, 0 = no wear |
| `aging` | 1 | how fast citizens age. The game: about 16 years per year of the calendar; `1 / 16.5` = real time, 0 = nobody ages |
| `birth_rate` | 1 | chance of births. It does not follow `aging`: with slower aging lower it as well, otherwise the city grows |
| `life_expectancy` | 1 | 35 to 90 years by happiness and health, times this value (0.5 to 5) |
| `escape` | 1 | chance that a citizen without any happiness leaves the republic, 0 = nobody. Grown-up children who find no flat still go |
| `construction_speed` | 1 | work done per day on building sites, roads, tracks and sites paid with money. The material is used up just as much faster, so it has to arrive in time |
| `rain`, `snow` | 1 | how often it rains or snows, 0 = never ([10.5](#105-weather)) |
| `temperature` | 0 | degrees added to the outdoor temperature, -60 to 60 (only with seasons) |

```lua
game_value("fuel_use", 1.3)                                                    -- directly in the script or in on_load
on_month(function() game_value("birth_rate", world.citizens < 5000 and 1.5 or 1) end)      -- or by the situation
```

If several scripts set the same value, the last one counts. Allowed are 0 to 20 for frequencies, wear, `fuel_use`, `aging`, `birth_rate` and `escape`, 0.01 to 20 for amounts (`heating` and `construction_speed` from 0.05). Lifetime of buildings and machines: rules `building_wear` and `machine_wear` ([4.1](#41-targets)).

### 10.2 Happiness by supply (`happiness_model`)

In the original, happiness is a running total: every round something is added or taken away, no matter how high it is. A balance slightly above zero ends at the upper limit, slightly below zero at flight; there is nothing in between. With this model every citizen has a **target** made of 100 fixed points and moves towards it by `speed` each round (3.6 days).

```lua
happiness_model{
  active = true,
  points  = { food = 12, medicine = 10, clothes = 8, power = 8, comfort = 62 },        -- keep the sum at 100
  weights = { meat = 1, pub = 1, culture = 1, sport = 1, electronics = 1, religion = 0 },         -- shares of the comfort points
  speed = 0.08,         -- closes 8 % of the gap per round
  base  = 0.7,          -- food, health, clothes: full points from this level, below that proportionally
  full  = 0.5,          -- comforts: the same (electronics: full from level 1 = radio)
  gate  = 0.3,          -- below this level of food, clothes or health all points fade out: people leave
  disloyal = 5,         -- up to this many points less for adults with loyalty below 30 % and no car
}
```

- Every active `need_add` need takes its `weight` as a share of the comfort points. The sum stays the same, a new need therefore costs the others something. `effects.happiness` and `unhappy` of `need_add` do nothing while the model is on; other effects (culture, loyalty ...) work.
- Not counted for a citizen: electronics with education up to 1.0 (they never want any in the game); their share goes to the other comforts.
- Living quality is a factor (in the original an upper limit): target x min(1, quality x 1.5 / 1.2 / 1.0 by the "citizens' reactions" setting).
- Water is untouched: without it citizens lose happiness and health at home and every plant, shop and clinic works at 30 %, as in the original. Free waterworks for the first town: [9.4](#94-waterworks-without-pipes-water_supply).
- Power switched off in the game settings counts as supplied.
- Radio and TV still raise culture, sport, loyalty and so on, but no longer happiness itself.
- Cold, crime, courts and missing water still lower happiness directly; the target pulls it back afterwards. A lasting loss of x per round therefore costs about x / `speed` points (12.5 times x with 0.08): a small shortage lowers happiness a little, a big one empties the town. Prisoners, orphans, tourists and foreign workers follow the original rules.
- `happiness_info()` -> `active`, `citizens`, `happiness`, `target`, `points` (average points per area), `comfort` (average 0..1 per comfort and need).
- `active = false` returns to the original at once. Saved as `happiness.bin` in the save folder (memory of meat and pub visits).
- Ready-made mod with sliders (F8): `examples/mods/supply`.

### 10.3 Vehicle types (`vehicle_set`)

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

`vehicle_set(filter, fields)` changes the data of vehicle types and returns how many were changed. The game reads them from the type everywhere, so vehicles on the road, filling stations and the windows for buying follow at once.

```lua
vehicle_set("t111", { fuel = 1.3, wear = 0.7 })          -- every type with "t111" in its name
vehicle_set({ kind = "locomotive" }, { cost = 1.5 })     -- all locomotives
vehicle_set("=vehicles/covered_skd_706rttn", { speed = 1.2, to = 1990 })   -- exactly this one
```

| Field | Meaning (all but the years are factors, 1 = as in the game) |
|---|---|
| `fuel` | consumption, multiplied with `game_value("fuel_use")` |
| `tank` | size of the tank |
| `speed` | top speed |
| `power` | engine |
| `capacity` | load or passengers |
| `wear` | how fast it wears out, multiplied with `game_value("vehicle_wear")` |
| `cost` | material and work: the price for buying and selling follows, and so does the material in a vehicle factory |
| `from`, `to` | years in which it can be bought, 0 = as in the game |

- Filter: a part of the name, `"=name"` for exactly one, `{ name =, kind = }`, `nil` or `""` for all. Kinds: `road`, `road_service`, `wagon`, `locomotive`, `rail_service`, `ship`, `cabin`, `airplane`, `container`, `helicopter`.
- A later call replaces the same fields, nothing adds up. Fields that are not given stay.
- Not saved: everything is reset when the scripts reload, so set it in the script or in `on_load`.
- `vehicle_types([filter])` lists the types: `name`, `kind`, `text` (for `game_text`), `fuel` (tonnes per second of driving, 60 per day), `tank` (t), `speed` (km/h), `power` (kW), `capacity`, `weight` (t), `lifespan` (days, 0 = by kind), `from`, `to`, `material = { steel = 9.4, ... }`, `wear` (factor).

```lua
for _, v in ipairs(vehicle_types("skd")) do print(v.name, game_text(v.text), v.speed, v.capacity, v.from) end
```

### 10.4 Events of the game

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

The game rolls three kinds of events once a day. At most one of each kind runs at a time.

| Name | Chance per day | What the game rolls |
|---|---|---|
| `epidemic` | 1 : 1000 | 10-159 days |
| `price` | 1 : 200 | one of oil, raw iron, raw coal: +45 % to +150 % or -15 % to -75 %, 10-109 days |
| `earthquake` | 1 : 1200 | strength 3.5-7.5, radius 300-1000 m, one day |

**How often:** `game_value("epidemics", x)`, `game_value("price_events", x)`, `game_value("earthquakes", x)`: 1 = as in the game, 2 = twice as often, 0 = never. Your own events and those of a campaign still work with 0.

**Change or refuse:** the function gets the event as a table before it has any effect. `return false` refuses it, changed fields are taken over. Also called for events of campaign scripts, not for your own.

```lua
on_game_event(function(e)
  if e.name == "epidemic" and world.year < 1965 then return false end
  if e.name == "price" then e.strength = e.strength / 2 end
end)
```

**Your own:**

```lua
game_event_start("price", { resource = "wood", strength = 0.8, days = 60 })   --> event, or nil and the reason
game_event_stop("epidemic")                                                   --> true if one was running
game_events()                                                                 --> list of the running events
```

Fields that are not given are rolled as by the game.

| Field | Events | Meaning |
|---|---|---|
| `name`, `elapsed` | all | kind, days since the start (read only) |
| `strength` | all | epidemic 0-1; price: 0.5 = up to +50 %, -0.5 = down to -50 % (-0.95 to 20); earthquake 0.1-10 |
| `days` | epidemic, price | length, 2-360. If only this is changed, `peak` and `message_day` are stretched with it |
| `peak` | epidemic, price | day of the greatest effect; it rises until then and fades afterwards |
| `message_day` | epidemic, price | day on which the message of the game comes, -1 = no message (then use `notify`) |
| `infection` | epidemic | risk of infection at the peak as 1 : n, the game takes 50-1049; smaller is worse |
| `resource` | price | `oil`, `rawiron`, `rawcoal`, `wood`, `plants`, `rawgravel`, `rawbauxite`, `uranium`: only these have a base price. Everything made of them follows. The message has no picture for goods other than the three above |
| `radius`, `x`, `z` | earthquake | metres and place; 0, 0 = a random building |

- The effect on prices comes with the price calculation of the game, every few days.
- Events belong to the game: they are in the save and go on without this plugin.
- Nothing starts if events are switched off in the settings of the game; earthquakes have a setting of their own.
- Events with several effects of your own: `examples/world_events.lua`. Example for this section: `examples/game_events.lua`.

### 10.5 Weather

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

```lua
weather_start("rain", 3)          --> true, or nil and the reason; days, 1 if not given (0.05 to 365)
weather_start("snow")             --> nil, "snow only in winter"
weather_stop("rain")              --> true if it was raining; weather_stop() ends both
road_snow()                       --> 0..1, average snow on the roads; road_snow(0.5) adds, road_snow(-1) clears all roads
weather()                         --> table, see below
on_weather(function(e) if e.name == "snow" and e.started then ... end end)     -- also for the weather of the game
```

| Field of `weather()` | Meaning |
|---|---|
| `rain`, `snow` | true while it rains or snows |
| `rain_days`, `snow_days` | days left |
| `season` | `"summer"` (from spring on), `"autumn"`, `"winter"`; nil if seasons are switched off |
| `climate` | `"normal"`, `"desert"`, `"tropics"`, `"siberia"`, `"dry"` |
| `temperature` | degrees |
| `night` | 0 = day, 1 = night |

**How often:** `game_value("rain", x)` and `game_value("snow", x)`: 1 = as in the game, 0 = never. The game rolls rain at the beginning of a day (1 : 8, tropics in the rainy season 1 : 2) and snow about every 40 seconds at normal speed in winter (1 : 8, Siberia 1 : 3). `game_value("temperature", -10)`: 10 degrees colder, takes effect slowly (one degree per second) and changes the heating.

- Rain does not fall in winter, snow only in winter and not in the desert, the tropics and dry land.
- The game has a cycle of 13 days with one night of about three days. It does not rain during sunset and night; rain that was started goes on in the morning if it has days left.
- Works together with the plugin Calendar Synchronizer (`daynight.dll`) and follows its days and nights.
- What was started goes on after loading. `game_value` has to be set again like all of them.
- While it snows, the roads fill up within a day. Snow on the roads slows down vehicles (according to the texts of the game), rain does not (measured). The snow on the roads stays until it is cleared or spring comes.
- Example with buttons in the settings window, a snowstorm and a cold wave: `examples/mods/weather`.

### 10.6 Calendar

> **Test status:** tried in the game by Claude (AI) only, not yet by me.

**Longer days:** `calendar_stretch(3.6)`: a day of the calendar takes 3.6 times as long (1 to 100; 1 = as in the game). Only the date goes slower. Loans, notices, pollution, the growth of fields and the change of day and night keep their pace.

- Call it in every load, it starts about a second later. `calendar_stretch()` returns the value and who decides: `"lua"`, `"other"` or `"undecided"`.
- Another plugin that changes the calendar (Calendar Synchronizer) has priority, then the call returns `false`.
- `world.day_length` is the length of a day, whichever plugin changes it, and `on_day_length(fn)` tells you when it is known or has changed.

**Research by the calendar:** `research_calendar("my_")`: researches whose name starts like this progress by the calendar. In a game with longer days research otherwise goes on at the old pace and is done after a fraction of the days.

### 10.7 Research and labs

- `research_only("my_", "/my_lab")`: researches whose name starts with the first text are only offered in buildings of kind 27 whose type name starts with the second, and these buildings offer nothing else.
- `research_requires("my_b", { "my_a", "steel_production" })`: only offered when all of these are finished.
- `research_material("my_a", { fabric = 37.5 })`: total material of a research, taken continuously from connected buildings first, then from the building itself. If something is missing the research stands still. `research_material_state(name)` returns the missing good or nil.
- Lines `$WR_UNLOCK_BUILDING <end of type name>` in `research.ini`: this research also unlocks all building types whose name ends like this.
- Buildings of kind 27 without student places (`$CITIZEN_ABLE_SERVE 0`) do research as well: `lab_research = 3` in `lua.ini` (as fast as the universities of the game, 0 = off). All their professors do research; the game would let half of them teach.

```lua
research_set("chemistry_init", 1)                                              -- finished at once
rule{ target = "research", category = 1, mul = 1.5, source = "Health campaign" }           -- medical research 50 % faster
on_load(function() research_requires("my_rolling_mill", { "steel_production", "engineering_1" }) end)
```

### 10.8 Bugs of the game that are fixed

Switches in `lua.ini`, section `[lua]`; 0 leaves the game as it is.

| Switch | What |
|---|---|
| `fix_health_research = 1` | heart attack prevention, first aid and vitamins had no or almost no effect |
| `fix_car_loyalty = 1` | owners of cars were pulled towards 8 % loyalty instead of 80 % |
| `fix_car_dealer = 1` | the last applicant got the car instead of the best one |

Always on:

- Demolishing technical services that still serve buildings left pointers behind; the game could crash some time later.
- A save loaded without a mod it used ("Missing workshop item(s)"). The game deletes the buildings of that mod, but the secret police kept them in the list of the buildings they watch and crashed the game a few seconds later. After loading, deleted buildings are taken out of these lists; the log says how many.

## 11. Windows

### 11.1 Your own windows (`ui.window`)

Needs `window.dll`: `window=1` in `tesmioloader.ini`. The windows look like those of the game (title bar, close button, movable by the title bar). Clicks on an own window do not reach the game.

```lua
local w = ui.window{ id="info", title="My factory", x=100, y=150, w=420, h=240,
                     closable=true, on_close=function() end }
w:text  { id="t", text="Hello", size=20, color="#202020" }     -- without y: next line
w:button{ id="b", text="More", w=140, h=36, on_click=function() w:set("t", {text="clicked"}) end }
w:check { id="c", text="On/off", value=false, on_change=function(on) end }
w:bar   { id="p", value=0.3, text="30 %", w=300, color="#B03A2E" }
w:image { tex="editor/window_eye.png", w=48, h=48 }
```

| Call | Effect |
|---|---|
| `w:set(id, {text=, value=, color=, visible=, x=, y=, w=, h=, size=, tex=})` | change an element |
| `w:get(id)` | read `value`, `text` and so on |
| `w:title(s)`, `w:show()`, `w:hide()`, `w:visible()` | the window |
| `w:move(x, y [, w, h])`, `w:rect()` | position and size |
| `w:close()` | remove the window |
| `ui.get(id)`, `ui.remove(id)` | a window by its id |

- Coordinates: windows in screen pixels, elements relative to the content (below the title bar).
- A window holds up to 256 elements.
- Colours: `0xAARRGGBB` or `"#RRGGBB"`. Font sizes: the nearest font of the game (13.6 / 17.6 / 19.2 / 20 / 24 / 32).
- Callbacks (`on_click`, `on_change`, `on_close`) run in the game tick, also while the game is paused.
- **Reload:** when a file in `plugins/lua` is saved, the plugin rebuilds the Lua state after about 1 s, as on loading: `data`, `b.data` and saved rules stay, windows are created anew. No restart of the game needed.

`ui.open_research_tree()` opens the research tree of the game.

### 11.2 Rows in building windows

```lua
on_building_window(function(b, win)        -- b = building, win = appendix at the bottom of its window
    win:text  { text = "Licence fee: 99 million $ per month", size = 18, color = "#990000" }
    win:bar   { value = b.efficiency or 0, text = "Efficiency", w = 360 }
    win:button{ text = "Cancel the licence", w = 180, on_click = function() ... end }
    win:replace("Maximum production per workday", "Max. per day")    -- only in this window
    win:hide_text("Notify me when production will stop")             -- empty text (the check box stays)
end)
```

- Called as soon as a building window shows a (different) building. The elements appear below the content of the game; the window grows accordingly (including scrolling), clicks work while scrolled too.
- `x` is relative to the text column of the window, without `y` it goes on line by line. `win:set/get` as for own windows.
- All scripts share the same `win`; their rows stand below each other.
- `window_status(b, text [, "#RRGGBB"])` writes one line at the top of a factory window, `nil` removes it.

### 11.3 Replace texts of the game

| Call | Effect |
|---|---|
| `ui.replace_text(key, "new")` | everywhere the game fetches this text |
| `ui.replace_text(key, nil)` | undo |
| `ui.hide_text(key)` | empty text |
| `win:replace(key, "new")`, `win:hide_text(key)` | only in the window of this building |

`key` is the English text exactly as the game shows it (without the colon), or the text id as a number. Numbers and units that the game formats itself cannot be changed this way.

### 11.4 Read and rearrange the game's own windows

```lua
on_window("population", function(win)
  for i, z in ipairs(win:rows()) do print(i, z.y, z.icon, z.text) end                      -- read
  win:insert{ after = "Car owners", height = 30, text = "My line", icon = "editor/status_furniture.png" }
  win:remove{ from = "Education", to = "Electronics" }
end)
on_building_window(function(b, win) win:insert{ before = "Building maintenance", height = 30, text = "Hello" } end)
```

**Windows:** `on_window(name, fn(win))` for the panels of the left bar: `population`, `storage` (Resource status), `trade`, `list` (vehicles and buildings), `lines`, `infrastructure`. `on_building_window(fn(b, win))` for building windows; the same `win` also takes `win:text{}`, `win:button{}` ... at the bottom as before.
The function runs once each time the window opens. window.dll keeps the result and applies it in every frame, so the numbers of the game stay live. `window_refresh(name)` runs the functions again while the window is open.

**A row** is everything the game draws at the same height. Anchors are its text or its picture, never a pixel position:

| Anchor | Example |
|---|---|
| beginning of a text in the row | `after = "Car owners"` |
| text number, works in every language | `after = 2397` |
| text per language | `after = { de = "Autobesitzer", en = "Car owners" }` |
| picture of the row | `after_icon = "editor/status_clothes.png"` |
| row object from `win:rows()` | `after = z` |

If an anchor fits several rows, the first one is used; `nth = 2` takes the second. Unknown anchors do nothing.

| Function | What |
|---|---|
| `win:rows{ from=, to= }` (or `from_icon`, `to_icon`; empty = all) | list of rows `{ y, x, icon, text, texts, width }`; `y` counts from the first row of the list, `width` is the length of the bar if there is one. `list.height` = height of the block |
| `z:place{ x=, y=, width= }` | puts a row somewhere else: `x` shifts it to the right, `y` counts from the first row of its list, `width` makes its bar shorter or longer |
| `win:insert{ after= or before=, height=, text=, icon=, color=, size=, x= }` | own line, everything below moves down. With `value =` (0..1) a bar instead of the text, `title` for the hint at the mouse. Returns an object with `:set{...}` and `:remove()`. With `on_click = function() ... end` the line is a button with this `text`, `width` wide |
| `win:remove{ from=, to= }` | rows disappear, everything below moves up |
| `win:bar{ icon=, title=, value= }` | own bar; put it into a list of rows and `place` it (only `on_window`) |

`text` and `value` may be functions, they are asked once per second. Units are those of the game window (screen pixels divided by the interface scale). At most 64 changes per window.

A button in the middle of the factory window, and a window that lists every rule acting on the building (`examples/ui_bonus_button.lua`):

![Button with the sum of all bonuses, and the list behind it](images/bonus_button.png)

Two columns out of nine bars plus one of your own - this is how the population statistics show `need_add` needs:

```lua
on_window("population", function(win)
  local w = win:rows{ from_icon = "editor/status_happiness.png", to_icon = "editor/status_clothes.png" }
  w[#w + 1] = win:bar{ icon = "editor/status_furniture.png", title = "Furniture", value = function() return need_info("furniture").level end }
  local lines = math.ceil(#w / 2); local h = w.height / lines
  for i, z in ipairs(w) do z:place{ x = (i - 1) // lines * 300, y = ((i - 1) % lines + 0.5) * h - 18, width = 205 } end
end)
```

Clicks and hints follow the moved parts. Limits: a row is only as wide as its window; long tables (vehicle list) can be read, but their rows change with every page. Example: `examples/mods/rearrange_windows`.

## 12. Console and testing

### 12.1 Console

1. Write Lua into `plugins/lua/console/command.lua` (optional first line `--id 17`).
2. The plugin runs it (in the game tick, also while the game is paused) and deletes the file.
3. The result is in `plugins/lua/console/answer.txt`: `print` output, return values, errors; it ends with `--end <id>`.

A command starting with `=` returns the expression: `= world.year`.

### 12.2 For tests only

These functions may change at any time. Use them in a copy of your save.

| Call | Effect |
|---|---|
| `debug_set_day(365)` | sets the day of the year; the next day is a new month and a new year |
| `debug_set_education(b, value [, min_age])` | sets the education of everyone in the building |
| `debug_people(b [, scan])` | the persons in the building: `{ edu, age, job, hasjob, ... }` |
| `debug_need_shop(b, "books", 5)` | gives a shop a shelf with 5 t of a good, to try a need without a shop of your own |
| `debug_counts()` | counters of the plugin, for example `mass_capped` |
| `timings()` | the slowest Lua events |
| `profile_start([ms])`, `profile_stop(file)` | samples what the game is doing into a file in `plugins/lua/console` |

## 13. Limits

### 13.1 Performance

- Measured (512 buildings, 14,600 citizens): simulation 69 steps/s of 1.5 ms each; factory step 1,098/s; productivity calculation 1,940/s. Applying rules in C costs a fraction of that.
- In events, loops over all buildings are fine (once a day). Avoid creating many tables in frequent calls.
- The building list used for validity checks is re-sorted at most once per second.
- `machine_wear`/`building_wear` rules: the affected buildings are collected once per day; only those are touched per tick.
- `base_price`/`price` and `customs` share their hooks with the resources plugin – with both active, the second one to load cannot hook and logs a warning.
- Harvests cannot be changed directly.

### 13.2 What has been tested

Who has tried what, as of version 0.19.2:

| | |
|---|---|
| **Played by me** (fefi-byte) in normal games | rules and bonuses, your own research with material and labs, goods and needs (furniture), happiness by supply, settings window, rows and windows, mods from workshop items |
| **Tried in the game by Claude (AI) only**, mostly in a republic with 14,500 citizens | everything else, in particular: tags, areas, `citizens_status_add`, `uneducated_work`, buildings and vehicles ([8.4](#84-buildings-and-vehicles)), goods from scratch and tonnes per unit, needs in the window "Show overlays", production lines, construction kits, containers, waterworks, service vehicles, single numbers, vehicle types, events, weather, calendar |
| **Not tried in the game by anybody** | see below |

| Area | Not or only partly tried |
|---|---|
| Goods | own 3D models of the load |
| Construction kits | buildings that need material besides the kit, helicopter offices, sites really paid with money |
| Containers | customs houses in the west (dollars), a full warehouse and a demolished facility: only checked outside the game. Trains, ships and containers of mods: not tried |
| Waterworks | chemicals delivered by truck |
| Vehicles and fuel | trains, ships and aircraft on their own |
| Weather and events | snow slowing down vehicles, events of campaign scripts |
| Calendar | loans with `calendar_stretch` |
| Other | the car dealer fix, a filter workshop in its first seconds after construction |

The chapters that belong to the second line are marked with **Test status**. Production lines, construction kits and containers ([chapter 9](#9-production-and-supply)) are new and **still largely untested**. If you use one of them, a short report in the issues helps: what you did and whether it worked.

## 14. Examples

| File | Content |
|---|---|
| `tutorial/` | the scripts of [Getting started](Getting_Started.md), 01 to 08, and the mod `factory_of_the_month`: settings, texts, a rule kept in the save, a research |
| `container_supply.lua` | a button in the window of every container unloading facility: choose the goods and tonnes that have to arrive in containers |
| `factory_lines.lua` | several production lines in one factory, workers shared out with sliders |
| `ui_bonus_button.lua` | a button in the factory window with the sum of all rules, behind it the list by source |
| `licence.lua` | 100,000 $ per month, otherwise licence factories stop, with a status text; retried daily |
| `education.lua` | productivity x0.6 below education 1, x1.15 from 2 |
| `education_bonus.lua` | up to +25 % output and -25 % raw materials by the share of workers with a degree; lines in the factory window |
| `experience.lua` | fabric with 50 % yield, +2 points per month, saved |
| `bad_harvest.lua` | plants x2.5 for a year, through every production chain |
| `research_labs.lua` | universities stop researching, labs need steel per research day |
| `world_events.lua` | eight events with a chance per year: harvests, oil crisis, steel boom, closed borders, rouble crisis, currency reform. Console: `event("oil_crisis")`, `= events_active()` |
| `game_events.lua` | the game's own epidemics and price jumps under your rules. Console: `price_shock("oil", 0.8, 60)` |
| `long_game.lua` | slower aging, other wear and consumption, vehicle types. Console: `= truck("706")` |
| `electronics_leaps.lua` | four technology eras by research or year. Console: `= electronics_eras()`, `electronics_start("tv_wave")` |
| `one_border_good.lua` | a good that only one border trades |
| `ui_demo.lua`, `ui_building_window.lua`, `ui_replace_text.lua` | windows |
| `research/example.lua` | own research |
| `mods/example_mod` | structure of a mod |
| `mods/books` | a good and a need, two lines of Lua |
| `mods/supply` | happiness by supply |
| `mods/weather` | rain, snow, snowstorm and temperature from the settings window |
| `mods/rearrange_windows` | changing the game's windows |

To try one, copy it from `examples` to `plugins/lua` (a mod to `plugins/lua/mods`) and load the save again.

## 15. Building kinds

The number in `b.kind` and `kind = `. Identified so far:

2 residential · 3 shop · 4 school · 5 storage · 6 factory · 7 oil well · 10 kindergarten · 12 construction office · 17 power plant · 19 transformer · 20 customs · 22 culture · 23 pub · 24 sport · 25 hospital · 26 fire station · 27 university / party HQ · 34 gas station · 49 technical services · 73 police · 75 court · 76 prison · 77 secret police · 90–98 water/sewage.

## 16. All functions from A to Z

| | |
|---|---|
| **A** | [`api_version`](#1-setup), [`areas`](#52-buildings) |
| **B** | [`book`](#6-actions), [`building`](#52-buildings), [`building_tag`](#46-tags), [`building_title`](#84-buildings-and-vehicles), [`building_types`](#52-buildings), [`buildings`](#52-buildings) |
| **C** | [`calendar_stretch`](#106-calendar), [`cesspit`](#84-buildings-and-vehicles), [`change_base_price`](#6-actions), [`citizens_status_add`](#6-actions), [`citizens_status_avg`](#54-statistics), [`construction_kit`](#92-construction-kits-construction_kit), [`construction_kits`](#92-construction-kits-construction_kit), [`consumed`](#53-goods), [`container_facility`](#93-containers-container_orders-container_supply), [`container_offers`](#93-containers-container_orders-container_supply), [`container_offices`](#93-containers-container_orders-container_supply), [`container_orders`](#93-containers-container_orders-container_supply), [`container_supplies`](#93-containers-container_orders-container_supply), [`container_supply`](#93-containers-container_orders-container_supply), [`customs_only`](#6-actions), [`customs_stats`](#6-actions) |
| **D** | [`data`](#7-saving-with-the-game) |
| **F** | [`factors`](#4-rules), [`factory_lines`](#91-several-lines-in-one-factory-factory_lines) |
| **G** | [`game_event_start`](#104-events-of-the-game), [`game_event_stop`](#104-events-of-the-game), [`game_events`](#104-events-of-the-game), [`game_text`](#56-loans-and-texts), [`game_value`](#101-single-numbers-game_value) |
| **H** | [`happiness_info`](#102-happiness-by-supply-happiness_model), [`happiness_model`](#102-happiness-by-supply-happiness_model), [`hide_city_stats`](#84-buildings-and-vehicles) |
| **I** | [`include`](#31-your-own-mod) |
| **L** | [`line_info`](#91-several-lines-in-one-factory-factory_lines), [`line_shares`](#91-several-lines-in-one-factory-factory_lines), [`loans`](#56-loans-and-texts), [`log`](#6-actions) |
| **M** | [`mass_cap`](#45-mass-cap), [`mods`](#31-your-own-mod) |
| **N** | [`need_add`](#82-needs-of-the-citizens-need_add), [`need_info`](#82-needs-of-the-citizens-need_add), [`need_list`](#82-needs-of-the-citizens-need_add), [`need_set`](#82-needs-of-the-citizens-need_add), [`notify`](#6-actions) |
| **O** | [`on_building_built`](#3-scripts-and-events), [`on_building_window`](#112-rows-in-building-windows), [`on_construction_started`](#3-scripts-and-events), [`on_day`](#3-scripts-and-events), [`on_day_length`](#106-calendar), [`on_game_event`](#104-events-of-the-game), [`on_key`](#34-keys), [`on_load`](#3-scripts-and-events), [`on_month`](#3-scripts-and-events), [`on_research_done`](#3-scripts-and-events), [`on_weather`](#105-weather), [`on_window`](#114-read-and-rearrange-the-games-own-windows), [`on_year`](#3-scripts-and-events) |
| **P** | [`print`](#6-actions), [`produced`](#53-goods), [`profile_start`](#122-for-tests-only), [`profile_stop`](#122-for-tests-only), [`put`](#6-actions) |
| **R** | [`remove`](#4-rules), [`research`](#55-research), [`research_add`](#83-research-research_add), [`research_calendar`](#106-calendar), [`research_free`](#84-buildings-and-vehicles), [`research_list`](#55-research), [`research_material`](#107-research-and-labs), [`research_material_state`](#107-research-and-labs), [`research_only`](#107-research-and-labs), [`research_requires`](#107-research-and-labs), [`research_set`](#55-research), [`resource`](#53-goods), [`resource_add`](#81-goods-resource_add), [`resource_added`](#81-goods-resource_add), [`resources`](#53-goods), [`road_snow`](#105-weather), [`rule`](#4-rules), [`rules`](#4-rules) |
| **S** | [`service_job`](#95-service-vehicles-service_), [`service_register`](#95-service-vehicles-service_), [`service_running`](#95-service-vehicles-service_), [`service_state`](#95-service-vehicles-service_), [`settings`](#33-settings-window-f8), [`show_storage`](#84-buildings-and-vehicles), [`stats`](#54-statistics) |
| **T** | [`tag_count`](#46-tags), [`tag_prune`](#46-tags), [`take`](#6-actions), [`take_connected`](#6-actions), [`timings`](#122-for-tests-only) |
| **U** | [`ui.get`](#111-your-own-windows-uiwindow), [`ui.hide_text`](#113-replace-texts-of-the-game), [`ui.open_research_tree`](#111-your-own-windows-uiwindow), [`ui.open_settings`](#33-settings-window-f8), [`ui.remove`](#111-your-own-windows-uiwindow), [`ui.replace_text`](#113-replace-texts-of-the-game), [`ui.window`](#111-your-own-windows-uiwindow), [`uneducated_work`](#6-actions) |
| **V** | [`vehicle_set`](#103-vehicle-types-vehicle_set), [`vehicle_title`](#84-buildings-and-vehicles), [`vehicle_types`](#103-vehicle-types-vehicle_set) |
| **W** | [`water_supply`](#94-waterworks-without-pipes-water_supply), [`water_supply_info`](#94-waterworks-without-pipes-water_supply), [`weather`](#105-weather), [`weather_start`](#105-weather), [`weather_stop`](#105-weather), [`window_refresh`](#114-read-and-rearrange-the-games-own-windows), [`window_status`](#112-rows-in-building-windows), [`world`](#51-world) |
