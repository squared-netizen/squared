# Plan: squared's standard extension facilities

Status: **vision confirmed 2026-12-20**, with Jesse's additions: native
libraries in plugins, offline copies, and keys with a blacklist. Jesse
answered questions 1 to 6 on 2026-12-17 and 2026-12-18, and 7 to 12 on
2026-12-20. All are answered. Process: [../guidelines/planning.md](../guidelines/planning.md).

Research: [../design/research/extensions.md](../design/research/extensions.md),
and for native libraries, offline use and trust,
[../design/research/native-plugins.md](../design/research/native-plugins.md).

## Vision (confirmed 2026-12-20)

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
- 2026-12-20, on the draft: "it looks good, but i want to add the option
  of compiled binary libs to plugins by default. for example sqgame will
  need to be one, as well as sqtile. i want an app yo work even if the
  original author never thought of a tool." Then: "user added repos and
  included code have the same security profile but with more steps.
  Include offline libs as an option." And: no install scripts, no typed
  repo addresses, keys with a warning when unknown, and a blacklist of
  keys kept as a packed `.sq` cartridge in its own repo, fed by issues and
  pull requests. The research note quotes him in full.

Vision, as confirmed:

> Every squared app is extended the same way, and an extension costs
> nothing until it is used. Most of what a plugin adds is data, merged by
> name in a fixed, visible order (as Endless Sky and Eclipse do): commands,
> screens of kinds the host already knows, settings, looks, layouts. Small
> logic people write is Lua in one shared sandbox. Real code runs as its own
> program over squared's tool protocol, so a broken plugin cannot take an
> app down. Code that must be fast runs in the app as a compiled library,
> a standard plugin option, so an app can grow tools its author never
> planned. Libraries come through pkg or beside the plugin, offline too,
> and are trusted by their signing key, never by where they came from.
> Anything else is a change to the vendored source, as squared's extension
> policy already says. sqgame is the first plugin and the test of the
> design.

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
    a clear notice before a plugin runs programs or loads a library.
11. Compiled libraries as a standard plugin option (Jesse, 2026-12-20),
    crossing only through `sq.plugin`: abstract interfaces, plain structs
    and views, each interface with an id and a version, versioned by inline
    namespace. A mismatch is refused with a message, never a crash.
12. Libraries by any of three ways, checked the same way: a pkg repo, a
    file beside the cartridge, or an archived plugin `.sq` that installs
    with no network.
13. Repos come from squared's signed repo list, fetched by pkg on update:
    each entry is a link, a description and the repo's key, which is its
    identity. Submissions come through a form, checked automatically for
    proof of the key and a working email;
    direct pull requests to the official plugin repo are source only and
    strongly discouraged. A lost key is never replaced: its owner submits a
    new repo (Jesse, 2026-12-20). A repo not on the list is added F-Droid
    style, from a link, QR code or `.sq` file carrying its address and key,
    never a typed address. A key unknown to the user warns once,
    then is pinned to its repo, and a changed key stops the update.
14. A key blacklist: a signed `.sq` cartridge in its own repo, fed by issues
    and pull requests. One report blacklists a key; its owner appeals the
    same way, and Jesse reviews appeals. Reports are signed by the
    reporter's key, and only an established key that was added to a plugin
    repo can report. A reporting key has one open report at a time, and a
    report shown false blacklists the reporter. For anything large, people
    message Jesse directly (Jesse, 2026-12-20).
