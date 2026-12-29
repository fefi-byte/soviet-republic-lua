# package.py [build folder] : packs LuaApiWaR.dll, window.dll, reference and examples into <build folder>/soviet-republic-lua-<version>.zip
# Run build.sh first. The folder "tesmioloader" in the archive goes over the one of the TesmioLoader.
import os, re, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); BUILD = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, "build")
version = re.search(r'#define VERSION "([^"]+)"', open(os.path.join(ROOT, "src", "part_a.c"), encoding="utf-8").read()).group(1)
target = os.path.join(BUILD, f"soviet-republic-lua-{version}.zip"); P = "tesmioloader/plugins/"
lua_h = open(os.path.join(ROOT, "src", "lua", "lua.h"), encoding="latin-1").read()
notice = "Lua 5.4 (src/lua) is distributed under the following licence:\n\n" + re.search(r"/\*{20,}\n(\* Copyright.*?)\*{20,}/", lua_h, re.S).group(1).replace("\n* ", "\n").replace("\n*\n", "\n\n").lstrip("* ")
install = f"""WRSR Lua {version} for Workers & Resources: Soviet Republic 1.2.0.9 and TesmioLoader 0.4.6

1. Copy the folder "tesmioloader" over the one of the TesmioLoader (workshop item 3773169177).
2. In tesmioloader.ini, section [plugins]:   LuaApiWaR=1   and   window=1
   Goods of your own also need   resources=1
3. The examples are in plugins/lua/examples and are not loaded from there. To try one, copy a script
   to plugins/lua, or a folder from examples/mods to plugins/lua/mods.
4. Small waterworks (optional): copy "media_soviet" over the one of the game and the folder waterworks from
   examples/mods to plugins/lua/mods.
5. Messages and errors are in tesmioloader.log, prefix "lua".

Reference: WRSR_Lua_Docs.md
Source code: https://github.com/fefi-byte/soviet-republic-lua (GPL-3.0, see LICENSE)
"""
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
    for f in ("LuaApiWaR.dll", "window.dll"): z.write(os.path.join(BUILD, f), P + f)
    for d, _, fs in os.walk(os.path.join(ROOT, "examples")):
        for f in sorted(fs): z.write(os.path.join(d, f), P + "lua/examples/" + os.path.relpath(os.path.join(d, f), os.path.join(ROOT, "examples")).replace(os.sep, "/"))
    for d, _, fs in os.walk(os.path.join(ROOT, "tools")):
        for f in sorted(fs):
            if f != "package.py" and "__pycache__" not in d: z.write(os.path.join(d, f), "tools/" + os.path.relpath(os.path.join(d, f), os.path.join(ROOT, "tools")).replace(os.sep, "/"))
    wip = os.path.join(BUILD, "workshop_wip")                                      # own buildings (tools/starter_buildings.py), if they have been built
    for d, _, fs in os.walk(wip):
        for f in sorted(fs): z.write(os.path.join(d, f), "media_soviet/workshop_wip/" + os.path.relpath(os.path.join(d, f), wip).replace(os.sep, "/"))
    z.write(os.path.join(ROOT, "docs", "WRSR_Lua_Docs.md"), "WRSR_Lua_Docs.md"); z.write(os.path.join(ROOT, "LICENSE"), "LICENSE")
    z.writestr("INSTALL.txt", install.replace("\n", "\r\n")); z.writestr("LICENSE-Lua.txt", notice)
print(target)
