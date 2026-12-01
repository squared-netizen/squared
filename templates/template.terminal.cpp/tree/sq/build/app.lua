-- sq/build/app.lua: what every squared template's build reads the same way
-- from build.lua's `app`: its settings (checked by name), optimize, std,
-- uses (squared's modules), and which squared. GENERATED: the template owns
-- this file and replaces it on update; every template carries the same copy.
--
-- The settings every template takes:
--   app = {
--     name = "hello",       -- what is built
--     std = nil,            -- the language standard: c++23 or later where
--                           -- squared is used, else the template's own
--     optimize = true,      -- false: -O0 -g (`optimise` is the same setting)
--     uses = {},            -- squared's modules the app imports, by name:
--                           -- {"sq.data"}, then `import sq.data;`
--     squared = nil,        -- which squared: a version ("1.5.0") of those
--                           -- installed (pkg install squared), or a folder;
--                           -- else a squared/ folder beside build.lua, else
--                           -- the newest installed
--     exclude = {},         -- sources under sq_app/src not to build
--     flags = {},           -- your own compile flags
--     link = {},            -- and link flags
--   }
--
-- `uses` adds to the list in sq/build/uses.lua, which square keeps
-- (`square use sq.data`, `square modules` lists them): either, or both.
-- A setting no template knows is refused by name, so a misspelt one never
-- does nothing quietly.
--
-- A template's build:
--   local settings = include("sq/build/app.lua").read{
--     template = "template.x",  -- for the messages
--     extra = {"min_sdk"},      -- the template's own settings
--     squared = true,           -- it always builds on squared (else only with uses)
--     std = "c++20",            -- its standard when squared is not used
--   }
--   ... include(settings.root .. "/build/squared.lua") ...
--   deps = settings.link(squared)  -- the libraries `uses` names

local M = {}

local common = {"name", "std", "optimize", "optimise", "uses", "squared", "exclude", "flags", "link"}

local function version_less(x, y)
  local xs, ys = {}, {}
  for n in x:gmatch("%d+") do xs[#xs + 1] = tonumber(n) end
  for n in y:gmatch("%d+") do ys[#ys + 1] = tonumber(n) end
  for i = 1, math.max(#xs, #ys) do
    if (xs[i] or 0) ~= (ys[i] or 0) then return (xs[i] or 0) < (ys[i] or 0) end
  end
  return false
end

--- Which squared: app.squared (a folder, or a version installed), else a
--- squared/ beside build.lua, else the newest installed
--- ($PREFIX/share/squared/<version>/squared: pkg install squared).
function M.find_squared(wanted)
  if wanted ~= nil and type(wanted) ~= "string" then
    error('build.lua: app.squared: a version ("1.5.0") or a folder', 0)
  end
  local root
  if wanted and not wanted:match("^%d") then
    root = wanted
  elseif not wanted and #glob("squared/build/squared.lua") > 0 then
    root = "squared"
  else
    local base = (os.getenv("PREFIX") or "") .. "/share/squared"
    if wanted then
      root = base .. "/" .. wanted .. "/squared"
      if #glob(root .. "/build/squared.lua") == 0 then
        error("build.lua: squared " .. wanted .. " is not installed (" .. root .. "): pkg install squared", 0)
      end
    else
      local newest
      for _, f in ipairs(glob(base .. "/*/squared/build/squared.lua")) do
        local v = f:sub(#base + 2):match("^([^/]+)/")
        if v and (not newest or version_less(newest, v)) then newest = v end
      end
      if not newest then
        error("build.lua: no squared here: pkg install squared (or a squared/ folder of the workspace's own)", 0)
      end
      root = base .. "/" .. newest .. "/squared"
    end
  end
  if #glob(root .. "/build/squared.lua") == 0 then
    error("build.lua: app.squared: " .. root .. " has no build/squared.lua", 0)
  end
  return root
end

--- A list of module names, checked: "sq.data" each.
local function names(list, where)
  if list == nil then return {} end
  if type(list) ~= "table" then error(where .. ' is a list: {"sq.data"}', 0) end
  for _, u in ipairs(list) do
    if type(u) ~= "string" or not u:match("^sq%.[%w_]+$") then
      error(where .. ": " .. tostring(u) .. ' is not a module\'s name ("sq.data")', 0)
    end
  end
  return list
end

--- build.lua's app, read: {app, name, optimise, std, uses, root, link}.
function M.read(spec)
  local a = app or error(spec.template .. ": set app = {name = ...} in build.lua before including it", 0)
  if type(a) ~= "table" then error("build.lua: app is a table: app = {name = ...}", 0) end
  local known = {}
  for _, k in ipairs(common) do known[k] = true end
  for _, k in ipairs(spec.extra or {}) do known[k] = true end
  for key in pairs(a) do
    if not known[key] then
      error("build.lua: app." .. tostring(key) .. " is not a setting (sq/build/app.lua and "
            .. "sq/build/template.lua list them)", 0)
    end
  end
  local s = {app = a}
  s.name = a.name or error("build.lua: app.name: what is built", 0)
  if a.optimize ~= nil and a.optimise ~= nil and a.optimize ~= a.optimise then
    error("build.lua: app.optimize and app.optimise say different things: keep one", 0)
  end
  s.optimise = a.optimize ~= false and a.optimise ~= false

  -- build.lua's, then square's (sq/build/uses.lua), each once.
  local uses, seen = {}, {}
  local square = {}
  if #glob("sq/build/uses.lua") > 0 then
    square = names(include("sq/build/uses.lua"), "sq/build/uses.lua")
  end
  for _, list in ipairs({names(a.uses, "build.lua: app.uses"), square, spec.uses or {}}) do
    for _, u in ipairs(list) do
      if not seen[u] then
        seen[u] = true
        uses[#uses + 1] = u
      end
    end
  end
  s.uses = uses

  local with_squared = spec.squared or #uses > 0
  s.std = a.std or (with_squared and "c++23" or spec.std or "c++20")
  if type(s.std) ~= "string" then error('build.lua: app.std: "c++20", "c++23" or "c++26"', 0) end
  local year = tonumber(s.std:match("^c%+%+(%d%d)$") or s.std:match("^gnu%+%+(%d%d)$") or "")
  if not year then error('build.lua: app.std: "c++20", "c++23" or "c++26", not ' .. s.std, 0) end
  if with_squared and year < 23 then
    error("build.lua: app.std " .. s.std .. ": squared's modules are C++23" ..
          (#uses > 0 and " (app.uses)" or "") .. ": c++23 or later", 0)
  end
  if with_squared then s.root = M.find_squared(a.squared) end

  --- The libraries the modules in `uses` are, from squared's build/squared.lua.
  function s.link(squared)
    local deps = {}
    for _, u in ipairs(uses) do
      local lib = u:match("^sq%.([%w_]+)$")
      local listed = squared.modules == nil
      for _, m in ipairs(squared.modules or {}) do
        if m == lib then listed = true end
      end
      if not listed or lib == "all" or lib == "zstd" or lib == "add_module" or type(squared[lib]) ~= "table" then
        local known_names = {}
        for _, m in ipairs(squared.modules or {}) do known_names[#known_names + 1] = "sq." .. m end
        error("build.lua: uses: " .. u .. " is not one of squared's modules" ..
              (#known_names > 0 and (": " .. table.concat(known_names, ", ")) or " (square modules lists them)"), 0)
      end
      deps[#deps + 1] = squared[lib]
    end
    return deps
  end
  return s
end

return M
