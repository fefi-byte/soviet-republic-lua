-- Licence production: 100,000 $ per game month, otherwise all licence factories stand still.
-- To use it, copy this file to plugins\lua (and switch the licence plugin off, if you have one).
local FEE  = 100000
local TYPE = "licence_factory"          -- building type of the licence factory

local function resting()
  if data.licence_rule then return end
  data.licence_rule = rule{ target = "production", type = TYPE, set = 0, source = "Licence", save = true }
  data.licence_text = rule{ target = "status_text", type = TYPE, text = "Production stopped! Licence not paid", save = true }
  notify("Licence not paid", "The licence factories stand still until the fee is paid (retried daily).")
end

local function paid()
  if not data.licence_rule then return end
  remove(data.licence_rule); remove(data.licence_text)
  data.licence_rule, data.licence_text = nil, nil
  notify("Licence paid", "The licence factories are running again.")
end

local function charge()
  if #buildings{ type = TYPE } == 0 then return end
  if world.usd >= FEE then
    book{ usd = -FEE }            -- category "import west" follows once its slot is known
    paid()
  else
    resting()
  end
end

on_month(charge)
on_day(function() if data.licence_rule then charge() end end)
