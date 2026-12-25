New: a small waterworks for the first town - pump, treatment and distribution in one building.

**Install:** unpack, copy the folder `tesmioloader` over the one of the TesmioLoader, set `lua=1` and `fenster=1` under `[plugins]` in `tesmioloader.ini`. Details are in `INSTALL.txt`. Your own scripts and settings stay.

**Small waterworks**
- a real treatment plant for the game: usual window, 5 workers, power, chemicals (25 % more per m³ than the small plant of the game, by truck)
- about 65 m³ of clean water per day from a well of its own
- supplies all buildings within 250 m without pipes, pump or substation; "show connections" shows them with their distance
- free, finished at once, at most 3
- the building is in the folder `media_soviet`: copy it over `media_soviet` of the game, and `examples/mods/waterworks` to `plugins/lua/mods`
- own model, nothing taken from the game
- for scripts: `water_supply{ type = ... }`

**Fixed**
- buildings that are finished at once (without `$COST_`) had no power, heat and water until the save was loaded again; this is a bug of the game and affects such buildings of other mods too

**Known limits**
- only game version 1.2.0.9; on any other version the plugin stays off
- service vehicles (`service_*`) belong to the mod W&R++ and are not included
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- Exhaust Filters 1.17.0 does not start when scripts add goods of their own (`resources.dll` uses the same place in the game)
- make a copy of your saves before you try new scripts
