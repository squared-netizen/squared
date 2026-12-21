-- sq/build/kit_cli.lua: kit.cli's part of the build, for sqmake.
-- GENERATED: kit.cli owns this file and replaces it on update.
--
-- The template's build (sq/build/template.lua) includes every
-- sq/build/kit_*.lua and adds what each returns: here, the `cli` module
-- (sq_kit/cli/cli.cppm), one of the app's modules, and squared's sq.text,
-- which it parses words and options with. So a workspace with kit.cli
-- builds on squared (pkg install squared).
return {
  id = "kit.cli",
  uses = {"sq.text"},
  srcs = {"sq_kit/cli/cli.cppm"},
}
