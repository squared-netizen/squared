-- build/sanitize.lua: a host build under AddressSanitizer and
-- UndefinedBehaviorSanitizer, asked for with SQUARED_SANITIZE=1: a use
-- after free, a read past an end or undefined behaviour ends the test that
-- did it, with where the memory was made and freed. For a build of tests
-- on a desktop or in CI (squared's own, sqgame's, sqIDE's test/host.lua);
-- never an app's for the phone.
--
--   local sanitize = include(squared .. "/build/sanitize.lua")
--   toolchain.cxxflags = {..., sanitize.flags}
--   toolchain.cflags = {..., sanitize.flags}
--   toolchain.ldflags = {..., sanitize.flags}
--   toolchain.build = sanitize.on and "build/sanitize" or ...
--   exec{sanitize.command(program)}        -- a test run
--
-- All of it is empty and `command` changes nothing when it is not asked
-- for. It needs clang's compiler-rt (apt.llvm.org: libclang-rt-23-dev).
local sanitize = {on = os.getenv("SQUARED_SANITIZE") == "1", flags = {}}

if sanitize.on then
  -- -shared-libasan: the runtime as a shared library, so a plugin's
  -- library, linked with no undefined symbol, shares the program's.
  sanitize.flags = {"-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                    "-fno-omit-frame-pointer", "-shared-libasan"}
end

-- The command that runs `program`, in `folder` when one is given. A
-- sanitized one finds the shared runtime beside clang's own libraries.
function sanitize.command(program, folder)
  local env = ""
  if sanitize.on then
    env = "lib=$(${CXX:-clang++} -print-file-name=libclang_rt.asan-$(uname -m).so); " ..
          "export LD_LIBRARY_PATH=\"${lib%/*}\" UBSAN_OPTIONS=print_stacktrace=1; "
  end
  return {"sh", "-c", env .. "cd \"$1\" && exec \"$2\"", "sh", folder or ".", program}
end

return sanitize
