-- build/squared.lua: squared's own libraries, for sqmake (0.6.0 or later:
-- squared's headers import its modules, which 0.6.0 reads).
-- A workspace's build includes it, after toolchain.sdk(), and links what it
-- returns:
--
--   toolchain.sdk("squared/build/toolchain.lua")
--   local squared = include("squared/build/squared.lua")
--   shlib{name = "game", srcs = glob("sq_app/src/*.cpp"), deps = {squared.all}}
--
-- The same libraries make's build makes (Makefile, build/common.mk, each
-- module's Makefile), from the same sources: each module's interfaces
-- (*.cppm, not its tests') and src/**/*.cpp, the graphics backend's folder,
-- the Android-only sources on Android, and the C code squared carries
-- (yyjson, stb_image, FreeType) compiled as C with squared's warnings off.
-- Module order is sqmake's (it reads each source's import lines); the
-- dependencies below give each link its order.
--
-- Settings, from the including file (all optional):
--   squared_settings = {
--     root = "squared",       -- this folder, from the build file's
--     platform = "android",   -- or "host": no Android-only sources (a
--                             -- build of squared's tools, such as sqconsole,
--                             -- for this machine)
--     graphics = "gles",      -- or "null" or "vulkan"; on Android, gles by default
--     hlsl_resource_dir = nil, -- vulkan: a clang resource folder holding
--                             -- hlsl.h, for a clang whose own has none
--                             -- (apt.llvm.org's; sqterm's has it)
--     debug = false,          -- -O0 -g instead of -O2 -DNDEBUG
--     flags = {},             -- what the app and squared must agree on: the
--                             -- Telegraph's and the Console's sizes
--                             -- (-DSQUARED_TELEGRAPH_RING=..., -DSQUARED_CONSOLE=1);
--                             -- a size goes to the one module that reads it
--                             -- (its_own, below), and the app reads it there
--   }
--
-- Every library gives its users the include root (<squared/...>) and those
-- shared flags; the modules themselves reach them through sqmake's module
-- path.

local s = squared_settings or {}
local root = s.root or "squared"
local platform = s.platform or "android"
local graphics = s.graphics or (platform == "android" and "gles" or "null")

-- Headers are included as <squared/...>: the folder above squared/.
local public_root = root:match("^(.*)/[^/]+$") or "."

