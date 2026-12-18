# Plan: squared's standard extension facilities

Status: **draft, 2026-12-17.** The vision below is drafted from Jesse's
words and waits for him to confirm or correct it. Nothing in this plan is
built until it does. Jesse answered the six questions at the end on
2026-12-17 and 2026-12-18. Process: [../guidelines/planning.md](../guidelines/planning.md).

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
4. Screens backed by a squared library. The tile map editor is sqtile, a
   library like sqgui; no standalone sqtile app is planned ("i dont want
   to deal with a standalone sqtile app. i was making a point").
   It is not part of the base sqIDE download: pkg fetches sqtile as a
   loadable library when the sqgame plugin installs, and sqIDE loads it at
   start, with no rebuild. It runs in sqIDE's process, so edits still show
   in one frame. The sqIDE sqgame plugin supplies only data and commands
   (Jesse, 2026-12-18: "Link it", then "Library via pkg").
5. Run actions declared by a plugin, run by sqIDE's Runner.
6. `requires` checked on import; cartridge and program versions checked
   against each other.
7. Plugin settings sections read from the cartridge.
8. Errors reported per item and per plugin without stopping the app;
   a running call can be cancelled.
9. Clean removal: everything a plugin added goes with it; files it wrote
   say which plugin is missing.
10. Plugins from other people (Jesse, 2026-12-18): signed cartridges, and
    a clear notice before a plugin runs programs.

### Should

1. One shared Lua sandbox in squared, used by sqedit and sqmake, with one
   set of budgets (today each has its own: sqedit
   `src/recipes.cppm:871-901`, sqmake `src/lua.cppm:417-431`).
2. Workspace-local plugins, beside installed ones (Jesse, 2026-12-18).
3. A `health` command per tool and a health view.
4. Start with plugins off.
5. The source of every merged item shown where it appears.
6. The same merge code for sqterm's and sqgui's looks, key rows and
   layouts. Plugins for sqterm and sqgui come after sqIDE's work (Jesse,
   2026-12-18).

### Could

`copy-from` and `abstract` in data; a plugin index; a lockfile of
installed plugins; a session protocol for live screens; more screen kinds.

### Not doing

- No plugin's native code loaded into an app's process (Notepad++ and
  GDExtension show the cost; sqcart already forbids it). sqgui is built
  into the app from source. sqtile is the one loaded library: a squared
  library that pkg installs from squared's own package index, never code
  that a plugin cartridge carries. A plugin only names it as a need.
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
- Built in squared, used by sqIDE first; sqterm and sqgui later (question 4).

### Sprint 2: Tool protocol, version 1 additions

Optional `context` in every request; typed answers (`text`, `open`,
`edits`, `list`, `run`); `health`; cancel; version checks between
cartridge and program. Old tools keep working.

- Repos: squared (`sq.tool`), sqIDE.
- A one-off command starts its program; the tile map editor is sqtile,
  loaded into sqIDE, so its edits need no program (question 6).

### Sprint 3: Screens of a known kind

sqtile as a library that pkg installs and sqIDE loads, and its screen,
configured by the sqgame plugin's data and commands. First check that
Android lets sqIDE load a library it installed itself; if it does not,
sqIDE is built with sqtile instead and the plan comes back to Jesse. Run actions from plugins
through the Runner; Run starts the game as its own program.

- Repos: sqtile (its home is a task below), sqIDE, sqterm (pkg),
  sqgame.
- Waits on: sqgame's plan.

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
- Decide where sqtile lives: its own repository, like sqgui, or in
  squared.
- Add a library loader to sqIDE, and a way for a plugin to name a pkg
  package it needs.
- Design cartridge signing and the notice for plugins from other people.

## Questions for Jesse

1. **Who draws the tile map editor?** sqIDE, configured by sqgame's data
   (proposed), or sqgame's own C++, which means building sqgame into sqIDE
   or running it as its own app beside sqIDE?
   Answered 2026-12-18: "The tile editor works a little like sqgui. Its a
   library that people can use. the sqide sqgame plugin, which is
   different from sqgame itself uses the library. but the tile editor
   should be able to be its own app too, relatively easy."
2. **What is the game screen on Run?** The game as its own app, launched by
   sqIDE, or a view inside sqIDE (the game's code then runs in sqIDE)?
   The sqgame plan now proposes its own app, the way EasyRPG's editor
   starts its player.
   Answered 2026-12-18: its own program, started by the sqIDE plugin.
3. **Should a workspace carry its own plugins** (Godot's `addons/`), or are
   plugins only installed through Settings and Packages?
   Answered 2026-12-18: per workspace too.
4. **Should plugins extend sqterm and sqgui too**, or only sqIDE for now?
   Answered 2026-12-18: sqIDE first.
5. **Do plugins come only from you, or from other people too?** Others
   means signed cartridges and a clear notice that a plugin runs programs.
   Answered 2026-12-18: other people too.
6. **Is a process start per command fast enough** for sqgame's map
   commands, or must some feel instant (under about 50 ms)?
   Answered 2026-12-18: "When i open the tilemap editor a tool ahould
   start like sqgui when i open the gui editor. or neovim when i open the
   code editor. Follows the squared gui / model distinction"
   Then, asked whether the tile editor can be linked like sqgui (the GUI
   editor stays linked: "keep it linked"): "Link it". Named sqtile. On
   how it reaches sqIDE: "i mean its a plugin. if it was bundled in it
   would be a different app." "wait. It is fetched with pkg right?" Chose
   "Library via pkg": installing the sqgame plugin pulls sqtile in through
   pkg, and sqIDE loads it. No standalone sqtile app: "i dont want to
   deal with a standalone sqtile app. i was making a point".
