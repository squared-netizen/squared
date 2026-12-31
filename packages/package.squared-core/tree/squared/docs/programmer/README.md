# squared &mdash; programmer documentation

For people building something with squared. Nothing here describes an
internal: for that, see [../developer/README.md](../developer/README.md).

- [Getting started](getting-started.md) &mdash; a window, a skin and a widget
- [Imports and file layout](include-layout.md) &mdash; `import squared;`, the modules, and where each type is written
- [Building](building.md) &mdash; g++ and make, on desktop Linux and Termux
- [Tools](tools.md) &mdash; the scripts in `squared/tools/`, and the workspace wrappers that run them
- [API reference](../reference/README.md) &mdash; every public type and function with its comment, made from the module interfaces by `sqmake docs`

## Modules

- [app](app.md) &mdash; the platform-neutral lifecycle, event and text-input boundary
- [assets](assets.md) &mdash; typed asset cache with dependency tracking
- [console](console.md) &mdash; the Console, compiled in with `CONSOLE=app`: commands and the built-ins, input, history, scrollback, crash reports, and drawing it
- [data](data.md) &mdash; strict RFC 8259 JSON parsing and writing
- [dialogs](dialogs.md) &mdash; dialogs any app shows over its screen: the file dialog (open, save, a folder), a modal pane (`import sq.dialogs;`)
- [dev](dev.md) &mdash; development aids: a loopback log sink and its listener, crash reporter and frame-allocation counter (not in release builds)
- [errors](errors.md) &mdash; one error shape for every module (`Error<Code>`, `Result`), and the guard that keeps a mapped file cut short from crashing the app
- [files](files.md) &mdash; virtual filesystem and libGDX-style file handles; files compiled into the program (`EmbeddedFileSystem`, `tools/embed_files.sh`)
- [font](font.md) &mdash; font faces read and rendered at run time (FreeType): cell metrics, glyphs as 8-bit coverage, bold and italic made; fallback faces; a glyph atlas for one texture
- [function](function.md) &mdash; something to call: `FunctionRef` during a call, `Callback` when it is kept, 16 bytes each
- [gles](gles.md) &mdash; the GL object layer: buffers, shaders, programs, textures
- [graphics](graphics.md) &mdash; the rendering context and colour, then textures, atlases, sprites, the sprite batch, the 2D camera and bitmap fonts
- [gui](gui.md) &mdash; the libGDX-flavoured widget set and skinning, on the Actor/Group/Widget tree and its input routing (the host is internal since 7.7)
  - [layouts](layouts.md) &mdash; screens and panes as data: the node table, writing one from C++, layout files, `names.json`, the `sqgen` build step, taps, and building widgets from it
  - [adaptive](adaptive.md) &mdash; one screen for every size: a `flow` toolbar, a `TextArea`, a pane for the phone and `when` for the tablet, worked through
- [stage](stage.md) &mdash; the App and the Stage: `squared_main`, the model at the Telegraph's far end, the stack of screens, C++ screens and custom nodes, panes, taps, the window, and what is reported
- [nvim](nvim.md) &mdash; neovim's UI as `nvim --embed` draws it, kept as sq.term's cells: a frontend's grid (1.38.0; sqIDE's CodeEditor, Sprint 5)
- [openpgp](openpgp.md) &mdash; `sqgpg`, squared's gpg: keys, signatures and encrypted files together with everyone else's, git's too; and `sq.openpgp` in a program
- [text](text.md) &mdash; UTF-8, a byte's line and column, and patterns (parsing expression grammars) to find and rewrite text with
- [android](android.md) &mdash; Android only: the tool API, the socket the sqterm-* commands (install, open) ask Android through
- [tool](tool.md) &mdash; the SDK's tools called: one JSON request to a tool's program (`TOOL call`), its response read
- [settings](settings.md) &mdash; an app's Settings: a search line over cards, adding a setting in three steps (no code), reading any value by its key alone
- [declare](declare.md) &mdash; what cartridges declare (a plugin's commands, its settings), merged by kind and id, each item's source kept
- [plugin](plugin.md) &mdash; the boundary a plugin library crosses: compiled C++ an app loads into its process, its one hidden entry, the loader and safe start
- [lua](lua.md) &mdash; people's Lua: a Lua 5.4 sandbox on a memory and step budget, a tool's own functions in it, and settings files read as values only
- [term](term.md) &mdash; a terminal emulator's core: bytes from a program in, a screen of 12-byte cells out (ECMA-48 over UTF-8), and a program in a pseudo-terminal (`Pty`); sqterm's, Sprint 12
- [messaging](messaging.md) &mdash; the Telegraph: names, addresses, keys, the 32-byte telegram and its text form, the rings, the cache, lists, both ends, and the model's thread
- [math](math.md) &mdash; small value types used across the framework
- [memory](memory.md) &mdash; `sq::Arena` (memory for things that go together, freed at once) and `sq::scratch()`, the scratch each frame and model turn gets and squared takes back by itself
- [time](time.md) &mdash; the time between ticks (`Timepiece`), the clocks, and a model's timers (`DeadlineQueue`)
- [version](version.md) &mdash; which build this is: the app's and squared's versions, stage and commits as the build stamped them, and the library's build id

| Module | Partitions at the root | Partitions in `src/` | Import |
|---|---:|---:|---|
| `app` | 4 | 9 | `import sq.app;` |
| `assets` | 1 | 8 | `import sq.assets;` |
| `console` | 16 | 10 | `import sq.console;` |
| `data` | 2 | 6 | `import sq.data;` |
| `declare` | 1 | 0 | `import sq.declare;` |
| `plugin` | 2 | 0 | `import sq.plugin;` |
| `lua` | 2 | 0 | `import sq.lua;` |
| `dev` | 3 | 1 | `import sq.dev;` |
| `errors` | 2 | 0 | `import sq.errors;` |
| `files` | 5 | 5 | `import sq.files;` |
| `font` | 8 | 0 | `import sq.font;` |
| `gles` | 5 | 9 | `import sq.gles;` |
| `graphics` | 11 | 19 | `import sq.graphics;` |
| `gui` | 30 | 38 | `import sq.gui;` |
| `messaging` | 15 | 7 | `import sq.messaging;` |
| `math` | 2 | 0 | `import sq.math;` |
| `stage` | 3 | 0 | `import sq.stage;` |
| `text` | 2 | 1 | `import sq.text;` |
| `nvim` | 1 | 0 | `import sq.nvim;` |
| `term` | 15 | 9 | `import sq.term;` |
| `time` | 5 | 0 | `import sq.time;` |
| `tool` | 1 | 0 | `import sq.tool;` |

`import squared;` is everything an app is written against: the standard
library (`std`), app, gui, messaging and stage. Private partitions under
`src/detail/` are not counted: they are the framework's own.

## Reading the tables

Each module page lists every public type, the file that defines it, and
what it is for. One type, one file: `squared/gui/button.cppm` defines
`sq::gui::Button` and nothing else.

A type at the module root is one you will reach for. A type under `src/` is
a supporting type &mdash; a style, an error code, an options struct &mdash;
that comes with it. One import gives both: `import sq.gui;`. See
[include-layout.md](include-layout.md).
