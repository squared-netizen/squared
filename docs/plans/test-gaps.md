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

- [ ] A workflow that builds it against squared's main and runs every test:
      release (no warnings), asserts, sanitizers.
- [ ] What the first run found, fixed.

### Sprint 3: leave and return, on Android (sqIDE)

- [ ] sqIDE's host tests with asserts and sanitizers, and run for a change
      to `test/`.
- [ ] A device test in CI: the debug APK on an emulator, through `adb` and
      the Console.
- [ ] Shown to fail on d227861, the build that crashed on his phone.

### Sprint 4: the backlog

- [ ] Every unchecked item checked against the code; out of date boxes
      corrected.
- [ ] The leftovers of work he approved, built.
- [ ] The rest listed with a proposal each, for him to drop or date.
