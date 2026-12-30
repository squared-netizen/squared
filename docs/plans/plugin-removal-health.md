# Plugin Sprint 6: removal, health and safe start

Answered 2026-12-23, built 2026-12-24 (squared 273 to 275, sqIDE 218,
test build test-a1ca1b1). The working copy is the Claude Doc "Plugin Sprint 6:
removal, health and safe start"; this is its repo copy. Part of
[extensions.md](extensions.md).

## Jesse's vision

> "plugins should just work, period." (Dec 23, with "leave sqgame alone")

From extensions.md: clean removal (Must 9), safe start (Must 15), a health
command and view (Should 3), start with plugins off (Should 4). Earlier
picks: health stays a command ("keep the command"); a crashed library is
turned off and said in the status line ("Status line, left off");
"Everything gets its own tab".

## Where it stood (squared c2f961f)

- Settings, Plugins, Remove forgets the cartridge folder (with the kept
  `describe` answer) and resets the plugin's settings (`forget_plugin`).
  A library stays loaded until the next start, and the row says so.
- Left behind: pins to its commands, its library package in
  `lib/sqplugin/`, its line in sqIDE's off list, anything it wrote. A
  plugin had no folder of its own.
- `:SqPluginCheck` asks each program `health` and shows the answers side by
  side, with nothing on versions, the program or the library.
- `sq.plugin::SafeStart` keeps the marker; sqIDE keeps its own off list and
  `:SqPluginOn`. No way to start with every plugin off.

## What others do

- **VS Code:** uninstall removes the extension's folder but not its stored
  data; an extension may run a `vscode:uninstall` script (ruled out here: no
  install scripts). Extension Bisect halves the enabled set each round.
  `--disable-extensions` starts with none.
- **Neovim** (`:help health`): `lua/<name>/health.lua` reports ok, warn and
  error with advice; `:checkhealth` shows them in a buffer of its own,
  `:checkhealth foo` one plugin.
- **Godot** (proposal 2628): a safe mode with plugins off, from the project
  list or `--safe-mode`, offered after a failed start, with a banner.

## End goal

1. Remove leaves nothing behind: cartridge and kept answer, settings, pins
   to its commands, its off-list line, its data folder, and its library
   package unless another plugin names it. The library leaves memory at the
   next start.
2. A data folder per plugin, named in every call's `context`, made on first
   use, deleted on Remove.
3. A file a removed plugin made says which plugin to install, by the file
   kinds the plugin declared. Nothing is written into the file.
4. One health view for every squared app: version and version match,
   program found, library loaded/off/crashed, key and repo ("not signed"
   until Sprint 7), and the tool's own ok/warn/error lines with advice.
5. Start with plugins off, by command.
6. The marker and the off list in squared, for every app.

## Answers (Jesse, Dec 23)

1. **The library on Remove:** "Remove it too". pkg removes the package
   unless another installed plugin names it.
2. **A data folder per plugin:** "Yes, one folder each".
3. **Files a removed plugin made:** "By the kinds it declares". A plugin
   declares the file kinds it makes (by extension). On Remove the app keeps
   one short line per kind (extension, plugin id and title), so opening
   such a file later says which plugin to install.
4. **The health view:** "A temporary tab". `:SqPluginCheck` opens a Health
   tab (`:SqPluginCheck <id>` for one plugin); a long press or Back closes
   it, like the Files tab.
5. **Starting with plugins off:** "A command." `:SqPluginsOff` turns every
   plugin off and the status line says so; `:SqPluginsOn` brings them back;
   after two crashes in a row the app offers it at start.
6. **Pins to a removed plugin's commands:** "Remove them".

## Sprints and tasks

**Sprint 6a: Remove leaves nothing behind**
- [x] Each plugin's data folder, given in `context`, deleted on Remove
- [x] Pins to a removed plugin's commands dropped
- [x] Its library package removed through pkg unless another plugin names it
- [x] Its off-list line cleared
- [x] Declared file kinds kept on Remove; opening such a file names the plugin

**Sprint 6b: The health view**
- [x] `health` answers `{level, text, advice}` lines; the old shape still read
- [x] `PluginHealth` and its screen in squared
- [x] sqIDE's temporary Health tab from `:SqPluginCheck`, one plugin by id

**Sprint 6c: Start with plugins off**
- [x] The off list and an "all off" state in `sq.plugin`
- [x] `:SqPluginsOff` and `:SqPluginsOn`; the offer after two crashes in a row

**Tasks**
- [x] Tick Sprint 1's sqIDE box (PluginCatalog reads declarations)
- [x] Measure launch time and RAM with and without a plugin: the same,
      within what a run can tell apart ([extensions.md](extensions.md),
      Sprint 1, 2026-12-29, on the emulator)
- [x] Test build for Jesse's phone (test-a1ca1b1)

The boxes above were ticked 2026-12-29, each checked against the code: they
were built on 2026-12-24 and nobody had ticked them.
