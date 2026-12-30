# Close the test gaps, then settle the backlog

Plan, 2026-12-29. Research:
[../design/research/test-gaps.md](../design/research/test-gaps.md).

## The ask

Jesse, 2026-12-29: "Why are the tests noy catching stuff like this? and why
ia there a large backlog of not done work?" Offered a pause on new features
while the gaps close and the unchecked items get settled, he said "Yes, do
that".

## End goal

**Must**

- A failed assert, a memory error or undefined behaviour in squared, sqgame
  or sqIDE's host tests turns the pull request red.
- sqgame's tests run on every change to sqgame.
- The APK the phone gets is installed, started, left and returned to on
  every change to sqIDE: with its window made again, with its process killed,
  and with a game's window open, closed and crashed.
- Each test here is seen to fail without the fix it guards.
- Every unchecked box in squared's plans is true: built and ticked, or open
  with a reason and a proposed place. Jesse decides what is dropped.

**Should**

- One switch for the sanitizers in every squared build of tests.
- The docs say what no test can catch, so nobody calls a fix done on them.

**Not now:** pictures of screens and an X11 platform (the research's last
section), and every new feature.

## Sprints and tasks

### Sprint 1: asserts and sanitizers (squared)

- [x] `stage_test` in a debug build: `App::shut_down` clears the Stage before
      it makes the next launch's Telegraph line.
- [x] `build/sanitize.lua` and `SQUARED_SANITIZE=1`.
- [x] CI jobs Asserts and Sanitizers, beside the release build's.
- [x] `actor_cast` refuses a type with no interface of its own; `Button` and
      `Stack` have one.
- [x] `nvim_mode_test` waits for each command it types;
      `telegraph_thread_test` asks for what a turn promises.
- [x] `gles_sprite_test`: the backend a phone draws with, run on Mesa in CI,
      its pixels read back. Nothing had run it off a phone (`vulkan` had a
      test, `null` draws nothing).

### Sprint 2: CI for sqgame

- [x] A workflow that builds it against squared's main and runs every test:
      release (no warnings), asserts, sanitizers.
- [x] What the first run found, fixed.

### Sprint 3: leave and return, on Android (sqIDE)

- [x] sqIDE's host tests with asserts and sanitizers, and run for a change
      to `test/`.
- [x] A device test in CI: the debug APK on an emulator, through `adb` and
      the Console (sqIDE's `test/device/device.lua`, Android 15 and 16; 14's
      image holds every program sqIDE starts in its translator).
- [ ] Shown to fail on d227861, the build that crashed on his phone.

What it found, each fixed with a test that fails without the fix:

| Found | Where |
|---|---|
| Home and Code came back empty after Android ended sqIDE in the background | sqIDE's `reopen_test` |
| Play window did nothing: a program pkg installed was never found from the app itself (Jesse's trace said the same that night) | `home_run_test`, its program only where a phone has it |
| After more than ten seconds in the game, sqIDE said "sqgame: stopped" while it ran | `home_run_test`, no frame drawn meanwhile |
| Home said "running, > time": the Console's echo read as the game's answer, so the date and the game's commands were never read | `home_run_test`, a stand-in game behind a real Console |
| Android ended sqIDE while a game was played: the next sqIDE knew nothing of the game | `home_run_test`, a second PlayWindow beside a running game |
| A game Android had frozen, as it does to what nobody sees, read as "stopped" | `home_run_test`, a game whose link takes no one |
| "running, safe area (px): left 0": a line of the game's own log read as its date | `home_run_test`, a log line between the asking and the answer |
| "sqIDE isn't responding": leaving Code while sqedit was asked for its recipes waited out its ten seconds | `leave_code_test`, a sqedit that takes its time: 8 s before, 0.1 s after |
| sqgame's `player_test` could wait 25 minutes on a covered map (sqgame's new CI found it) | itself, 72 runs of 72 |
| As an app closed, `exit()` unmapped the scratch a model was still writing in, and it crashed (sqIDE's `new_file_test` in CI, about 1 run in 40) | squared's `scratch_exit_test`: 10 crashes of 10 before, 0 of 30 after |
| After a restart the Console answered nothing for as long as a program sqIDE had started held its port | squared's `bridge_test` |

### Sprint 4: the backlog

- [x] Every unchecked item checked against the code; out of date boxes
      corrected.
- [x] The leftovers of work he approved, built.
- [x] The rest listed: 14. Jesse, 2026-12-29: "Are you not already working on
      this having made choices?", so they are built in this order, not
      handed back: the Android layer ([android-platform.md](android-platform.md)),
      New and Files' acts ([file-dialog-create.md](file-dialog-create.md)),
      Vulkan's pages ([vulkan-drawing.md](vulkan-drawing.md)), a plugin's
      cost ([extensions.md](extensions.md)), search by type, size and date
      ([search-and-files.md](search-and-files.md)).
