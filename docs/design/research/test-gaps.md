# Why the tests missed what the phone showed, and what can catch it

Research, 2026-12-29. Feeds [../../plans/test-gaps.md](../../plans/test-gaps.md).

Jesse, 2026-12-29: "Why are the tests noy catching stuff like this? and why
ia there a large backlog of not done work?"

## What the phone showed that no test did

| What he saw | Why every check passed |
|---|---|
| Play window opened main.cpp instead of the game | sqIDE's `home_run_test` used a plugin whose program does not exist and checked that Code was showing: the broken state itself |
| sqIDE ended (SIGSEGV) when he came back to it | `sq.walk` made the activity again but ran `squared_main` again with it, or kept the old window's files alive. On the phone the process lives on in the background, `squared_main` does not run again, and the old files are gone |
| Play window's reason was nowhere he looked | the reason was in Code's status line; no test read what the screen says |

Both were fixed the same day, with tests, in sqIDE 274 and 275 and squared 343.

## What was not checked at all

- **Asserts.** squared's CI ran only the release build, `-DNDEBUG`. The debug
  build's `stage_test` had been failing on main (see below).
- **Memory errors.** AddressSanitizer had been run by hand now and then, by
  whoever remembered. Nothing ran it on a change.
- **sqgame.** 25 test programs and no CI.
- **The Android side.** `sq_android/entry.cpp`, 2,500 lines, is where every
  leave and return goes through. It is not in any host test, and no workflow
  installed or started an APK. sqIDE's workflow did not even run for a change
  to `test/`.

## What turned up the first time each was run

Run here on 2026-12-29, clang 23.1.8, before anything was changed:

| Check | Found |
|---|---|
| squared's debug tests | `App::shut_down` made a new Telegraph line and only then cleared the Stage, so each binding was let go in a cache that never held it. `stage_test` stops at the assert. In a release build what a widget says as it goes would have reached the next launch |
| Sanitizers, squared | `sheet_test`'s sheets told a caller that was gone. The test's own mistake |
| Sanitizers, squared, on the change merged the same afternoon | `stage_test` left a hook for the process with the address of a local. The test's own mistake |
| A slower build, squared | two tests that raced. `nvim_mode_test` asked about a typed command before nvim had run it, so it could pass without looking; it waits now, and what nvim answers to four of them is written down. `telegraph_thread_test` asked for more than a turn promises, and failed about 1 run in 5 |
| sqgame's debug tests | the player's frame-time line made a heap string inside a frame, which the zero-allocation rule forbids |
| Sanitizers, sqgame | a `memcpy` from null in `session.cppm`; and `actor_cast<Button>` returning things that are not buttons (next) |

**`actor_cast` lied.** `Button` and `Stack` published no interface of their
own and inherited `Widget`'s identifier, so `actor_cast<Button>(anything)`
succeeded. sqgame's test read past the end of a `Stack` that way. The
player's own code used `actor_cast<Stack>`, which stopped at the first
parent whatever it was. squared 1.72.0 gives both an identifier, and a type
without one no longer compiles in `actor_cast`.

## Can the real app run in CI?

Yes. Tried on GitHub's own runners, 2026-12-29:

- `ubuntu-24.04` runners have `/dev/kvm`. GitHub opened Android hardware
  acceleration to all its Linux runners in April 2024
  ([changelog](https://blog.github.com/changelog/2024-04-02-github-actions-hardware-accelerated-android-virtualization-now-available/)).
- The `google_apis` `x86_64` system images run arm64 apps: they translate the
  app's own ARM code and run the rest of Android natively
  ([Android Developers](https://android-developers.googleblog.com/2020/03/run-arm-apps-on-android-emulator.html)).
  Their terms allow app development and debugging, on a machine of one's own
  or a cloud machine one rents, and not a commercial hosted service.
- Measured: the image installs in 32 to 56 s, boots in 18 s (API 30) and 23 s
  (API 34), and sqIDE's released arm64 APK installs, starts in 1.8 s and 4.0 s
  and draws through `entry.cpp`, EGL and GLES 3.0 (SwiftShader, a GPU made
  of CPU code).

So the same APK the phone gets can be installed, started, left and returned
to on every change. No Java, no test framework and no third-party action is
needed: `adb` and the app's own Console bridge are enough.

## What none of this can catch

- **The phone's GPU driver.** SwiftShader is not Adreno or Mali. A shader or
  buffer-age bug in the phone's driver shows only there.
- **The phone maker's Android.** Background killing, gesture bars, split
  screen and installers differ from the emulator's plain image.
- **The arm64 CPU itself.** The code is translated, so timing, memory
  ordering between threads and speed are not the phone's. Frame times from
  the emulator mean nothing. The translator has a fault of its own, too: a
  program the app starts can stop for good in the translator's lock, before
  its first instruction, since the lock is not made for `fork()`. The device
  test knows it by its stack and starts over; it is said, never counted as
  a pass.
- **His keyboard** (CleverKeys), his files, his `~/squared` checkout and his
  packages.
- **Whether it looks right.** A test reads the words and the state it was
  told to. It does not see an ugly or cramped screen.

So a fix is called fixed after it has run on Jesse's phone, and until then
the report says which checks it has passed and that the phone is still to
come.

## Pictures of screens: would an X11 platform help?

Jesse, 2026-12-29: "if adding an x11 platform layer, for testing and desktop
use would make graphics teating easier let me know. Then you could do screen
capture tests or screen shots and cropping. [...] just at the end of the 42+
items add a small research question regarding this."

**For testing: not the shortest way.** The host tests draw nothing because
they build with the null graphics backend, not because there is no window.
OpenGL ES can draw with no window at all: Mesa's surfaceless EGL gives GLES
3.2 in software (`EGL_PLATFORM=surfaceless eglinfo`, tried here: llvmpipe,
Mesa 25.2.8), and squared's Vulkan tests already draw that way on lavapipe.
A test could draw a screen into a picture and compare or crop it with a
small change to the gles context (an off-screen surface beside the window
one), and no X server in CI. The emulator already gives captures of the real
app (`adb exec-out screencap`).

**What pictures would add.** Overlap, clipping, wrong colours, missing icons
and unreadable text: things a test that reads state misses. Android's own
guide warns that the same screen comes out slightly different on another
machine, so references are made in CI, with a tolerance
([screenshot testing](https://developer.android.com/training/testing/ui-tests/screenshot)).

**For desktop use: yes, that is what X11 is for.** It is a platform layer of
its own beside `sq_android`: window, keyboard, mouse, clipboard, sizes. It
would use the same desktop GLES context, so the off-screen work is its first
half and is not wasted.

**Which gaps it closes.** Neither closes the leave-and-return gap or the
phone's driver. Off-screen pictures close "does it draw what it should"; X11
adds nothing to the tests beyond them.

**Recommendation, for Jesse to decide:** off-screen pictures first, small;
X11 later, if he wants squared's apps on a desktop. Nothing is built for
either.
