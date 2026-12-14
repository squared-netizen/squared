# errors

`import sq.errors;` &mdash; what went wrong, said the same way in every
module, and the guard that keeps a mapped file from crashing the app.

## One error shape

Every module's error is an `sq::errors::Error<Code>`, with its own `Code`
enum (`None` first):

| Field | Is |
|---|---|
| `code` | what went wrong, the module's enum |
| `system` | the number the system gave: errno, FreeType's, GL's; 0 when none |
| `at` | where in the input, a byte offset (a JSON text, a font file); 0 when there is none |
| `what()` | fixed text for `code` (the module's `describe( code )`): never null, never freed |

It owns nothing: 12 bytes, copied as bytes, returned in registers. What you
already have (the path you asked for) is not copied into it, and a line and
column are worked out from `at` only when shown.

A call that can fail returns `sq::errors::Result<T, Code>`, so every
failure is read the same way:

```cpp
if (auto r = f(); !r.has_value()) { log(r.error().what()); return; }
```

`Result` is a `std::expected<T, Error<Code>>` with one thing taken away: it
does not turn into `bool`. Ask `has_value()`; `if (r)`, `!r`, `assert(r)`
and `static_cast<bool>(r)` do not build. Everything else is `std::expected`'s
own (`*r`, `r->`, `error()`, `value_or`, `and_then`, `transform`), and what
`transform` and the like hand back turns into a `Result` again. Same size
and layout as the `std::expected`; nothing is added at run time.

Modules move to this shape one at a time; until a module has, its own
`XError` stays as it is. Moved so far: files, assets, font, graphics (`BitmapFont`, `GlyphLayout`),
term (`Pty`, `PipedProcess`), data's JSON, msgpack and zstd (`JsonError`, `ZstdError`; sqcart and
sqdrive's copies included), settings' file (`SettingsError`, with
`settings_place` for its section and entry), and the `start` of nvim's `NvimClient` and
code's `LspClient` and `NvimMode`, which return term's `PtyResult`: starting
one is starting a process.

Why no `bool`: before a module moved, its calls returned an error that read
as true on failure, so `if( face.open_file( path ) ) { fail(); }` meant "it
failed". On a result that turned into `bool` the same line would still
build and mean "it worked", flipping without a word. It does not build
instead: the compiler lists each old test, and each is rewritten with
`has_value()` (`if( !face.open_file( path ).has_value() ) { fail(); }`).

## The map guard

A mapped file outlives its size: when another program truncates the file, a
read of a page past the new end raises SIGBUS and ends the app. A mapping
`PosixFileSystem::map` makes is watched by a `MapGuard`: that page reads as
zeros instead, and the mapping says so.

| Call | Does |
|---|---|
| `file.cut_short()` (`MappedFile`, `MappedText`) | true once a read went past the file's end: some bytes are zeros, not the file's; map the file again |
| `MapGuard( data, size )` | watch a mapping of your own; `watching()` is false when 64 are watched already |
| `recover_fault( signal, info )` | for a crash handler of your own, before anything else: true when the fault was recovered, so return |

With 64 mappings watched at once, `map` reads the next file into memory
instead (`in_place()` false): a copy cannot be cut short.

Under lldb a SIGBUS stops the program, as any signal does; `continue` and
the guard recovers it. `process handle SIGBUS -s false` keeps lldb from
stopping.
