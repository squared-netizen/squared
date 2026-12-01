-- sq/build/template.lua: template.term.edu.cpp's build, for sqmake.
-- GENERATED: the template owns this file and replaces it on update;
-- build.lua, which includes it, is yours.
--
--   app = {name = "hello"}
--   include("sq/build/template.lua")
--
-- The settings (all but name optional):
--   app = {
--     name = "hello",         -- build/NAME
--     std = "c++20",          -- the language standard (c++23 with `uses`)
--     optimize = true,        -- false: -O0 -g (sqmake --debug says so too);
--                             -- `optimise` is the same setting
--     uses = {},              -- squared's modules to import, from the
--                             -- squared installed (pkg install squared):
--                             -- {"sq.data"}, then `import sq.data;`
--     squared = nil,          -- which squared `uses` takes: a version
--                             -- ("1.5.0") of the installed, or a folder;
--                             -- else a squared/ folder beside build.lua,
--                             -- else the newest installed
--     exclude = {},           -- sources under sq_app/src not to build
--     flags = {},             -- your own compile flags
--     link = {},              -- and link flags
--   }
--
-- A setting not listed here is refused, by name: a misspelt one would
-- otherwise do nothing, quietly.
--
-- The verbs: `sqmake` builds build/NAME; `sqmake run` runs it; `sqmake test`
-- builds and runs each sq_app/test/*.cpp, linked with the app's modules
-- (sq_app/src/**/*.cppm; never its main). The compiler is $CXX, else
-- clang++ (sqmake's toolchain).
--
-- Kits and packages: every sq/build/kit_*.lua (a kit's, generated), then
-- every sq/build/package_*.lua (a package's), returns what it adds ({id,
-- flags, link, srcs}); they are added in the order of their names.

local a = app or error("sq/build/template.lua: set app = {name = ...} before including it", 0)
local known = {name = true, std = true, optimize = true, optimise = true, uses = true, squared = true,
               exclude = true, flags = true, link = true}
for key in pairs(a) do
  if not known[key] then
    error("build.lua: app." .. tostring(key) .. " is not a setting (sq/build/template.lua lists them)", 0)
  end
end
local name = a.name or error("build.lua: app.name: the program's name", 0)
if a.optimize ~= nil and a.optimise ~= nil and a.optimize ~= a.optimise then
  error("build.lua: app.optimize and app.optimise say different things: keep one", 0)
end
local optimise = a.optimize ~= false and a.optimise ~= false and not mode.debug
local opt = optimise and "-O2" or {"-O0", "-g", "-fno-omit-frame-pointer"}
local uses = a.uses or {}
if type(uses) ~= "table" then error('build.lua: app.uses is a list: {"sq.data"}', 0) end

-- The standard: c++20 at first; squared's modules are C++23 with
-- `import std;`, so a program that uses them is too.
local std = a.std or (#uses > 0 and "c++23" or "c++20")
local year = tonumber(std:match("^c%+%+(%d%d)$") or std:match("^gnu%+%+(%d%d)$") or "")
if not year then error('build.lua: app.std: "c++20", "c++23" or "c++26"', 0) end
if #uses > 0 and year < 23 then
  error("build.lua: app.uses needs app.std c++23 or later (squared's modules are C++23), not " .. std, 0)
end

toolchain.cxxflags = {"-std=" .. std, opt}
toolchain.cflags = {opt}

-- squared, when `uses` names its modules: the installed one (pkg install
-- squared: $PREFIX/share/squared/<version>/squared, the newest unless
-- app.squared names one), shared by every workspace on the device, built
-- once into its cache; or a folder (a squared/ beside build.lua, or app.squared).
local squared_deps = {}
if #uses > 0 then
  local function version_less(x, y)
    local xs, ys = {}, {}
    for n in x:gmatch("%d+") do xs[#xs + 1] = tonumber(n) end
    for n in y:gmatch("%d+") do ys[#ys + 1] = tonumber(n) end
    for i = 1, math.max(#xs, #ys) do
      if (xs[i] or 0) ~= (ys[i] or 0) then return (xs[i] or 0) < (ys[i] or 0) end
    end
    return false
  end
  local base = (os.getenv("PREFIX") or "") .. "/share/squared"
  local function installed(version)
    if version then
      local root = base .. "/" .. version .. "/squared"
      if #glob(root .. "/build/squared.lua") == 0 then
        error("build.lua: squared " .. version .. " is not installed (" .. root .. "): pkg install squared", 0)
      end
      return root
    end
    local newest
    for _, f in ipairs(glob(base .. "/*/squared/build/squared.lua")) do
      local v = f:sub(#base + 2):match("^([^/]+)/")
      if v and (not newest or version_less(newest, v)) then newest = v end
    end
    if not newest then
      error("build.lua: app.uses: no squared installed: pkg install squared", 0)
    end
    return base .. "/" .. newest .. "/squared"
  end
  local sq
  if a.squared and not a.squared:match("^%d") then
    sq = a.squared
  elseif not a.squared and #glob("squared/build/squared.lua") > 0 then
    sq = "squared"
  else
    sq = installed(a.squared)
  end
  if #glob(sq .. "/build/squared.lua") == 0 then
    error("build.lua: app.squared: " .. sq .. " has no build/squared.lua", 0)
  end
  -- For this machine: no graphics, no Android sources; only what is linked
  -- is built.
  squared_settings = {root = sq, platform = "host", graphics = "null", debug = not optimise}
  local squared = include(sq .. "/build/squared.lua")
  for _, u in ipairs(uses) do
    local module = tostring(u):match("^sq%.([%w_]+)$")
    if not module or module == "all" or module == "zstd" or module == "add_module"
       or type(squared[module]) ~= "table" then
      error("build.lua: app.uses: " .. tostring(u) .. " is not one of squared's modules"
            .. ' (sq.data, sq.math, sq.time, sq.files, sq.term, sq.keys, ...)', 0)
    end
    squared_deps[#squared_deps + 1] = squared[module]
  end
  -- squared is built with libc++ and threads.
  toolchain.cxxflags[#toolchain.cxxflags + 1] = "-stdlib=libc++"
  toolchain.ldflags = {"-stdlib=libc++", "-pthread"}
end

-- What the kits and packages add.
local kit_flags, kit_link, kit_srcs = {}, {}, {}
local parts = glob("sq/build/kit_*.lua")
for _, f in ipairs(glob("sq/build/package_*.lua")) do parts[#parts + 1] = f end
for _, file in ipairs(parts) do
  local k = include(file)
  if type(k) ~= "table" then error(file .. ": a kit's or package's build file returns {id, flags, link, srcs}", 0) end
  kit_flags[#kit_flags + 1] = k.flags or {}
  kit_link[#kit_link + 1] = k.link or {}
  for _, s in ipairs(k.srcs or {}) do kit_srcs[#kit_srcs + 1] = s end
end

local excluded = {}
for _, f in ipairs(a.exclude or {}) do excluded[f] = true end
-- The app's sources: its modules (*.cppm, ordered by what they import), built
-- once as a library the program and each test link (a test may import them),
-- and its *.cpp.
local modules, srcs = {}, {}
for _, f in ipairs(glob("sq_app/src/**/*.cppm")) do
  if not excluded[f] then modules[#modules + 1] = f end
end
for _, f in ipairs(glob("sq_app/src/**/*.cpp")) do
  if not excluded[f] then srcs[#srcs + 1] = f end
end
-- A kit's or package's modules join the app's (a test may import them too).
for _, f in ipairs(kit_srcs) do
  if f:match("%.cppm$") then modules[#modules + 1] = f else srcs[#srcs + 1] = f end
end

local flags = {"-Isq_app/include", "-Wall", "-Wextra", "-Wpedantic", kit_flags, a.flags or {}}
local link = {kit_link, a.link or {}}
local deps = squared_deps
if #modules > 0 then
  deps = {library{name = name .. "_modules", srcs = modules, deps = squared_deps, flags = flags, default = false}}
end
local bin = exe{name = name, srcs = srcs, deps = deps, flags = flags, link = link}

verb("run", {needs = {bin}, call = function() return exec{bin} end})

-- Each test: one program from one source, with the kits (not the app's main).
local tests = {}
for _, src in ipairs(glob("sq_app/test/*.cpp")) do
  local t = src:match("([^/]+)%.cpp$")
  tests[#tests + 1] = exe{name = "test/" .. t, srcs = {src}, deps = deps, flags = flags, link = link, default = false}
end
verb("test", {needs = tests, call = function()
  if #tests == 0 then
    print("no tests: add .cpp files under sq_app/test/")
    return 0
  end
  local failed = 0
  for _, t in ipairs(tests) do
    if exec{t} ~= 0 then failed = failed + 1 end
  end
  print(failed == 0 and "tests passed" or (failed .. " test(s) failed"))
  return failed == 0 and 0 or 1
end})

return bin
