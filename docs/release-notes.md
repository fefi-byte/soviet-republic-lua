Kits, containers, production lines and names in the language of the player.

**This download is the API and nothing else:** `LuaApiWaR.dll`, `window.dll` and the licences. No buildings, no goods, no scripts. Mods that use it: [W&R++](https://github.com/fefi-byte/Workers-and-Resources-Soviet-Republic-Plus-Plus).

**Install:** copy the folder `tesmioloader` over the one of the TesmioLoader, set `LuaApiWaR=1` and `window=1` under `[plugins]` in `tesmioloader.ini` (for own goods also `resources=1`). Your own scripts, settings and saves stay. Coming from 0.9 or older: delete `lua.dll` and `fenster.dll`.

> **Test status:** everything new in this version was tried in the game by Claude (AI) only, not yet by me. Construction kits, containers and production lines are **still largely untested**: only parts of them have been tried at all. Make a copy of your save first, and tell me in the issues what works and what does not.

## New since 0.17.2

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

**Documentation:** the reference has a new order, links and a list of all functions from A to Z.

## Known limits

- only game version 1.2.0.9; on any other version the plugin stays off
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- everything else: [Known trouble](https://github.com/fefi-byte/soviet-republic-lua#known-trouble)

[Getting started](https://github.com/fefi-byte/soviet-republic-lua/blob/main/docs/Getting_Started.md) · [Cookbook](https://github.com/fefi-byte/soviet-republic-lua/blob/main/docs/Cookbook.md) · [Reference](https://github.com/fefi-byte/soviet-republic-lua/blob/main/docs/WRSR_Lua_Docs.md) · [Changelog](https://github.com/fefi-byte/soviet-republic-lua/blob/main/docs/Changelog.md)
