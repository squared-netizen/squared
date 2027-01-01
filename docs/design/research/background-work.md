# Research: work that runs off the UI in the apps today

Status: findings of 2026-12-30, **acted on 2027-01-01.** They were input to
[the plan for models on several threads](../../plans/model-threads.md). sqIDE's
ten places below are jobs and models now, and the faults' test passes; how, and
what was chosen, is in [the decisions](../../plans/model-threads-decisions.md),
part 6. It has yet to run on his phone.

Jesse, 2026-12-30, on apps with threads of their own: "Not using squared's
framework abstractions means that an alternative per app path ia created. a
bug hack mess in other words. The definition of bad code."

## What sqIDE starts itself

Read at sqIDE main c3ab94b. "Flag" is a done flag or a pipe that a screen
looks at every 0.05 to 0.25 s with `request_frame_in`.

| # | Work | Where | How it comes back | What goes wrong |
|---|---|---|---|---|
| 1 | start clangd | `ide/native_code.cpp`, detached thread | flag | a start dropped once done destroys its client on the UI thread |
| 2 | run a plugin's command | `ide/native_code.cpp`, a jthread a run | flag | the answer is lost when Code closes or Android remakes the window |
| 3 | plugin health | `ide/native_code.cpp` | flag | the same |
| 4 | recipes | `ide/native_code.cpp`, `recipe_worker_` | flag | no way to stop it; the UI joins it, up to 10 s |
| 5 | plan a refactor or a replace | `ide/native_code.cpp`, `replace_worker_` | flag | no way to stop it; joined by the UI, up to 60 s; the plan is never cleared, so its sheet opens again on every frame |
| 6 | apply a refactor | `ide/native_code.cpp`, `refactor_worker_` | flag | joined by the UI; must not be stopped half way |
| 7 | Git | `git.cpp`, the model's part with a thread of its own | pipe, then Telegraph | one slot for the next ask, so an ask can be dropped; a screen whose ask went waits for ever |
| 8 | ask a plugin what it does | `plugins.cpp`, detached thread | flag, looked at by Home and Code only | nothing takes the answer on another screen |
| 9 | end the game, ask sqterm to run it | `play.cpp`, `ender_` | joined | the UI waits up to 2 s for the programs to end, and with no limit for sqterm's answer |
| 10 | `square`, `sqpg`, `git clone` | `workspaces.cpp`, `editor_model.cpp`, `popen` on the model's thread | Telegraph | no thread at all: the terminal, the build and Git stand still until it ends |

Beside them, squared's own readers (`JsonStream`, `NvimClient`, the
`MappedText` indexer) wake no one. So Code draws four frames a second for
as long as it is open (`PipeFrames`), and each reader wakes every 50 ms.

## The faults, reproduced

sqIDE's `test/known/work_test.cpp` opens the whole app with stand-in
programs that take their time. On c3ab94b it fails 9 checks, 7 faults:

| Fault | Measured |
|---|---|
| Everything on the model waits while `square` looks for workspaces | a run asked for then started 4.5 s late |
| A refactor's preview opens again on every frame, so its buttons cannot be pressed | every time |
| Leaving Code, or changing workspace, while a plan is made freezes the screen | one frame of 4.0 s |
| "git: ..." stays for ever after the workspace changes during an ask | for ever |
| A plugin's answer is lost when Android remakes the window | every time |
| The Play window never opens if another screen shows when the build ends | every time |
| Stop freezes the screen | one frame of 4.0 s |

What people saw that this explains: the screen freezing on leaving Code,
changing workspace and stopping the game; a dead terminal during a clone,
New or Find; a Replace preview that cannot be pressed; a Play window that
does not open; "git: ..." that stays.

What it does not explain: clangd's crash on modules, a build that stays at
its first step, and `zsh` ending with 127 after a reinstall.

## The other apps

- **sqterm**: none of its own.
- **sqgame's player**: one, the engine's `Background` in `turns.cppm`: a
  thread with a mutex and a queue whose answers are taken at the turn's
  boundary. Not looked at for faults yet.

## What a shared way has to do

From the ten places, whatever its shape:

1. The work ends with whoever asked for it, or outlives them on purpose
   (6 above). The asker says which, once.
2. Ending it never waits on the UI's thread or on the model's.
3. An answer arrives as an event of its own. Nobody looks for it, and no
   frame is drawn to look.
4. An answer for a screen that Android remade reaches the new one, or is
   kept until it does.
5. A program that is run can be stopped: `sq::term::run_to_end` and
   `describe_tool` take no `std::stop_token` today.
6. A value too big for a line is not lost without a word. A line's data
   ring takes 2048 bytes at most, and callers that ignore `SendResult`
   wait for ever.
7. A test fails when an app starts a thread itself.

## How others do it

- **Zed's gpui**: `spawn` gives a `Task`. "If you drop a task it will be
  cancelled immediately"; `detach` lets it run to its end
  ([executor.rs](https://docs.rs/crate/gpui/0.2.0/source/src/executor.rs)).
- **Android's `viewModelScope`**: work belongs to a scope and is
  "automatically canceled if the ViewModel is cleared"
  ([coroutines](https://developer.android.com/topic/libraries/architecture/views/coroutines-views)).
- **Qt's `QFutureWatcher`**: the state arrives as signals. Its own notes
  warn of the race when a listener connects after the future is set, and
  that not every computation can be cancelled
  ([QFutureWatcher](https://doc.qt.io/qt-6/qfuturewatcher.html)).

All three tie the work's life to an owner and send the answer to the
owner's thread.

## A draft that was tried on paper

A small handle (`Job`, 8 bytes) that ends its work when dropped; a few
worker threads for the whole app that start when first needed and end when
idle; the answer delivered by Telegraph on the asker's thread; and a bell
that a reader thread rings to wake the UI. It was written and never
compiled or measured. It covers work that is asked for and answered once.
It does not cover a model that lives on a thread of its own, which is the
plan's question, so the two are to be settled together.
