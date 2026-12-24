Bug fixes. Please update: with 0.9.0 the data of scripts is **lost in compressed saves** (`.zip`).

**Install:** unpack, copy the folder `tesmioloader` over the one of the TesmioLoader, set `lua=1` and `fenster=1` under `[plugins]` in `tesmioloader.ini`. Details are in `INSTALL.txt`. Your own scripts and settings stay.

**Saving and loading**
- compressed saves now contain `lua.save.lua`, `needs.bin` and `happiness.bin` and load them again
- after loading another save without restarting the game, own windows were drawn with wrong pictures (black window)
- scripts no longer run in a second thread while the game loads or saves
- a new game or a save made right after loading can no longer get the data of another save
- tables in `data` that refer back to themselves no longer make saving hang; the file is replaced only when it is complete

**Scripts from others**
- the time limit can no longer be bypassed with `pcall`, `xpcall` or `__gc`
- `load` takes only text, no bytecode; `string.dump` is gone
- file names in `profile_stop` and `debug_dump_vtype` cannot leave the console folder

**Other**
- a rule with `days = N` works for N days instead of N + 1
- scripts, windows and the console work fully while the game is paused
- next to the plugin Exhaust Filters the filter workshop is tied to its research again
- the log says when a research needs the academy (not part of this plugin) or a building type that does not exist

**Known limits**
- only game version 1.2.0.9; on any other version the plugin stays off
- service vehicles (`service_*`) belong to the mod W&R++ and are not included
- a save made with goods of your own needs these goods from then on; the plugin warns before the game would crash
- Exhaust Filters 1.17.0 does not start when scripts add goods of their own (`resources.dll` uses the same place in the game)
- make a copy of your saves before you try new scripts
