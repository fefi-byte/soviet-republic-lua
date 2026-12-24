-- World event: bad harvest. 15 % chance per year (checked monthly) from 1965 on:
-- plants cost 2.5 times as much for a year. (Plants are priced by a special rule of the game, not
-- from their base price, so the market price is changed directly.)
on_month(function()
  if world.year < 1965 or data.harvest_until and world.date < data.harvest_until then return end
  if math.random() < 0.15 / 12 then
    rule{ target = "price", resource = "plants", mul = 2.5, days = 365, source = "Bad harvest" }
    data.harvest_until = world.date + 365
    notify("Bad harvest in the Eastern Bloc", "Grain prices are exploding.")
  end
end)
