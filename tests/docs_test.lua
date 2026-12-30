-- docs_test.lua: every Lua block in docs/ and README.md must at least be valid Lua, and the scripts printed in Getting_Started.md must be
-- the ones in examples/tutorial. Blocks that only show the shape of a call (with "<" or " ...") are skipped. Run in tests/: lua5.4 docs_test.lua
local function read(p) local f = io.open(p, "rb"); if not f then return nil end local t = f:read("a"):gsub("\r\n", "\n"); f:close(); return t end
local bad, n, skipped, files = 0, 0, 0, 0
for _, p in ipairs{ "../README.md", "../docs/WRSR_Lua_Docs.md", "../docs/Getting_Started.md", "../docs/Cookbook.md" } do
  for block in assert(read(p), p):gmatch("```lua\n(.-)```") do
    if block:find("%.%.%.[ ,})]") or block:find("%.%.%.\n") or block:find("%-%->") or block:find("^= ") then skipped = skipped + 1
    else
      n = n + 1; local ok, e = load(block, "=" .. p)
      if not ok then bad = bad + 1; print("FAILED " .. e .. "\n" .. block) end
      local name = block:match("^%-%- ([%w_/]+%.lua):")
      local file = name and (read("../examples/tutorial/" .. name) or read("../examples/tutorial/factory_of_the_month/" .. name))
      if file then files = files + 1; if file ~= block then bad = bad + 1; print("FAILED " .. p .. ": " .. name .. " differs from the file in examples/tutorial") end end
    end
  end
end
print(string.format("docs: %d Lua blocks checked, %d of them with a file in examples/tutorial, %d skipped, %d bad", n, files, skipped, bad))
os.exit(bad == 0)
