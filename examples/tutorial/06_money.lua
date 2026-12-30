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
