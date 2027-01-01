# Getting started

From the first message to a complete mod, step by step. You need no Lua beforehand, only a text editor. All scripts of this page are in [`examples/tutorial`](../examples/tutorial): copy them or type them.

| Step | You learn |
|---|---|
| [0](#0-before-you-start) | installing, where the files go, where errors are shown |
| [1](#1-hello-comrade) | a first script |
| [2](#2-your-first-rule) | rules: changing how factories work |
| [3](#3-when-something-happens) | events, rules for a limited time |
| [4](#4-remembering-things) | saving numbers with the game |
| [5](#5-looking-around) | reading buildings |
| [6](#6-money) | statistics and money |
| [7](#7-a-line-in-the-games-windows) | lines in building windows |
| [8](#8-a-window-of-your-own) | your own window on a key |
| [9](#9-a-complete-mod) | a mod with settings, texts and a research |
| [10](#10-showing-what-acts) | showing the player every bonus |
| [Help](#when-it-does-not-work) | when it does not work |
| [Next](#where-to-go-from-here) | recipes and reference |

## 0. Before you start

1. Install the API as described in the [README](../README.md#install).
2. Make a copy of your save. For trying things out, a small republic loads fastest.
3. Remember three places in the folder `tesmioloader`:

| Place | What |
|---|---|
| `plugins/lua/` | your scripts, every `.lua` file in it runs |
| `plugins/lua/mods/<name>/` | bigger mods, one folder each |
| `tesmioloader.log` | messages and errors, lines with `lua` |

**You do not have to restart the game.** When you save a script while a republic is loaded, all scripts run again after about a second. The log then says `Lua reloaded`.

Four bits of Lua are enough to begin:

```lua
local price = 100                        -- a variable; everything after -- is a comment
if price > 50 and price ~= 80 then       -- ~= means "not equal"
  price = price / 2
end
for i, name in ipairs({ "steel", "coal" }) do log(i .. ": " .. name) end       -- a loop over a list; .. joins texts
local function double(x) return x * 2 end                                       -- a function
```

## 1. Hello, comrade

Save this as `plugins/lua/01_hello.lua` and load a republic:

```lua
-- 01_hello.lua: a message as soon as a save is loaded
on_load(function()
  notify("Hello, comrade!", "Your first script is running. It is the year " .. world.year .. ".")
  log("hello from 01_hello.lua, buildings: " .. world.building_count)
end)
```

You see a message in the game, and the line in `tesmioloader.log`.

- `on_load(function() ... end)` means: run this when the save is loaded. Outside of it the script itself runs, a moment earlier.
- `notify` talks to the player, `log` talks to you.
- `world` knows the date, the money and more ([section 5](WRSR_Lua_Docs.md#5-reading-the-game)).

**Try it:** show `world.rub` as well. Save the file and watch the message come again.

## 2. Your first rule

```lua
-- 02_first_rule.lua: every building that makes clothes works 20 % better
rule{ target = "productivity", resource = "clothes", mul = 1.2, source = "Tutorial" }

-- check it: one line in tesmioloader.log for each of these buildings
on_load(function()
  for _, b in ipairs(buildings{ resource = "clothes" }) do
    log(string.format("%s: productivity x%.2f", b.display, factors(b).productivity_mul))
  end
end)
```

You do not calculate anything every day. You tell the game once what applies, and it applies until the script is gone.

A rule has three parts:

| Part | Here | Others |
|---|---|---|
| **What** changes | `target = "productivity"` | `input`, `output`, `price`, `machine_wear`, `living_quality` ... |
| **Where** | `resource = "clothes"` | `type = "fabric_factory"`, `kind = 6`, `area = "St.Anton"`, `building = b.key` |
| **How** | `mul = 1.2` | `set = 0`, `add = 0.1` |

`source` is a name for people: it shows up where bonuses are listed (step 10).

**Try it:** `rule{ target = "input", resource = "eletric", kind = 6, mul = 0.8, source = "Saving power" }`: all factories need 20 % less electricity. Yes, `eletric`: the names of the goods come from the game.

## 3. When something happens

```lua
-- 03_winter_prices.lua: every December clothes get 50 % dearer for 90 days
on_month(function()
  if world.month ~= 12 then return end
  rule{ target = "price", resource = "clothes", mul = 1.5, days = 90, source = "Hard winter" }
  notify("Hard winter", "Clothes cost 50 % more at the customs house for 90 days.")
end)
```

- `on_month` runs on the first day of every month. There are also `on_day`, `on_year`, `on_building_built`, `on_research_done` and more.
- `days = 90` ends the rule by itself. Such a rule is saved with the game and goes on after loading.

That is why it is made inside an event. Written directly into the script it would be made again on every load, and there would be two, three, four of them:

| Rule | Where to write it |
|---|---|
| always active | directly in the script, without `days` |
| for some time | inside an event, with `days` |

**Try it** without waiting for December: put `rule{ target = "price", resource = "clothes", mul = 1.5, days = 90, source = "Test" }` into the console (see [help](#when-it-does-not-work)).

## 4. Remembering things

When a save is loaded, all variables of a script are new. Only `data` is saved with the game:

```lua
-- 04_remember.lua: count finished buildings; the numbers are saved with the game
data.finished = data.finished or 0          -- keep the saved number, start with 0 in a new save

on_building_built(function(b)
  data.finished = data.finished + 1
  b.data.opened = world.year                -- a note on this one building, saved as well
  if data.finished % 10 == 0 then
    notify("Construction", "Building number " .. data.finished .. " is finished: " .. b.display)
  end
end)
```

- `data.finished or 0` means: take the saved number, or 0 if there is none yet.
- `b.data` is the same for a single building.
- Allowed are numbers, texts, `true`/`false` and tables of these. Not a building itself: save `b.key` and get it back with `building(key)`.

## 5. Looking around

```lua
-- 05_look_around.lua: once a month a list of the factories that lack workers
local function short_of_workers()
  local list = {}
  for _, b in ipairs(buildings{ kind = 6 }) do           -- 6 = factory
    if not b.under_construction and b.workers < b.workers_needed / 2 then
      list[#list + 1] = string.format("%s in %s: %d of %d", b.display, b.area, b.workers, b.workers_needed)
    end
  end
  return list
end

on_month(function()
  local list = short_of_workers()
  if #list == 0 then return end
  notify("Workers wanted", #list .. " factories have less than half of their workers.")
  for _, line in ipairs(list) do log(line) end
end)
```

`buildings{ ... }` returns a list. It takes the same words as a rule: `type`, `kind`, `resource`, `area`. What a building knows (`b.workers`, `b.storage`, `b.efficiency` ...) is in [section 5.2](WRSR_Lua_Docs.md#52-buildings), the kinds are in [section 15](WRSR_Lua_Docs.md#15-building-kinds).

**Try it:** list the residential buildings (`kind = 2`) with `b.living_quality` below 0.8.

## 6. Money

```lua
-- 06_money.lua: at the end of the year the state pays 10 roubles for every child born
on_year(function()
  local s = stats(365)                                   -- sums of the last 365 days
  local cost = s.born * 10
  if cost == 0 then return end
  if world.rub < cost then
    notify("Birth grant", "The treasury is empty, the grant is cancelled this year.")
    return
  end
  book{ rub = -cost }
  notify("Birth grant", string.format("%d children, %d roubles paid.", s.born, cost))
end)
```

`book` changes the balance, `stats(365)` adds up the statistics of the game. Always ask first whether the money is there, otherwise the player ends up in debt because of a script.

## 7. A line in the game's windows

```lua
-- 07_window_line.lua: two lines of our own in the window of every factory
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  local free = b.workers_needed - b.workers
  win:text{ text = free > 0 and "Free jobs: " .. free or "Every job is taken", size = 18, color = free > 0 and "#990000" or "#206020" }
  if b.data.opened then win:text{ text = "Opened in " .. b.data.opened, size = 16 } end      -- from 04_remember.lua
end)
```

Click a factory and scroll down:

![Lines of our own at the bottom of a factory window](images/window_lines.png)

The last two lines come from the mod in step 9.

- The function runs every time a building window opens, `b` is the building, `win` is the space at the bottom.
- `win:button{ text = ..., on_click = function() ... end }` and `win:bar{ value = 0.5 }` work the same way.

## 8. A window of your own

```lua
-- 08_own_window.lua: key F6 opens a window with the ten busiest factories
local function open_window()
  local old = ui.get("tutorial_factories")
  if old then ui.remove("tutorial_factories") return end               -- second press closes it

  local list = buildings{ kind = 6 }
  table.sort(list, function(a, b) return a.efficiency > b.efficiency end)

  local w = ui.window{ id = "tutorial_factories", title = "Busiest factories", x = 120, y = 160, w = 520, h = 420 }
  for i = 1, math.min(10, #list) do
    local b, y = list[i], (i - 1) * 34
    w:text{ text = b.display .. ", " .. b.area, x = 0, y = y + 4, size = 16 }
    w:bar{ value = math.min(1, b.efficiency), text = string.format("%.0f %%", b.efficiency * 100), x = 290, y = y, w = 200 }
  end
end

on_key("F6", open_window)
```

![The window of this script](images/own_window.png)

`x` and `y` of the window are screen pixels, inside the window they count from its upper left corner. The game itself uses F1 to F4, F7 and F11, F8 opens the settings of the mods.

## 9. A complete mod

As soon as a script needs settings, several files or its own `data`, give it a folder. This one chooses the **factory of the month**:

```
plugins/lua/mods/factory_of_the_month/
    main.lua               runs when a save is loaded
    texts.lua              loaded by main.lua with include("texts")
    research/medals.lua    a research of its own
```

```lua
-- Factory of the month: a complete small mod. Copy this folder to plugins/lua/mods/
-- Every month the factory with the best productivity wins and gets a bonus until the next month.

local T = include("texts")                               -- texts.lua in this folder

-- 1. Settings: a tab of its own in the window behind F8. S.bonus is always the current value.
local choose                                             -- the function comes further down, the button needs its name now
S = settings{ title = T.title,
  { heading = "Competition" },
  { id = "on",    title = "Choose a factory every month", default = true },
  { id = "bonus", title = "Bonus for the winner", default = 10, min = 5, max = 50, step = 5, unit = "%", help = "Counts from the next choice on." },
  { heading = "Now" },
  { text = function() return data.winner and T.winner(data.winner) or "No winner yet." end },
  { button = "Choose now", on_click = function() choose() end, help = "Does not wait for the next month." },
}

-- 2. The bonus. "save = true" keeps the rule in the save, its number is in data.rule so that it can be removed later.
local function bonus_percent()
  local r = research("factory_of_the_month_medals")      -- research/medals.lua: doubles the bonus
  return S.bonus * (r and r.progress >= 1 and 2 or 1)
end

function choose()
  local best
  for _, b in ipairs(buildings{ kind = 6 }) do
    if b.workers > 0 and (not best or b.efficiency > best.efficiency) then best = b end
  end
  if data.rule then remove(data.rule); data.rule = nil end
  if not best then data.winner = nil; return end
  local percent = bonus_percent()
  data.rule = rule{ target = "productivity", building = best.key, mul = 1 + percent / 100, source = T.title, save = true }
  data.winner = { key = best.key, name = best.display, area = best.area, percent = percent }
  best.data.wins = (best.data.wins or 0) + 1
  notify(T.title, T.winner(data.winner))
end

on_month(function() if S.on then choose() end end)

-- 3. The window of the factory shows it.
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  if data.winner and data.winner.key == b.key then
    win:text{ text = "Factory of the month: +" .. data.winner.percent .. " %", size = 18, color = "#990000" }
  end
  if b.data.wins then win:text{ text = "Titles so far: " .. b.data.wins, size = 16 } end
end)

-- 4. Other mods can ask for the winner: mods.factory_of_the_month.winner()
return { winner = function() return data.winner end }
```

```lua
-- texts.lua: all texts in one place, loaded with include("texts")
return {
  title = "Factory of the month",
  winner = function(w) return string.format("%s in %s works %d %% better this month.", w.name, w.area, w.percent) end,
}
```

```lua
-- A research of this mod. New researches appear when a save is loaded, not on a reload.
research_add{
  name        = "factory_of_the_month_medals",
  title       = "Medals for the best",
  description = "Doubles the bonus of the factory of the month.",
  category    = "soviet",                 -- researched in the party headquarters
  cost        = 400,                      -- workdays
}
```

**F8** opens the settings. Every mod has a tab of its own:

![Settings window with one tab per mod](images/settings.png)

And once a month the comrades hear about it:

![Message of the mod](images/message.png)

What is new here:

- **`settings`** makes the tab. `S.bonus` is always what the player has chosen, saved with the game.
- **`save = true`** keeps a rule without an end in the save. Its number goes into `data.rule`, so that the mod can remove it next month, also after loading.
- **`include`** loads another file of the mod.
- **`research_add`** puts a research into the tree. It appears when a save is loaded, a reload of the scripts is not enough.
- **`return`** at the end offers something to other mods.

**Your turn:** copy the folder, give it a new name, change the names of the research and the settings, and build something else out of it.

## 10. Showing what acts

Players want to know why a factory is faster. [`examples/ui_bonus_button.lua`](../examples/ui_bonus_button.lua) puts a button into every factory window. A click lists every rule with its `source`, no matter which mod it comes from:

![Button with the sum of all bonuses, and the list behind it](images/bonus_button.png)

The list comes from `factors(b).details`, that is all there is to it:

```lua
for _, d in ipairs(factors(b).details) do print(d.source, d.target, d.mul) end
```

So give every rule a `source` a player understands.

## When it does not work

**1. Look into `tesmioloader.log`.** Errors name the file and the line:

```
lua  error in 02_first_rule.lua: ...02_first_rule.lua:2: '}' expected near 'source'
```

Here a comma is missing in line 2.

**2. Ask the running game.** Write a line into `plugins/lua/console/command.lua` and save it. The answer is in `answer.txt` next to it:

```lua
for _, r in ipairs(rules()) do print(r.target, r.source, r.mul) end
```

**3. The usual suspects:**

| You see | Reason |
|---|---|
| nothing at all, not even in the log | the file is not in `plugins/lua`, does not end in `.lua` (`.lua.txt`?), or `LuaApiWaR=1` is missing in `tesmioloader.ini` |
| the rule does nothing | wrong name. Look it up: `= table.concat(building_types("fabric"), "\n")`, `= table.concat(resources(), " ")` |
| `output` does not go up any further | a factory may not put out more tonnes than it takes in ([mass cap](WRSR_Lua_Docs.md#45-mass-cap)). Take `productivity` or lower `input` |
| the price has not changed yet | the game calculates its prices every few days |
| the effect grows with every load | a rule with `days` or `save = true` directly in the script (step 3) |
| a number is 0 again after loading | it was not in `data` |
| `building no longer exists` | the building was demolished. Do not keep `b` for long, save `b.key` |
| the new research is missing | load the save again |
| your good or research is missing, no error in the log | the mod folder has no `main.lua` |
| `time limit exceeded` | one call took longer than 200 ms: loop over all buildings once a day, not in every window |

**4. Try things faster:** `debug_set_day(365)` in the console jumps to the end of the year, the next day `on_month` and `on_year` run. Only in a copy of your save.

## Where to go from here

- [Cookbook](Cookbook.md): short scripts for "I want to ..."
- [Reference](WRSR_Lua_Docs.md): every function and field, with a list [from A to Z](WRSR_Lua_Docs.md#16-all-functions-from-a-to-z)
- [`examples`](../examples): longer scripts, described in [section 14](WRSR_Lua_Docs.md#14-examples)

| You want | Look here |
|---|---|
| a good of your own that citizens buy | [`examples/mods/books`](../examples/mods/books) (two lines of Lua), [8.1](WRSR_Lua_Docs.md#81-goods-resource_add) and [8.2](WRSR_Lua_Docs.md#82-needs-of-the-citizens-need_add) |
| a research of your own | step 9 and [8.3](WRSR_Lua_Docs.md#83-research-research_add) |
| a mod with buildings for the Steam workshop | [3.2](WRSR_Lua_Docs.md#32-mods-in-the-steam-workshop) |
| a factory with several production lines | [9.1](WRSR_Lua_Docs.md#91-several-lines-in-one-factory-factory_lines) |
| to change a number of the game | [10.1](WRSR_Lua_Docs.md#101-single-numbers-game_value) |

Complete mods built with this API: [W&R++](https://github.com/fefi-byte/Workers-and-Resources-Soviet-Republic-Plus-Plus), two of them also on Steam ([Five-Year Plan](https://steamcommunity.com/sharedfiles/filedetails/?id=3867909890), [New Industry](https://steamcommunity.com/sharedfiles/filedetails/?id=3867910573)).
