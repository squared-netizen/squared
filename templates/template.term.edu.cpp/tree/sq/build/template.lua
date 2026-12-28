-- sq/build/template.lua: template.term.edu.cpp's build, for sqmake. GENERATED: the
-- template owns this file (and sq/build/app.lua, which reads the settings)
-- and replaces it on update; build.lua, which includes it, is yours.
--
--   app = {name = "hello"}
--   include("sq/build/template.lua")
--
-- The settings are sq/build/app.lua's, every template's: name, std (c++23),
-- optimize, uses, squared, exclude, flags, link.
--
--   app = {name = "hello", uses = {"sq.data"}}   -- then: import sq.data;
--
-- The verbs: `sqmake` builds build/NAME; `sqmake run` runs it; `sqmake test`
-- builds and runs each test/*.cpp, linked with the app's modules
-- (sq_app/src/**/*.cppm; never its main) and those it uses. The compiler is
-- $CXX, else clang++ (sqmake's toolchain): clang and libc++ 19 or later,
-- with `import std;` (sqterm's is 23).
--
-- Kits and packages: every sq/build/kit_*.lua (a kit's, generated), then
-- every sq/build/package_*.lua (a package's), returns what it adds ({id,
-- flags, link, srcs, deps, uses}); they are added in the order of their
-- names. `uses` names squared's modules the kit is built on.

-- The kits and packages first: the squared modules they use (a kit's
-- `uses`, as kit.cli's sq.text) join the app's.
local parts, part_uses = {}, {}
local files = glob("sq/build/kit_*.lua")
for _, f in ipairs(glob("sq/build/package_*.lua")) do files[#files + 1] = f end
for _, file in ipairs(files) do
  local k = include(file)
  if type(k) ~= "table" then
    error(file .. ": a kit's or package's build file returns {id, flags, link, srcs, deps, uses}", 0)
  end
  parts[#parts + 1] = k
  for _, u in ipairs(k.uses or {}) do part_uses[#part_uses + 1] = u end
end

local s = include("sq/build/app.lua").read{template = "template.term.edu.cpp", uses = part_uses}
local name = s.name
local optimise = s.optimise and not mode.debug
local opt = optimise and "-O2" or {"-O0", "-g", "-fno-omit-frame-pointer"}

-- C++23 with libc++ and `import std;`, as squared is, whether or not the
-- app uses squared's modules.
toolchain.cxxflags = {"-std=" .. s.std, "-stdlib=libc++", opt}
toolchain.cflags = {opt}
toolchain.ldflags = {"-stdlib=libc++", "-pthread"}

-- squared's modules, when uses names them: built for this machine (no
-- graphics, no Android sources), only what is linked.
local squared_deps = {}
local squared
if s.root then
  squared_settings = {root = s.root, platform = "host", graphics = "null", debug = not optimise}
  squared = include(s.root .. "/build/squared.lua")
  squared_deps = s.link(squared)
end

-- What the kits and packages add (read above).
local kit_flags, kit_link, kit_srcs = {}, {}, {}
for _, k in ipairs(parts) do
  kit_flags[#kit_flags + 1] = k.flags or {}
  kit_link[#kit_link + 1] = k.link or {}
  for _, d in ipairs(k.deps or {}) do squared_deps[#squared_deps + 1] = d end
  for _, f in ipairs(k.srcs or {}) do kit_srcs[#kit_srcs + 1] = f end
end

local excluded = {}
for _, f in ipairs(s.app.exclude or {}) do excluded[f] = true end
-- The app's sources: its modules (*.cppm, ordered by what they import), built
-- once as a library the program and each test link (a test may import them),
-- and its *.cpp.
local modules, srcs = {}, {}
-- Modules in sq_app/modules (and any in src/).
for _, f in ipairs(glob("sq_app/modules/**/*.cppm")) do
  if not excluded[f] then modules[#modules + 1] = f end
end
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

local flags = {"-Isq_app/src", "-Wall", "-Wextra", "-Wpedantic", kit_flags, s.app.flags or {}}
local link = {kit_link, s.app.link or {}}
local deps = squared_deps
if #modules > 0 then
  deps = {library{name = name .. "_modules", srcs = modules, deps = squared_deps, flags = flags, default = false}}
end
-- Which build this is (squared's docs/programmer/version.md): the version
-- stamp, a source written again only when a number changes, and the build
-- id; sq.version reads them (uses = {"sq.version"}, then `import
-- sq.version;`). Only with a squared that has them (squared-core 1.68.0 and
-- later).
if squared and #glob(s.root .. "/build/version.lua") > 0 and squared.version then
  local version = include(s.root .. "/build/version.lua")
  srcs[#srcs + 1] = version.stamp(version.numbers{app = name, squared = s.root})
  link[#link + 1] = version.link
end
local bin = exe{name = name, srcs = srcs, deps = deps, flags = flags, link = link}

verb("run", {needs = {bin}, call = function() return exec{bin} end})

-- Each test: one program from one source, with the kits (not the app's main).
local tests = {}
for _, src in ipairs(glob("test/*.cpp")) do
  local t = src:match("([^/]+)%.cpp$")
  tests[#tests + 1] = exe{name = "test/" .. t, srcs = {src}, deps = deps, flags = flags, link = link, default = false}
end
verb("test", {needs = tests, call = function()
  if #tests == 0 then
    print("no tests: add .cpp files under test/")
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
