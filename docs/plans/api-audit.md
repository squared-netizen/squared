# Audit: the API between squared and the apps built on it

Plan, draft 2026-12-26. Part of sqIDE's task "Make sqIDE usable for working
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

## Questions (one at a time)

1. How to stop lifetime bugs: (a) the Stage keeps custom types and C++
   screens across starts, since they are only function pointers; (b) every
   module registers from one per-start hook that the App calls; (c) a
   module declares what it registers in a table the Stage reads.
2. Where the app screen walks run: in squared's CI against sqIDE and
   sqgame's main branches, or in each app's own CI only.
3. Whether the vendored copies of squared stay, and how drift is caught.

## Sprints and tasks

Sprint (hard): lifetimes and screen walks
- [ ] Finish the inventory: read every squared module's start and stop
      paths, and every app's `squared_main`, and fill the table above
- [ ] The fix picked in question 1, in squared, with tests
- [ ] Debug builds fail loudly on a missing custom type or screen
- [ ] A screen walk helper in squared's test kit (start, open each, end,
      start again, open each)
- [ ] Screen walks for squared's own panes, sqIDE and the player
- [ ] CI: squared's PRs run the app walks (question 2)

Tasks
- [ ] The file dialog: check `the_dialog` after a start ends with it open
- [ ] Docs: the two lifetimes in squared's design docs and each module's
      start function
