-- build.lua: squared's own build, for sqmake: the libraries (build/squared.lua,
-- the same ones an app links), for this machine, and their tests.
--
--   sqmake          every library, sqconsole, dexgen and every test's program
--   sqmake test     the tests, each run from its module's folder
--   sqmake --debug  -O0 (build/sqmake-debug; else build/sqmake). Its
--                   asserts are on: `sqmake --debug test` runs them, as CI
--                   does (the release build is -DNDEBUG)
--
--   SQUARED_SANITIZE=1 sqmake --debug test
--                   the tests, with asserts, under AddressSanitizer and
--                   UndefinedBehaviorSanitizer (build/sqmake-sanitize): a
--                   use after free, a read past an end or undefined
--                   behaviour fails its test. Not the ones that say why
--                   not in `tests` below. Needs clang's compiler-rt
--                   (apt.llvm.org: libclang-rt-23-dev)
--
--   SQUARED_GRAPHICS=vulkan sqmake
--                   the libraries with the vulkan backend, a compile check
--                   (build/sqmake-vulkan; Vulkan's headers installed)
--   SQUARED_GRAPHICS=gles sqmake --debug test
--                   the gles backend's sprites, off screen, their pixels
--                   read back (build/sqmake-gles; EGL's and GLES's headers
--                   and Mesa's drivers installed: CI's libegl-dev,
--                   libgles-dev)
--   SQUARED_TARGET=android sqmake
--                   the libraries for Android (the gles backend and the
--                   Android-only sources), by the SDK's toolchain
--                   (build/toolchain.lua: sqterm's), in build/sqmake-android;
--                   what tools/lint.sh analyses those sources with
--
-- The compiler is $CXX (and $CC): clang and libc++ 23 with `import std;`. The
-- tests are the host's (platform "host", the null graphics backend): an app's
-- build for Android includes build/squared.lua itself, with its template's
-- toolchain. Offline: everything it compiles is in this folder (third_party/
-- included). Every build writes its compile_commands.json (sqmake 0.13.0).

if os.getenv("SQUARED_TARGET") == "android" then
  toolchain.build = mode.debug and "build/sqmake-android-debug" or "build/sqmake-android"
  toolchain.sdk("build/toolchain.lua")
  squared_settings = {root = "../squared", platform = "android", graphics = "gles", debug = mode.debug}
  default(include("build/squared.lua").all.out)
  return
end

local opt = mode.debug and {"-O0", "-g"} or {"-O1", "-g"}
local sanitize = include("build/sanitize.lua")
toolchain.cxxflags = {"-std=c++23", "-stdlib=libc++", opt, sanitize.flags}
toolchain.cflags = {opt, sanitize.flags}
toolchain.ldflags = {"-stdlib=libc++", "-pthread", "-ldl", sanitize.flags}

-- SQUARED_GRAPHICS=vulkan sqmake: every library for this machine with the
-- vulkan graphics backend (kit.vulkan's), in build/sqmake-vulkan: a compile
-- check, since this machine has no window for it to draw in. It needs
-- Khronos's Vulkan headers on the include path (CI: libvulkan-dev).
-- SQUARED_HLSL_RESOURCE_DIR names a clang resource folder with hlsl.h, for
-- a clang that has none of its own (apt.llvm.org's; sqterm's has it).
if os.getenv("SQUARED_GRAPHICS") == "vulkan" then
  toolchain.build = "build/sqmake-vulkan"
  squared_settings = {root = "../squared", platform = "host", graphics = "vulkan", debug = mode.debug,
                      hlsl_resource_dir = os.getenv("SQUARED_HLSL_RESOURCE_DIR")}
  local libs = include("build/squared.lua")
  -- Each library's archive, not only the umbrella's: that one needs its
  -- dependencies' interfaces alone, so their sources would go uncompiled.
  for _, name in ipairs(libs.modules) do default(libs[name].out) end
  -- The backend's own tests, headless (a device, no window): `sqmake test`
  -- with SQUARED_GRAPHICS=vulkan. CI runs them on Mesa's lavapipe.
  local vulkan_tests = {}
  for _, name in ipairs({"vulkan_texture_test", "vulkan_sprite_test"}) do
    vulkan_tests[#vulkan_tests + 1] = exe{name = "graphics/" .. name, deps = {libs.graphics},
      srcs = {"../squared/graphics/test/" .. name .. ".cpp"},
      flags = {"-Wall", "-Wextra", "-Wpedantic"}, link = {"-lvulkan"}, default = false}
  end
  verb("test", {needs = vulkan_tests, call = function()
    for _, program in ipairs(vulkan_tests) do
      print("  test " .. program)
      if exec{program} ~= 0 then print("FAILED: " .. program) return 1 end
    end
    print("all tests passed")
    return 0
  end})
  return
end
-- SQUARED_GRAPHICS=gles: the backend a phone draws with, on this machine.
-- The Context's window half is not run (it is Android's surface).
if os.getenv("SQUARED_GRAPHICS") == "gles" then
  toolchain.build = "build/sqmake-gles"
  squared_settings = {root = "../squared", platform = "host", graphics = "gles", debug = mode.debug}
  local libs = include("build/squared.lua")
  local program = exe{name = "graphics/gles_sprite_test", deps = {libs.graphics},
    srcs = {"../squared/graphics/test/gles_sprite_test.cpp"},
    flags = {"-Wall", "-Wextra", "-Wpedantic"}, link = {"-lEGL", "-lGLESv2"}}
  verb("test", {needs = {program}, call = function()
    if exec{program} ~= 0 then print("FAILED: " .. program) return 1 end
    print("all tests passed")
    return 0
  end})
  return
end
-- SQUARED_NO_EXCEPTIONS=1: every library without exceptions and RTTI, in
-- build/sqmake-no-exceptions: a compile check that no throw, try or catch
-- comes back (docs/plans/exceptions.md). Not sq.lua: a Lua error is a C++
-- throw, and unwinds through it.
if os.getenv("SQUARED_NO_EXCEPTIONS") == "1" then
  toolchain.build = "build/sqmake-no-exceptions"
  toolchain.cxxflags = {toolchain.cxxflags, "-fno-exceptions", "-fno-rtti"}
  squared_settings = {root = "../squared", platform = "host", graphics = "null", debug = mode.debug}
  local libs = include("build/squared.lua")
  for _, name in ipairs(libs.modules) do
    if name ~= "lua" then default(libs[name].out) end
  end
  return
end
-- build/ holds this build's own Lua (squared.lua, toolchain.lua): the
-- outputs go in a folder of their own there.
toolchain.build = sanitize.on and "build/sqmake-sanitize" or mode.debug and "build/sqmake-debug" or "build/sqmake"

-- Headers are <squared/...>: the root is named from the folder above.
squared_settings = {root = "../squared", platform = "host", graphics = "null", debug = mode.debug}
local squared = include("build/squared.lua")

-- build/modules.json (what square lists, what `uses` names) and the modules
-- built here say the same: each listed is made, each made is listed. sq.gles
-- and sq.android are Android's alone.
do
  local text = read_file("build/modules.json") or error("build/modules.json: missing", 0)
  local in_json = {}
  for m in text:gmatch('"name"%s*:%s*"sq%.([%w_]+)"') do in_json[m] = true end
  local made = {}
  for _, m in ipairs(squared.modules) do
    made[m] = true
    if not in_json[m] then error("build/modules.json: sq." .. m .. " is built but not listed", 0) end
  end
  for m in pairs(in_json) do
    if not made[m] and m ~= "gles" and m ~= "android" then error("build/modules.json: sq." .. m .. " is listed but not built", 0) end
  end
end
local root = "../squared"

-- The tests are told where things are as absolute paths: each runs from its
-- module's folder (as make's did), not this one.
local here = os.getenv("PWD") or "."
local function quoted(path) return "\"" .. here .. "/" .. path .. "\"" end

local warn = {"-Wall", "-Wextra", "-Wpedantic"}

-- sqconsole, the Console's host client (console/client/sqconsole.cpp).
local sqconsole = exe{name = "sqconsole", srcs = {root .. "/console/client/sqconsole.cpp"},
                      deps = {squared.console}, flags = warn}

-- sqgpg, squared's gpg (tools/sqgpg; docs/plans/openpgp.md).
local sqgpg = squared.sqgpg{flags = warn}

-- dap_test's program: debug information, no optimisation (code/test).
local dap_debuggee = exe{name = "code/dap_debuggee", srcs = {root .. "/code/test/dap_debuggee.cpp"},
                         flags = {warn, "-g", "-O0"}}

-- loader_test's libraries (plugin/test): one as an author writes it, one whose
-- make() throws, one built for another interface version, one with no entry,
-- and a file that is no library at all.
local plugin_test = function(name)
  return squared.plugin_library{name = name, srcs = {root .. "/plugin/test/" .. name .. ".cppm"},
                                plugin = name .. "::make"}
end
local hello_plugin = plugin_test("hello_plugin")
local thrower_plugin = plugin_test("thrower_plugin")
local other_interface_plugin = shlib{name = "other_interface_plugin",
                                     srcs = {root .. "/plugin/test/other_interface_plugin.cpp"},
                                     deps = {squared.plugin}, flags = {warn, "-fPIC"}}
local no_entry_plugin = shlib{name = "no_entry_plugin", srcs = {root .. "/plugin/test/no_entry_plugin.cpp"},
                              flags = {warn, "-fPIC"}}
local not_a_library = write_file(toolchain.build .. "/plugin/not_a_library.so", "not a library\n")

-- dexgen, the shim dex's writer (tools/dexgen.sh), and its self-test: the
-- same source twice, so the self-test's is a source of its own.
local dexgen = exe{name = "dexgen", srcs = {root .. "/tools/dexgen/dexgen.cpp"}, flags = warn}
local self_test_src = write_file(toolchain.build .. "/gen/dexgen-self-test.cpp",
                                 "#define DEXGEN_SELF_TEST 1\n#include \"" .. here .. "/tools/dexgen/dexgen.cpp\"\n")
local dexgen_self_test = exe{name = "dexgen-self-test", srcs = {{self_test_src, imports = {"std"}}}, flags = warn}

-- The core types' sizes, for docs/developer/memory-profile.md: `sqmake sizes`.
local sizes = exe{name = "measure_sizes", srcs = {root .. "/tools/sizes/measure_sizes.cpp"},
                  deps = {squared.all}, default = false}
action{name = "sizes", needs = {sizes}, desc = "the core types' sizes (docs/developer/memory-profile.md)",
       cmd = {sizes}}

-- sq::Arena against new and std::pmr, on this machine: `sqmake arena-bench`
-- (docs/design/research/frame-memory.md, Measured).
local arena_bench = exe{name = "arena_bench", srcs = {root .. "/tools/bench/arena_bench.cpp"},
                        deps = {squared.memory}, flags = {warn, "-O2"}, default = false}
action{name = "arena-bench", needs = {arena_bench}, desc = "sq::Arena against new and std::pmr",
       cmd = {arena_bench}}

-- Several models and their dispatcher, on this machine: `sqmake
-- dispatch-bench` (docs/design/research/model-threads.md, Measured).
local dispatch_bench = exe{name = "dispatch_bench", srcs = {root .. "/tools/bench/dispatch_bench.cpp"},
                           deps = {squared.messaging}, flags = {warn, "-O2"}, default = false}
action{name = "dispatch-bench", needs = {dispatch_bench}, desc = "what several models cost",
       cmd = {dispatch_bench}}

-- Every test: {module, name, deps (squared's libraries by name), and what
-- else it compiles (its stubs, a source the host's library leaves out) or
-- says}. The source is <module>/test/<name>.cpp unless `src` says.
-- `unsanitized`: why SQUARED_SANITIZE leaves it out.
-- package.squared-tui's sq.tui, beside squared-core in this repository
-- (packages/package.squared-tui), three folders up (sqmake 0.13.2 keeps its
-- objects in the build folder all the same). Only in squared's repository: a
-- copy of squared-core elsewhere (sqterm's, the SDK's) has no package beside
-- it, and is tested without it.
local tui_dir = "../../../package.squared-tui/tree/sq_pkg/squared_tui"
if #glob(tui_dir .. "/module.cppm") == 0 then tui_dir = nil end
if tui_dir then squared.tui = squared.add_module("tui", tui_dir, {"term", "keys"}) end

-- The version stamp's writer (build/version.lua), for version_stamped_test.
local version_stamp = include("build/version.lua")

local tests = {
  {"errors", "errors_test", {"errors"}},
  {"function", "function_ref_test", {"function"}},
  {"function", "callback_test", {"function"}},
  {"memory", "arena_test", {"memory"}},
  {"memory", "scratch_test", {"memory"}},
  {"memory", "scratch_exit_test", {"memory"}},
  {"version", "version_test", {"version"}, link = version_stamp.link},
  {"version", "version_stamped_test", {"version"}, link = version_stamp.link,
   srcs = {version_stamp.source(toolchain.build .. "/version/test_stamp.cpp", {
     app = "demo", app_version = "1.4.2", stage = "alpha",
     app_commit = "3f2a1c9d0e1f2a3b4c5d6e7f8091a2b3c4d5e6f7", squared_version = "1.67.0",
     squared_commit = "d6cb5e68252a2ee0278a52d54aecbc48ee58ac71", sqmake = "", mode = "debug"})}},
  {"version", "version_no_stage_test", {"version"}, link = version_stamp.link,
   srcs = {version_stamp.source(toolchain.build .. "/version/test_stamp_no_stage.cpp", {
     app = "demo", app_version = "1.4.2", stage = "",
     app_commit = "3f2a1c9d0e1f2a3b4c5d6e7f8091a2b3c4d5e6f7", squared_version = "1.67.0",
     squared_commit = "d6cb5e68252a2ee0278a52d54aecbc48ee58ac71", sqmake = "", mode = "debug"})}},
  {"text", "pattern_test", {"text"}},
  {"text", "change_test", {"text"}},
  {"text", "search_test", {"text"}},
  {"text", "query_test", {"text"}},
  {"crypto", "hash_test", {"crypto"}},
  {"crypto", "aes_test", {"crypto"}},
  {"crypto", "public_key_test", {"crypto"}},
  {"openpgp", "openpgp_test", {"openpgp"}},
  {"openpgp", "gnupg_test", {}, needs = {sqgpg}, flags = {"-DSQGPG_PATH=\"" .. here .. "/" .. sqgpg .. "\""}},
  {"tool", "call_test", {"tool"}},
  {"declare", "declarations_test", {"declare"}},
  {"plugin", "loader_test", {"plugin"}, link = version_stamp.link,
   srcs = {version_stamp.source(toolchain.build .. "/version/loader_test_stamp.cpp", {
     app = "loader_test", app_version = "1.0.0", squared_version = "1.68.0",
     squared_commit = "0000000000000000000000000000000000000000", mode = "debug"})},
   needs = {hello_plugin, thrower_plugin, other_interface_plugin, no_entry_plugin},
   flags = {"-DHELLO_PLUGIN=\"" .. here .. "/" .. hello_plugin .. "\"",
            "-DTHROWER_PLUGIN=\"" .. here .. "/" .. thrower_plugin .. "\"",
            "-DOTHER_INTERFACE_PLUGIN=\"" .. here .. "/" .. other_interface_plugin .. "\"",
            "-DNO_ENTRY_PLUGIN=\"" .. here .. "/" .. no_entry_plugin .. "\"",
            "-DNOT_A_LIBRARY=\"" .. here .. "/" .. not_a_library .. "\""}},
  {"lua", "sandbox_test", {"lua"}},

  {"dev", "dev_log_test", {"dev"}, unsanitized = "its crash handlers' own frames are read, and the sanitizers' come first"},
  {"dev", "frame_allocations_test", {"dev"}},
  {"dev", "log_listener_test", {"dev"}},

  {"files", "android_asset_test", {"files"},
   srcs = {"files/test/asset_stub.cpp", "files/src/android_asset_file_system.cpp"}},
  {"files", "posix_file_system_test", {"files"}},
  {"files", "embedded_file_system_test", {"files"}},
  {"files", "sniff_test", {"files"}},

  {"assets", "asset_manager_test", {"assets"}},

  {"time", "time_test", {"time"}},

  {"messaging", "address_test", {"messaging"}},
  {"messaging", "composite_test", {"messaging"}},
  {"messaging", "dispatcher_test", {"messaging"}},
  {"messaging", "list_test", {"messaging"}},
  {"messaging", "snapshot_test", {"messaging"}},
  {"messaging", "telegram_ring_test", {"messaging"}},
  {"messaging", "telegram_test", {"messaging"}},
  {"messaging", "telegraph_test", {"messaging"}},
  {"messaging", "telegraph_thread_test", {"messaging"}},
  {"messaging", "value_cache_test", {"messaging"}},
  {"messaging", "watch_test", {"messaging"}},
  {"messaging", "workbench_test", {"messaging", "term"}},
  {"messaging", "parcel_test", {"messaging"}},

  {"data", "zstd_test", {"data"}},
  {"data", "json_test", {"data"}},
  {"data", "msgpack_test", {"data"}},
  {"data", "msgpack_rpc_test", {"data"}},

  {"preferences", "preferences_test", {"preferences"}},

  {"settings", "settings_test", {"settings"}},

  {"dialogs", "file_dialog_test", {"dialogs"}},
  {"dialogs", "files_view_test", {"dialogs"}},
  {"dialogs", "file_filter_test", {"dialogs"}},
  {"dialogs", "file_acts_test", {"dialogs", "walk"}},
  {"walk", "walk_test", {"walk"}},

  {"stage", "stage_test", {"stage"}, flags = {"-DSTAGE_SKIN_DIR=" .. quoted("stage/skin/default/skin")}},
  {"stage", "stage_alone_test", {"stage"}},

  {"gui", "batch_painter_test", {"gui"}},
  {"gui", "text_reader_test", {"gui"}},
  {"gui", "ui_safe_area_test", {"gui"}},
  {"gui", "skin_loader_test", {"gui"}},
  {"gui", "resource_test", {"gui"}},
  {"gui", "ui_keys_test", {"gui"}},
  {"gui", "pane_frame_test", {"gui"}},
  {"gui", "screen_layout_test", {"gui"}},
  {"gui", "layout_view_test", {"gui"}},
  {"gui", "tokens_test", {"gui"}, flags = {"-DLOOKS=" .. quoted("../../../../assets")}},
  {"gui", "choice_test", {"gui"}},
  {"gui", "number_field_test", {"gui"}},
  {"gui", "help_marker_test", {"gui"}},
  {"gui", "selectable_text_test", {"gui"}},
  {"gui", "text_selection_test", {"gui"}},
  {"gui", "tabbed_pane_test", {"gui"}},
  {"gui", "redraw_test", {"gui"}},
  {"gui", "card_test", {"gui"}},
  {"gui", "button_test", {"gui"}},
  {"gui", "tree_test", {"gui"}},
  {"gui", "context_menu_test", {"gui"}},
  {"gui", "sheet_test", {"gui"}},
  {"gui", "text_field_test", {"gui"}},
  {"gui", "search_bar_test", {"gui"}},
  {"gui", "layout_class_test", {"gui"}},
  {"gui", "drawer_test", {"gui"}},
  {"gui", "stack_test", {"gui"}},
  {"gui", "text_area_test", {"gui"}},
  {"gui", "flow_test", {"gui"}},
  {"gui", "label_test", {"gui"}},
  {"gui", "audit_test", {"gui"}},
  {"gui", "layout_book_test", {"gui"}},
  {"gui", "scroll_claim_test", {"gui"}},
  {"icons", "icons_test", {"icons", "files"},
   flags = {"-DICON_FONT=" .. quoted("../../../../assets/look.dark/tree/fonts/SymbolsNerdFontMono-Regular.ttf")}},
  {"gui", "layout_file_test", {"gui"}, flags = {"-DLAYOUT_FILE_CASES=" .. quoted("gui/test/layout_file_cases.txt")}},

  {"font", "font_test", {"font", "dev"},
   flags = {"-I" .. root .. "/font/src/freetype", "-I" .. root .. "/third_party/freetype/include"}},

  -- gles_test and console's gl_command_test are the gles backend's: an
  -- Android build's, as they were make's.

  {"graphics", "image_decode_test", {"graphics"}, flags = {"-I" .. root .. "/third_party/stb"}},
  {"graphics", "texture_test", {"graphics"}},
  {"graphics", "texture_atlas_test", {"graphics"}},
  {"graphics", "sprite_batch_test", {"graphics"}},
  {"graphics", "glyph_layout_test", {"graphics"}},
  {"graphics", "bitmap_font_error_test", {"graphics"}},
  {"graphics", "spirv_clean_test", {"graphics"}},

  {"console", "scrollback_test", {"console"}},
  {"console", "console_test", {"console"}, unsanitized = "it reads the heap's mappings, which are the sanitizer's"},
  {"console", "bridge_client_test", {"console"}},
  {"console", "layout_test", {"console"}},
  {"console", "dump_test", {"console"}},
  {"console", "renderer_test", {"console"}},
  {"console", "telegraph_tools_test", {"console", "messaging"}},
  {"console", "crash_file_test", {"console"}},
  {"console", "bridge_test", {"console"}, needs = {sqconsole}, link = version_stamp.link,
   flags = {"-DSQCONSOLE_PATH=\"" .. here .. "/" .. sqconsole .. "\""}},

  {"term", "term_test", {"term"}},
  {"nvim", "nvim_grid_test", {"nvim", "term", "data"}},
  {"nvim", "nvim_client_test", {"nvim", "term", "data"}},
  {"nvim", "nvim_keys_test", {"nvim", "keys"}},
  {"nvim", "nvim_help_test", {"nvim"}},
  {"code", "code_test", {"code", "dev", "gui", "font", "files", "term", "data", "nvim", "keys"}},
  {"code", "cell_view_test", {"code", "gui", "font", "files", "term", "data", "nvim", "keys", "dev"}},
  {"code", "nvim_mode_test", {"code", "gui", "font", "graphics", "files", "term", "data", "nvim", "keys"}},
  {"code", "dap_test", {"code", "gui", "font", "files", "term", "data", "nvim", "keys"}, needs = {dap_debuggee},
   unsanitized = "a debugger runs its program",
   flags = {"-DDAP_DEBUGGEE=\"" .. here .. "/" .. dap_debuggee .. "\""}},
  {"term", "pty_test", {"term"}},
  {"term", "piped_process_test", {"term"}},
  {"term", "key_test", {"term"}},
  {"term", "text_test", {"term"}},

}
-- package.squared-tui's sq.tui (packages/package.squared-tui): tested here,
-- against this squared-core, from its own folder, when it is beside it.
if tui_dir then tests[#tests + 1] = {"tui", "tui_test", {"tui"}, dir = tui_dir} end

-- A list of paths, nested lists flattened (srcs are not flattened by sqmake).
local function flat(list, out)
  out = out or {}
  for _, v in ipairs(list) do
    if type(v) == "table" then flat(v, out) else out[#out + 1] = v end
  end
  return out
end
local function rooted(paths)
  local out = {}
  for _, p in ipairs(flat(paths)) do
    out[#out + 1] = p:sub(1, #root + 1) == root .. "/" and p or root .. "/" .. p
  end
  return out
end

local programs = {}
local runs = {}
for _, t in ipairs(tests) do
  local mod, name = t[1], t[2]
  local deps = {}
  for _, d in ipairs(t[3]) do deps[#deps + 1] = assert(squared[d], "no library " .. d) end
  -- A module's folder: squared's own, or one a test names (a package's).
  local dir = t.dir or root .. "/" .. mod
  local srcs = {dir .. "/test/" .. name .. ".cpp"}
  for _, s in ipairs(rooted(t.srcs or {})) do srcs[#srcs + 1] = s end
  local program = exe{name = mod .. "/" .. name, srcs = srcs, deps = deps,
                      flags = {warn, "-I" .. dir .. "/src", "-I" .. dir .. "/test", t.flags or {}}, link = t.link}
  programs[#programs + 1] = program
  runs[#runs + 1] = {mod = mod, name = name, dir = t.dir, program = program, needs = t.needs,
                      unsanitized = t.unsanitized}
end
for _, r in ipairs(runs) do
  if r.needs then for _, n in ipairs(r.needs) do programs[#programs + 1] = n end end
end

-- What stops an app's build at a thread of its own (squared.no_threads):
-- each source, and what in it starts one, on which line.
local thread_cases = {
  {"int main() {}\nstd::jthread worker;", "std::jthread", 2},
  {"/* a\n b */ std::thread( [] {} ).detach();", "std::thread", 2},
  {"auto f = std::async( work );", "std::async", 1},
  {"pthread_create( &t, nullptr, run, nullptr );", "pthread_create", 1},
  {"// std::thread is not for an app\nlog( \"std::thread\" ); /* std::jthread */", nil},
  {"std::this_thread::sleep_for( 1ms ); std::thread::id me; std::threadlike x;", nil},
}

verb("test", {needs = {programs, dexgen, dexgen_self_test}, call = function()
  local failed = {}
  print("  test build/no_threads")
  for i, case in ipairs(thread_cases) do
    local what, line = squared.starts_thread(case[1])
    if what ~= case[2] or line ~= case[3] then
      print("    case " .. i .. ": " .. tostring(what) .. " on line " .. tostring(line))
      failed[#failed + 1] = "build/no_threads"
    end
  end
  for _, r in ipairs(runs) do
    if sanitize.on and r.unsanitized then
      print("  not under the sanitizers: " .. r.mod .. "/" .. r.name .. " (" .. r.unsanitized .. ")")
    else
      print("  test " .. r.mod .. "/" .. r.name)
      if exec{sanitize.command(here .. "/" .. r.program, r.dir or r.mod)} ~= 0 then
        failed[#failed + 1] = r.mod .. "/" .. r.name
      end
    end
  end
  if sanitize.on then
    -- dexgen has no test of its own to sanitize; the plain runs check it.
    print(#failed == 0 and "all tests passed" or "FAILED: " .. table.concat(failed, ", "))
    return #failed == 0 and 0 or 1
  end
  -- dexgen (as tools/dexgen.sh checks it): the committed shim dex written
  -- again byte for byte, and the self-test's dex read back.
  print("  test tools/dexgen")
  local dex, test_dex = toolchain.build .. "/shims.dex", toolchain.build .. "/dexgen-self-test.dex"
  if exec{"sh", "-c", "\"$1\" \"$2\" >/dev/null && cmp -s \"$2\" tools/dexgen/shims.dex", "sh", dexgen, dex} ~= 0 then
    print("tools/dexgen/shims.dex differs from what dexgen writes now: tools/dexgen.sh --write, then commit")
    failed[#failed + 1] = "tools/dexgen"
  end
  if exec{"sh", "-c", "\"$1\" \"$2\" && \"$1\" --dump \"$2\" >/dev/null", "sh", dexgen_self_test, test_dex} ~= 0 then
    failed[#failed + 1] = "tools/dexgen-self-test"
  end
  if #failed == 0 then
    print("all tests passed")
    return 0
  end
  print("FAILED: " .. table.concat(failed, ", "))
  return 1
end})

-- What make's `headers` checked (tools/check_modules.sh): FreeType's pinned
-- sources, every import covered by its library's dependencies, every
-- interface unit named for its path. Nothing to build first.
action{name = "headers", desc = "check the pinned sources and the modules' imports and names",
       cmd = {"bash", "tools/check_modules.sh"}}

-- What make's `lint` ran (tools/lint.sh, docs/developer/lint.md): format,
-- the source rules, clang-tidy on every unit with this build's commands
-- (its compile_commands.json). tools/lint.sh itself takes --changed and the
-- rest.
action{name = "lint", desc = "format, source-rule and clang-tidy checks (tools/lint.sh)",
       cmd = {"bash", "tools/lint.sh"}}

-- The API reference, docs/reference/ (tools/docs.sh, clang-doc), and its
-- check that what is committed is what the sources say.
action{name = "docs", desc = "the API reference, written again (tools/docs.sh)", cmd = {"bash", "tools/docs.sh"}}
action{name = "docs-check", desc = "the API reference is what the sources say", cmd = {"bash", "tools/docs.sh", "--check"}}
