# squared &mdash; developer documentation

For people maintaining and extending squared. Programmer-facing API
documentation is in [../programmer/README.md](../programmer/README.md).

## Cross-cutting

- [File layout](file-layout.md) &mdash; where files go in a module, a
  partition per type, and what a partition may declare
- [Memory profile](memory-profile.md) &mdash; measured `sizeof` of every core
  type, and what allocates
- [Priority audit](priority-audit.md) &mdash; where the tree contradicts the
  project's own priority order
- [Standard library deviations](standard-library-deviations.md)
- [Extension policy](extension-policy.md) &mdash; why squared adds fewer
  extension points than a linked library would, and what that obliges
- [Design patterns](design-patterns.md)
- [Modules](modules.md) &mdash; squared as modules (7b.4; C++23 since
  2026-11-02): what the build makes and in what order, `import std` (libc++'s,
  pinned, made once per toolchain and shared), what an importer must share,
  the measured cost of a partition per type
- [Build and toolchain](build-and-toolchain.md)
- [Code style](code-style.md) &mdash; CDDA's formatting rules, as
  `squared/.clang-format`, and where squared differs
- [API reference](../reference/README.md) &mdash; made from the public
  headers' comments by `tools/docs.sh` ([tools.md](tools.md#docssh))
- [Lint](lint.md) &mdash; `sqmake lint`: clang-tidy, the source rules and their
  baseline, and the planned frame-allocation counter
- [Refactor notes](refactor-notes.md) &mdash; how the split was done and how it
  was verified (history: written before the Sprint 1 layout move)
- [The SDK's tools](sdk-tools.md) &mdash; Lua for what people write, JSON for
  what tools say to each other: `TOOL call`, `TOOL describe`, cartridges'
  `consumers`
- [Tools](tools.md) &mdash; the scripts in `squared/tools/` and the workspace
  wrappers
- [Shims](shims.md) &mdash; the generated classes Android calls into, and
  `dexgen`, which writes them without a Java toolchain

## Modules

- [the Android platform layer](platform-android.md) &mdash; `android/app/`: how
  every app meets Android, one copy, compiled into each
- [android](android.md) &mdash; `sq.android`, Android only: the tool API the
  sqterm-* commands ask Android through, moved from sqterm so sqterm and
  sqIDE serve one copy
- [app](app.md)
- [assets](assets.md)
- [console design](console-design.md) &mdash; what the Console is for: a light, embedded debugger for models and GUIs, launched first; what it is not (sqterm); the rules for changes
- [console](console.md) &mdash; the Console (Sprint 4): where it lives, its sizes, the built-in commands, the font, layout and renderer, the template's hook, the scrollback ring
- [data](data.md)
- [dev](dev.md) &mdash; loopback log sink and its listener, crash reporter and frame-allocation counter (development only)
- [errors](errors.md) &mdash; `sq.errors`: the one error shape and why, the map guard (SIGBUS on a mapped file cut short)
- [files](files.md)
  - [asset-index](asset-index.md) &mdash; how nested APK assets are listed
- [code](code.md) &mdash; `sq.code`: `MappedText` (files of any size, lines found by a thread of its own), `CodeGlyphs`, `CodeView` (gutter, current line, indent guides, scroll and fling), the build steps of sqIDE's Code screen
- [font](font.md) &mdash; FreeType pinned and configured from outside, what is compiled and what it costs, `Face`, `FontSet` and its fallbacks, `GlyphAtlas`'s table and shelves, tests (Sprint 12.3a and b)
- [function](function.md) &mdash; `sq.function`: `Callback`'s two words, what it holds in place and what it shares, and why a call holds what it calls
- [openpgp](openpgp.md) &mdash; `sq.openpgp` and `sqgpg`: a message as a stack of sources, what is believed and what never is, and the tests against GnuPG
- [crypto](crypto.md) &mdash; `sq.crypto`: hashes, AES, RSA and the curves, how their timing is kept even, and what they were checked against
- [gles](gles.md)
- [graphics](graphics.md) &mdash; includes the former `graphics2d`
- [gui](gui.md) &mdash; includes the former `scene2d`
  - [layouts](layouts.md) &mdash; the node table, `check`, the writer and `instantiate`; reading layout files and `names.json`; `sqgen` and its app-build wiring: sizes, allocation, patterns, tests
- [messaging](messaging.md)
- [stage](stage.md) &mdash; the App and the Stage (Sprint 7.1 to 7.3): lifetimes, a recreated activity and a quit, the model's holder, the stack and its waiting navigations, C++ screens, panes and their slots, taps, the weak layout catalog, `Drawing`, sizes, tests
- [text](text.md) &mdash; `sq.text`: why patterns have a module of their own, errors without exceptions, the machine
- [term](term.md) &mdash; the terminal core (Sprint 12.1): the parser on UTF-8, the grid's row table, the scrollback's ring of cells, the pending wrap, wide characters, the width table and how it was generated, memory, tests; the `Pty` (12.2): what the child may call between fork and exec, ending a program, sizes
- tui &mdash; character-cell programs: now `package.squared-tui`, beside squared-core (`packages/package.squared-tui`; its internals in `tree/sq_pkg/squared_tui/docs/tui.md`)
- [math](math.md)
- [time](time.md)
