-- tools/test_templates.lua: the templates' builds read build.lua the same way.
--
--   lua tools/test_templates.lua [SQMAKE]
--
-- 1. Every template's sq/build/app.lua (the settings every template reads:
--    name, std, optimize, uses, squared, ...) is the same file, and so is
--    every template's .clang-format (squared's layout).
-- 2. The terminal templates (template.terminal.cpp, template.term.edu.cpp,
--    template.sq_tui.cpp and its .edu, template.tui_tool.cpp), made in a scratch folder with what
--    they require, build (and run) with sqmake: as they come, with
--    uses = {"sq.data"} (squared from this checkout, app.squared), and with
--    square's list (sq/build/uses.lua); a test that imports a module passes.
-- 3. Every template is C++23 as it comes: `import std;` and std::println
--    build with no std setting.
-- 4. What is wrong is refused with its message: a misspelt setting, uses at
--    c++20, a module squared does not have, a version not installed.
--
-- SQMAKE is sqmake (default: sqmake on PATH); $CXX and $CC are the compiler,
-- as for squared's own build. Run from the repository's root.

local sqmake = arg[1] or "sqmake"
local root = io.popen("pwd"):read("l")
local squared = root .. "/packages/package.squared-core/tree/squared"
local failed = 0

local function read(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local text = f:read("a")
  f:close()
  return text
end

local function write(path, text)
  local f = assert(io.open(path, "wb"))
  f:write(text)
  f:close()
end

local function q(s) return "'" .. s:gsub("'", "'\\''") .. "'" end

local function run(command)
  local p = io.popen(command .. " 2>&1")
  local out = p:read("a")
  local ok, _, status = p:close()
  return ok and 0 or status, out
end

local function check(what, ok, detail)
  if ok then
    print("ok   " .. what)
  else
    failed = failed + 1
    print("FAIL " .. what .. (detail and ("\n" .. detail) or ""))
  end
end

-- 1. One app.lua.
local templates = {}
for line in io.popen("ls templates"):lines() do templates[#templates + 1] = line end
local first, first_name
for _, t in ipairs(templates) do
  local text = read("templates/" .. t .. "/tree/sq/build/app.lua")
  check(t .. " has sq/build/app.lua", text ~= nil)
  if text then
    if not first then
      first, first_name = text, t
    else
      check(t .. "'s app.lua is " .. first_name .. "'s", text == first)
    end
  end
end

-- One layout: every template's .clang-format is the same file (squared's
-- layout, Jesse 2026-12-21).
local first_format, format_name
for _, t in ipairs(templates) do
  local text = read("templates/" .. t .. "/tree/.clang-format")
  check(t .. " has .clang-format", text ~= nil)
  if text then
    if not first_format then
      first_format, format_name = text, t
    else
      check(t .. "'s .clang-format is " .. format_name .. "'s", text == first_format)
    end
  end
end

-- Every template's build files are Lua that loads (template.android.cpp's
-- is built by the SDK's toolchain alone, so here it is only read).
for _, t in ipairs(templates) do
  for _, f in ipairs({"template.lua", "app.lua"}) do
    local path = "templates/" .. t .. "/tree/sq/build/" .. f
    local chunk, why = loadfile(path)
    check(path .. " loads", chunk ~= nil, why)
  end
end

-- 2, 3 and 4. The terminal templates, made and built.
local scratch = os.tmpname()
os.remove(scratch)
assert(run("mkdir -p " .. q(scratch)) == 0)

-- A template's tree, and the kits and packages it requires
-- (template.terminal.cpp: kit.cli), filled in as sqpg fills them.
local function make(t, kits)
  local ws = scratch .. "/" .. t
  assert(run("cp -r " .. q("templates/" .. t .. "/tree") .. " " .. q(ws)) == 0)
  for _, k in ipairs(kits or {}) do
    assert(run("cp -r " .. q(k .. "/tree") .. "/. " .. q(ws)) == 0)
  end
  for file in io.popen("find " .. q(ws) .. " -type f"):lines() do
    local text = read(file)
    local changed = text:gsub("{{project_name}}", "hello"):gsub("{{[%w_]+}}", "")
    if changed ~= text then write(file, changed) end
  end
  return ws
end

local function build(ws, settings, goal)
  write(ws .. "/build.lua", "app = {" .. settings .. "}\ninclude(\"sq/build/template.lua\")\n")
  -- quit: template.terminal.cpp's program reads commands until it is told to.
  return run("cd " .. q(ws) .. " && printf 'quit\\n' | " .. sqmake .. " " .. (goal or "run"))
end

local json_main = [[
import sq.data;
import std;
int main() {
    auto r = sq::data::parse_json(R"({"name": "Ada"})");
    std::println("Hello, {}!", *r->find("name")->string_if());
}
]]

local std_main = [[
import std;
int main() {
    std::println("C++{}", __cplusplus >= 202302L ? 23 : 20);
}
]]

local here = 'squared = ' .. string.format("%q", squared)
-- What each requires, whether its program can run here (sq.tui's take the
-- whole screen, so they are built, not run, as they come), and whether it
-- builds on squared as it comes (sq.tui's, and kit.cli's sq.text).
local terminal = {
  {"template.terminal.cpp", {"kits/kit.cli"}, true, true},
  {"template.term.edu.cpp", {}, true, false},
  {"template.sq_tui.cpp", {"packages/package.squared-tui"}, false, true},
  {"template.sq_tui.cpp.edu", {"packages/package.squared-tui"}, false, true},
  {"template.tui_tool.cpp", {"packages/package.squared-tui"}, false, true},
}
for _, entry in ipairs(terminal) do
  local t, needs, runs, on_squared = entry[1], entry[2], entry[3], entry[4]
  local ws = make(t, needs)
  -- sq.tui's are always on squared: this checkout's.
  local as_it_comes = 'name = "hello"' .. (on_squared and ", " .. here or "")
  local status, out = build(ws, as_it_comes, runs and "run" or "")
  check(t .. (runs and ": builds and runs as it comes" or ": builds as it comes"), status == 0, out)

  -- `hello --version`: the stamped build says which it is (sq.version).
  if t == "template.sq_tui.cpp" or t == "template.tui_tool.cpp" then
    local p = io.popen("cd " .. q(ws) .. " && ./build/hello --version 2>&1")
    local said = p:read("a")
    p:close()
    check(t .. ": hello --version names the build",
          said:find("version: hello ", 1, true) and said:find("version: squared ", 1, true), said)
  end

  -- C++23 as it comes, with `import std;`, whether or not squared is used.
  write(ws .. "/sq_app/src/main.cpp", std_main)
  status, out = build(ws, as_it_comes)
  check(t .. ": C++23 with import std as it comes", status == 0 and out:find("C++23", 1, true), out)

  -- kit.cli's own test, run in the workspace that requires it.
  if t == "template.terminal.cpp" then
    run("cp kits/kit.cli/test/cli_test.cpp " .. q(ws .. "/test/"))
    status, out = build(ws, as_it_comes, "test")
    check(t .. ": kit.cli's test and the template's pass", status == 0 and out:find("tests passed", 1, true), out)
    os.remove(ws .. "/test/cli_test.cpp")

    -- kit.termux, added to the same workspace: its module builds and
    -- its JSON reader and quoting pass their test.
    assert(run("cp -r kits/kit.termux/tree/. " .. q(ws)) == 0)
    run("cp kits/kit.termux/test/termux_test.cpp " .. q(ws .. "/test/"))
    status, out = build(ws, as_it_comes, "test")
    check(t .. ": with kit.termux, its test passes", status == 0 and out:find("tests passed", 1, true), out)
    os.remove(ws .. "/test/termux_test.cpp")
    os.remove(ws .. "/sq/build/kit_termux.lua")
    run("rm -rf " .. q(ws .. "/sq_kit/termux"))
  end

  write(ws .. "/sq_app/src/main.cpp", json_main)
  status, out = build(ws, 'name = "hello", std = "c++23", optimize = false, uses = {"sq.data"}, ' .. here)
  check(t .. ": uses = {\"sq.data\"}", status == 0 and out:find("Hello, Ada!", 1, true), out)

  write(ws .. "/sq/build/uses.lua", 'return {"sq.data"}\n')
  status, out = build(ws, 'name = "hello", ' .. here)
  check(t .. ": sq/build/uses.lua (square's list)", status == 0 and out:find("Hello, Ada!", 1, true), out)

  run("mkdir -p " .. q(ws .. "/test"))
  write(ws .. "/test/json.cpp", 'import sq.data;\nint main() { return sq::data::parse_json("[1]").has_value() ? 0 : 1; }\n')
  status, out = build(ws, 'name = "hello", ' .. here, "test")
  check(t .. ": a test imports what is used", status == 0 and out:find("tests passed", 1, true), out)
  os.remove(ws .. "/sq/build/uses.lua")

  local refused = {
    {'name = "hello", optimse = false', "app.optimse is not a setting"},
    {'name = "hello", optimize = false, optimise = true', "say different things"},
    {'name = "hello", std = "c++20", uses = {"sq.data"}, ' .. here, "c++23 or later"},
    {'name = "hello", uses = {"sq.nope"}, ' .. here, "sq.nope is not one of squared's modules: sq.math, sq.errors, sq.data"},
    {'name = "hello", uses = {"data"}', 'is not a module\'s name'},
    {'name = "hello", uses = {"sq.data"}, squared = "0.0.1"', "squared 0.0.1 is not installed"},
  }
  for _, r in ipairs(refused) do
    status, out = build(ws, r[1], "nothing-to-make")
    local shown = r[1]
    local at = shown:find(here, 1, true)
    if at then shown = shown:sub(1, at - 1) .. "squared = ..." .. shown:sub(at + #here) end
    check(t .. ": refuses {" .. shown .. "}", status ~= 0 and out:find(r[2], 1, true), out)
  end
end

run("rm -r " .. q(scratch))
print(failed == 0 and "templates: all passed" or ("templates: " .. failed .. " failed"))
os.exit(failed == 0 and 0 or 1)
