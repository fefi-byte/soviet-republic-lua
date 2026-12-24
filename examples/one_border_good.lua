-- one_border_good.lua: a good that is only traded at one border.
--   * only at western customs houses, not visible at all at eastern ones
--   * a fixed price as long as no building in the game produces it (otherwise the price would be 0)
-- Needs a good of your own, e.g. "special_parts" made with resource_add (examples/mods/furniture shows how).
-- Console: = customs_stats()  -> entries added and removed at customs houses

local GOOD = "special_parts"
local PRICE_USD, PRICE_RUB = 900, 1100

if not resource(GOOD) then
  log("one_border_good.lua: the good " .. GOOD .. " is missing - nothing to do")
  return
end

customs_only(GOOD, "west")
rule{ target = "price", resource = GOOD, currency = "usd", set = PRICE_USD, source = "Special parts" }
rule{ target = "price", resource = GOOD, currency = "rub", set = PRICE_RUB, source = "Special parts" }
