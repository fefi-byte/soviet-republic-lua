-- education_bonus.lua: a better educated workforce gives a bonus.
-- School stays the minimum - the game itself enforces that (uneducated citizens only look for a school).
-- The bonus follows the average education of the workers present: 1.0 (all school) = 0 %, 2.0 (all university) = BONUS_MAX.
--   amount:     productivity x (1 + bonus)     -> more goods per day
--   efficiency: raw materials x (1 - bonus)    -> less raw material for the same product
local BONUS_MAX = 0.25
local STEPS = 10                        -- bonus in steps of 0.1 education

-- one rule for productivity and one for raw materials per band of education (factories only)
for i = 0, STEPS do
  local from = 1 + i / STEPS
  local bonus = (i == STEPS) and BONUS_MAX or BONUS_MAX * (i + 0.5) / STEPS
  local below = (i < STEPS) and (from + 1 / STEPS) or nil
  local source = string.format("Education %.1f", from)
  rule{ target = "productivity", kind = 6, education_min = from, education_below = below, mul = 1 + bonus, source = source }
  rule{ target = "input",        kind = 6, education_min = from, education_below = below, mul = 1 - bonus, source = source }
end

-- two lines in the building window
local open = {}
local function lines(b)
  local e = b.education or 0
  local f = factors(b)
  local output = (f.productivity_mul or 1) - 1
  local input = 0
  for k, v in pairs(f) do if k:sub(1, 6) == "input_" then input = 1 - v; break end end
  return string.format("Education of the workforce: %.2f (about %.0f %% with a degree)", e, math.max(0, math.min(1, e - 1)) * 100),
         string.format("Education bonus: +%.0f %% output, -%.0f %% raw materials", output * 100, input * 100)
end
on_building_window(function(b, win)
  if b.kind ~= 6 or (b.workers_needed or 0) <= 0 then return end
  local first, second = lines(b)
  win:text{ id = "education1", text = first, size = 18, color = "#990000" }
  win:text{ id = "education2", text = second, size = 16 }
  open[#open + 1] = { b = b, win = win }
end)
on_day(function()
  for i = #open, 1, -1 do
    local o = open[i]
    local ok = pcall(function() local a, c = lines(o.b); o.win:set("education1", { text = a }); o.win:set("education2", { text = c }) end)
    if not ok then table.remove(open, i) end   -- window closed or building gone
  end
end)
