# package.py [build folder] : packs LuaApiWaR.dll, window.dll and the licences into <build folder>/soviet-republic-lua-<version>.zip
# Run build.sh first. Only the API: no examples, no buildings, no pictures. The folder "tesmioloader" goes over the one of the TesmioLoader.
import os, re, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); BUILD = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, "build")
version = re.search(r'#define VERSION "([^"]+)"', open(os.path.join(ROOT, "src", "part_a.c"), encoding="utf-8").read()).group(1)
target = os.path.join(BUILD, f"soviet-republic-lua-{version}.zip")
lua_h = open(os.path.join(ROOT, "src", "lua", "lua.h"), encoding="latin-1").read()
notice = "Source code of this plugin: https://github.com/fefi-byte/soviet-republic-lua (GPL-3.0, see LICENSE)\n\nIt contains Lua 5.4, distributed under the following licence:\n\n" + re.search(r"/\*{20,}\n(\* Copyright.*?)\*{20,}/", lua_h, re.S).group(1).replace("\n* ", "\n").replace("\n*\n", "\n\n").lstrip("* ")
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
    for f in ("LuaApiWaR.dll", "window.dll"): z.write(os.path.join(BUILD, f), "tesmioloader/plugins/" + f)
    z.write(os.path.join(ROOT, "LICENSE"), "LICENSE"); z.writestr("LICENSE-Lua.txt", notice)
print(target)
