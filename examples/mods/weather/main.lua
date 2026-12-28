-- Weather: rain, snow and temperature from the settings window (key F8). Needs the Lua API 0.13.
-- Copy the folder to plugins/lua/mods/ (so that plugins/lua/mods/weather/main.lua exists).
if not (api_version and api_version("0.13")) then log("needs the Lua API 0.13 or newer"); return end

local german = (game_text(19047) or ""):find("Forschungsbaum", 1, true) ~= nil
local function T(de, en) return german and de or en end
local SEASON = { summer = T("Sommer", "summer"), autumn = T("Herbst", "autumn"), winter = T("Winter", "winter") }
local REASON = german and { ["no rain in winter"] = "Im Winter regnet es nicht.", ["snow only in winter"] = "Schnee gibt es nur im Winter.",
  ["no snow in this climate"] = "In diesem Klima schneit es nie.", ["seasons are switched off in the settings of this game"] = "Die Jahreszeiten sind in diesem Spiel ausgeschaltet." } or {}
local message = ""
local S
local function apply()
  game_value("rain", S.rain / 100); game_value("snow", S.snow / 100)
  game_value("temperature", S.temperature + (data.cold_until and data.cold_degrees or 0))       -- data belongs to this mod and is saved
end
local function start(kind, days)
  local ok, why = weather_start(kind, days)
  message = ok and "" or REASON[why] or why
  return ok
end
local function status()
  local w = weather()
  local t = string.format("%s, %.0f °C, ", SEASON[w.season] or T("ohne Jahreszeiten", "no seasons"), w.temperature)
  if w.snow then t = t .. string.format(T("Schnee noch %.1f Tage", "snow for %.1f days"), w.snow_days)
  elseif w.rain_days > 0 then t = t .. string.format(T("Regen noch %.1f Tage", "rain for %.1f days"), w.rain_days)
  else t = t .. T("trocken", "dry") end
  return (t .. string.format(T(". Schnee auf den Straßen: %.0f %%", ". Snow on the roads: %.0f %%"), road_snow() * 100)):gsub("%.(%d)", german and ",%1" or ".%1")
end

S = settings{ title = { de = "Wetter", en = "Weather" },
  { text = status },
  { text = function() return message end, color = "#B02020" },
  { heading = { de = "Jetzt", en = "Now" } },
  { id = "days", title = { de = "Dauer", en = "Length" }, default = 2, min = 1, max = 20, unit = { de = "Tage", en = "days" } },
  { button = { de = "Regen", en = "Rain" }, on_click = function() start("rain", S.days) end },
  { button = { de = "Schnee", en = "Snow" }, on_click = function() start("snow", S.days) end },
  { button = { de = "Schneesturm mit Kältewelle", en = "Snowstorm with a cold wave" }, help = { de = "Schnee, 12 Grad kälter, alle Straßen sofort verschneit", en = "Snow, 12 degrees colder, all roads covered at once" },
    on_click = function() if start("snow", S.days) then data.cold_degrees, data.cold_until = -12, world.date + S.days; road_snow(1); apply() end end },
  { button = { de = "Aufhören", en = "Stop" }, on_click = function() weather_stop(); data.cold_until = nil; message = ""; apply() end },
  { button = { de = "Straßen räumen", en = "Clear the roads" }, on_click = function() road_snow(-1) end },
  { heading = { de = "Immer", en = "Always" } },
  { id = "rain", title = { de = "Wie oft es regnet", en = "How often it rains" }, default = 100, min = 0, max = 800, step = 50, unit = "%", on_change = function() apply() end },
  { id = "snow", title = { de = "Wie oft es schneit", en = "How often it snows" }, default = 100, min = 0, max = 800, step = 50, unit = "%", on_change = function() apply() end },
  { id = "temperature", title = { de = "Wärmer oder kälter", en = "Warmer or colder" }, default = 0, min = -20, max = 20, step = 1, unit = "°C", on_change = function() apply() end },
}
apply()

on_day(function()
  if data.cold_until and world.date >= data.cold_until then data.cold_until = nil; apply() end
end)
on_weather(function(e) log(e.name .. (e.started and " begins" or " ends")) end)
