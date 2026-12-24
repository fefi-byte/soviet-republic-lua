-- Experience per product: fabric starts with a 50 % yield and gains 2 points per month up to 100 %.
data.yield = data.yield or { fabric = 0.5 }

local ids = {}
local function apply()
  for res, factor in pairs(data.yield) do
    if ids[res] then remove(ids[res]) end
    ids[res] = rule{ target = "output", resource = res, mul = factor, source = "Experience " .. res }
  end
end
apply()

on_month(function()
  for res, factor in pairs(data.yield) do data.yield[res] = math.min(1.0, factor + 0.02) end
  apply()
end)
