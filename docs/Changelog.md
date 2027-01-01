# Changelog

The newest version is at the top. Only versions with a release are listed.

## 0.19.2 (January 2027)

> Everything new in this version was tried in the game by Claude (AI) only, not yet by me (fefi-byte). Construction kits, containers and production lines are **still largely untested**: only parts of them have been tried at all.

**Construction kits**
- `construction_kit{ type, vehicle, count, fetch }`: buildings that need a kit on their site. The kit is a vehicle of the mod: the player buys it at the customs house, the construction offices fetch it, it is used up when the building is finished
- `construction_kits(b)`: how many are needed, there and on the way, and why one is missing

**Containers without hand work**
- `container_orders(true)`: the player ticks the goods for a container unloading facility in the window of a distribution office. Full containers are bought until the storage percent are reached. Nothing ticked means everything, as in the rest of the game
- `container_supply{ to, good, amount }`: the same as an order of a script
- `container_offices(true)`: distribution offices carry all containers between their buildings, also for export
- `container_offers`, `container_supplies`, `container_facility`

**Several production lines in one factory**
- `factory_lines{ type, lines }`, `line_shares(b, {...})`, `line_info(b)`: each line makes its own goods and runs on its own, the workers are shared out in per cent. The factory window shows only the goods of the lines in use

**Your own content**
- own needs appear in the window "Show overlays": level per home and stock of the shops, with icon and number on the map
- `building_title`, `vehicle_title`: names in the language of the player
- `research_free(type)`: a building does not wait for the research the game ties it to because of its goods
- `cesspit{ type }`: buildings that need no sewer
- goods without a template (`transport`) and the room a good takes (`fields = { class = "covered, 0.6" }`) have been tried and described
- `resource(name).title`, type names with a leading slash (`"/my_hut"`) everywhere

**Windows** (`window.dll` 1.11)
- up to 256 elements in a window (before: 96)
- `b.display` also holds long names, up to 60 characters

**Fixed**
- crash a few seconds after loading a save without a mod whose residential buildings the secret police watched. This is a bug of the game and affects every such mod
- a rule with `set = 0` on an `input` really takes the good out of the recipe; before, the factory stood still when this good was not in the storage
- `put` fills a storage as the game does: some goods need more room per tonne

## 0.17.1 and 0.17.2 (December 2026)

From 0.17.2 on the download holds the API only, without buildings and examples. `lua.dll` became `LuaApiWaR.dll`, `fenster.dll` became `window.dll`. New since 0.9.1:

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
- `factors(b).sources` and `.details`: which rule does how much to a building
- rules by education look at the workers several times a day, not only at midnight
- a price rule with `set` stays fixed, whatever other rules do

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

**Buildings**
- own needs can change the living quality of the home (`living_quality`)
- `b.professional_limit`, `b.demolished`
- in labs without student places all professors do research

**Fixed**
- crash of the game some time after demolishing technical services that still served buildings
- a filter workshop or service building took vehicles in for repair until a few seconds after its construction
- `on_building_built` came at once for a building placed while the game was paused, and never for construction sites that were already in the save
- buildings that are finished at once (without `$COST_`) had no power, heat and water until the save was loaded again; this is a bug of the game and affects such buildings of other mods too

## 0.9.1 (December 2026)

The first release: rules, events of your own, saving, own research, goods and needs, happiness by supply, windows, console.
