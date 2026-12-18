# Plan: squared's standard extension facilities

Status: **draft, 2026-12-17.** The vision below is drafted from Jesse's
words and waits for him to confirm or correct it. Nothing in this plan is
built until it does. Process: [../guidelines/planning.md](../guidelines/planning.md).

Research: [../design/research/extensions.md](../design/research/extensions.md).

## Vision (draft, for Jesse to confirm)

Jesse's words this draws on:

- 2026-12-17: the end goal of each project includes "possible extension
  options, maybe using squareds standard extension facilities we are
  building for sqIDE." "eclipse and endless sky have interesting extension
  facilities."
- 2026-12-15: next targets are "the reusable settings/ preferences module.
  then the gui editor. then a plugin system. with the first plugin being
  sqgame engine".
- 2026-12-16: the sqgame plugin "should add a tile map editor screen and
  some extra game specific commands to the code and gui editor. When the
  run command is used another screen the game screen should launch."
- 2026-12-11: priorities RAM, speed, developer ergonomics, extensibility.

Drafted vision:

> Every squared app is extended the same way, and an extension costs
> nothing until it is used. Most of what a plugin adds is data, merged by
> name in a fixed, visible order (as Endless Sky and Eclipse do): commands,
> screens of kinds the host already knows, settings, looks, layouts. Small
> logic people write is Lua in one shared sandbox. Real code runs as its own
> program over squared's tool protocol, so a broken plugin cannot take an
> app down. Anything else is a change to the vendored source, as squared's
> extension policy already says. sqgame is the first plugin and the test
> of the design.

## End goal

### Must

1. Declarations read from a plugin cartridge at import and kept; no
   process started at launch.
2. Commands get context: workspace, file, selection, the plugin's
   settings.
3. Typed answers: text, open a file at a line, edits, a list, run a
   program.
4. Screens of a host-provided kind, declared by data, `tilemap` first.
5. Run actions declared by a plugin, run by sqIDE's Runner.
6. `requires` checked on import; cartridge and program versions checked
   against each other.
7. Plugin settings sections read from the cartridge.
8. Errors reported per item and per plugin without stopping the app;
   a running call can be cancelled.
9. Clean removal: everything a plugin added goes with it; files it wrote
   say which plugin is missing.

### Should

1. One shared Lua sandbox in squared, used by sqedit and sqmake, with one
   set of budgets (today each has its own: sqedit
   `src/recipes.cppm:871-901`, sqmake `src/lua.cppm:417-431`).
2. Workspace-local plugins.
3. A `health` command per tool and a health view.
4. Start with plugins off.
5. The source of every merged item shown where it appears.
6. The same merge code for sqterm's and sqgui's looks, key rows and
   layouts.

### Could

`copy-from` and `abstract` in data; a signed plugin index; a lockfile of
installed plugins; a session protocol for live screens; more screen kinds.

### Not doing

- No native code loaded into an app's process (Notepad++ and GDExtension
  show the cost; sqcart already forbids it).
- No Lua bindings to an app's object model (CDDA removed its Lua for this).
- No permission fields that nothing can enforce.

## The four layers

| Layer | What | Cost at launch | Failure domain |
|---|---|---|---|
| 1 Data | declarations merged by kind and id | read kept declarations (KB) | the bad item |
| 2 Lua | sandboxed recipes, run then discarded | none | the run |
| 3 Tools | programs over `sq.tool` call and describe | none | the call |
| 4 Source | edits to vendored code | none | the build |

Merge order: the app's own, then installed cartridges by `requires` depth
then id, then the workspace's own. A later item patches fields;
`overwrite: true` replaces; `disable` removes.

## Sprints

### Sprint 1: Declarations, merged and kept

A squared module that reads `consumers.squared` declarations from
cartridges, merges by kind and id in the order above, records each item's
source and reports bad items. sqIDE reads plugin commands, drawer entries
and settings sections from it at import, and stops starting each plugin's
program at launch.

- Repos: squared (new module), sqIDE.
- Done when: launch time and RAM with sqgame's plugin installed equal
  launch without it, measured on the phone.
- Waits on: question 4 (in squared now, or sqIDE first).

### Sprint 2: Tool protocol, version 1 additions

Optional `context` in every request; typed answers (`text`, `open`,
`edits`, `list`, `run`); `health`; cancel; version checks between
cartridge and program. Old tools keep working.

- Repos: squared (`sq.tool`), sqIDE.
- Waits on: question 6 (whether a spawn per command is fast enough).

### Sprint 3: Screens of a known kind

A `tilemap` screen kind in sqIDE, configured by a plugin's declaration;
Run actions from plugins through the Runner.

- Repos: sqIDE, sqgame.
- Waits on: questions 1 and 2, and sqgame's plan.

### Sprint 4: One Lua sandbox

Move the sandbox sqedit and sqmake each build into squared, with memory
and step budgets; both tools use it.

- Repos: squared, sqedit, sqmake.

### Sprint 5: Removal, health and safe start

Clean removal, `health` per tool, a health view, start with plugins off.

- Repos: squared, sqIDE.

## Tasks

- Read `requires` in `import_plugin`.
- Let more than one plugin call run at a time, each cancellable.
- Measure a tool spawn on the phone and record it here.
- Update `extension-policy.md` with the four layers once confirmed.

## Questions for Jesse

1. **Who draws the tile map editor?** sqIDE, configured by sqgame's data
   (proposed), or sqgame's own C++, which means building sqgame into sqIDE
   or running it as its own app beside sqIDE?
2. **What is the game screen on Run?** The game as its own app, launched by
   sqIDE, or a view inside sqIDE (the game's code then runs in sqIDE)?
   The sqgame plan now proposes its own app, the way EasyRPG's editor
   starts its player.
3. **Should a workspace carry its own plugins** (Godot's `addons/`), or are
   plugins only installed through Settings and Packages?
4. **Should plugins extend sqterm and sqgui too**, or only sqIDE for now?
5. **Do plugins come only from you, or from other people too?** Others
   means signed cartridges and a clear notice that a plugin runs programs.
6. **Is a process start per command fast enough** for sqgame's map
   commands, or must some feel instant (under about 50 ms)?
