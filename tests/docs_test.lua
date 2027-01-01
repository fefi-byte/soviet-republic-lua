-- docs_test.lua: every Lua block in docs/ and README.md must at least be valid Lua, the scripts printed in Getting_Started.md must be the ones in
-- examples/tutorial, every link inside the repository must lead somewhere, and every function of the API must be in the list from A to Z of the reference.
-- Blocks that only show the shape of a call (with "<" or " ...") are skipped. Run in tests/: lua5.4 docs_test.lua
local function read(p) local f = io.open(p, "rb"); if not f then return nil end local t = f:read("a"); f:close(); return t and (t:gsub("\r\n", "\n")) end
local bad, n, skipped, files, links = 0, 0, 0, 0, 0
local function fail(...) bad = bad + 1; print("FAILED " .. table.concat({ ... }, " ")) end
local PAGES = { "README.md", "docs/WRSR_Lua_Docs.md", "docs/Getting_Started.md", "docs/Cookbook.md", "docs/Changelog.md", "docs/release-notes.md", "docs/window.md" }
for _, p in ipairs(PAGES) do
  for block in assert(read("../" .. p), p):gmatch("```lua\n(.-)```") do
    if block:find("%.%.%.[ ,})]") or block:find("%.%.%.\n") or block:find("%-%->") or block:find("^= ") then skipped = skipped + 1
    else
      n = n + 1; local ok, e = load(block, "=" .. p)
      if not ok then fail(e .. "\n" .. block) end
      local name = block:match("^%-%- ([%w_/]+%.lua):")
      local file = name and (read("../examples/tutorial/" .. name) or read("../examples/tutorial/factory_of_the_month/" .. name))
      if file then files = files + 1; if file ~= block then fail(p .. ": " .. name .. " differs from the file in examples/tutorial") end end
    end
  end
end

-- links: [text](file#anchor). Anchors as GitHub makes them: small letters, no punctuation, blanks become "-"
local function plain(t) return (("\n" .. t):gsub("\n```.-\n```", "\n")) end
local anchors = {}
local function anchors_of(p)
  if anchors[p] == nil then
    local t = read("../" .. p); anchors[p] = false
    if t then
      anchors[p] = {}
      for h in (plain(t) .. "\n"):gmatch("\n#+ ([^\n]+)") do anchors[p][h:lower():gsub("[^%w_%- ]", ""):gsub(" ", "-")] = true end
    end
  end
  return anchors[p]
end
local function exists(p) local f = io.open("../" .. p, "rb"); if f then f:close(); return true end return false end
for _, p in ipairs(PAGES) do
  local dir = p:match("^(.*/)") or ""
  for target in plain(read("../" .. p)):gmatch("%]%(([^)%s]+)%)") do
    local file, anchor = target:match("^([^#]*)#?(.*)$")
    local page = target:match("^https://github%.com/fefi%-byte/soviet%-republic%-lua/blob/main/(.+)$")      -- links of the release notes to this repository
    if page then file, anchor = page:match("^([^#]*)#?(.*)$") elseif target == "https://github.com/fefi-byte/soviet-republic-lua#known-trouble" then file, anchor, page = "README.md", "known-trouble", "" end
    if page or not target:find("^%a+:") then
      links = links + 1
      local full = page and file or file == "" and p or dir .. file
      repeat local k; full, k = full:gsub("[^/]+/%.%./", "", 1) until k == 0
      if not exists(full) then fail(p .. ": link to " .. target .. ", no such file")
      elseif anchor ~= "" and full:find("%.md$") and not anchors_of(full)[anchor] then fail(p .. ": link to " .. target .. ", no such heading") end
    end
  end
end

-- the list from A to Z: everything the plugin registers, without debug_ and names that are not meant for scripts
local HIDDEN = { ui = 1, service_debug = 1, building_data = 1, setmetatable = 1, xpcall = 1, load = 1, loadfile = 1, dofile = 1 }
local list, known, count = read("../docs/WRSR_Lua_Docs.md"):match("\n## 16%..*$"), {}, 0
for name in list:gmatch("%[`([%w_.]+)`%]") do known[name] = true end
local dir = io.popen("ls ../src/*.c ../src/*.lua")
for path in dir:lines() do
  local t, names = read(path), {}
  if path:find("%.c$") then
    for name in t:gmatch('{%s*"([%w_]+)"%s*,%s*l_[%w_]+%s*}') do names[name] = true end
    for name in t:gmatch('{%s*"([%w_]+)"%s*,%s*scr_[%w_]+%s*}') do names[name] = true end
    for name in t:gmatch('lua_setglobal%(%w+,%s*"([%w_]+)"') do names[name] = true end
  else for name in ("\n" .. t):gmatch("\nfunction ([%l_][%w_.]*)%(") do names[name] = true end end
  for name in pairs(names) do
    if not HIDDEN[name] and not name:find("^debug_") and not name:find("^__") and not name:find("^%u") then
      count = count + 1
      if not known[name] and not known["ui." .. name] then fail(path .. ": " .. name .. " is missing in the list from A to Z") end
    end
  end
end
dir:close()
print(string.format("docs: %d Lua blocks checked, %d of them with a file in examples/tutorial, %d skipped, %d links, %d functions, %d bad", n, files, skipped, links, count, bad))
os.exit(bad == 0)
