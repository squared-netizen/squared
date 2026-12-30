# Audit: the API between squared and the apps built on it

Plan, 2026-12-26: findings and decisions below (Jesse's go to change the API). Part of sqIDE's task "Make sqIDE usable for working
on sqgame and player". Not built from until its questions are answered.

## Jesse's words

> "the game is in a bad state. Its too buggy. it shouldn't lose features
> every time one is added. this hints that the api situation is terrible"
> (Dec 26, after Settings broke in the player as it had in sqIDE)

> "Add the audit" (Dec 26), to the offer: list where apps depend on
> squared's internals, tighten those spots, and add tests that run each
> app's screens after every squared change.

## What happened (the case that started it)

1. squared PR 297 fixed a crash: Settings kept, for the whole process, a
   Preferences holding the first activity's file access.
2. To keep Settings across activities, `start_settings` (settings_file.cpp)
   now keeps its Settings in a function's statics and returns the kept one
   on the next start.
3. But `App::shut_down` (stage/src/app.cpp) clears the Stage: its screens,
   its added C++ screens and its custom types. The next start calls
   `squared_main` again, which adds the app's own screens again, but
   `start_settings` returned early, so `settings_view` was never registered
   again. Opening Settings drew "no custom type settings_view" in sqIDE,
   and in the player the console said "stage: settings: no custom type of
   that name" and "the screens are not kept: settings is not found by its
   name".
4. Nothing tested a second start in the same process. squared's tests
   passed, sqIDE's APK check passed, and the break showed only on the phone.

The general shape: **two lifetimes that the API does not name.** The App
lives as long as the process. The Stage's registrations, the window and the
file access live for one start. Anything a module keeps in a static or a
global lives for the process, so a module that registers once and keeps
itself breaks on the second start. Fixed one case at a time, it comes back
with the next module.

## Where squared keeps process-lifetime state (first inventory)

Found by reading squared's library sources (tests and third_party left out):

| Where | What it keeps | Risk |
|---|---|---|
| settings/src/settings_file.cpp | `kept` Preferences, `settings`, `file` (statics) | the case above; PR 300 registers again |
| settings/src/settings.cpp | `the_settings` pointer | points at the kept one; fine while the above holds |
| dialogs/src/file_dialog.cpp | `the_dialog` (optional FileDialog) | if a start ends with the dialog open, does the next `show` refuse? to check |
| android/src/tool_api.cpp | `Server one`, a tag | one server per process; check it follows the new activity |
| plugin/src/library.cpp | last load failure text | harmless text, check it is not read as state |
| gui/src/table.cpp | kept `Lines` and a count | a pool; check it never holds widgets of an ended start |
| graphics gles/vulkan context.cpp | display, surface, device | made per window by design; check every path resets them |
| errors/src/map_guard.cpp | signal handler slots, installed once | process-wide by nature |
| dev/src (frame_allocations, dev_log) | counters, log fd | debug only, process-wide by nature |

Apps: sqIDE registers its 7 screens and 7 custom types in `squared_main`
(sq_app/src/main.cpp), so they come back each start. The player builds its
screens in code the same way. Neither uses squared's `detail::` names.

## Other places an app can be broken without a compile error

- **Names as contracts.** Custom types and screens are found by string
  ("settings_view", "file_dialog_view", a layout's screen name). A rename
  or a missed registration is found only when the screen opens.
- **Copies of squared.** sqIDE vendors squared at a fixed revision
  (SQUARED_REV, aede6fc today), sqterm vendors its own, the player builds
  from the ~/squared checkout first. The same app can meet three squareds.
- **Errors drawn as text.** The Stage says "no custom type" on the screen
  and in the log; nothing fails loudly in a debug build or a test.

## What others do

- **Android itself (Activity and ViewModel):** a ViewModel survives a
  configuration change; anything tied to the activity (views, context) is
  re-made in `onCreate` every time. Holding an activity's object in a
  static is the classic leak, and Android's lint flags it
  (StaticFieldLeak).
- **Qt:** types are registered once per process (`qmlRegisterType`), and
  that registry is never cleared; what a window owns dies with it.
- **Godot:** autoloads (singletons) live for the process and are re-added to
  each new scene tree; a scene's nodes die with the scene.
- **Flutter:** a widget test pumps a widget, tears the tree down and pumps
  it again in the same process, which finds exactly this kind of bug.

What carries over: name the two lifetimes in the API, make registries that
hold only function pointers live for the process (as Qt's does), re-make
per-start objects every start (as Android does), and test a second start in
one process (as Flutter's tests do).

## End goal

- squared's docs name the two lifetimes: per process (the App, the model,
  process registries) and per start (the Stage's stack, the window, file
  access, panes). Every module's start function says which it keeps.
- No module keeps per-start state in a static. A module that keeps itself
  across starts registers again on each start, or registers in a registry
  that is never cleared.
- In a debug build, a missing custom type or screen fails loudly: the
  console says which module should have registered it, and tests fail.
- **Screen walk tests:** a headless App (null graphics) for each app opens
  every screen and pane, ends the start as Android does, starts again in the
  same process, and opens every screen again. Any "no custom type" or "not
  found" is a failure. squared's own Settings, file dialog and console pane
  are walked in squared's tests; sqIDE's and the player's screens in theirs.
- squared's CI builds sqIDE's and the player's screen walks against the
  squared change, so a squared PR that breaks an app is red before merge.

## Extension options (later)

- A static check (clang-tidy style, run by sqmake) that flags a namespace
  or function static holding a squared per-start type.
- sqIDE showing a workspace's squared revision beside the vendored one, and
  warning when they differ.
- One squared for every app on the phone (no vendoring), once the SDK
  package can be relied on.

Related: [zii-and-warnings.md](zii-and-warnings.md) investigates explicit
subsystem lifetimes and arenas; the lifetimes named here (process, launch,
activity) are the ones an arena per lifetime would follow.

## Findings, with the apps as evidence (2026-12-26)

Jesse's go (Dec 26): "Continue the api audit. make changes to the api as
necessary. Tradeoffs against my priorities are acceptable, as long as the
tradeoff is the most advantageous. Use the apps like sqterm, sqide, and
sqgame player as evidence of requirements." So the questions above are
settled here, each with its reason, and he can overturn any of them.

1. **Every app carries its own copy of the Android platform layer.**
   sq_android/entry.cpp, background.cpp and android_text.cpp are seeded
   into each app (about 3,450 lines each). sqterm's and sqIDE's are the
   same but for the app's name; the player's differs by 270 diff lines: it
   lacks sqterm's keyboard-visibility fix (`ime_visible`) and adds test
   play. A fix to how squared meets Android reaches an app only when
   someone edits that app's copy. This is the biggest reason a squared
   change "loses features": the lifecycle code that calls squared is not
   squared's.
2. **Two lifetimes, unnamed.** The App and every namespace or function
   static live for the process; the Stage's stack, the window, the file
   access and every widget live for one launch. The apps keep both kinds
   in statics with nothing to tell them apart:
   - sqIDE (sq_app/src/ide): 30 namespace globals and function statics
     (open workspace, Code's sessions, opened files, the plugin catalog,
     the play window), and a raw widget pointer kept in a global
     (`native_ctrl`, a ToggleButton).
   - The player (sq_app/src/ui.cppm): view pointers kept in globals
     (`live_play`, `live_console`, `live_death`, ...), each cleared by its
     view's destructor, plus kept art, fonts and pending state in statics.
   - sqterm: its theme, glyphs and drawer in statics.
   Most are process state on purpose (Code's sessions must outlive a
   window). The danger is the few that hold a launch's object: a widget,
   the Stage, a FileSystem. That is what broke Settings (PR 297, then 300).
3. **Three squareds at once.** sqterm vendors squared at d6cb5e6, sqIDE at
   aede6fc, and the player builds from the ~/squared checkout. A fix in
   squared main is in none of the vendored apps until each is vendored
   again.
4. **Names as contracts, failures as text.** Custom types and screens are
   found by string. A missing one draws "no custom type" on screen and logs
   a line; no test fails and a debug build carries on.
5. **No test runs an app's screens.** squared's tests run its own modules;
   sqIDE's CI builds its APK; nothing opens each screen, ends the launch
   and opens them again.

## Decisions

1. **Registries live for the process** (question 1, option a): the Stage
   keeps added screens and custom makers across a quit, as Qt's type
   registry does. They are static entries and function pointers, so this
   costs no RAM and no time, and a module that registers once is safe.
   Done in squared PR 300 (the Sprint 5 work).
2. **Launch-lifetime state gets a named end.** The App gains `on_stop`
   (a fixed list of function pointers with a context each, no allocation):
   a module or an app that keeps anything tied to a launch (a widget, the
   Stage, a FileSystem) registers a reset there, and `App::shut_down` calls
   each before it clears the Stage. squared's own process statics
   (settings_file.cpp, file_dialog.cpp) use it. The developer guide names
   the two lifetimes and the rule: a static may hold process state; a
   launch's object goes in a screen, a pane, or behind `on_stop`.
3. **Missing names fail loudly in debug builds.** A custom type or screen
   that is asked for and not there still draws its line, and in a debug
   build also counts a Stage problem that tests read and the Console shows
   once, naming the name and the module that registers it when known.
4. **Screen walks** (question 2): squared's test kit gets a walk: start the
   App headless (null graphics), open every added screen and every layout
   screen, quit, run `squared_main` again, open them all again; any
   problem the Stage counted fails it. squared walks its own Settings,
   file dialog and Console pane; sqIDE and the player each get a walk test
   of their own screens. squared's CI running the apps' walks waits for the
   platform layer to be squared's (finding 1), since today each app builds
   its own copy.
5. **The platform layer moves into squared** (finding 1). squared's android
   package gets the event loop, graphics surface, file system, keyboard,
   insets, saved state, background and tool API as a library, with an
   `AndroidHooks` struct for what an app adds (its log tag, Console
   commands, test play's start file and files folder). An app's
   sq_android/ shrinks to a small entry that fills the hooks. This costs a
   little flexibility (an app no longer edits 2,500 lines freely; it uses
   hooks or asks squared for a new one) and gains every fix reaching every
   app at its next build. It is the most advantageous trade here: RAM and
   speed are unchanged, and dev ergonomics gain the most.
6. **Vendored copies stay for now** (question 3): sqterm and sqIDE vendor
   squared so a phone build does not depend on a checkout. Their CI checks
   that SQUARED_REV is no more than one squared merge behind the vendored
   files' own record, and their vendoring script reports what changed. Once
   the SDK package is the one squared on the phone, vendoring can go.

## Sprints and tasks (revised)

Sprint A (hard): lifetimes
- [x] Registries for the process (squared PR 300)
- [x] `App::on_stop`, squared's statics on it, the guide's lifetimes section
      (built as `App::at_end`, told which ended, a launch or an activity;
      the lifetimes are said there and in `docs/developer/stage.md`)
- [x] Debug builds count and show missing names; tests read the count
- [x] Screen walk in squared's test kit (`sq.walk`); squared's own panes
      walked (Settings and the file dialog, by the apps' walks)
- [x] sqIDE's and the player's walk tests (the player's 2026-12-29); their
      launch-tied statics (native_ctrl, the live_* view pointers) are each
      cleared by the widget they name, as it goes

Sprint B (hard): the platform layer in squared
- [x] squared's `android/app/` (1.76.0): the loop, surface, files, keyboard,
      insets, saved state, background, tool API. Not hooks: a weak
      `squared_console` and `create_in` were enough
      ([android-platform.md](android-platform.md))
- [x] squared-pg's Android templates: no entry at all, squared's own is
      compiled in (squared-pg 49)
- [x] sqterm, sqIDE and the player move to it (sqterm 240, sqIDE 280,
      sqgame 291); the player's test play is `create_in`
- [ ] sqIDE's CI builds the player's walk against the squared change

Tasks
- [x] The file dialog: `the_dialog` after a launch ends with it open (the
      next `show` forgets one whose pane is gone)
- [x] Vendored copies: the check in sqterm's and sqIDE's CI
      (`tools/vendor_framework.sh --check`, 2026-12-29: a copy that is not
      its SQUARED_REV's fails; one behind squared's main is a warning)