16. Every squared SDK app, not only sqIDE (Jesse, 2026-12-20: "remember not
    just sqIDE but all squared sdk apps. So we cant assume clang, etc is
    there."). Libraries arrive prebuilt for the device; nothing is compiled
    at install, and nothing assumes clang, curl or sqterm's other tools.
    The loader, the signature check and the download live in squared.
15. Safe start for libraries: if the app crashes while a library is loaded,
    the next start offers to turn it off.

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

- No native code without a signature from a key the user accepted.
  (Replaces "no native code in an app's process", 2026-12-20.)
- No install scripts. A cartridge declares what it needs as data; pkg
  resolves it (Jesse agreed, 2026-12-20).
- No types other than `sq.plugin`'s crossing between an app and a
  library, so squared can change without breaking plugins.
- No Lua bindings to an app's object model (CDDA removed its Lua for this).
- No permission fields that nothing can enforce.

## The layers

| Layer | What | Cost at launch | Failure domain |
|---|---|---|---|
| 1 Data | declarations merged by kind and id | read kept declarations (KB) | the bad item |
| 2 Lua | sandboxed recipes, run then discarded | none | the run |
| 3 Library | compiled code loaded when first used, through `sq.plugin` | none until used | the app (safe start) |
| 4 Tools | programs over `sq.tool` call and describe | none | the call |
| 5 Source | edits to vendored code | none | the build |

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

Design (2026-12-21, drafted for Jesse in the Claude Doc "Plugin Sprint 1:
declarations, merged and kept"): a cartridge lists what it adds under
`consumers.squared.declares`, one array per kind (`command` in `describe`'s
shape, `setting`). `sq.declare` merges sources in add order: new by kind
and id adds, the same patches the fields it names, `overwrite` replaces,
`disable` removes, a bad item is skipped and told with its source. A plugin
imported with no `declares` is asked `describe` once, at import, and its
answer kept. Plugins add no right-drawer entries: commands only, under the
plugin's title in Commands, and Jesse pins (2026-12-21: "Commands only, I
pin"). A workspace's own plugins live in `plugins/<id>/` at its top, each with
its `SQ-INF/manifest.json` (2026-12-21: "Top-level plugins/").

- [x] `sq.declare` (`docs/programmer/declare.md`).
- [x] sq.settings: declarations from kept plugin manifests (`PluginName::declares`), and `keep_described` for an app to keep what `describe` said once (`sq::tool::declared`).
- [x] sq.settings: a plugin's declared settings drawn in its row (`declared_settings`).
- [x] sqIDE: PluginCatalog from declarations, no `describe` at launch.
- [x] Launch time and memory with and without a plugin: no difference that can be told apart (below).

Measured 2026-12-29 on Android 15's emulator, by sqIDE's device test
(`test/device/device.lua`, every run: the middle of 7 starts each, sqgame's
plugin installed or not):

| Run | Start without, ms | With | Memory without, KB | With |
|---|---|---|---|---|
| 1 | 892 | 909 | 87,165 | 88,050 |
| 2 | 914 | 935 | | |
| 3 | 885 | 984 | 86,257 | 86,774 |
| 4 | 950 | 914 | 87,311 | 87,348 |

The differences are 17, 21, 99 and -36 ms (about 25 on average) and 0.04 to
0.9 MB; the starts without it alone range over 65 ms. So a launch with
it is, within what this can tell apart, a launch without it. That is what
declarations are for: the plugin's program is not run and its library not
loaded until it is used. A phone's times will be other numbers; the device
test says both on whatever it runs on.

### Sprint 2: Tool protocol, version 1 additions

Optional `context` in every request; typed answers (`text`, `open`,
`edits`, `list`, `run`); `health`; cancel; version checks between
cartridge and program. Old tools keep working.

- Repos: squared (`sq.tool`), sqIDE.
- A one-off command starts its program; the tile map editor is sqtile,
  loaded into sqIDE, so its edits need no program (question 6).

### Sprint 3: The library boundary

First, load a small test library from sqIDE's files folder on Jesse's
phone (Android allows it for these apps, research section 1; this checks
the phone itself). Then `sq.plugin`: interfaces with ids and versions,
the inline namespace, squared's one hidden C entry that calls the
author's plain C++ function (question 7), the safe-start
marker, and pkg records of which interface a library provides.

- Repos: squared (`sq.plugin`), sqIDE, sqterm (pkg).
- Built in squared for every app; sqIDE is the first to use it.
- Done when: a test library built against one squared loads in a sqIDE
  built against the next, and one built for another interface version is
  refused with a message.

### Sprint 4: Screens of a known kind

sqtile as a library that pkg installs and sqIDE loads, and its screen,
configured by the sqgame plugin's data and commands. Run actions from
plugins through the Runner; Run starts the game as its own program.

- Repos: sqtile (its home is a task below), sqIDE, sqterm (pkg),
  sqgame.
- Waits on: sqgame's plan.

### Sprint 5: One Lua sandbox

Move the sandbox sqedit and sqmake each build into squared, with memory
and step budgets; both tools use it.

- Repos: squared, sqedit, sqmake.

Design (2026-12-22, from the Claude Doc "Plugin Sprint 5: one Lua
sandbox"): squared carries Lua 5.4.7 (`third_party/lua`, compiled as C++ so
an error unwinds) and `sq.lua`: a `Sandbox` on a `Budget` (64 MiB, 100
million steps, sqedit's numbers; past the step cap the hook runs at every
step so `pcall` cannot carry on), the shared environment (string, table,
math, utf8, the base functions that reach nothing outside, `os.getenv`)
plus a tool's own functions, `run` for text-only code, `read_settings` for
settings files, and borrowing a host's state with no budget. sqedit and
sqmake copy it into `third_party/squared-lua` as they copy sq.data
(sqmake's copy carries sq.errors too). Measured before the move: squared's
own build.lua peaks at 348 KB and 209 thousand steps, sqIDE's at 314 KB and
132 thousand.

- Question 1, answered 2026-12-22: build files run under the same caps as
  recipes ("Yes, same caps").
- Done: squared PR 260 (sq.lua), sqedit PR 13, sqmake PR 25; sqedit v0.4.1
  and sqmake v0.13.3 tagged, and sqterm PR 198 and sqIDE PR 215 ship them
  (2026-12-22). Sprint 5 is done.

### Sprint 6: Removal, health and safe start

Clean removal, `health` per tool, a health view listing each loaded
library with its key, repo and versions, start with plugins off.

- Repos: squared, sqIDE.
- Planned and answered 2026-12-23: [plugin-removal-health.md](plugin-removal-health.md)
  (Jesse picked it before plugin screens: "Removal and health first").
- Built 2026-12-24: squared 273, 274 and 275, sqIDE 218; test build test-a1ca1b1.

### Sprint 7: Keys, repos and the blacklist

Signing with sqcart 3.0's Ed25519 signatures; one signed trust cartridge
holding the repo list and the blacklist; the submission form and its
automatic checks; pinned keys; the report and appeal templates; pkg
reading the cartridge on update and turning off what a blacklisted key
signed.

- Repos: sqcart, sqterm (pkg), squared, sqIDE, a new blacklist repo.
- Questions 9 to 11 are answered.

### Sprint 8: Offline plugins

An archived plugin `.sq` with its libraries, made from what is installed
and installed from a file with no network; libraries beside a cartridge;
the blacklist's age shown when offline.

- Repos: sqterm (pkg), sqcart, sqIDE.
- Waits on: the pkg offline audit (a task below).

## Tasks

- Add `square plugin` (add, list, remove a workspace's plugins) once the
  sqgame plugin exists; until then `square explode` into `plugins/<id>/`
  (Jesse, 2026-12-21: "Wait for a real plugin").
- Read `requires` in `import_plugin`.
- Let more than one plugin call run at a time, each cancellable.
- Measure a tool spawn on the phone and record it here.
- Update `extension-policy.md` with the layers, now that the vision is confirmed.
- Decide where sqtile lives: its own repository, like sqgui, or in
  squared.
- Let a cartridge name what it needs as data: repo key, package, version
  range, plugin interface version.
- Audit pkg's speed offline: measure on the phone with Wi-Fi up but no
  internet; the first trace (research section 7) points at curl's 20 s
  connect timeout, 3 retries and two index names, about 3 minutes.
- Write the notice shown before a plugin runs programs or loads a library.
- Decide how an app without sqterm fetches a library: pkg downloads with
  sqterm's own curl (`curl_to`), and squared has no downloader of its own
  yet. Either squared gets one, or pkg's fetch moves into squared.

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
7. **How does sqIDE find a library's first interface?**
   1. squared hides the one C entry; authors write plain C++ (my pick:
      GDExtension's reliability, no `extern "C"` or macro in their code).
   2. No C at all: found by its C++ mangled name, which a clang upgrade
      could break for every plugin at once.
   3. Authors write `extern "C"` themselves, as Qt and LLVM do.
   Answered 2026-12-20: "C hidden in squared".
8. **Which libraries run inside the app?**
   1. All signed by keys you accepted, with safe start as the net (my pick:
      sqgame and sqtile need the speed, and a crash costs one restart).
   2. Only yours in-process; other people's as their own program.
   3. Only yours; other people's can't ship libraries.
   Answered 2026-12-20: "All accepted keys".
9. **Can any key report, or only established ones?** You chose: one
   report blacklists, appeals go to you, a false report blacklists the
   reporter, and one report per key per key (read as: a reporting key can
   report a given key once). A new key costs nothing, so a griefer can use
   a fresh one for each false report.
   1. Only keys that have signed something others installed can report
      (my pick: a throwaway key can't report).
   2. Any key can report; your rules as they stand.
   3. Established keys only, plus a weekly limit per reporting key.
   Answered 2026-12-20: "Established keys that got added to a plugin repo.
   And its only one report at a time, period. If massive issues happen
   they can dm me."

10. **What does an unknown key get?**
    1. A warning once, then the key is pinned to its repo, and a changed
       key is a hard stop (my pick: the warning that matters can't be
       clicked through).
    2. A warning every time.
    3. Refused until you add the key by hand.
    Answered 2026-12-20: "Warn once, then pin".
11. **How is a repo added?** Replaced by Jesse's repo list
    (2026-12-20): squared signs a list of repos, and submissions come
    through a form. Two parts left to settle:
    - **The form's check:** an email check, as Jesse first said, or proof
      of the key, where the script checks that the submitted repo's index
      is signed by the submitted key, through a GitHub issue form and
      Action (my pick: only the key holder can pass, and no personal data
      is kept).
      Answered 2026-12-20: "Proof of the key", then "add the email check
      as well to the key check. i like that. bad guys will need a valid
      email and key. less likely then juat having one." So the form checks
      both. The email is checked but kept out of the published list, which
      is public.
    - **Repos not on the list:** Jesse, 2026-12-20: "i like the fdroid
      style." So, as F-Droid does, a repo not on the list is added from a
      link, QR code or `.sq` file that carries its address and key, into
      one window with the warning for an unknown key. Nothing is typed.
12. **What is the offline copy?**
    1. One archived `.sq` holding the plugin and its libraries, made from
       what's installed (my pick: one file to keep or pass on).
    2. pkg's existing archive and packages folder only.
    3. Both.
    Answered 2026-12-20: "One archived .sq".
