# Cookbook

Short scripts for "I want to ...". Every block is a complete script: save it as a `.lua` file in `tesmioloader/plugins/lua/` (or put it into the `main.lua` of your mod), then change names and numbers.

New to this? Start with [Getting started](Getting_Started.md). All fields and functions are in the [reference](WRSR_Lua_Docs.md).

| | |
|---|---|
| [Factories](#factories) | faster, cheaper, one city only, full shifts, no money, tools |
| [Prices and trade](#prices-and-trade) | fixed, by season, by your own production, closed border, currency reform |
| [Citizens](#citizens) \* | births, holidays, warnings, less drinking |
| [Vehicles](#vehicles) \* | faster, longer on sale, thirstier |
| [Weather, events, calendar](#weather-events-calendar) \* | hard winters, no earthquakes, an epidemic, longer days |
| [Goods, needs, buildings](#goods-needs-buildings) | a good citizens buy, how much fits in, production lines, kits, containers |
| [Research](#research) | give it away, faster, a reward |
| [Windows and keys](#windows-and-keys) | lines, buttons, other texts, a key |
| [Patterns](#patterns) | once per save, every five years, in 30 days, by chance |
| [Several mods](#several-mods) | share values, work without the other one |
| [Console one-liners](#console-one-liners) | look things up while the game runs |

\* tried in the game by Claude (AI) only, not yet by me

## Factories

**One type of factory 25 % faster**

```lua
rule{ target = "productivity", type = "fabric_factory", mul = 1.25, source = "New looms" }
```

`type` is the end of the type name. Not sure how it is called? Console: `= table.concat(building_types("fabric"), "\n")`.

**All factories need 20 % less electricity**

```lua
rule{ target = "input", resource = "eletric", kind = 6, mul = 0.8, source = "Saving power" }
```

It really is `eletric` and `eletronics`: the names of the goods come from the game, spelling mistakes included.

**Machines and buildings last twice as long**

```lua
rule{ target = "machine_wear",  mul = 0.5, source = "Careful workers" }
rule{ target = "building_wear", mul = 0.5, source = "Careful workers" }
```

**A bonus for one city only**

```lua
on_load(function()
  local best
  for _, a in ipairs(areas()) do if not best or a.buildings > best.buildings then best = a end end
  if best then rule{ target = "productivity", kind = 6, area = best.key, mul = 1.1, source = "Industrial centre " .. best.name } end
end)
```

This takes the city with the most buildings. With a fixed one: `area = "St.Anton"`.

**A full shift works better**

```lua
rule{ target = "productivity", tag = "full_shift", mul = 1.1, source = "Full shift" }

local function look()
  for _, b in ipairs(buildings{ kind = 6 }) do building_tag(b, "full_shift", b.workers >= b.workers_needed) end
end
on_load(look)
on_day(look)
```

One rule and a tag is much cheaper than one rule per building.

**No money, no work**

```lua
local stop                                            -- the numbers of the two rules while they are active

on_day(function()
  local broke = world.rub < 10000
  if broke and not stop then
    stop = { rule{ target = "production",  kind = 6, set = 0, source = "No money" },
             rule{ target = "status_text", kind = 6, text = "No money for the wages" } }
    notify("Treasury empty", "The factories stand still until there are 10,000 roubles again.")
  elseif stop and not broke then
    for _, id in ipairs(stop) do remove(id) end
    stop = nil
  end
end)
```

**A factory that uses up something extra**

```lua
-- fabric factories take 10 kg of chemicals a day from their storage for better dyes; with them they work 15 % better
rule{ target = "productivity", tag = "good_dyes", mul = 1.15, source = "Good dyes" }

on_day(function()
  for _, b in ipairs(buildings{ type = "fabric_factory" }) do
    building_tag(b, "good_dyes", b.workers > 0 and take(b, { chemicals = 0.01 }))
  end
end)
```

`take` takes everything on the list or nothing, and tells you with `true` or `false`.

## Prices and trade

**A fixed price**

```lua
rule{ target = "price", resource = "steel", currency = "rub", set = 900, source = "State contract" }
```

The game calculates its prices every few days, so a new price rule shows up a little later.

**Prices by season**

```lua
local id
local function season()
  if id then remove(id) end
  local winter = world.month <= 2 or world.month == 12
  id = rule{ target = "price", resource = "food", mul = winter and 1.3 or 0.9, source = "Season" }
end
on_load(season)
on_month(season)
```

Remove the old rule before you make the new one, otherwise they multiply.

**The more you make, the cheaper it gets**

```lua
local id
on_month(function()
  local made = stats(365).produced.clothes or 0                  -- tonnes in the last year
  if id then remove(id) end
  id = rule{ target = "price", resource = "clothes", mul = math.max(0.6, 1 - made / 5000), source = "Full market" }
end)
```

**The west closes its border for 60 days**

```lua
on_year(function()
  if math.random(10) > 1 then return end                         -- one year in ten
  rule{ target = "customs", border = "west", set = 0, days = 60, source = "Closed border" }
  notify("Cold War", "The western customs houses are closed for 60 days.")
end)
```

**Prices without inflation**

```lua
rule{ target = "inflation", set = 0, source = "Planned prices" }
```

**A currency reform, once and for good**

```lua
on_month(function()
  if data.reform or world.year < 1965 then return end
  data.reform = true
  change_base_price{ mul = 0.5, currency = "rub" }
  book{ rub = -world.rub / 2 }
  notify("Currency reform", "Two old roubles are one new rouble.")
end)
```

## Citizens

**More children, longer lives**

```lua
game_value("birth_rate", 1.2)
game_value("life_expectancy", 1.1)
```

`game_value` belongs directly into the script or into `on_load`: it is not saved.

**A holiday that makes people happy**

```lua
on_day(function()
  if world.day ~= 121 then return end                            -- 1 May
  citizens_status_add(0, 0.05)                                   -- 0 = happiness, +5 points for everyone
  notify("Labour Day", "The whole republic celebrates.")
end)
```

**A warning before it gets bad**

```lua
on_month(function()
  local names = { [0] = "Happiness", [1] = "Food", [2] = "Health" }
  for index = 0, 2 do
    local average = citizens_status_avg(index)
    if average < 0.5 then notify("Attention", string.format("%s is down to %.0f %%.", names[index], average * 100)) end
  end
end)
```

**Less drinking, less crime, but nobody is happy about it**

```lua
game_value("alcohol_use", 0.5)
game_value("crime", 0.7)
rule{ target = "living_quality", kind = 2, mul = 0.97, source = "Dry years" }
```

## Vehicles

**All road vehicles 10 % faster and thirstier**

```lua
vehicle_set({ kind = "road" }, { speed = 1.1, fuel = 1.15 })
```

**An old lorry stays on sale**

```lua
vehicle_set("t138", { to = 1985 })                               -- every type with "t138" in its name
```

**Better trains after a research**

```lua
local function trains()
  local r = research("train_production_line")
  if r and r.progress >= 1 then vehicle_set({ kind = "locomotive" }, { power = 1.15 }) end
end
on_load(trains)
on_research_done(trains)
```

## Weather, events, calendar

**A really hard winter every five years**

```lua
local function winter()
  local hard = world.year % 5 == 0 and world.month <= 2
  game_value("temperature", hard and -12 or 0)
  return hard
end
on_load(winter)
on_month(function()
  if winter() then
    weather_start("snow", 6)
    notify("Hard winter", "It is 12 degrees colder than usual.")
  end
end)
```

**No earthquakes, no epidemics in the first years**

```lua
game_value("earthquakes", 0)
on_game_event(function(e)
  if e.name == "epidemic" and world.year < 1965 then return false end
end)
```

**Bad health brings an epidemic**

```lua
on_month(function()
  if citizens_status_avg(2) < 0.5 and math.random(6) == 1 then game_event_start("epidemic", { strength = 0.4, days = 40 }) end
end)
```

**Longer days in the calendar**

```lua
calendar_stretch(2)                                              -- the date goes at half speed, everything else as before
```

## Goods, needs, buildings

Recipes with \* were tried in the game by Claude (AI) only, not yet by me. Production lines, kits and containers are **still largely untested**: copy your save first.

**A good the citizens want** \*

Two files in a folder of your own, `plugins/lua/mods/books/`. This is all it takes for the good, its price, the demand, the bars in all windows and the overlays:

```lua
-- resources/books.lua
resource_add{ name = "books", title = { de = "Bücher", en = "Books" }, like = "eletronics", kind = "consumer", price = { rub = 900, usd = 300 } }
```

```lua
-- main.lua
need_add{ id = "books", resource = "books", title = { de = "Bücher", en = "Books" }, icon = "editor/status_culture.png",
  amount = 0.002, effects = { culture = { 0.05, 0 } } }              -- 2 kg per purchase, culture goes up by 5 points
```

A new good needs a restart of the game. The citizens can only buy it in a shop that has a shelf for it, that is a building of your own ([8.1](WRSR_Lua_Docs.md#81-goods-resource_add)).

**Heavy or bulky goods** \*

```lua
-- resources/books.lua: 0.6 tonnes per unit of space; food has 0.5, steel 1
resource_add{ name = "books", title = "Books", like = "eletronics", price = { rub = 900, usd = 300 }, fields = { class = "covered, 0.6" } }
```

**One factory, three goods** \*

```lua
factory_lines{ type = "/my_factory", lines = {                         -- tonnes per day with all workers on this line
  food    = { output = { food = 2.0 },    input = { plants = 8.0 } },
  fabric  = { output = { fabric = 0.8 },  input = { plants = 6.4 } },
  clothes = { output = { clothes = 0.4 }, input = { fabric = 1.2 } },
} }
on_load(function()
  for _, b in ipairs(buildings{ type = "/my_factory" }) do line_shares(b, { food = 0.6, fabric = 0.2, clothes = 0.2 }) end
end)
```

**A hut that needs a kit from the customs house** \*

```lua
construction_kit{ type = "/my_hut", vehicle = "/my_kit", fetch = "customs" }          -- the kit is a vehicle of the mod
on_building_window(function(b, win)
  local k = construction_kits(b)
  if k and k.why then win:text{ text = "No kit yet: " .. k.why, color = "#A05000" } end
end)
```

**Distribution offices that buy full containers** \*

```lua
container_orders(true)        -- the player ticks the goods in the window of the office
container_offices(true)       -- its open trucks carry the containers
```

**Names in two languages, no sewer, no research** \*

```lua
local german = (game_text(19047) or ""):find("Forschungsbaum", 1, true)
if german then building_title("/my_hut", "Holzhaus") end               -- $NAME_STR holds the English name
cesspit{ type = "/my_hut" }
```

```lua
-- research/free.lua: this building does not wait for a research of the game
research_free("/my_factory")
```

## Research

**A present for the start**

```lua
on_load(function()
  if data.present then return end
  data.present = true
  research_set("chemistry_init", 1)
  notify("Fraternal aid", "The Soviet Union sends the plans for a chemical industry.")
end)
```

All names: console, `for _, r in ipairs(research_list()) do print(r.name, r.progress) end`

**Medical research runs 50 % faster**

```lua
rule{ target = "research", category = 1, mul = 1.5, source = "Health campaign" }      -- 1 medical, 2 technical, 3 soviet
```

**A reward for every finished research**

```lua
on_research_done(function(r)
  book{ rub = 5000 }
  notify("Science", "Research finished: " .. r.name .. ". Premium: 5,000 roubles.")
end)
```

Your own research: [`examples/tutorial/factory_of_the_month/research/medals.lua`](../examples/tutorial/factory_of_the_month/research/medals.lua) and [8.3](WRSR_Lua_Docs.md#83-research-research_add) of the reference.

## Windows and keys

**A line with a live number in the middle of a building window**

```lua
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  win:insert{ before = "Building maintenance", height = 28, x = 30, color = "#7A1010",
    text = function() return string.format("Education of the workers: %.2f", b.education or 0) end }
end)
```

**A button that does something for this building**

```lua
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  win:button{ text = "Extra shift (5,000 roubles)", w = 260, on_click = function()
    if world.rub < 5000 then notify("Extra shift", "Not enough money.") return end
    book{ rub = -5000 }
    rule{ target = "productivity", building = b.key, mul = 1.3, days = 10, source = "Extra shift" }
    notify("Extra shift", b.display .. " works 30 % better for 10 days.")
  end }
end)
```

**Other words for the game**

```lua
ui.replace_text("Happiness", "Mood of the masses")
```

**A key for a quick look at the situation**

```lua
on_key("F10", function()
  notify("Situation", string.format("%d comrades, %.0f roubles, %.0f dollars", world.citizens, world.rub, world.usd))
end)
```

## Patterns

**Only once per save**

```lua
on_load(function()
  if data.welcome then return end
  data.welcome = true
  book{ rub = 100000 }
  notify("Start-up capital", "The Party gives you 100,000 roubles.")
end)
```

**In 30 days**

```lua
-- world.date is a running number of days, so it also works across the end of the year and after loading
on_load(function() data.surprise_on = data.surprise_on or world.date + 30 end)
on_day(function()
  if data.surprise_on and world.date >= data.surprise_on then
    data.surprise_on = false                                     -- false, not nil: otherwise it starts again on the next load
    notify("Surprise", "30 days are over.")
  end
end)
```

**Every five years**

```lua
on_year(function()
  if world.year % 5 == 0 then notify("Party congress", "Five years are over, comrades.") end
end)
```

**About once in two years, by chance**

```lua
on_month(function()
  if math.random() < 1 / 24 then notify("Inspection", "A delegation from Moscow is here.") end
end)
```

**The best and the worst of a list**

```lua
on_year(function()
  local list = buildings{ kind = 6 }
  if #list == 0 then return end
  table.sort(list, function(a, b) return a.efficiency > b.efficiency end)
  notify("Annual report", "Best: " .. list[1].display .. ", worst: " .. list[#list].display)
end)
```

**A message with a picture**

```lua
on_year(function() notify("New year", "Good luck, comrade.", "notification/gov_propaganda.png") end)
```

The pictures are in `media_soviet/notification` of the game: `gov_architect`, `gov_construction`, `gov_doctor`, `gov_education`, `gov_industry`, `gov_propaganda`, `gov_science`, `gov_secretary`, `gov_transportation`.

## Several mods

**Ask another mod, and work without it too**

```lua
on_load(function()
  local other = mods and mods.factory_of_the_month               -- what its main.lua returned; nil if it is not installed
  local w = other and other.winner()
  if w then log("the winner is " .. w.name) end
end)
```

Mods run in alphabetical order. In `on_load` all of them are there.

**Ask for a new enough version of the API**

```lua
if not (api_version and api_version("0.19")) then
  on_load(function() notify("My mod", "Please update the Lua API (0.19 or newer).") end)
  return
end
```

## Console one-liners

Write one of these into `plugins/lua/console/command.lua` and look at `answer.txt` next to it ([12.1](WRSR_Lua_Docs.md#121-console) of the reference).

| Line | Shows |
|---|---|
| `= world.year` | the year |
| `= table.concat(resources(), " ")` | the names of all goods |
| `= table.concat(building_types("shop"), "\n")` | all building types with "shop" in the name |
| `for _, b in ipairs(buildings{ kind = 6 }) do print(b.key, b.display, b.area, b.efficiency) end` | all factories |
| `for _, a in ipairs(areas()) do print(a.key, a.name, a.buildings) end` | all cities and areas |
| `for _, r in ipairs(rules()) do print(r.id, r.target, r.source, r.mul) end` | all active rules |
| `for _, f in ipairs(factors(buildings{ kind = 6 }[1]).details) do print(f.target, f.source, f.mul) end` | which rule does what to the first factory |
| `for _, r in ipairs(research_list()) do print(r.name, r.progress) end` | all researches |
| `for _, v in ipairs(vehicle_types("706")) do print(v.name, v.speed, v.from, v.to) end` | vehicle types |
| `weather_start("rain", 2)` | makes it rain |
| `game_event_start("price", { resource = "oil", strength = 0.8 })` | a price jump |
