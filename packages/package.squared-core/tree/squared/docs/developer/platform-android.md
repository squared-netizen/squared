# The Android platform layer

How every squared app meets Android: `android/app/` in squared, one copy,
compiled into each app's own library by the Android template's build
(`sq/build/template.lua`) with the app's flags. Until 2026-12-30 each app
carried its own copy, seeded in its `sq_android/`, about 3,400 lines, and a
fix reached only the app it was made in (docs/plans/android-platform.md).

```text
android/app/entry.cpp              native_app_glue loop → your App
android/app/android_text.hpp/.cpp  the keyboard, what a key types, the clipboard (JNI)
android/app/background.hpp/.cpp    running in the background: the service, its notification, the wake lock
```

## What is an app's own

| What | Where |
| --- | --- |
| Its name: the log's tag, the clipboard's label | `app.name` in `build.lua` |
| The background service, the tool API the `sqterm-*` commands use | `app.background`, `app.tool_api` in `build.lua` |
| A window held landscape (or upright) that turns with the phone while the keyboard is up, to type as it is held | `app.turn_to_type` in `build.lua` |
| Its package, label, icon and permissions | `sq_android/` (the manifest, `res/`) |
| Its screens and its model | `squared_main` |
| Its commands on the debug build's Console | `squared_console( sq::console::Console & )`, if it has any: `import sq.console;`, in a debug build. A command its model answers later: `console.set_waiting` |
| Its activity run with its files elsewhere (a game in sqIDE's play window) | `sq::android::create_in`, from `import sq.android;` |

An app that needs more asks for it here, so the next app has it too. The way
out stays open: a project with an `entry.cpp` in its own `sq_android/` is
built with that one, and none of squared's (an older project's, or an
expert's copy of these files).

## What it does

`entry.cpp` runs the `android_native_app_glue` event loop, translates lifecycle and input
events into calls on the `App`, and brings up the rendering surface through
`sq::graphics::Context`.

It names no graphics API. A rendering kit chooses squared's backend at link
time (`kit.opengl` chooses gles, as does a project with no rendering kit), so
this file is the same whichever one is applied.

**What the device lacks is decided from its API level**, read once at start
from the configuration NativeActivity already holds
(`AConfiguration_getSdkVersion`) and logged with the process's name as
`device: API <n>, process <name>` (an app with a `:console` process logs
each separately); the GL
driver is logged once as `driver: <version>; <renderer>; <vendor>` when the
first context is current. Both reach logcat (`sqmake logcat`, through adb), which is
how a device without Termux is read. Each such check costs a comparison,
cheaper than reading a cached answer from storage, so nothing is cached.

**The UI thread.** Everything here runs on the glue's thread, but a window's
views belong to Android's main thread, so hiding the bars must happen there.
The manifest names `squared_on_create` as the activity's entry
(`android.app.func_name`): it runs on the main thread, adds a pipe to that
thread's looper, then starts the glue as its own entry would. The glue's
thread writes one byte, a job, into the pipe (`hide bars`, `show bars`, `to
the background`) and the main thread runs it: a few JNI calls on the thread
they belong to, no Java. Without the manifest line the glue starts alone:
the bars stay up, and the rest works.

**The system bars are hidden** (immersive) unless your app says
`app.stage.hide_bars( false )`: through `WindowInsetsController` from API 30,
the system UI flags from 19. A swipe from the edge shows them for a moment.
They are asked for again after each focus (a dialog may bring them back).

**Back at your root screen** sends the app to the background
(`moveTaskToBack`), as Home does; only a quit (`quit`, `app.quit()`) ends it.

**What Android keeps.** When Android asks (its save instance state), the App
hands it the screen stack, a few hundred bytes; the log says `saved state: N
bytes, for Android to keep with the activity`. At the next start the log
says what came back: `saved state: N bytes: Android brings the activity
back` when Android ended the process itself (memory, the freezer), and the
App shows the screens again; `saved state: none: a new launch` after a swipe
from the recent apps, a quit, a force stop or a reboot, and the App starts
fresh. Your model's own save (`save()`) comes back either way.

**The safe area** (the camera cut-out, the keyboard, the bars when shown) is
measured from the window's insets from API 23. Below that, those methods do
not exist, and the window's visible frame (`getWindowVisibleDisplayFrame`,
API 1) answers instead: some older devices lay the window out under
translucent bars, and the Android 5.1 tablet does (found 2026-10-19: its
clock and battery drew over the Console's `[x]`). It is measured on events,
never on a timer: for a few frames after a new window, a rotation, the bars
hidden or shown, and the keyboard shown or hidden, and every 30 frames while
the keyboard is up (it can be closed without a word to the app).

**Typing.** NativeActivity gives native code key codes, never characters.
`android_text.cpp` turns a key press into the character it types through
Java's `KeyCharacterMap` (one JNI call per key press, never per frame), and
shows and hides the soft keyboard. `entry.cpp` hands the `App` a
`sq::app::TextInputService` (`set_text_input_service`): when a text field
takes focus the keyboard shows (once every finger is up: one shown while the
touch is still going, Android puts away when it ends), tapping it again
brings the keyboard back after it was put away, Enter asks for it again
(some keyboards, CleverKeys among them, put themselves away after Enter with
no text view behind them), and each key arrives as a `KeyDown` event and, if
it types something, a `TextInput` event (with Ctrl, Alt or Meta held, the
character without them and the modifiers). What does not arrive: an
input method's composition (accents built from two keys, CJK input, emoji),
which needs a Java `InputConnection`. The volume keys are left to Android.

**Running in the background** (`app.background = true` in `build.lua`;
`background.hpp/.cpp`). For an app whose work goes on with the app off the
screen (a shell, a download): `app.keep_running({.title = ..., .text = ...})`
in `squared_main` starts a foreground service, `dev.squared.ModelService`,
with a notification saying so, so Android neither freezes nor ends the
process; and a swipe from the recent apps no longer starts the app afresh.
The notification opens the app when tapped, and has **Exit** (the app gets
`QuitRequested` and quits; with no activity left, the service stops and the
process ends) and **Acquire / Release wakelock** (the CPU stays on with the
screen off). Quitting stops it, as does `app.stop_running()`.

The service is a shim from squared's `tools/dexgen` (a constructor and three
native methods, 812 bytes with the Console's): `BACKGROUND=1` packs it as the
APK's `classes.dex`, and gives the APK a copy of your manifest with the
service, `android:hasCode="true"` and the permissions it needs
(`FOREGROUND_SERVICE`, `FOREGROUND_SERVICE_SPECIAL_USE`, `WAKE_LOCK`,
`POST_NOTIFICATIONS`); your manifest is not edited. The service is declared
`android:foregroundServiceType="specialUse"`, with the subtype property
Android 14 asks for: an app that targets SDK 34 or later (the template's
default) is stopped with `MissingForegroundServiceTypeException` when it
starts a foreground service whose type the manifest does not declare. A
specialUse service has no time limit, unlike dataSync from Android 15; an app
published on Google Play explains its use in the Play Console. The natives are registered as the activity is made, through its class
loader. Android 13 and later ask for the notification permission the first
time, while the app is on screen; without it the service still runs, its
notification hidden. Without `BACKGROUND=1`, `keep_running` returns false and
the log says why.

**The clipboard.** `entry.cpp` also hands the `App` a
`sq::app::ClipboardService` (`set_clipboard_service`, after `create()`):
`sq_android::Clipboard`, Android's ClipboardManager through the same JNI
code. `text(out)` reads the whole clip (512 UTF-16 units at a time, on the
stack) and says its size in UTF-8; `set_text` writes one, labelled with the
app's name. An `sq::App` passes it to its Stage, where a widget reaches it as
`stage.clipboard()`.

**The Console** (`sqmake --debug`; see squared's `docs/programmer/console.md`).
A three-finger tap anywhere, or `` ` `` on a keyboard, opens and closes it;
the gesture is taken before the `App` sees it (fingers already down are
released far off screen, so nothing is clicked). While it is open, a gesture
that starts on it is its own: tap to type (the keyboard shows), drag to
scroll back, hold the input row for half a second to paste, `[x]` or Back
to close. `copy` puts lines on the clipboard. Every other touch, and every
key while it is closed, reaches the `App` as before.

`app stop` disposes the `App` and puts a fresh, uncreated one in its place;
`app start` creates it and hands it the surface again, as at launch;
`app restart` does both. The process, the window, the graphics context and
the Console stay, so this recovers from a stuck screen or bad state, not from
a crash. While stopped, no method of the `App` is called and the screen is
cleared under the Console. In a Console build a `create()` that fails no
longer leaves a black window: the Console opens and `app start` tries again.
`quit` finishes the activity, the same way your `quit_requested()` does.

**From the terminal.** A Console build also listens on this phone
(`127.0.0.1`, a port made from the package name, and a secret your build
makes): `sqmake console` in the project shows the Console's lines as they are
written and runs what you type. It waits for the app, and reconnects when the
app restarts. Started with the intent extra `squared.console_only`, the app
runs only the Console: the `App` is created by `app start`, so an app that
crashes at start can still be reached.
The app's own files go through it both ways: `ls files`, `pull
files/crash-previous.txt` (saved in `build/pulled/`), `pull apk`, and `push
<file> [name]` typed in `sqmake console` (into the app's `files/`); `logcat`
shows the app's own system log (a library that failed to load, a Java
exception) and `libs` what it loaded, no adb needed. `screens` lists your
App's screens and panes and what each keeps (scrolls, an unfinished edit),
as Android would be given them; `screens low-memory` sends Android's
low-memory event through it. `dump` runs groups of
commands, one a frame: `dump sys` (every system command, `gl` and `display`
among them), `dump memory`, `dump crash` (the last crash report, the last
run's log, the system log), several at once (`dump sys crash`), `dump all`;
`dump` alone lists them. The entry calls `console.update()` every loop turn
for it, and wakes every 16 ms while a dump runs with the app in the
background.
The secret is in the APK, which other apps can read, so this keeps out apps
that are not looking for it, no more: dev builds only. A Console build
carries the `INTERNET` permission, as a `DEV_LOG` build does.

**The last run's log.** The newest 200 lines are saved to `files/log.txt`
when the app leaves the screen and when it ends; the next launch moves them
to `log-previous.txt`, and `log previous` shows how that run ended (a
`quit`, a swipe away).

**Crash reports.** In a Console build a fatal signal (a segfault, an abort)
writes a report to the app's private files, `files/crash.txt`: the trace,
each frame as a library and an offset for `addr2line`, then the last 40 lines
of the log. The next launch shows it in the Console, in red, once, and moves
it to `crash-previous.txt`; `crash` shows it again. The signal then goes on
to the dev log's handler (with `DEV_LOG`) and to Android's own crash report,
so nothing else is lost.
