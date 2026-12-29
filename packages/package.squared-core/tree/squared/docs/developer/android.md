# android &mdash; internals

`sq.android`: what only an Android app has, shared by squared's apps.
Programmer counterpart: [../programmer/android.md](../programmer/android.md).

## Why a module

sqterm's tool API (`sq_android/api.cpp`, the server behind `sqterm-install`
and the rest) was an app's own file, and sqIDE, which has sqterm's shell,
carried a copy with one word changed. On 2026-12-24 sqterm's copy got the
install fix (no more hangs) and `sqterm-open`, and sqIDE's did not: two copies
had already drifted. The rule for squared's apps is that what several of them
need goes into squared once (decided 2026-12-14), so the server moved here and
both apps call it.

Android only, as `sq.gles` is: `build/squared.lua` makes it when `platform`
is `"android"`, and `build.lua`'s check of `build/modules.json` lets it be
listed but not built on this machine.

## Layout

| File | What |
|---|---|
| `android/module.cppm` | `export module sq.android;` |
| `android/tool_api.cppm` | `ToolApiOptions`, `start_tool_api`, `watch_tool_api`, `tool_api_path`: no JNI or NDK header in the interface (`ANativeActivity` is declared, as `sq.files` declares `AAssetManager`) |
| `android/src/tool_api.cpp` | the server: a class of its own in an unnamed namespace, one a process |

## What differs between apps

Only what a person reads, and two names the app's package gives:

- `app_name`: in what the commands print ("allow sqIDE in Settings, Install
  unknown apps", "keep sqIDE on screen") and the log's tag.
- `socket_name`: `sqterm.sock` for both apps today, since both ship sqterm's
  commands, which connect to that name.
- The provider's authority, `<package>.files`, and the extra that says which
  request a result answers, `<package>.REQUEST`: from `getPackageName`, so an
  app never writes them.

## The server

As sqterm's was after its install fix (sqterm PR 206, squared PR 288):

- **One thread a connection**, attached to the VM, at most 8 at once: a
  status or a launch never waits behind an install that waits on a person.
- **The prompt waits for the app to be on screen.** Android blocks an
  activity start from an app that is not in front, in silence (Android 10
  and later). The confirmation PackageInstaller sends
  (`STATUS_PENDING_USER_ACTION`) is started at once when the app is in front,
  and otherwise kept (a global reference) until `on_resume`.
  `watch_tool_api` puts `on_resume` and `on_pause` in front of the glue's
  own callbacks, and calls them.
- **No prompt for an update, where Android allows it** (Android 12 and
  later). The session asks for `USER_ACTION_NOT_REQUIRED`; Android then
  installs without asking when the app installed an earlier version itself,
  its manifest declares `android.permission.UPDATE_PACKAGES_WITHOUT_USER_ACTION`,
  and the app being installed targets API 29 or later on Android 12, 30 on
  13, 31 on 14 and 33 on 15 (PackageInstaller.SessionParams'
  setRequireUserAction; the bar rises with each Android). A first install,
  or an app that targets less, is asked about as before. squared's template
  targets 28: an app that wants this sets `target_sdk` (sqgame's player: 35).
- **Never in silence.** A request with `"progress": true` gets a line for each
  step; after 20 s with no prompt it says why that may be (Play Protect).
- **A command that goes is abandoned.** The waiting thread polls its
  connection for a hang-up (Ctrl+C, the shell closed) and abandons the
  session, so its prompt never turns up later. A new install replaces one
  still waiting; sessions an earlier process left are abandoned at start.
  Request ids come from the clock, since PendingIntents outlive the process.
- **activity** starts one of the app's own activities by its class
  (`{"class": "dev.squared.PlayActivity"}`), in a task of its own: sqIDE's
  play window. `setClassName` with the app's own package, so nothing outside
  the app is reached through it; only while the app is on screen, as a
  launch.
- **open** hands a link as it is, and a file as
  `content://<package>.files/<token>/<name>`, read only: the token, 16 hex
  digits from `std::random_device`, is the only name the provider knows the
  file by, and only the newest 64 are kept.

The tables (waiting requests, shared files) hold a handful of entries and
change only when a command connects, so they are `std::map`, as sq.code's
LSP client keeps its own.

## How it is checked

On this machine, `android/` compiles with squared's warnings (clang 23,
`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion`, no
findings) against stand-ins for the NDK's headers and a JNI header patched to
Android's signatures; nothing runs. The apps' Android builds compile it
for real. On a phone: sqterm's checks of 2026-12-24 apply to the same code;
sqIDE's are its own.
