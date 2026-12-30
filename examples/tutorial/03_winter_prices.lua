-- 03_winter_prices.lua: every December clothes get 50 % dearer for 90 days
on_month(function()
  if world.month ~= 12 then return end
  rule{ target = "price", resource = "clothes", mul = 1.5, days = 90, source = "Hard winter" }
  notify("Hard winter", "Clothes cost 50 % more at the customs house for 90 days.")
end)
