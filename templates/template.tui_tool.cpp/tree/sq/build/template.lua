-- sq/build/template.lua: template.tui_tool.cpp's build, for sqmake: a C++23
-- terminal tool whose core is apart from its squared-tui (sq.tui) frontend,
-- and which parses text with sqedit's PEG (third_party/sqedit), never with
-- <regex>. GENERATED: the template owns this file (and sq/build/app.lua,
-- which reads the settings) and replaces it on update; build.lua, which
-- includes it, is yours.
--
--   app = {name = "hello"}
--   include("sq/build/template.lua")
--
-- The settings are sq/build/app.lua's, every template's: name, std (c++23),
-- optimize, uses, squared, exclude, flags, link. sq.term is always linked;
-- uses adds more of squared's modules.
--
-- The verbs:
--   sqmake          build/NAME
--   sqmake run      run it (in a terminal: it takes the whole screen)
--   sqmake test     build and run each test/*.cpp, linked with the
--                   app's modules (sq_app/src/**/*.cppm, sq.tui, sqedit.peg),
--                   never its main
--   sqmake lint     every source as .clang-format lays it out
--   sqmake format   every source rewritten as .clang-format lays it out
--
-- Every build refuses <regex> in sq_app (parse with sqedit.peg instead).
--
-- The compiler is $CXX, else clang++: clang and libc++ 19 or later, with
-- `import std;` (sqterm's is 23). clang-format is $CLANG_FORMAT, else
-- clang-format (sqterm: pkg install llvm-tools).
--
-- Kits and packages: every sq/build/kit_*.lua, then every
-- sq/build/package_*.lua (package.squared-tui's among them), returns what it
-- adds ({id, flags, link, srcs}), in the order of their names.

local s = include("sq/build/app.lua").read{template = "template.tui_tool.cpp", squared = true}
local name = s.name
local optimise = s.optimise and not mode.debug
local opt = optimise and "-O2" or {"-O0", "-g", "-fno-omit-frame-pointer"}

-- squared's modules are C++23 with `import std;`, so the program is too.
toolchain.cxxflags = {"-std=" .. s.std, "-stdlib=libc++", opt}
toolchain.cflags = {opt}
toolchain.ldflags = {"-stdlib=libc++", "-pthread"}

local sq = s.root
if #glob(sq .. "/keys/module.cppm") == 0 then
  error("sq/build/template.lua: " .. sq .. " has no sq.keys: squared-tui needs squared-core 1.3.0 or later", 0)
end

-- squared for this machine: no graphics, no Android sources. Only what the
-- program links is built: sq.term and sq.keys, and what uses names.
squared_settings = {root = sq, platform = "host", graphics = "null", debug = not optimise}
local squared = include(sq .. "/build/squared.lua")
local squared_deps = s.link(squared)
squared_deps[#squared_deps + 1] = squared.term
squared_deps[#squared_deps + 1] = squared.version -- nil before squared-core 1.68.0

-- What the kits and packages add.
local kit_flags, kit_link, kit_srcs = {}, {}, {}
local parts = glob("sq/build/kit_*.lua")
for _, f in ipairs(glob("sq/build/package_*.lua")) do parts[#parts + 1] = f end
for _, file in ipairs(parts) do
  local k = include(file)
  if type(k) ~= "table" then error(file .. ": a kit's or package's build file returns {id, flags, link, srcs, deps}", 0) end
  kit_flags[#kit_flags + 1] = k.flags or {}
  kit_link[#kit_link + 1] = k.link or {}
  for _, d in ipairs(k.deps or {}) do squared_deps[#squared_deps + 1] = d end
  for _, s in ipairs(k.srcs or {}) do kit_srcs[#kit_srcs + 1] = s end
end

local excluded = {}
for _, f in ipairs(s.app.exclude or {}) do excluded[f] = true end
-- The app's sources: its modules (*.cppm, ordered by what they import), built
-- once as a library the program and each test link (a test may import them),
-- and its *.cpp. The packages' modules (sq.tui) join them.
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
local pkg_srcs = {}
for _, f in ipairs(kit_srcs) do
  if f:match("%.cppm$") then modules[#modules + 1] = f else pkg_srcs[#pkg_srcs + 1] = f end
end
if #glob("sq/build/package_squared_tui.lua") == 0 then
  error("sq/build/template.lua: no package.squared-tui (sq/build/package_squared_tui.lua): make the workspace again"
        .. " with sqpg, which adds it", 0)
end

-- sqedit's PEG, a module of its own (third_party/sqedit/peg.cppm): its own
-- warnings are sqedit's business, so none here.
if #glob("third_party/sqedit/peg.cppm") == 0 then
  error("sq/build/template.lua: no third_party/sqedit/peg.cppm: copy src/peg.cppm from sqedit there", 0)
end
local peg = library{name = name .. "_sqedit_peg", srcs = {"third_party/sqedit/peg.cppm"}, flags = {"-w"},
                    default = false}

local flags = {"-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", kit_flags, s.app.flags or {}}
local link = {kit_link, s.app.link or {}}
-- The modules (the app's and sq.tui) and sq.tui's sources, one library, on
-- squared's sq.term (which brings sq.keys).
for _, f in ipairs(pkg_srcs) do modules[#modules + 1] = f end
local modules_deps = {peg}
for _, d in ipairs(squared_deps) do modules_deps[#modules_deps + 1] = d end
local modules_lib = library{name = name .. "_modules", srcs = modules, deps = modules_deps,
                            flags = flags, default = false}
-- Which build this is (squared's docs/programmer/version.md): the version
-- stamp, a source written again only when a number changes, and the build
-- id; sq.version reads them, and `NAME --version` prints them. Only with a
-- squared that has them (squared-core 1.68.0 and later).
if #glob(sq .. "/build/version.lua") > 0 and squared.version then
  local version = include(sq .. "/build/version.lua")
  srcs[#srcs + 1] = version.stamp(version.numbers{app = name, squared = sq})
  link[#link + 1] = version.link
end
local bin = exe{name = name, srcs = srcs, deps = {modules_lib}, flags = flags, link = link}

verb("run", {needs = {bin}, call = function() return exec{bin} end})

-- Each test: one program from one source, with the modules (not the app's main).
local tests = {}
for _, src in ipairs(glob("test/*.cpp")) do
  local t = src:match("([^/]+)%.cpp$")
  tests[#tests + 1] = exe{name = "test/" .. t, srcs = {src}, deps = {modules_lib}, flags = flags, link = link,
                          default = false}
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

-- What lint and format look at: the app's sources and tests (not the
-- packages' or sqedit's, which keep their own layout).
local own = {}
for _, pattern in ipairs({"sq_app/**/*.cppm", "sq_app/**/*.cpp", "sq_app/**/*.hpp"}) do
  for _, f in ipairs(glob(pattern)) do own[#own + 1] = f end
end
local clang_format = os.getenv("CLANG_FORMAT") or "clang-format"

-- Text is parsed with sqedit.peg: a grammar says what it matches and fails
-- where it cannot, where a regular expression guesses. Every build checks.
for _, f in ipairs(own) do
  local text = read_file(f) or ""
  for _, word in ipairs({"<regex>", "std::regex", "std::wregex"}) do
    if text:find(word, 1, true) then
      error(f .. ": " .. word .. ": parse with sqedit.peg (import sqedit.peg;), not <regex>", 0)
    end
  end
end

if #own > 0 then
  local check = {clang_format, "--dry-run", "--Werror"}
  local rewrite = {clang_format, "-i"}
  for _, f in ipairs(own) do
    check[#check + 1] = f
    rewrite[#rewrite + 1] = f
  end
  action{name = "lint", desc = "every source as .clang-format lays it out", cmd = check}
  action{name = "format", desc = "lay every source out as .clang-format says", cmd = rewrite}
end

return bin
