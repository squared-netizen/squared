-- sq/build/template.lua: template.android.cpp's build, for sqmake (0.8.1 or
-- later): squared, the app's native library and its APK, with no shell;
-- sqmake's verbs
-- (install, run) and Android's own words (logcat, devices, uninstall) from
-- squared's Android platform (squared/build/android.lua). `sqmake --debug
-- VERB` is the debug build (below). A project's build.lua says what
-- is its own and includes this:
--
--   app = {name = "mygame"}
--   include("sq/build/template.lua")
--
-- The settings: sq/build/app.lua's, every template's (name, std, optimize,
-- uses, squared, exclude, flags, link), and Android's own (all optional):
--   app = {
--     name = "mygame",            -- libNAME.so, build/NAME.apk
--     title = nil,                -- the name its version line in the log gives,
--                                 -- where a person knows it by another ("sqIDE")
--     uses = {},                  -- squared's modules outside squared.all
--                                 -- (`import squared;`) the app imports:
--                                 -- "sq.settings" (the Settings screen;
--                                 -- brings sq.dialogs and sq.preferences),
--                                 -- "sq.dialogs", "sq.preferences"
--     squared = nil,              -- which squared: a version ("1.0.0"), or a
--                                 -- folder of its own ("squared": vendored,
--                                 -- the expert's way)
--     optimize = true,            -- false: -O0 -g (squared's too) instead of -O2
--     min_sdk = 28,               -- the sysroot package's API level
--     target_sdk = 28,
--     background = true,          -- nothing since 0.20.0: every app carries
--                                 -- squared's background service, so that
--                                 -- its models can go on off the screen
--     debuggable = false,         -- a release build that run-as reaches
--     console = true,             -- the debug build's Console (CONSOLE=app)
--     dev_log = 5555,             -- and its log, to this UDP port (DEV_LOG=1)
--     tool_api = nil,             -- "Name": it serves the API the sqterm-*
--                                 -- commands ask Android through (an app with
--                                 -- sqterm's shell), by this name to a person
--     turn_to_type = false,       -- true: a window held one way (the manifest's
--                                 -- screenOrientation) turns as the phone is
--                                 -- held while the keyboard is up
--     libraries = {},             -- uses' old name, without "sq.": "settings"
--     shared = {},                -- what the app and squared must agree on:
--                                 -- -DSQUARED_TELEGRAPH_...=, -DSQUARED_CONSOLE=1
--     key = nil,                  -- apkpack's key (~/.android/apkpack.pem)
--     package = nil,              -- the manifest's package: for run, uninstall
--     device = {"bash", "tools/device.sh"},
--                                 -- what talks to the device (build/android.lua)
--     sqgui_gen = "sqgui-gen",    -- for sq/names.json, sq/layouts/
--     setting_keys = false,       -- true: settings.json's keys as constants
--                                 -- (settings.hpp: settings::code_tab_width),
--                                 -- sqgui-gen 0.9.0 or later
--     sqconsole = "sqconsole",    -- `sqmake console`: a debug build's Console
--     assets = "sq_app/assets",   -- the folder packed as assets/: another
--                                 -- (one the build file fills) gives a debug
--                                 -- build assets a release leaves out
--     native = {},                -- more native libraries in the APK, each
--                                 -- {name, srcs, uses}: libNAME.so beside the
--                                 -- app's, built with its flags, linking the
--                                 -- squared modules `uses` names ({"sq.plugin"}),
--                                 -- not squared.all (sqIDE's play window host)
--     play = nil,                 -- the app linked again as a game library
--                                 -- for a play window (sq.plugin's Play;
--                                 -- sqIDE's test play): {name = "sqgame-play",
--                                 -- make = "sqgame::play::make"}, the app's
--                                 -- own objects in build/libNAME.so
--   }
--
-- Kits and packages add to it through their own sq/build/kit_*.lua and
-- sq/build/package_*.lua (below).
--
-- The template's layout: sq_app/src/**/*.cpp and *.cppm (the app: its own
-- modules too, ordered by what they import), sq_android/ (the manifest, res/,
-- and any *.cpp of its own; how the app meets Android is squared's, its
-- android/app/), sq_app/third_party/**/*.c, sq_android/AndroidManifest.xml,
-- res/ and assets/. classes.dex is squared's shims (tools/dexgen/shims.dex,
-- committed): nothing is built to run during the build. An app with
-- sq/names.json or sq/layouts/ needs sqgui-gen, the SDK's (pkg
-- install sqgui).

-- The settings, read as every template reads them (sq/build/app.lua),
-- and which squared: the SDK's, installed by version (pkg install squared:
-- $PREFIX/share/squared/<version>/squared, the newest unless app.squared
-- names one), so every workspace on the device shares one copy and one
-- build cache. The escape hatch, for a workspace that changes squared
-- itself: a copy of its own, a squared/ folder beside build.lua (squared-pg
-- adds one when asked; app.squared = "squared" or any path says so too),
-- which is used whenever it is there.
local libraries = {}
for _, lib in ipairs(app and type(app) == "table" and app.libraries or {}) do
  libraries[#libraries + 1] = "sq." .. tostring(lib)
end
local s = include("sq/build/app.lua").read{
  template = "template.android.cpp", squared = true, uses = libraries,
  extra = {"min_sdk", "target_sdk", "background", "debuggable", "console", "dev_log", "tool_api", "libraries", "shared",
           "key", "package", "device", "sqgui_gen", "sqgen", "sqconsole", "assets", "native", "play", "turn_to_type", "title",
           "setting_keys"},
}
local a = s.app
local name = s.name
local sq = s.root
local api = a.min_sdk or 28

-- POSIX cksum (what the Console's port is made from: the package's).
local function cksum(s)
  local t = {}
  for i = 0, 255 do
    local c = i << 24
    for _ = 1, 8 do
      if c & 0x80000000 ~= 0 then c = ((c << 1) ~ 0x04C11DB7) & 0xffffffff else c = (c << 1) & 0xffffffff end
    end
    t[i] = c
  end
  local crc = 0
  local function add(b) crc = ((crc << 8) & 0xffffffff) ~ t[((crc >> 24) ~ b) & 0xff] end
  for i = 1, #s do add(s:byte(i)) end
  local n = #s
  while n > 0 do add(n & 0xff); n = n >> 8 end
  return (~crc) & 0xffffffff
end

-- The debug build (`sqmake --debug`, in build/debug): a
-- CONSOLE=app DEV_LOG=1 build, debuggable so run-as reaches it. Its Console
-- and its log are the app's (squared's libraries are the same either way).
local debug_flags = {}
if mode.debug then
  if a.console ~= false then
    -- Its sizes are squared's own defaults (console/src/limits.cppm).
    debug_flags[#debug_flags + 1] = "-DSQUARED_CONSOLE=1"
    -- Its bridge, which sqconsole reaches (`sqmake console`): a port from
    -- the package and a secret made once, in build/dev/bridge.conf, the
    -- file the Console client reads (sqconsole: the same port, POSIX cksum).
    if a.package then
      local port = 20000 + cksum(a.package) % 20000
      local conf = "build/dev/bridge.conf"
      local text = read_file(conf) or ""
      local secret = text:match("secret=(%x+)")
      if not text:find("port=" .. port .. "\n", 1, true) or not secret or #secret ~= 32 then
        local bytes = read_file("/dev/urandom", 16)
        if not bytes or #bytes ~= 16 then error("sq/build/template.lua: no /dev/urandom for the Console's secret") end
        secret = bytes:gsub(".", function(c) return string.format("%02x", c:byte()) end)
        write_file(conf, string.format("port=%d\nsecret=%s\npackage=%s\n", port, secret, a.package))
      end
      debug_flags[#debug_flags + 1] = {"-DSQUARED_BRIDGE_PORT=" .. port,
                                       "-DSQUARED_BRIDGE_SECRET_HIGH=0x" .. secret:sub(1, 16) .. "ULL",
                                       "-DSQUARED_BRIDGE_SECRET_LOW=0x" .. secret:sub(17, 32) .. "ULL"}
    end
  end
  if a.dev_log ~= false then debug_flags[#debug_flags + 1] = "-DSQUARED_DEV_LOG=" .. tostring(a.dev_log or 5555) end
end
local optimise = s.optimise

local t = toolchain.sdk(sq .. "/build/toolchain.lua")
-- Kits and packages: every sq/build/kit_*.lua (a kit's, generated;
-- kit.opengl's, say), then every sq/build/package_*.lua (a package's),
-- returns what it adds, {id, flags, link, srcs, deps, graphics}, in the
-- order of their names: square adds and updates one by its file, never this
-- one. They are read before squared, because a rendering kit chooses
-- squared's graphics backend: kit.opengl says graphics = "gles".
local kit_parts = {}
local parts = glob("sq/build/kit_*.lua")
for _, f in ipairs(glob("sq/build/package_*.lua")) do parts[#parts + 1] = f end
for _, file in ipairs(parts) do
  local k = include(file)
  if type(k) ~= "table" then
    error(file .. ": a kit's or package's build file returns {id, flags, link, srcs, deps, graphics}", 0)
  end
  kit_parts[#kit_parts + 1] = k
end

-- The graphics backend: the one a rendering kit chooses, or gles, as before
-- there were rendering kits. Two kits that choose differently are refused
-- (square refuses them too: both take render.backend).
local graphics, chosen_by = "gles", nil
for _, k in ipairs(kit_parts) do
  if k.graphics then
    if chosen_by and k.graphics ~= graphics then
      error((k.id or "a kit") .. " chooses graphics = \"" .. k.graphics .. "\", but " .. chosen_by ..
            " chose \"" .. graphics .. "\": a project has one rendering kit", 0)
    end
    graphics, chosen_by = k.graphics, k.id or "a kit"
  end
end

squared_settings = {root = sq, platform = "android", graphics = graphics, debug = not optimise, flags = a.shared or {}}
local squared = include(sq .. "/build/squared.lua")

-- The app's sources: its own, the platform side, the C it carries; and
-- native-app-glue (squared's copy), whose entry point nothing else names.
local excluded = {}
for _, f in ipairs(a.exclude or {}) do excluded[f] = true end
local srcs = {}
local function add(list)
  for _, f in ipairs(list) do
    if not excluded[f] then srcs[#srcs + 1] = f end
  end
end
add(glob("sq_app/modules/**/*.cppm"))
add(glob("sq_app/src/**/*.cppm"))
add(glob("sq_app/src/**/*.cpp"))
if squared.no_threads then squared.no_threads(srcs) end -- squared before 1.84.0
add(glob("sq_android/*.cpp"))
-- How the app meets Android: squared's platform layer, compiled with the
-- app's flags (its Console's port is the app's). A project with an entry.cpp
-- of its own in sq_android/ keeps it: the expert's way, and an older one's.
local platform_flags = {}
if #glob("sq_android/entry.cpp") == 0 then
  local layer = glob(sq .. "/android/app/*.cpp")
  if #layer == 0 then
    error("this squared (" .. sq .. ") is older than 1.76.0 and has no Android platform layer: " ..
          "pkg upgrade squared, or keep an entry.cpp in sq_android/", 0)
  end
  add(layer)
  platform_flags = {"-DSQUARED_APP_NAME=\"" .. name .. "\"",
                    a.tool_api and "-DSQUARED_TOOL_API=\"" .. a.tool_api .. "\"" or {},
                    a.turn_to_type and "-DSQUARED_TURN_TO_TYPE=1" or {}}
end
add(glob("sq_app/third_party/**/*.c"))
-- Which build this is (docs/plans/versions.md): the version stamp, a source
-- of the app's library written again only when a number changes
-- (build/version.lua), and the build id every library here is linked with.
local version = include(sq .. "/build/version.lua")
local numbers = version.numbers{app = a.title or name, squared = sq}
srcs[#srcs + 1] = version.stamp(numbers)
local glue = sq .. "/third_party/native_app_glue"
-- Google's code, with its own warnings: compiled without the app's (squared's
-- build compiles it so too), and linked as an object, not from an archive.
local glue_obj = rules.cc(glue .. "/android_native_app_glue.c", {optimise and {"-O2"} or {"-O0", "-g"}, "-fPIC", "-w", "-I" .. glue})

-- Kits and packages (read above): what each adds.
local kit_flags, kit_link, kit_deps = {}, {}, {}
for _, k in ipairs(kit_parts) do
  kit_flags[#kit_flags + 1] = k.flags or {}
  kit_link[#kit_link + 1] = k.link or {}
  for _, d in ipairs(k.deps or {}) do kit_deps[#kit_deps + 1] = d end
  add(k.srcs or {})
end

-- sqgui-gen (sqgui's; once squared's sqgen): sq/names.json and sq/layouts/*.json
-- into C++ (names.hpp, layouts.hpp, layouts.cpp in build/gen), for an app
-- with either; the app's sources include them, so every compile waits. An
-- app with neither builds without it. With app.setting_keys, the assets'
-- settings.json too: settings.hpp, every setting's key a constant (squared's
-- settings cards plan, question 3), so a mistyped key fails to compile. sqgui-gen is the SDK's, on PATH (or
-- app.sqgui_gen; app.sqgen, its old name, still says so), as sqedit is.
local gen_flags, after = {}, {}
local names = glob("sq/names.json")
local layouts = glob("sq/layouts/*.json")
local settings_json = a.setting_keys and glob((a.assets or "sq_app/assets") .. "/settings.json") or {}
if #names + #layouts + #settings_json > 0 then
  local gen = toolchain.build .. "/gen"
  -- Which files there are, so adding or removing one regenerates too.
  local inputs = {}
  for _, f in ipairs(names) do inputs[#inputs + 1] = f end
  for _, f in ipairs(layouts) do inputs[#inputs + 1] = f end
  for _, f in ipairs(settings_json) do inputs[#inputs + 1] = f end
  local listed = write_file(gen .. "/inputs", table.concat(inputs, "\n") .. "\n")
  local cmd = {a.sqgui_gen or a.sqgen or "sqgui-gen"}
  if #names > 0 then cmd[#cmd + 1] = {"--names", names[1]} end
  if #layouts > 0 then cmd[#cmd + 1] = {"--layouts", "sq/layouts"} end
  if #settings_json > 0 then cmd[#cmd + 1] = {"--settings", settings_json[1]} end
  cmd[#cmd + 1] = {"--out", gen}
  local cpp = gen .. "/layouts.cpp"
  -- touch: sqgui-gen leaves an unchanged file as it was.
  target{out = cpp, ins = {inputs, listed}, desc = "sqgui-gen", cmds = {cmd, {"touch", cpp}}}
  -- What layouts.cpp imports (sqgui-gen writes these three).
  srcs[#srcs + 1] = {cpp, imports = {"sq.gui", "sq.messaging", "std"}}
  gen_flags = {"-I" .. gen}
  after = {cpp}
end

-- FreeType's API (FT_EXPORT: default visibility) stays inside: it is
-- squared_font's, not the app's to export; nor is the C++ runtime's (the
-- runtimes package's libc++.a carries the unwinder too).
-- Android's libraries, named by path in the sysroot (a bare -lEGL could bind
-- another EGL, such as libglvnd's X11 one on a desktop sysroot).
local platform = t.sysroot .. "/usr/lib/aarch64-linux-android/" .. api
-- The graphics API's own libraries: EGL and GLES 3 for gles, the Vulkan
-- loader for vulkan (kit.vulkan); none for null.
local graphics_libs = {}
if graphics == "gles" then
  graphics_libs = {platform .. "/libEGL.so", platform .. "/libGLESv3.so"}
elseif graphics == "vulkan" then
  graphics_libs = {platform .. "/libvulkan.so"}
end
-- squared's libraries the app uses (app.uses, sq/build/uses.lua), before
-- squared.all: what they use is in it.
local deps = s.link(squared)
if #platform_flags > 0 then deps[#deps + 1] = squared.android end
deps[#deps + 1] = squared.all
for _, d in ipairs(kit_deps) do deps[#deps + 1] = d end
local app_flags = {"-std=" .. s.std, gen_flags, debug_flags, platform_flags, optimise and {"-O2"} or {"-O0", "-g"}, "-Wall", "-Wextra", "-Wpedantic", "-fPIC", "-fvisibility=hidden", "-DANDROID", "-I" .. glue, kit_flags, a.flags or {}}
local runtime_link = {"-Wl,--exclude-libs,libsquared_font.a",
                      "-Wl,--exclude-libs,libsquared_freetype.a", "-Wl,--exclude-libs,libc++.a:libc++abi.a:libunwind.a", "-pthread", "-landroid", "-llog"}
local so = shlib{
  name = name,
  srcs = srcs,
  objs = {glue_obj},
  deps = deps,
  after = after,
  flags = app_flags,
  link = {"-Wl,--hash-style=both", "-Wl,--gc-sections", "-Wl,--no-undefined", runtime_link,
          graphics_libs, kit_link, version.link, a.link or {}},
}

-- The app as a game library for a play window (app.play): the app's own
-- objects and glue (the same ones its library links, so nothing is compiled
-- twice) linked again as squared's plugin_library, whose one export is the
-- entry, its squared and libc++ kept inside. The play window's host loads it
-- (sq.plugin) and asks for its Play; the app tells a play start from its own
-- by which of its functions Android's activity reaches.
if a.play then
  local p = a.play
  if type(p) ~= "table" or not p.name or not p.make then
    error('build.lua: app.play: {name = "mygame-play", make = "mygame::play::make"}', 0)
  end
  -- Where sqmake puts a source's object (its object_of): <build>/obj/<path>.o,
  -- ".." as "__" and a leading "/" as "_/".
  local function object_of(src)
    local parts = {}
    if src:sub(1, 1) == "/" then parts[1] = "_" end
    for part in src:gmatch("[^/]+") do
      if part ~= "." then parts[#parts + 1] = part == ".." and "__" or part end
    end
    return toolchain.build .. "/obj/" .. table.concat(parts, "/") .. ".o"
  end
  local objs = {glue_obj}
  for _, src in ipairs(srcs) do
    objs[#objs + 1] = object_of(type(src) == "table" and src[1] or src)
  end
  squared.plugin_library{
    name = p.name,
    objs = objs,
    after = after,
    deps = deps,
    flags = app_flags,
    link = {"-Wl,--hash-style=both", "-Wl,--gc-sections", runtime_link,
            graphics_libs, kit_link, version.link, a.link or {}},
    plugin = p.make,
  }
end

-- The APK's copy is stripped (--strip-unneeded keeps the dynamic symbols the
-- loader and dladdr() read); build/libNAME.so keeps its symbols for addr2line.
-- A debug build's copy keeps its function table (.symtab; --strip-debug
-- drops only debug information), so the Console's allocation lines name
-- functions on the phone (sq.dev reads the table from the APK); a release
-- build's has none. llvm-objcopy, which sqterm's llvm package has (llvm-strip
-- it may not).
local strip = mode.debug and "--strip-debug" or "--strip-unneeded"
local stripped = toolchain.build .. "/apk/" .. name .. "/lib" .. name .. ".so"
target{out = stripped, ins = {so}, desc = "strip lib" .. name .. ".so", cmds = {
  {t.llvm_bin .. "/llvm-objcopy", strip, so, stripped},
}}

-- More native libraries in the APK (app.native): each built with the app's
-- flags, against the squared modules it names alone, stripped as the app's.
local apk_files = {{"lib/arm64-v8a/lib" .. name .. ".so", stripped}}
for _, n in ipairs(a.native or {}) do
  if type(n) ~= "table" or not n.name or not n.srcs then
    error("build.lua: app.native: each {name = ..., srcs = {...}, uses = {...}}", 0)
  end
  local native_deps = {}
  for _, u in ipairs(n.uses or {}) do
    local lib = squared[(tostring(u):gsub("^sq%.", ""))]
    native_deps[#native_deps + 1] = lib or error("app.native: squared has no module " .. tostring(u), 0)
  end
  local lib = shlib{
    name = n.name,
    srcs = n.srcs,
    deps = native_deps,
    flags = app_flags,
    link = {"-Wl,--hash-style=both", "-Wl,--gc-sections", "-Wl,--no-undefined", runtime_link, version.link},
  }
  local out = toolchain.build .. "/apk/" .. n.name .. "/lib" .. n.name .. ".so"
  target{out = out, ins = {lib}, desc = "strip lib" .. n.name .. ".so", cmds = {
    {t.llvm_bin .. "/llvm-objcopy", strip, lib, out},
  }}
  apk_files[#apk_files + 1] = {"lib/arm64-v8a/lib" .. n.name .. ".so", out}
end
apk_files[#apk_files + 1] = {"classes.dex", sq .. "/tools/dexgen/shims.dex"}

-- The manifest: the build's copy, with versionCode and versionName from the
-- workspace's version (build/version.lua: docs/plans/versions.md), and
-- squared's background service added: a model goes on when the window closes
-- while its notification shows (App::keep_running). Each change is made
-- once, and the file in sq_android/ is never written.
local manifest = version.manifest("sq_android/AndroidManifest.xml", numbers)
do
  local out = toolchain.build .. "/background/AndroidManifest.xml"
  local sqedit = {"sqedit", "sub", "--in-place", "--expect", "1"}
  target{out = out, ins = {manifest}, desc = "manifest (background service)", cmds = {
    {"cp", manifest, out},
    {sqedit, "-x", '{%s*} "<application" {%s*}',
     '{1}<uses-permission android:name="android.permission.FOREGROUND_SERVICE" />\\n' ..
     '{1}<uses-permission android:name="android.permission.FOREGROUND_SERVICE_SPECIAL_USE" />\\n' ..
     '{1}<uses-permission android:name="android.permission.WAKE_LOCK" />\\n' ..
     '{1}<uses-permission android:name="android.permission.POST_NOTIFICATIONS" />\\n{1}<application{2}', out},
    -- hasCode: true, whether it said false or true already.
    {sqedit, [['android:hasCode="' ("false" / "true") '"']], 'android:hasCode="true"', out},
    {sqedit, "-x", '{%s*} "</application>" {.*}',
     '{1}    <service android:name="dev.squared.ModelService" android:exported="false" ' ..
     'android:foregroundServiceType="specialUse">\\n' ..
     '{1}        <property android:name="android.app.PROPERTY_SPECIAL_USE_FGS_SUBTYPE" ' ..
     'android:value="Keeps the work going that the user started when they leave the app, until they end it from the notification" />\\n' ..
     '{1}    </service>\\n{1}</application>{2}', out},
  }}
  manifest = out
end

-- The debug build's Console bridge and dev log are sockets on the phone
-- (`sqmake console`), which Android refuses without INTERNET. The debug
-- APK gets a copy of the manifest with it; the release keeps the manifest
-- as written, with no INTERNET unless the app asks for it there.
if mode.debug and (a.console ~= false or a.dev_log ~= false)
   and not (read_file(manifest) or ""):find("android.permission.INTERNET", 1, true) then
  local out = toolchain.build .. "/sockets/AndroidManifest.xml"
  target{out = out, ins = {manifest}, desc = "manifest (INTERNET, for the debug sockets)", cmds = {
    {"cp", manifest, out},
    {"sqedit", "sub", "--in-place", "--expect", "1", "-x", '{%s*} "<application" {%s*}',
     '{1}<uses-permission android:name="android.permission.INTERNET" />\\n{1}<application{2}', out},
  }}
  manifest = out
end

-- squared's asset index (assets/SQ-INF/index): every asset path, sorted,
-- written only when it changes; apkpack link checks it against the files.
local assets = a.assets or "sq_app/assets"
local listed = {}
for _, f in ipairs(glob(assets .. "/**/*")) do
  local rel = f:sub(#assets + 2)
  if not rel:match("^SQ%-INF/") then listed[#listed + 1] = rel end
end
table.sort(listed)
if #listed > 0 then write_file(assets .. "/SQ-INF/index", table.concat(listed, "\n") .. "\n") end

local built = apk{
  name = name,
  manifest = manifest,
  res = "sq_android/res",
  assets = #listed > 0 and assets or nil,
  min_sdk = api,
  target_sdk = a.target_sdk or 28,
  debuggable = a.debuggable or mode.debug,
  key = a.key,
  files = apk_files,
}

-- The verbs and Android's own words: squared's Android platform says what
-- each does (squared/build/android.lua); a verb the build file says after
-- this include wins.
include(sq .. "/build/android.lua").verbs{apk = built, library = so, name = name, package = a.package, device = a.device,
                                          sqconsole = a.sqconsole, bridge = "build/dev/bridge.conf"}

return built
