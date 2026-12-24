First public version of Lua scripting for **Workers & Resources: Soviet Republic 1.2.0.9** with **TesmioLoader 0.4.6**.

**Install:** unpack, copy the folder `tesmioloader` over the one of the TesmioLoader, set `lua=1` and `fenster=1` under `[plugins]` in `tesmioloader.ini`. Details are in `INSTALL.txt`.

**What scripts can do**
- change production, consumption, prices, productivity and wear with rules
- react to events: day, month, year, load, research done, building finished
- add goods, needs of the citizens and research
- replace the game's happiness by one with 100 fixed points that follows supply
- open own windows, add rows to building windows, rearrange windows of the game
- settings in the game (F8), data saved with the game, live console, reload on save

The reference `WRSR_Lua_Docs.md` and 18 examples are included.

**Known limits**
- only game version 1.2.0.9; on any other version the plugin stays off
- service vehicles (`service_*`) belong to the mod W&R++ and are not included
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- make a copy of your saves before you try new scripts
