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

A call that can fail returns `sq::errors::Result<T, Code>`
(`std::expected<T, Error<Code>>`), so every failure is read the same way:

```cpp
if (auto r = f(); !r) { log(r.error().what()); return; }
```

Modules move to this shape one at a time; until a module has, its own
`XError` stays as it is. Moved so far: files, assets, font, graphics (`BitmapFont`, `GlyphLayout`),
term (`Pty`, `PipedProcess`), and the `start` of nvim's `NvimClient` and
code's `LspClient` and `NvimMode`, which return term's `PtyResult`: starting
one is starting a process.

When a module moves, a call that used to return an error which read as true
on failure now returns a result which reads as true on success. An old
`if( face.open_file( path ) ) { fail(); }` still compiles, but reads the
other way: turn each such test round (`if( !face.open_file( path ) )`).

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
