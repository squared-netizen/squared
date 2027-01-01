# console

The Console: text in, text out, for when the rest of the program is what's broken. It is being built in Sprint 4; this page grows with it. So far: the **build switches**; what a `CONSOLE=app` build **shows** and how you **use it on the device**; the **`Console`** itself, its **commands** and built-ins, the **input line** with history and completion, and the **scrollback**; **crash reports**; the **bridge**, which puts the Console in a Termux terminal (`sqmake console`), with the **last run's log** and the **Console-only start**; and the **drawing** parts, for drawing it yourself. the **app's own files** through it (`ls`, `pull`, `push`), and its **own system log** and **libraries** (`logcat`, `libs`); **`dump`**, which runs groups of commands (`dump sys`, `dump state`); and the **Telegraph's commands** (`telegraph`). The monitor app comes later.

Developer side: [../developer/console.md](../developer/console.md).

> **The commands.** Written when a project built with make: a project
> builds with sqmake now (its template's `sq/build/template.lua`). `sqmake
> --debug install` is a debug build (`CONSOLE=app DEV_LOG=1` here), `sqmake
> console` the Console in this terminal (`CMD='...' sqmake console`, one
> command); `make console-only`, `CONSOLE=monitor` and `make status` have no
> sqmake word yet.

## Turning it on

The Console is off unless you ask for it, and then it is compiled in, with its sizes fixed at compile time:

```sh
make dev                                            # the in-app console and the dev log: CONSOLE=app DEV_LOG=1 install
make dev console                                    # the same, then its Console here in Termux
make CONSOLE=monitor DEV_LOG=1 install              # plus the monitor process (Sprint 4.7)
make CONSOLE=app CONSOLE_SCROLLBACK=1048576 install # a bigger history
```

`sqmake --debug run` is the build you debug with, in one word; `CONSOLE` or `DEV_LOG`
beside it win (`make dev CONSOLE=monitor`). The names are case-sensitive, so
one in the wrong case (`make console=app install`) would set nothing and
install a build without the Console: the build stops instead, with `console=
is not a setting: did you mean CONSOLE=?`.

| Setting | Default | Meaning |
|---|---|---|
| `CONSOLE` | `0` | `0`: none of it is linked, no flag reaches the compiler. `app`: the in-app console. `monitor`: `app`, plus a monitor process that survives the app's crashes |
| `CONSOLE_SCROLLBACK` | `65536` | Bytes of history: about 1,000 lines. At least 1024, a multiple of 4 |
| `CONSOLE_COMMANDS` | `64` | Commands the table holds, 1 to 1024 |

In code, `SQUARED_CONSOLE` is defined (1 for `app`, 2 for `monitor`) when it is on, and `sq::console::scrollback_bytes` and `sq::console::command_slots` hold the sizes. A wrong value is a build error, not a surprise on the device. Two more sizes, for `dump`, are set with `-D` until a project needs them as make variables: `SQUARED_CONSOLE_GROUPS` (16 groups) and `SQUARED_CONSOLE_GROUP_LINES` (128 command lines among them).

## What you see

With `CONSOLE=app` the Android template draws the Console over the upper half of your app, from the first frame. With `DEV_LOG=1` too, it shows the dev log of the main thread: the template's lines (`device:`, `driver:`, `graphics:`, `safe area`, the lifecycle), your own `sq::dev::log_line()` lines, and the `alloc:` reports; warnings in amber, errors in red. Without `DEV_LOG`, only the template's lines. Your app runs underneath as usual. A `CONSOLE=0` build has none of this.

| To | Do |
|---|---|
| open or close it | a three-finger tap anywhere, or `` ` `` on a keyboard |
| type into it | tap it: the soft keyboard shows (it covers the lower half; the Console is the upper) |
| run a command | type it, Enter. Tab completes a name; Up and Down walk the history |
| scroll back | drag it down; typing returns to the newest |
| paste | hold the input row for half a second, or Ctrl+V on a keyboard |
| copy | `copy`, `copy errors` or `copy 20` |
| close it | `[x]`, Back, or `close` |
| stop, start or restart your app | `app stop`, `app start`, `app restart` (`app` says which it is) |
| see or end the models that go on without it | `models`, `models stop` |
| quit, app and Console together | `quit` |
| see how the last run ended (a `quit`, a swipe away) | `log previous` |
| use it from Termux instead | `sqmake console` in the project (below) |
| start with only the Console, your app not created | `make console-only`, then `app start` when ready |
| look at the app's files | `ls`, `ls files`, `ls cache` (relative to the app's data directory) |
| copy one to Termux / from Termux | `pull files/crash.txt` (lands in `build/pulled/`), `push <file> [name]` typed in `sqmake console` (lands in the app's `files/`) |
| read the app's own system log | `logcat`, `logcat 500`: Android's lines about this app, a library that failed to load or a Java exception among them |
| see what it loaded | `libs` |
| run a group of commands | `dump sys` (every system command), `dump memory`, `dump crash` (the last crash, the last run's log, the system log), `dump state` (every value the UI holds), `dump telegraph`; several at once: `dump sys state`; everything: `dump all`; `dump` lists them; `dump stop` |

`app stop` takes down your app's screens; its models go on if the notification shows (`models` says whether they do, and `models stop` has them save and end). `app start` runs `squared_main` and gives it the surface, as at launch, and a model that went on is there with what it did in between. It all happens in this process, so it recovers from a stuck screen or bad state, not from a crash (a crash ends the process, Console included: the next launch shows its report, and `sqmake console` waits for the app to come back). If your `App::create()` fails in a Console build, the Console opens instead of a black window, and `app start` tries again.

**Which build has it.** The debug build does: `sqmake --debug install` (and `--debug run`), each time, and a plain `sqmake install` builds without it. What the debug build carries is the project's `build.lua` to say:

```lua
app = {name = "mygame", console = true, dev_log = 5555}   -- the defaults
```

While it is open, a gesture that starts on it is the Console's, and while it has the keyboard, so are the keys (but not the volume keys); everything else reaches your app. The three-finger tap is taken before your app sees it: the fingers already down are released far off screen, so nothing under them is clicked. Typed text is what the keyboard's keys map to: ASCII and the accented Latin letters a keyboard has keys for; an input method's composition (accents built from two keys, CJK input, emoji) does not arrive.

## Console

`import sq.console;`

```cpp
// Once, at start: hold it in something long-lived. It is about 70 KB.
auto console = std::make_unique<sq::console::Console>();

console->add("spawn", "spawn <monster> [count]",
    [](sq::console::Console& c, const sq::console::Args& a, void*) {
        c.printf(sq::console::Level::info, "spawned %lld %.*s",
                 static_cast<long long>(a.integer(2, 1)),
                 static_cast<int>(a.text(1).size()), a.text(1).data());
    });

console->run("spawn goblin 3");          // or typed: text("spawn goblin 3"), then key(Enter)
```

| Call | Does |
|---|---|
| `add(name, help, handler, context = nullptr)` | Register a command. Returns `Commands::AddResult`: `added`, `table_full`, `duplicate_name`, `invalid_name` (empty, a space or a quote, or no handler) |
| `print(text, level = info)` | Add lines to the scrollback |
| `printf(level, format, ...)` | printf rules, into a fixed 512-byte buffer; a longer line is cut |
| `run(line)` | Echo `> line`, split it into words, call the command. Unknown names and too many words print an error line |
| `submit()` | Run the input line: remember it in the history, clear it, run it |
| `complete()` | Complete the command name being typed. Returns the number of matches: one fills it in with a space; several fill in the common part and print them |
| `key(Key, KeyModifiers)` | Left, Right, Home, End, Up and Down (history), Backspace, Delete, Enter (`submit`), Tab (`complete`), Escape (clear the line). Returns false for keys it leaves alone, Space among them: typed characters, a space included, come through `text()` |
| `text(utf8)` | Typed text, inserted at the cursor |
| `lines()`, `input()`, `commands()`, `groups()` | The scrollback, the input line, the command table, the groups |
| `add_to_group(group, line)` | Add a whole command line (`"logcat 100"`) to a group for `dump`, making the group if it is new. Returns `Groups::AddResult`: `added` (a line already there counts), `groups_full`, `lines_full`, `invalid_name` (an empty name, a space or a quote, `all` or `stop`; an empty line, or one that is itself a `dump`) |
| `add_group(group, { lines... })` | Each line in turn; the first refusal, or `added` |
| `update()` | Run the next line `dump` queued, if any. Call it once a frame (the Android template does, drawn or not) |
| `dumping()` | Whether `dump` has lines left: a loop that sleeps should wake soon for them |
| `queue_group(name)`, `stop_dump()` | What `dump` does, for code: queue a group's lines (`all`: every group), or forget the queue |
| `set_mirror(mirror, context)` | Hand every printed line to `mirror(context, level, line)` too, a call a line, the echo of a command and its output included; `nullptr` stops it. The bridge uses it |

Four commands are built in: `help` (all commands, or `help <name>` for one), `clear`, `close` and `dump` (below). More come from the calls below, and the Android template adds them all.

| Call | Does |
|---|---|
| `show()`, `hide()`, `shown()` | Whether it should be drawn. A new Console is hidden; `close` and the close button hide it. The drawing code reads it |

## Crash reports

`import sq.console;`. The Android template does all of this in a Console build: a crash writes `files/crash.txt` in the app's private files, the next launch shows it in the Console in red, once, and `crash` shows it again.

```text
the last run crashed; its report follows, and `crash` shows it again
CRASH SIGSEGV (11) code 1 addr 0x0
  #0 pc 0x4a5f0 libdemo.so
  #1 pc 0x51c2c libdemo.so
END
log: the last 40 lines
  show settings: content x 0 y 53 w 720 h 1417
```

Each frame is an offset into a library, which is what `addr2line -C -f -e build/libdemo.so 0x4a5f0` turns into a function and a line (use the unstripped library in `build/`, not the APK's).

| Call | Does |
|---|---|
| `install_crash_file(path, console, log_lines = 40)` | On a fatal signal (SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGTRAP), write the trace and the newest `log_lines` of `console` to `path`, then hand the signal on to the handler before it. The file is made at the crash, never before. False if `path` is empty or over 511 bytes, or a handler would not install |
| `remove_crash_file()` | Put the earlier handlers back; before the Console goes away |
| `show_crash_file(console, path, previous_path)` | Print a report an earlier run left, as error lines, then move it to `previous_path`. False when there is none |
| `add_crash_command(console, previous_path)` | The `crash` command; `crash segv` and `crash abort` crash on purpose, to see a report made. `previous_path` is kept, not copied |

## From Termux: the bridge

A `CONSOLE` build also listens for Termux, so the Console can be used from a terminal on the same phone: everything it prints appears there as it is written (errors in red, warnings in amber), and every line you type runs as a command, exactly as if typed into the Console. No adb, no Wi-Fi, no computer.

`sqmake console` needs nothing on its command line: it finds the bridge's
file the CONSOLE build made, and says so when there is none, or when the
last build here had no Console (make one with `sqmake --debug run`).

```sh
make console                       # interactive; Ctrl-D (or Ctrl-C) ends it
make console CMD='mem'             # one command: its output, then back to the shell
make console CMD='app restart'
make console CMD='pull files/log-previous.txt'   # a file of the app's, into build/pulled/
make console-only                  # start the app with only the Console running
```

**Files, both ways.** Typed in `sqmake console`:

```text
ls files                       the app's files/: type, size, name
pull files/crash-previous.txt  sqconsole: saved build/pulled/crash-previous.txt (1840 bytes)
pull apk                       the installed APK (unzip -l it to see the assets)
pull /proc/self/smaps          anything the app may read
push sprites.png               into the app's files/, as sprites.png
push build/x.lua game.lua      under another name
```

- A relative path starts at the app's data directory (`files/`, `cache/`, `lib/` are in it); an absolute one is used as it is; `apk` is the installed APK. The app reads them, so it reaches what the app may, nothing more.
- A pushed file arrives whole or not at all: it is written to `<name>.part` and renamed when the last byte is in. Its name must be a plain file name, no `/`.
- Large files are fine. They travel in 4 KB pieces as the connection takes them, so neither end holds the whole file and the app keeps drawing meanwhile. Log lines still arrive between the pieces.
- `pull` typed in the app's own Console sends the file to a connected `sqmake console` too.

- **Start it before or after the app.** It waits for the app without asking again and again: the app sends one datagram when it starts, and `sqconsole` connects then. When the app quits or crashes it says so and waits; when the app starts again it reconnects by itself.
- **It shows the history first:** the newest 200 lines the Console already held. `CMD=` runs skip that and print only the command's own lines.
- **One at a time.** A second `sqmake console` takes over, and the first is told so.
- **`sqconsole` by itself** (`build/host/sqconsole --conf build/dev/bridge.conf ...`): `--run CMD` (repeatable) runs commands and exits; `--wait SECONDS` is how long `--run` waits for the app to start (30; `0` not at all); `--until-closed` makes the app closing the connection the success, so `--run quit --until-closed` returns once the app has gone; `--into DIR` is where pulls are saved. Exit 0 on success, 1 when the app could not be reached or refused it, or a pull failed or came short. Several `--run` commands are sent at once, and each one's end is kept in order, so a pull followed by a push still saves the whole file.
- **`make console-only`** starts the app with the Console running and your `App` not created, so an app that crashes at start can still be reached: `crash`, `log previous`, then `app start`. If a `CONSOLE` build is already running it is asked to `quit` first, through the bridge, and started again once it has gone (Android would only bring it to the front, and it would carry on as it was). It goes through Termux's `am` (`pkg install termux-am`) or adb.
- **Private enough for a dev build, not more.** The port is on `127.0.0.1`, so nothing off the phone reaches it, and a client must give a secret made by your build (in `build/dev/bridge.conf`; `sqmake clean` makes a new one). The secret is inside the APK, which other apps can read, so it keeps out any app that isn't looking for it, not one that reads your APK. A build without `CONSOLE` has none of it.
- **The port** comes from your package name (20000 to 39999), so two projects do not collide. `make status` shows it.
- A `CONSOLE` build carries the `INTERNET` permission, like a `DEV_LOG` build: the bridge is a socket.

| `sqconsole` says | Meaning |
|---|---|
| `make console: no CONSOLE build has been made here` | `sqmake --debug run` (or `sqmake --debug run`, then `sqmake console`) |
| `make console: the last build here has no Console` | The last build was a plain one: `sqmake --debug run` builds and installs one with the Console |
| `waiting for the app to start` | Not running yet; start it from the launcher, or `make console-only` |
| `no answer for 30 s; an app in the background can be frozen by Android` | Connected, but the app did not answer: bring it to the front, or keep it on screen beside Termux (split screen) |
| `the app closed the connection` | It quit or crashed during a `CMD=` run; `log previous` after it starts again |
| `refused: is build/dev/bridge.conf from the build that is installed?` | The secret did not match: install the build you just made |
| `saved build/pulled/<name> (N bytes)` | A pull arrived whole |
| `<name> came short (N bytes); kept as …part` | The file shrank while it was read, or the app went away mid-file |
| `another connection took over` | A second `sqmake console` started |
| `bridge: N lines dropped (the client read too slowly)` | Termux fell behind (a huge burst of log); the Console itself kept every line |

To wire it yourself (another template), `import sq.console;`:

```cpp
sq::console::Bridge bridge;   // about 17 KB; hold it beside the Console
const auto status = bridge.open(
    {.port = 30123, .secret = secret},                // 16 to 64 letters and digits
    {.watch = watch, .command = run_line, .connected = replay, .note = print, .context = this});
console.set_mirror([](void* b, sq::console::Level level, std::string_view line) noexcept {
    static_cast<sq::console::Bridge*>(b)->send(level, line); }, &bridge);
// in your event loop, when a socket watch() named is ready:
bridge.ready(fd, readable, writable);
```

| Call | Does |
|---|---|
| `open(config, handlers)` | Listen on `127.0.0.1:config.port` (0 picks a free one) and, unless `config.announce` is false, send the one datagram a waiting `sqconsole` connects on. Returns `listening`, `already_open`, `bad_secret` (not 16 to 64 letters and digits) or `refused` (the port is taken; on Android, no `INTERNET` permission) |
| `handlers.watch(context, fd, read, write)` | Yours: watch `fd` in your event loop, for reading and (when `write`) writing; both false: stop watching it. The template uses Android's looper |
| `handlers.command(context, line)` | Yours: a line from Termux; the template runs it with `console.run(line)` |
| `handlers.connected(context, replay)` | Yours: a client gave the secret; `replay` when it wants the history |
| `handlers.note(context, level, line)` | Optional, yours: what the bridge says about a push (written, refused); the template prints it into the Console, from where the mirror sends it on. Without it, notes go to the client only |
| `config.push_directory` | Where a client's `push` is written (copied, up to 255 bytes); empty refuses pushes |
| `ready(fd, readable, writable)` | Call it when a watched socket is ready. False when that socket is now closed |
| `send(level, line)` | To the client, if one is connected; else nothing. A line is at most 1 KB; a newline inside becomes a space |
| `send_file(fd, name, size)` | Send an open file to the client as `name`, `size` bytes or `Bridge::unknown_size` (read until it ends, as a `/proc` file must be). The bridge reads and closes it. Called from a command, that command's end mark follows the file. False, `fd` left open, with no client, a file already on its way, or a name that is not plain |
| `set_busy(busy)` | Whether a command's work goes on after it returned (a `dump`, one line a frame). While busy, every command's end mark waits, so `sqconsole --run` (`CMD=... sqmake console`) reads to the end; `set_busy(false)` sends them, in order. Set it after running a command and after each `Console::update()`: `bridge.set_busy( console.dumping() )`, as the template does |
| `transferring()` | A file is going out or coming in |
| `close()` | Close everything; `watch` is told to stop watching each socket |
| `listening()`, `connected()`, `port()`, `dropped()` | State; `dropped()` counts lines lost to a slow client since `open` |

Nothing allocates, and it never waits on a timer: it acts only when `ready` is called.

## Files

`import sq.console;`

```cpp
static_cast<void>(sq::console::add_file_commands(console, "/data/user/0/<package>", &bridge));
```

`ls [path]`, `pull <path>` and `push` (which says how to push: it is typed in `sqmake console`). Paths as above: relative to `home`, absolute, or `apk`. `bridge` may be null, and then `pull` says it needs one. `home` and `bridge` are kept, not copied. Returns how many did not fit in the table. Nothing allocates: `ls` reads the directory straight into the stack (`getdents64`), `pull` hands the file to the bridge.

## The last run's log

`import sq.console;`. The Android template keeps the end of every run, not only a crash's: the newest 200 lines are saved to `files/log.txt` when the app leaves the screen and when it ends; the next launch moves them to `files/log-previous.txt`, and `log previous` shows them. A swipe from the recent apps, a `quit` and Android closing the app for memory are all covered, because the app leaves the screen first.

| Call | Does |
|---|---|
| `save_log(console, path, count)` | Write the newest `count` lines to `path`, through `path.tmp` and a rename, so a reader never sees half a file. Allocates nothing. False if it could not be written (the old file is kept) |
| `keep_previous_log(path, previous_path)` | At start: move the last run's log aside before this run saves over it. False when there was none |
| `show_log(console, path, title)` | Print a saved log into the Console after a title line. False when there is no file |
| `add_log_command(console, previous_path)` | The `log` command: `log previous`. `previous_path` is kept, not copied |

## dump: groups of commands

```cpp
console->add_group("crash", {"crash", "log previous", "logcat 100"});
console->add_to_group("sys", "gl");   // the system group, one more line
console->run("dump sys crash");       // queued; each frame...
console->update();                    // ...runs the next line
```

| Typed | Does |
|---|---|
| `dump` | the usage, then each group and its lines |
| `dump sys` | queues the group's lines, which run one a frame; each is echoed (`> mem`) and prints as if typed, then `dump: done, 7 run` |
| `dump sys state` | several groups, in the order typed; a line in more than one runs once |
| `dump all` | every group, in the order they were made |
| `dump stop` | forgets what is still queued |

A line in a group is a whole command line, so it can carry arguments (`logcat 100`, `telegraph state`). One a frame, so a long group never holds up a frame, and through the bridge each command's output goes out before the next; while a dump runs with the app in the background, the Android template wakes every 16 ms for the next line. A command typed meanwhile runs at once. An unknown group is an error line; the rest of the dump still runs.

The groups that come with squared:

| Group | Lines | Added by |
|---|---|---|
| `sys` | `mem`, `heap`, `threads`, `fds`, `device`, `smaps`, `libs`; `gl`, `display` | `add_system_commands`; the Android template |
| `memory` | `mem`, `heap`, `smaps`; `alloc` with `DEV_LOG` | `add_system_commands`; the Android template |
| `crash` | `crash`, `log previous`, `logcat 100` | the Android template |
| `app` | `screens` | the Android template |
| `telegraph` | `telegraph`, `dispatcher` | `TelegraphTools::add_commands`; squared's Android entry |
| `state` | `telegraph state` | `TelegraphTools::add_commands`; squared's Android entry |

Nothing is allocated: the groups and the queue are fixed tables in the Console (about 3 KB). Group names and lines are kept as pointers: pass string literals.

`squared/console/line_reader.cppm` has the reader these use: `for_each_line(fd, buffer, line)` calls `line(std::string_view)` for each line of a descriptor, through a buffer you give it, with no allocation.

## Built-in commands

```cpp
import sq.console;

if (sq::console::add_system_commands(console) != 0) { /* the table was too small */ }
```

| Command | Prints |
|---|---|
| `mem` | `memory: resident 52.3 MB (peak 60.1 MB); the system has 2140.0 MB of 7660.2 MB available` ("about" on kernels before 3.14, which do not estimate it themselves) |
| `heap` | the allocator's bytes in use, free in its arena, and mapped |
| `threads` | `threads: 14` |
| `fds` | `open files: 37` |
| `device` | `device: <maker> <model>, Android 16 (API 36), arm64-v8a` (Android and Termux), then `kernel: Linux <release>, aarch64` |
| `libs` | `libs: <n> libraries, <size> MB of address space`, then each library with the space it maps, from `/proc/self/maps` (the first 256) |
| `smaps` | memory by kind, largest first: this program's code, the native heap, the GPU driver, the Java runtime, stacks, other libraries, other files, other anonymous memory. Each with PSS (this process's fair share of pages it shares with others), RSS (every page it touches, shared ones whole) and private dirty (pages only it has written: what it alone costs the device) |
| `gl` | the driver's version, renderer and vendor; the GLSL version; texture, renderbuffer and viewport limits, vertex attributes, texture units; the extension count. With the gles backend: `add_gl_command(console)`, from `renderer.cppm` |
| `display` | pixels, dpi, the Console's cell and grid, the safe area. Added by the Android template |
| `alloc` | the frame-allocation counter's figures, what `operator new` holds now (your code and squared's, apart from the GPU driver's and the C library's own `malloc`), and every site it found (`sq::dev::report_allocations()`). Added by the Android template with `DEV_LOG` |
| `app`, `quit` | stop, start or restart your `App`; quit. Added by the Android template |
| `screens` | your `App`'s screens: a line a screen from the first, then the panes over the top, each with what it keeps (its scrolls, an unfinished edit; [stage.md](stage.md#what-is-kept)), and the bound values and lists. `screens read` says the words on screen now, a line each with where they are in pixels (`Stage::read`), which is how a test on a device looks and knows where to tap (`adb shell input tap`). `screens low-memory` sends Android's low-memory event through the App first. Added by the Android template |
| `crash` | the last crash report again (above). Added by the Android template |
| `log` | `log previous`: the end of the last run's log (below). `add_log_command(console, previous_path)`, from `log_file.cppm`; added by the Android template |
| `ls`, `pull`, `push` | the app's files ([Files](#files)); added by the Android template |
| `logcat` | `logcat [lines]`: the app's own system log, newest 200 by default (`/system/bin/logcat -d`). Added by the Android template, through `run_program` |
| `telegraph` | each capacity of the Telegraph and its highest fill since start, the states held back, the lists, and how often the model waited for room or was refused. From `TelegraphTools`, below |
| `telegraph state` | every value the UI holds from the model, one line each in the text form, ordered by address |
| `telegraph tap [on \| off]` | every telegram as a line, both ways: `ui>model set settings.sound false`, `model>ui state settings.sound false` |
| `telegraph record [file] \| record stop` | what the UI sends, to `files/replay.txt` (or `file`), each line with its milliseconds since the start |
| `telegraph replay [file] [fast] \| replay stop` | send a recording again, at its pace or as fast as the ring takes it |
| `dispatcher` | the models that run, and every service with who provides it |
| `dispatcher dump` | every name: who takes it, who hears it, and whether it is express, blocked or logged |
| `dispatcher find <tag>` | the models with that tag |
| `dispatcher log <name \| tag:t>`, `dispatcher quiet ...` | each telegram sent with it, a line with who sent it; or no longer |
| `dispatcher block <name \| tag:t>`, `dispatcher allow ...` | nothing is sent with it, or again |
| `dispatcher express <name> [off]` | it passes what waits at its model |

| `copy` | `copy`: every line; `copy errors`: the error lines; `copy 20`: the last 20. The command's own echo is left out. `add_copy_command(console, writer)`, from `copy_command.cppm`; the Android template's writer is the system clipboard |

**`run_program(console, argv, max_lines)`** (`system_commands.cppm`) runs a program to its end and prints what it writes, stdout and stderr, at most `max_lines` lines and then how many more there were. `argv` is its path, its arguments, `nullptr`; no `PATH` search. It runs as the app does. False when it could not run. The template's `logcat` is one call:

```cpp
const char* const argv[] = {"/system/bin/logcat", "-d", "-t", "200", "-v", "brief", nullptr};
sq::console::run_program(console, argv, 208);
```

**The Telegraph's tools** (`squared/console/telegraph_tools.cppm`): the commands above, the name table the text form uses, the tap, and recording and replaying. One per line, beside the Console, in Console builds (about 15 KB, the name table most of it). On Android squared's own entry has one for the app (1.85.0): nothing to write.

```cpp
sq::console::TelegraphTools tools(app.dispatcher(), files_directory);   // files_directory may be nullptr
static_cast<void>(tools.add_commands(console));
tools.set_sink(to_dev_log, nullptr);   // with DEV_LOG: tap lines to the dev log; else into the Console
// each frame:
tools.update(sq::time::now());          // a replay's next telegrams, as their time comes
```

| Call | Does |
|---|---|
| `TelegraphTools(dispatcher, directory)` | the tools for the whole app, with the `dispatcher` words |
| `TelegraphTools(ui, directory)` | the tools for one line, `ui`, without them; from now on the UI names each key it uses (`set`, `do_`, `view`, `value`) in their table. `directory` is where `record` writes and `replay` reads (the app's `files/`); nullptr: neither is offered |
| `add_commands(console)` | `telegraph` and `dispatcher` with their words, and the groups `telegraph` and `state`; how many did not fit |
| `set_sink(sink, context)` | where the tap's lines go: `sink(context, line)`; nullptr, the default: the Console's scrollback |
| `update(now)` | once a frame: prints what was logged, and replays what is due, at most 64 a frame; a full ring waits for the next frame |
| `tap(on)`, `record(file)`, `stop_recording()`, `replay(file, fast)`, `stop_replay()` | what the words do, for code; `record` and `replay` are false when the file cannot be opened or its name holds a directory |
| `names()`, `tapping()`, `recording()`, `replaying()` | |

Names the UI never uses (a value only shown through a binding) are added with `ui.register_names(names::hp, names::item, ...)`; a name not in the table shows as `#` and 16 hex digits. A list's rows are named with `.view` and `.count` when the UI first asks for a view. A recording holds only what the UI sends: the model makes its own replies again, so a model that ticks or keeps timers repeats only as exactly as its time does. A replay line is `<milliseconds> <telegram>`; `#` starts a comment, a line that is no telegram is counted and named, and a line over 4 KB is left out. The tools detach from the UI when they go; one at a time to a line.

```
> telegraph
to the model: 0 of 256 telegrams at most, 0 of 8192 data bytes
to the UI:    2 of 256 telegrams at most, 8 of 8192 data bytes
cache:        2 of 512 entries, 0 bound
              text 0 of 8192 bytes, 0 at most
              0 evicted for room, 0 dropped
held back:    0 now, 0 at most, of 256
lists:        0 of 16
model sends:  waited 0 times, refused 0 (full)
> telegraph state
state player.hp 42
state item[17].name "fur coat"
telegraph: 2 values; 0 bound, with no value yet
> telegraph tap on
telegraph: the tap is on
ui>model set settings.sound false
model>ui state settings.sound false
```

The highest fills are what the `TELEGRAPH_*` make variables are set from. A value too long for one line (over 512 bytes as text) is named, with its size, instead. The UI must outlive the tools; the App wires them in Sprint 7.

`add_system_commands` returns how many did not fit in the table (0 when all did); `add_gl_command` and `add_copy_command` return the table's `AddResult`. None of them allocates or keeps anything.

**`ClipboardWriter`** (`squared/console/src/clipboard_writer.cppm`) is where `copy` writes: a `context` and three functions, `begin(context)` (false: there is no clipboard), `append(context, text)` as often as needed, and `end(context)` (false: it refused). The text arrives in pieces, so nothing builds a copy of the whole scrollback first. `add_copy_command` keeps the writer by address: it must outlive the Console.

```cpp
std::string clip;   // a test's clipboard
const sq::console::ClipboardWriter writer{
    .context = &clip,
    .begin = [](void* c) noexcept { static_cast<std::string*>(c)->clear(); return true; },
    .append = [](void* c, std::string_view text) noexcept { static_cast<std::string*>(c)->append(text); },
    .end = [](void*) noexcept { return true; }};
static_cast<void>(sq::console::add_copy_command(console, writer));
```

**A command** is a plain function, `void(Console&, const Args&, void* context)`; a lambda that captures nothing converts to one. The `context` is what you passed to `add`. Names and help texts are kept as pointers, not copied: pass string literals, or text that lives as long as the Console.

**`printf`, not `{}` formatting.** `std::format` would add a large amount of code to every console build, and its convenient form returns a `std::string`, which allocates. `printf` formatting into a fixed buffer does neither.

Nothing the Console does allocates, and nothing fails with an error value: a full table refuses with `AddResult`, a long line is cut, unknown input prints an error line. One thread uses it.

## Args

`import sq.console;`. What a command receives: the words of its line, word 0 its name. Words are separated by spaces; double quotes group words (`say "two words"`). Every word is a view into the line being run, valid while the command runs.

| Call | Returns |
|---|---|
| `size()` | Words, the name included |
| `text(i)` | Word `i`, or empty |
| `integer(i, fallback = 0)` | Word `i` as a whole number (decimal, or hex with `0x`, a sign allowed), or `fallback` |
| `real(i, fallback = 0.0)` | Word `i` as a real number, or `fallback` |

At most 16 words, the name included.

## InputLine

`import sq.console;`. The line being typed, which the Console owns and edits through `key()` and `text()`; use it directly to show the text and the cursor, or to edit by hand. UTF-8: the cursor moves, and deletes, whole characters. 256 bytes; text beyond is cut at a character boundary, and control characters are dropped. The history holds about 50 earlier lines (2 KB): `previous()` and `next()` walk it, keeping the line you were typing to come back to; `remember()` adds the current line unless it is empty or repeats the newest.

## Scrollback

`import sq.console;`

| Type | Header | Purpose |
|---|---|---|
| `Scrollback` | `squared/console/scrollback.cppm` | The ring of lines: pushed in, read oldest first, the oldest dropped when full |
| `Line` | `squared/console/src/line.cppm` | One line as the ring hands it out: `text` and `level` |
| `Level` | `squared/console/src/level.cppm` | `info`, `warning`, `error` |

```cpp
std::array<char, sq::console::scrollback_bytes> storage;
sq::console::Scrollback lines(storage);

lines.push(sq::console::Level::error, "shader did not link\nsee the driver log");
for (const auto line : lines) { draw(line.text, line.level); }
for (auto it = lines.last(20); it != lines.end(); ++it) { copy((*it).text); }
```

The Console owns the storage and the scrollback, and the input line uses one for its history; this is how they use it, and how a test can.

| Call | Does |
|---|---|
| `Scrollback(std::span<char> storage)` | Uses `storage`, at least 64 bytes, for the lines. Kept, not copied. Never allocates |
| `push(Level, std::string_view)` | One line per `\n`-separated part; a trailing newline adds none. Drops the oldest lines until the new one fits; cuts a line longer than `longest_line()` |
| `begin()`, `end()` | The lines, oldest first, as `Line` values |
| `last(n)` | An iterator to the newest `n` lines, oldest of them first |
| `size()`, `empty()`, `dropped()` | Lines held; whether none is; lines dropped since construction |
| `clear()` | Forget the lines; `dropped()` is kept |
| `longest_line()` | The longest line kept whole: the storage less 4 bytes, at most 65535 |

**A `Line`'s `text` points into the storage.** It is valid until the next `push()` or `clear()`; copy it to keep it.

Nothing here fails: there are no error values. A line that doesn't fit drops older ones, and a line too long for the storage is cut.

## Drawing it yourself

The template does this for you. To draw the Console somewhere else, or in another engine's frame:

```cpp
import sq.console;

sq::console::Renderer renderer;                        // 16 KB; keep it with the Console
if (!renderer.create()) { /* no GLES 3.0: draw nothing */ }

// Each frame, after your own drawing:
renderer.draw(console, {.x = 0, .y = 0, .width = w, .height = h / 2, .cell = 24}, w, h);
```

| Type | Header | Purpose |
|---|---|---|
| `Renderer` | `squared/console/renderer.cppm` | Draws a `Console` with GLES 3.0. Built with the gles backend only |
| `Frame` | `squared/console/src/frame.cppm` | Where: `x`, `y`, `width`, `height` in pixels from the top left; `cell`, the character size in pixels; `scroll`, rows moved back from the newest |
| `layout()` | `squared/console/layout.cppm` | Where each character goes, as `Quad`s, without drawing: for another renderer, or a test |
| `grid(frame)` | `squared/console/layout.cppm` | The columns and rows a frame holds |
| `touches_close(frame, x, y)` | `squared/console/layout.cppm` | Whether a point is on `[x]` |
| `scroll_limit(console, frame)` | `squared/console/layout.cppm` | The largest useful `frame.scroll`: clamp a scroll you keep to it, so scrolling back down takes effect at once |

| Call | Does |
|---|---|
| `Renderer::create()` | Compile its shader, upload its 8 KB font, make its buffers. Needs a current context. Returns `false` if any of that failed, leaving nothing behind |
| `Renderer::draw(console, frame, width, height)` | Draw into `frame`, with a `width` by `height` pixel viewport. Nothing before a successful `create()`. Leaves blending on, the scissor off, and no program or buffer bound |
| `Renderer::invalidate()` | The context was lost with its objects: forget them. Then `create()` again |
| `Renderer::destroy()` | Delete its GL objects (also done by the destructor). The context must be current |

**Pick a cell that is a multiple of 8**: the font is 8 by 8 pixels, and whole steps keep it sharp. The template uses 8 for every 160 dpi. Characters outside ASCII show as `?`; their bytes are kept in the scrollback.

**`layout(console, frame, emit)`** calls `emit(const Quad&)` once per rectangle, back to front: background, title, lines, input row. A `Quad` is `x`, `y`, `width`, `height`, a `glyph` (an ASCII code; 127, `solid_glyph`, is a filled square) and a `colour` (`Colour::text`, `warning`, `error`, `dim`, `background`, `cursor`, `title`). It allocates nothing.

