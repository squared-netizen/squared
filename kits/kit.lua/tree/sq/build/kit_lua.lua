-- sq/build/kit_lua.lua: kit.lua's part of the build, for sqmake.
-- GENERATED: kit.lua owns this file and replaces it on update.
--
-- Lua 5.4 itself (sq_kit/lua: its own sources, MIT) is a library of its own,
-- built quietly (-w: Lua's code, not the app's) for POSIX, and the `lua`
-- module (sq_kit/modules/lua.cppm) is one of the app's modules, built on it.
-- So `import lua;` in the app's code, and nothing to install: no system Lua.
local srcs = {}
for _, f in ipairs(glob("sq_kit/lua/*.c")) do srcs[#srcs + 1] = f end
local lua = library{name = "kit_lua", srcs = srcs, flags = {"-w", "-fPIC", "-DLUA_USE_POSIX"},
                    public = {flags = {"-Isq_kit/lua"}}, default = false}
return {
  id = "kit.lua",
  srcs = {"sq_kit/modules/lua.cppm"},
  deps = {lua},
}
