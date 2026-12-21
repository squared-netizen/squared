-- sq/build/kit_termux.lua: kit.termux's part of the build, for sqmake.
-- GENERATED: kit.termux owns this file and replaces it on update.
--
-- The template's build (sq/build/template.lua) includes every
-- sq/build/kit_*.lua and adds what each returns: here, the `termux`
-- module (sq_kit/termux/termux.cppm), one of the app's modules.
-- The termux-api programs it runs are found at run time, not at build.
return {
  id = "kit.termux",
  srcs = {"sq_kit/termux/termux.cppm"},
}
