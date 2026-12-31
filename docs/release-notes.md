**New names:** `lua.dll` is now `LuaApiWaR.dll`, `fenster.dll` is now `window.dll`. Please delete the two old files and set `LuaApiWaR=1` and `window=1` in `tesmioloader.ini`. Scripts, mods and saves stay as they are.

New since 0.9.1: the events of the game and the weather under your control, longer calendar days, consumption and wear you can adjust, mods straight from the workshop.

**This download is the API and nothing else:** `LuaApiWaR.dll`, `window.dll` and the licences. No buildings, no goods, no scripts.

**Install:** copy the folder `tesmioloader` over the one of the TesmioLoader, set `LuaApiWaR=1` and `window=1` under `[plugins]` in `tesmioloader.ini` (for own goods also `resources=1`). Your own scripts and settings stay.

**Docs and examples:** [reference](https://github.com/fefi-byte/soviet-republic-lua/blob/main/docs/WRSR_Lua_Docs.md), [examples](https://github.com/fefi-byte/soviet-republic-lua/tree/main/examples)

**Water**
- `water_supply{ type = ... }`: a treatment plant of your own gets raw water by itself and supplies all buildings within 250 m, no pipes, no pump, no substation

**Events of the game**
- `game_value("epidemics" | "price_events" | "earthquakes", x)`: how often they come, 0 = never
- `on_game_event(fn)`: change or refuse an event before it begins
- `game_event_start`, `game_event_stop`, `game_events`: your own epidemics, price jumps (any raw good) and earthquakes

**Consumption and wear** (`game_value`, 1 = as in the game)
- `clothes_wear`, `electronics_wear`, `vehicle_wear`
- `food_use`, `meat_use`, `clothes_use`, `electronics_use`, `alcohol_use`
- `home_electricity`, `home_water`, `building_electricity`, `heating`, `fuel_use`

**Construction** (`game_value`)
- `construction_speed`: work done on building sites, roads and tracks

**Construction kits**
- `construction_kit{ type, vehicle, count }`: buildings that need a kit on their site. The kit is a vehicle of the mod: buy it at the customs house, store it, the construction offices bring it by themselves, it is used up when the building is finished
- `construction_kits(b)`: how many are needed, there and on the way, and why one is missing

**Research**
- `research_free(type)`: a building of your own does not wait for the research the game ties it to because of its goods

**Containers without hand work**
- `container_orders(true)`: the player ticks the goods for a container unloading facility in the window of a distribution office, no window of your own needed. Full containers are bought until the storage percent are reached
- `container_supply{ to, good, amount }`: keeps a container unloading facility supplied. Full containers are bought at the customs house at the price of the game, open trucks of a distribution office bring them, its workers unload them as always
- `container_offices(true)`: distribution offices carry all containers between their buildings, also for export
- `container_offers`, `container_supplies`, `container_facility`; example `container_supply.lua` with a window

**Several production lines in one factory**
- `factory_lines{ type, lines }`, `line_shares(b, {...})`, `line_info(b)`: each line makes its own goods and runs on its own, you share out the workers in per cent. The factory window shows only the goods of the lines in use

**Names in the language of the player**
- `building_title(type, name)`, `vehicle_title(type, name)`: `$NAME_STR` knows one language only
- `cesspit{ type }`: buildings of your own that need no sewer

**Citizens** (`game_value`)
- `world.citizens`: number of inhabitants
- `aging`, `birth_rate`, `life_expectancy`, `escape`

**Weather**
- `weather_start`, `weather_stop`, `weather`, `on_weather`, `road_snow`: rain and snow on command
- `game_value("rain" | "snow" | "temperature", x)`: how often, how warm

**Settings window (F8)**
- a tab for every mod with only its own entries
- headings, lines of text and buttons between the values

**Windows** (window.dll 1.9)
- `win:insert{ text = ..., on_click = fn }`: a button in the middle of a window of the game
- a click on a window no longer selects the building behind it, and that building is no longer outlined
- the text of a covered window no longer shines through

**Mods from the Steam workshop**
- mods in workshop items (`<item>/plugins/lua/mods/<mod>/`) are found; buildings lie in the item as usual
- `research_only` and `show_storage` also take the end of a type name (`"/my_lab"`), so the number of the item does not matter

**Cities and areas**
- `areas()` lists cities and areas, `building.area_key` names the one a building belongs to
- `rule{ area = key, ... }`: a rule for one city or area only
- `hide_city_stats(type)`: a building made from a town hall without the tabs with statistics

**Rules**
- a rule with `set = 0` on an `input` really takes the good out of the recipe: before, the factory stood still when this good was not in the storage
- `put` fills a storage as the game does: some goods need more room per tonne
- `factory_lines`, `line_shares`, `line_info`: several production lines in one factory, each with its own share of the workers
- `factors(b).sources` and `.details`: which rule does how much to a building
- rules by education look at the workers several times a day, not only at midnight

**Calendar**
- `calendar_stretch(3.6)`: a day of the calendar takes 3.6 times as long, only the date goes slower. Another calendar mod has priority
- `world.day_length`, `on_day_length`: how long a day is, whichever plugin changes it
- `research_calendar`: research by the calendar

**Vehicle types**
- `vehicle_set(filter, { fuel, tank, speed, power, capacity, wear, cost, from, to })` for single types, a kind or all
- `vehicle_types()` lists all types with their data

**For mods**
- a mod folder may contain a complete `research.ini` (`media_soviet/research/`), so a mod with its own tree can be removed by deleting one folder

**For authors**
- `api_version("0.10")` asks for the version of the plugin
- service vehicles (`service_register`, `service_job` ...): own service buildings whose vans drive to other buildings
- `window.dll` can be used by other plugins without Lua: `docs/window.md`

**Exhaust Filters** (workshop item 3856890137)
- the Lua API takes over the control of its filter workshop; it now also works together with goods of your own

**Rules and buildings**
- a price rule with `set` stays fixed, whatever other rules do
- own needs can change the living quality of the home (`living_quality`)
- own needs appear in the window "Show overlays": level per home and stock of the shops, with icon and number on the map
- `b.professional_limit`, `b.demolished`
- in labs without student places all professors do research

**Fixed**
- crash of the game a few seconds after loading a save without a mod whose residential buildings the secret police watched; this is a bug of the game and affects every such mod
- crash of the game some time after demolishing technical services that still served buildings
- a filter workshop or service building took vehicles in for repair until a few seconds after its construction
- `on_building_built` came at once for a building placed while the game was paused, and never for construction sites that were already in the save
- buildings that are finished at once (without `$COST_`) had no power, heat and water until the save was loaded again; this is a bug of the game and affects such buildings of other mods too

**Known limits**
- only game version 1.2.0.9; on any other version the plugin stays off
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- make a copy of your saves before you try new scripts
- everything else: "Known trouble" in the README