-- build/common.mk's flags (the toolchain gives the standard, the target and
-- the rest that changes a compiled module).
local optimise = s.debug and {"-O0", "-g"} or {"-O2", "-DNDEBUG"}
local warnings = {"-Wall", "-Wextra", "-Wpedantic", "-Wshadow", "-Wconversion", "-Wsign-conversion"}
-- -fPIC: the libraries go into the app's shared library.
local codegen = {"-fno-common", "-ffunction-sections", "-fdata-sections", "-fvisibility=hidden", "-fPIC"}
-- A size one module reads is that module's flag alone: on every command, a
-- change to one would compile every file there is (docs/plans/rebuild-size.md).
-- The rest (SQUARED_CONSOLE and the like) are read in many places: everyone's.
local its_own = {SQUARED_TELEGRAPH_ = "messaging", SQUARED_CONSOLE_ = "console"}
local sizes, everyones = {messaging = {}, console = {}}, {}
local function sort_flag(f)
  if type(f) == "table" then
    for _, v in ipairs(f) do sort_flag(v) end
    return
  end
  for prefix, name in pairs(its_own) do
    if f:find("-D" .. prefix, 1, true) == 1 then
      sizes[name][#sizes[name] + 1] = f
      return
    end
  end
  everyones[#everyones + 1] = f
end
sort_flag(s.flags or {})
local shared = {"-I" .. public_root, everyones}
local cxx = {optimise, warnings, codegen, shared, "-Xclang", "-fmodules-embed-all-files"}
-- Third-party C: its own warnings are not squared's to keep.
local c = {"-x", "c", "-std=c11", optimise, codegen, "-w"}

local function without_tests(files)
  local out = {}
  for _, f in ipairs(files) do
    if not f:find("/test/", 1, true) then out[#out + 1] = f end
  end
  return out
end
-- A module's sources: everything under src/ (src/common/, src/detail/ and
-- the like included), but the backends' folders (src/gles/, src/null/),
-- which the backend chosen adds back, and tests.
local function sources(dir)
  local out = {}
  for _, f in ipairs(without_tests(glob(dir .. "/src/**/*.cpp"))) do
    -- A backend's folder (gles, null, vulkan) comes in only when it is chosen.
    if not f:find("/src/gles/", 1, true) and not f:find("/src/null/", 1, true) and
       not f:find("/src/vulkan/", 1, true) then out[#out + 1] = f end
  end
  return out
end
local function join(...)
  local out = {}
  for _, list in ipairs({...}) do
    for _, f in ipairs(list) do out[#out + 1] = f end
  end
  return out
end

-- The C squared carries, a library each.
local tp = root .. "/third_party"
local yyjson = library{name = "squared_yyjson", srcs = {tp .. "/yyjson/yyjson.c"}, flags = c,
                       public = {flags = {"-I" .. tp .. "/yyjson"}}}
local stb = library{name = "squared_stb", srcs = {tp .. "/stb/stb_image_impl.c"}, flags = c,
                    public = {flags = {"-I" .. tp .. "/stb"}}}
-- zstd: squared's one copy (sq.data's compress and decompress, sq.cart's
-- cartridges); what else wants it links this library, not a copy of its own.
local zstd = library{name = "squared_zstd", srcs = {tp .. "/zstd/zstd.c"},
                     flags = {c, "-DZSTD_MULTITHREAD=0"}, public = {flags = {"-I" .. tp .. "/zstd"}}}
local freetype_includes = {"-I" .. root .. "/font/src/freetype", "-I" .. tp .. "/freetype/include"}
local freetype_sources = {}
for _, f in ipairs({"base/ftbase.c", "base/ftinit.c", "base/ftsystem.c", "base/ftdebug.c",
                    "base/ftbitmap.c", "base/ftsynth.c", "base/ftglyph.c", "base/ftmm.c",
                    "truetype/truetype.c", "sfnt/sfnt.c", "smooth/smooth.c", "autofit/autofit.c",
                    "cff/cff.c", "psaux/psaux.c", "pshinter/pshinter.c", "psnames/psnames.c"}) do
  freetype_sources[#freetype_sources + 1] = tp .. "/freetype/src/" .. f
end
-- Lua 5.4.7 (third_party/lua/README.md): sq.lua's, the one copy sqedit's
-- recipes and sqmake's build files run in (docs/plans/extensions.md, Sprint 5).
-- Compiled as C++, as both tools compile theirs, so a Lua error unwinds
-- through a tool's own frames (their destructors run). Built only for a
-- program that imports sq.lua; no dlopen (people's Lua loads no C modules),
-- so LUA_USE_POSIX alone.
local lua_sources = {}
for _, f in ipairs(glob(tp .. "/lua/*.c")) do
  if not f:match("/luac?%.c$") then lua_sources[#lua_sources + 1] = f end
end
local lua_c = library{name = "squared_lua_c", srcs = lua_sources,
                      flags = {"-x", "c++", optimise, codegen, "-w", "-DLUA_USE_POSIX"},
                      public = {flags = {"-I" .. tp .. "/lua"}}}

-- Optimised in a debug build too, as Monocypher is: a window's font is a
-- thousand glyphs, and nobody steps through FreeType (docs/plans/shared-settings.md).
local freetype = library{name = "squared_freetype", srcs = freetype_sources,
                         flags = {c, "-O2", "-DFT2_BUILD_LIBRARY"}, public = {flags = freetype_includes}}

-- One module: its interfaces, src/*.cpp, and what else it names.
local libs = {}
-- The modules' names, in the order made ("data" for sq.data): libs.modules,
-- what a template's `uses` may name (build/modules.json says what each is).
local listed = {}
local function module(name, deps, extra, more)
  listed[#listed + 1] = name
  local dir = (more or {}).dir or root .. "/" .. name
  local units = without_tests(glob(dir .. "/**/*.cppm"))
  if name == "graphics" then
    -- A backend's own partitions (src/vulkan/device.cppm) are its alone:
    -- the others are built without its headers.
    local kept = {}
    for _, u in ipairs(units) do
      local backend = u:match("/src/(%a+)/[^/]+%.cppm$")
      if not (backend == "gles" or backend == "null" or backend == "vulkan") or backend == graphics then
        kept[#kept + 1] = u
      end
    end
    units = kept
  end
  local srcs = join(units, sources(dir), extra or {})
  local use = {}
  for _, d in ipairs(deps) do use[#use + 1] = libs[d] or d end
  libs[name] = library{name = "squared_" .. name, srcs = srcs, deps = use,
                       flags = {cxx, sizes[name] or {}, (more or {}).flags or {}, "-I" .. dir .. "/src"},
                       public = {flags = shared}, after = (more or {}).after}
  return libs[name]
end
local function only(cond, files) return cond and files or {} end

-- The vulkan backend's shaders (graphics/src/vulkan/shaders/*.hlsl): HLSL
-- made SPIR-V by clang, one stage a compile, before sq.graphics compiles;
-- src/vulkan/shaders.cpp takes the words in with #embed
-- (docs/plans/vulkan-drawing.md, Sprint 1). The compiler is the build's own
-- clang in its HLSL mode. --no-default-config: sqterm's clang.cfg adds
-- --sysroot, which that mode refuses. -fspv-extension: by default clang may
-- use any SPIR-V extension, and a Vulkan 1.3 phone has few; this one only
-- names what the module is, and adds no feature.
local shader_dir = toolchain.build .. "/shaders"
local shaders = {}
if graphics == "vulkan" then
  local function first(v) while type(v) == "table" do v = v[1] end return v end
  local hlsl = first(toolchain.cxx) or "clang++"
  local resource = s.hlsl_resource_dir and {"-resource-dir", s.hlsl_resource_dir} or {}
  local stages = {{"vs", "vs_6_6", "vertex_main", "SQ_VERTEX"}, {"ps", "ps_6_6", "pixel_main", "SQ_PIXEL"}}
  for _, src in ipairs(glob(root .. "/graphics/src/vulkan/shaders/*.hlsl")) do
    local base = src:match("([^/]+)%.hlsl$")
    for _, st in ipairs(stages) do
      local out = shader_dir .. "/" .. base .. "." .. st[1] .. ".spv"
      target{out = out, ins = {src}, desc = "hlsl " .. base .. "." .. st[1] .. ".spv",
             cmd = {hlsl, "--no-default-config", "--driver-mode=dxc", resource,
                    "-Wno-spirv-validation", "-fspv-target-env=vulkan1.3",
                    "-fspv-extension=SPV_KHR_non_semantic_info", "-O3",
                    "-D", st[4], "-T", st[2], "-E", st[3], "-spirv", src, "-Fo", out}}
      shaders[#shaders + 1] = out
    end
  end
end
-- The order is make's (Makefile): what a module depends on comes first.
module("math", {})
-- What went wrong, said one way, and the guard on mapped files: every module's
-- errors (sq.data's and sq.files' first), and the crash handlers (sq.dev's) ask it first.
module("errors", {})
-- Something to call, 16 bytes both: sq::FunctionRef during a call, sq::Callback
-- when it is kept (docs/plans/callbacks.md).
module("function", {})
module("data", {"errors", "function", yyjson, zstd})
-- Which build this is: the stamp a template writes (build/version.lua) and
-- the library's build id (docs/plans/versions.md): libc's dl_iterate_phdr
-- alone.
module("version", {})
-- Text: UTF-8, a place in a text, and patterns (sqedit's engine): sq.errors alone,
-- so a tool that only reads text takes it without JSON or zstd.
module("text", {"errors"})
-- What cartridges declare (a plugin's commands, its settings), merged by
-- kind and id: sq.data for the JSON (docs/plans/extensions.md, Sprint 1).
module("declare", {"errors", "data"})
-- The boundary a plugin library crosses, and its loader (docs/plans/extensions.md,
-- Sprint 3): sq.errors alone; dlopen is libc's (-ldl on older systems).
module("plugin", {"errors", "version"})
-- People's Lua, sandboxed and on a budget, and settings files (docs/programmer/
-- lua.md): Lua itself, and sq.data for a settings file's values.
module("lua", {"errors", "data", lua_c})
libs.zstd = zstd
module("time", {})
-- Cryptography (docs/developer/crypto.md): hashes, AES, RSA, the curves.
-- Ed25519, X25519 and Argon2 are Monocypher's, the copy sqcart carries,
-- compiled here once more: sqcart's build keeps its library to itself.
-- `import sq.crypto;` (not in the umbrella). Optimised in a debug build too:
-- it is ten times slower without, and what keeps its timing even is to be
-- tested as it ships.
local mono = tp .. "/sqcart/third_party/monocypher-4.0.3"
local monocypher = library{name = "squared_monocypher",
                           srcs = {mono .. "/monocypher.c", mono .. "/optional/monocypher-ed25519.c"},
                           flags = {c, "-O2", "-I" .. mono, "-I" .. mono .. "/optional"},
                           public = {flags = {"-I" .. mono, "-I" .. mono .. "/optional"}}}
module("crypto", {"errors", monocypher}, {}, {flags = {"-O2"}})
-- Keys, signatures and messages as gpg has them (docs/developer/openpgp.md):
-- what sqgpg is made of. `import sq.openpgp;` (not in the umbrella).
module("openpgp", {"errors", "crypto", "function"})
-- Memory for things that go together: sq::Arena, and the scratch each frame
-- and model turn gets, sq::scratch() (docs/plans/frame-memory.md).
module("memory", {})
module("dev", {"errors", "memory"})
local files_srcs = {}
for _, f in ipairs(sources(root .. "/files")) do
  if platform == "android" or not f:match("/android_[^/]*$") then files_srcs[#files_srcs + 1] = f end
end
libs.files = library{name = "squared_files",
                     srcs = join(without_tests(glob(root .. "/files/**/*.cppm")), files_srcs),
                     deps = {libs.errors},
                     flags = {cxx, "-I" .. root .. "/files/src"}, public = {flags = shared}}
listed[#listed + 1] = "files"
module("assets", {"errors", "files", "function"})
module("graphics", {"dev", "errors", "math", "files", stb}, glob(root .. "/graphics/src/" .. graphics .. "/*.cpp"),
       {flags = only(graphics == "vulkan", {"--embed-dir=" .. shader_dir}), after = shaders})
if graphics == "gles" then module("gles", {"graphics"}) end
module("keys", {})
module("app", {"keys", "graphics", "files", "assets"})
module("messaging", {"time", "memory"})
module("gui", {"errors", "app", "graphics", "math", "data", "dev", "files", "messaging", "text", "memory", "function"})
module("console", {"app", "dev", "graphics", "messaging", "time", "version"},
       glob(root .. "/console/src/" .. (graphics == "gles" and "gles" or "null") .. "/*.cpp"))
module("term", {"errors", "keys"})
-- The SDK's tools called (docs/developer/sdk-tools.md): sq.data for the JSON,
-- sq.term to start them.
module("tool", {"errors", "data", "term"})
-- Optimised in a debug build too: pixels copied one by one, which -O0 does
-- a call each.
module("font", {"errors", freetype}, {}, {flags = {freetype_includes, "-O2"}})
-- The stage bakes its skin's font (default.ttf) with sq.font.
module("stage", {"app", "gui", "graphics", "assets", "dev", "files", "messaging", "data", "time", "math",
                 "font", "memory", "function"})
-- Icons by name (Nerd Fonts' symbols), drawn as gui drawables: `import
-- sq.icons;` (not in the umbrella: it brings FreeType).
module("icons", {"gui", "files", "font", "graphics", "text", "function"}, {}, {flags = freetype_includes})
-- sq.drive and sq.cart (third_party/sqdrive, third_party/sqcart:
-- tools/vendor_sqdrive.sh), for the preferences' export and import: sq.cart
-- with squared's own sq.data and zstd, so there is one of each.
-- Its libraries take squared's optimisation and code generation (-fPIC: they
-- go into the app's shared library).
sqcart_settings = {root = tp .. "/sqcart/v3", data = libs.data, zstd = zstd, flags = {optimise, codegen}}
local cart = include(tp .. "/sqcart/v3/build.lua")
local drive = library{name = "squared_sqdrive", srcs = {tp .. "/sqdrive/src/drive.cppm"}, deps = {cart.write},
                      flags = {cxx, "-w"}}
-- An app's preferences, one cartridge: `import sq.preferences;` (not in the
-- umbrella's import, nor linked with it, since it brings sq.cart and zstd:
-- an app that keeps preferences links squared.preferences, or
-- squared.settings, which brings it).
module("preferences", {"files", "data", drive})
-- Dialogs any app shows over its screen (the file dialog): `import
-- sq.dialogs;` (not in the umbrella's import, nor linked with it).
module("dialogs", {"stage", "gui", "files", "text", "function"})
-- Every app's Settings screen, bound to its preferences: `import sq.settings;`
-- (not in the umbrella's import, nor linked with it: an app that has the
-- screen links squared.settings, which brings squared.dialogs).
module("settings", {"stage", "gui", "preferences", "data", "files", "dialogs", "tool", "text",
                    "memory", "function"})
-- A screen walk, for an app's tests (docs/plans/api-audit.md): every screen
-- and pane, in a first launch, an activity made again and a second launch.
-- `import sq.walk;` (not in the umbrella: a test links squared.walk).
module("walk", {"stage", "app", "assets", "files", "graphics"})
-- neovim's UI as sq.term's cells (`nvim --embed`, ext_linegrid): `import
-- sq.nvim;` (not in the umbrella's import, nor linked with it: an app with
-- an nvim frontend, sqIDE's CodeEditor, links squared.nvim).
module("nvim", {"term", "data", "keys"})
-- (sq.code is after sq.nvim: its Vim mode drives nvim.)
-- Code shown by squared's own widgets (CodeView), and files of any size
-- (MappedText): `import sq.code;` (not in the umbrella: an app with a code
-- screen, sqIDE, links squared.code).
module("code", {"gui", "font", "graphics", "files", "app", "term", "data", "nvim", "keys", "function"})
-- What only an Android app has, shared by squared's apps instead of each
-- carrying a copy (docs/developer/android.md): today the tool API, the socket
-- the sqterm-* commands ask Android through. `import sq.android;` (not in the
-- umbrella: an app that serves the commands, sqterm or sqIDE, links
-- squared.android). Android's alone, as sq.gles is.
if platform == "android" then module("android", {"errors", "data"}) end

-- A module of squared's kind from another folder (a package's, such as
-- package.squared-tui's sq.tui): built as squared's own are, with its flags,
-- against the libraries named.
libs.modules = listed
libs.add_module = function(name, dir, deps) return module(name, deps, {}, {dir = dir}) end

-- What in a C++ source starts a thread, and its line; nil: nothing does. Its
-- comments and its text in quotes do not count, nor std::thread::id and the
-- like, nor std::this_thread.
libs.starts_thread = function(text)
  local bare = text:gsub("//[^\n]*", ""):gsub('"[^"\n]*"', '""')
  bare = bare:gsub("/%*.-%*/", function(comment) return (comment:gsub("[^\n]", "")) end)
  for _, what in ipairs{"std::jthread", "std::thread", "std::async", "pthread_create"} do
    local at = 1
    while true do
      local first, last = bare:find(what, at, true)
      if not first then break end
      local before, after = bare:sub(first - 1, first - 1), bare:sub(last + 1, last + 2)
      if not before:match("[%w_:]") and not after:match("^[%w_]") and after ~= "::" then
        return what, select(2, bare:sub(1, first):gsub("\n", "")) + 1
      end
      at = last + 1
    end
  end
end

-- An app has no thread of its own making: squared gives each model one, and
-- does what takes long on the workbench (Telegraph::work), where a job can be
-- stopped and its answer comes back to the model with no lock. A thread made
-- beside them shares the model's things with no rule. So the build stops at
-- one (docs/programmer/messaging.md, Work that takes long):
--
--   squared.no_threads(glob("sq_app/src/**/*.cpp"))
libs.no_threads = function(files)
  if not read_file then return end -- sqmake before 0.13
  for _, file in ipairs(files) do
    local what, line = libs.starts_thread(read_file(file) or "")
    if what then
      error(file .. ":" .. line .. ": " .. what .. ": an app starts no thread. Launch a model (app.launch), " ..
            "or have it done with Telegraph::work (squared/docs/programmer/messaging.md)", 0)
    end
  end
end

-- A plugin library (docs/programmer/plugin.md): the author's own sources and
-- the function that makes its object, named as `plugin = "sqtile::make"`.
-- squared writes the library's one exported C function, sq_plugin_entry,
-- which imports the module named before the last "::" ("sqtile";
-- "sq::tile::make" imports sq.tile) and calls `make` through
-- sq::plugin::entry_for. The library links its own squared (deps) and
-- libc++, and exports the entry alone (a version script), so nothing of
-- either binds to the app's.
--
--   squared.plugin_library{name = "sqtile", srcs = glob("src/*.cpp"),
--                          plugin = "sqtile::make", deps = {squared.gui}}
--
-- `objs` (objects built elsewhere) and `after` (what the sources wait for)
-- are passed on as shlib takes them: a template's game library for a play
-- window has both (template.android.cpp's app.play).
libs.plugin_library = function(p)
  local make = p.plugin or error("plugin_library: no plugin (the function that makes its object)", 0)
  local space = make:match("^(.+)::[%w_]+$") or error("plugin_library: plugin \"" .. make ..
                "\" names no namespace (\"sqtile::make\")", 0)
  local module_name = space:gsub("::", ".")
  local dir = toolchain.build .. "/plugin/" .. p.name
  local entry = dir .. "/entry.cpp"
  write_file(entry, table.concat({
    "// Written by squared's build/squared.lua (plugin_library): the library's",
    "// exported functions. Not to edit: build.lua's `plugin` says what it calls.",
    "",
    "import sq.plugin;",
    "import sq.version;",
    "import " .. module_name .. ";",
    "",
    "extern \"C\" [[gnu::visibility(\"default\")]] const sq::plugin::Entry *sq_plugin_entry() noexcept",
    "{",
    "    return sq::plugin::entry_for( " .. make .. " );",
    "}",
    "",
    "// Which squared the library was built from, and its build id (sq.version),",
    "// for the loader's warning when the app's differs (docs/plans/versions.md).",
    "extern \"C\" [[gnu::visibility(\"default\")]] const char *sq_plugin_squared_commit() noexcept",
    "{",
    "    return sq::version::stamp().squared_commit.data();",
    "}",
    "extern \"C\" [[gnu::visibility(\"default\")]] const char *sq_plugin_build_id() noexcept",
    "{",
    "    return sq::version::build_id().data();",
    "}",
    "",
  }, "\n"))
  local exports = write_file(dir .. "/exports.map",
                             "{ global: sq_plugin_entry; sq_plugin_squared_commit; sq_plugin_build_id; local: *; };\n")
  local srcs = {{entry, imports = {"sq.plugin", "sq.version", module_name}}}
  -- Its own version stamp, unless it is linked from objects built elsewhere
  -- (a template's game library: the app's objects, the app's stamp among them).
  if not p.objs then
    local version = include(root .. "/build/version.lua")
    srcs[#srcs + 1] = version.source(dir .. "/stamp.cpp", version.numbers{app = p.name, squared = root})
  end
  for _, f in ipairs(p.srcs or {}) do srcs[#srcs + 1] = f end
  local deps = {libs.plugin}
  for _, d in ipairs(p.deps or {}) do deps[#deps + 1] = d end
  return shlib{
    name = p.name,
    srcs = srcs,
    -- Objects built elsewhere (a template's native_app_glue), and what the
    -- sources wait for (generated headers): as shlib takes them.
    objs = p.objs,
    after = p.after,
    deps = deps,
    flags = {cxx, p.flags or {}},
    link = {"-Wl,--version-script=" .. exports, "-Wl,--exclude-libs,ALL", "-Wl,--no-undefined",
            "-Wl,--build-id=sha1", p.link or {}},
  }
end

-- sqgpg, the program (tools/sqgpg). Here once, for squared's own build and
-- for sqterm's bundle of it. `p.flags`, `p.link`: more, as exe takes them.
libs.sqgpg = function(p)
  local tool = root .. "/tools/sqgpg/"
  local parts = library{name = "sqgpg_parts", deps = {libs.openpgp, libs.text}, flags = {cxx, p.flags or {}},
                        srcs = {tool .. "options.cppm", tool .. "options.cpp", tool .. "terminal.cppm",
                                tool .. "terminal.cpp", tool .. "files.cppm", tool .. "files.cpp"}}
  return exe{name = "sqgpg", srcs = {tool .. "sqgpg.cpp"}, deps = {parts}, flags = p.flags, link = p.link}
end

-- The umbrella: `import squared;`, and every library in one dependency.
local every = {}
for _, name in ipairs({"stage", "console", "term", "font", "gui", "messaging", "time", "memory", "function", "version", "app",
                       "gles", "assets", "graphics", "files", "dev", "data", "text", "errors", "math", "keys"}) do
  if libs[name] then every[#every + 1] = libs[name] end
end
libs.all = library{name = "squared", srcs = {root .. "/squared.cppm"}, deps = every, flags = cxx,
                   public = {flags = shared}}
return libs
