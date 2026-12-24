New: a small waterworks for the first town - pump, treatment and distribution in one building.

**Install:** unpack, copy the folder `tesmioloader` over the one of the TesmioLoader, set `lua=1` and `fenster=1` under `[plugins]` in `tesmioloader.ini`. Details are in `INSTALL.txt`. Your own scripts and settings stay.

**Small waterworks**
- free, finished at once, at most 3; no power, workers or pipes needed
- uses chemicals (by truck), about 0.17 t per day: 25 % more per m³ than the small treatment plant of the game
- 50 to 80 m³ of clean water per day (F8), supplies all buildings within 250 m; the game shows them when placing, as for a water substation
- the building is in the folder `media_soviet`: copy it over `media_soviet` of the game, and `examples/mods/waterworks` to `plugins/lua/mods`
- own model, nothing taken from the game
- for scripts: `water_source{ type = ..., per_day = ... }`

**Known limits**
- only game version 1.2.0.9; on any other version the plugin stays off
- service vehicles (`service_*`) belong to the mod W&R++ and are not included
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- Exhaust Filters 1.17.0 does not start when scripts add goods of their own (`resources.dll` uses the same place in the game)
- make a copy of your saves before you try new scripts
