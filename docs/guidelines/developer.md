# squared developer guidelines

Status: draft (2026-12-17), for Jesse to confirm. How code is written for
the squared system: the SDK, the framework, and the development and
debugging tools (squared, sqIDE, sqterm, sqgui, sqedit, sqmake, sqcart,
sqdrive, sqgame, squared-pg). Built on the
[Motif research](../design/research/motif-mobile-gui.md), the existing
[GUI guidelines](gui.md), the developer docs under
[packages/package.squared-core/tree/squared/docs/developer/](../../packages/package.squared-core/tree/squared/docs/developer/README.md)
and Jesse's own rules, quoted with their dates.

Each rule says what to do and why. Where a rule points at a document that
already covers it in depth, that document is the authority and this page
only says when to read it.

## 1. Priorities

Jesse, 2026-12-11. When two choices pull apart, the earlier one wins:

1. **RAM efficiency**
2. **Speed**
3. **Developer ergonomics**
4. **Extensibility**

In practice:

- **RAM**: count what a feature keeps alive. A screen that is not shown
  holds no decoded images, no fonts it does not draw, no buffers it will
  rebuild. Record the cost in
  [memory-profile.md](../../packages/package.squared-core/tree/squared/docs/developer/memory-profile.md)
  when it changes.
- **Speed** means time a person feels: from a key or a tap to the pixel
  that answers it, and from launch to the first useful frame. Measure it
  on the phone, not on the build machine (section 8).
- **Ergonomics** means the next developer can guess how a thing is used
  from having used one like it (section 3).
- **Extensibility** comes last and is earned: see
  [extension-policy.md](../../packages/package.squared-core/tree/squared/docs/developer/extension-policy.md)
  and section 6.

## 2. Work starts with research and a plan

Jesse, 2026-12-17: "as a rule for now on we need to do detailed research
and create a detailed plan for all future work."

No feature is started without a plan that opens with Jesse's vision,
rests on research into existing tools, and sets an end goal of features
and extension options. How: [planning.md](planning.md).

A bug fix needs no plan, but it needs a test that failed before the fix.
A fix that changes how something is used is a feature.

## 3. No surprises

Jesse, 2026-12-14: "A complicated piece of code is less complicated if it
always used in a similar manner; no surprises."

- **An app has no path of its own beside squared's.** Jesse, 2026-12-30:
  "Not using squared's framework abstractions means that an alternative per
  app path ia created. a bug hack mess in other words. The definition of bad
  code." When squared's way falls short, squared's is fixed.
- **One way to do each thing.** Before writing a new way, find the
  existing one and use it. If it does not fit, change it for everyone, in
  squared, rather than adding a second.

  | Need | The one way |
  |---|---|
  | report an error | `sq.errors`: `Error<Code>` and `Result<T>` ([errors.md](../../packages/package.squared-core/tree/squared/docs/developer/errors.md)) |
  | something to call during a call (a painter's selection, a visitor) | `sq::FunctionRef<R( Args... )>` from `sq.function`: 16 bytes, refers and never owns or allocates; never kept past the call (2026-12-27) |
  | something to call later, kept (a widget's tap, a menu row, a command) | `sq::Callback<R( Args... )>` from `sq.function`: 16 bytes, a lambda or a function; `[this]` or an index is held in place and never allocates, more than a pointer is one allocation as it is made ([function.md](../../packages/package.squared-core/tree/squared/docs/developer/function.md); 2026-12-30, in place of a function pointer and a `void*`) |
  | memory a frame or a model turn needs and then forgets | `sq::scratch()` from `sq.memory`: taken back by squared as the next starts; `Arena::Scope` for work nested inside one; never a buffer kept in a member only to avoid allocating (2026-12-28, [frame-memory.md](../plans/frame-memory.md)) |
  | memory for things that live and go together (a level, a parse) | an `sq::Arena` you own: zeroed, freed all at once; only types with nothing to destroy go in |
  | move between screens | `Stage`: push, pop, back, the deferred navigation queue ([stage.md](../../packages/package.squared-core/tree/squared/docs/developer/stage.md)) |
  | talk between threads, wait on a file descriptor | `Telegraph`, its watched descriptors ([messaging.md](../../packages/package.squared-core/tree/squared/docs/developer/messaging.md)) |
  | app state that screens share | the model on Telegraph |
  | a pane that slides over a screen | `Sheet` and `SheetSlot` |
  | a layout a person can edit | `LayoutBook` and sqgui's JSON ([layouts.md](../../packages/package.squared-core/tree/squared/docs/developer/layouts.md)) |
  | a setting | `Preferences` and `Setting<T>`; a plugin's under `plugin.<id>.` |
  | a command another program calls | `sq.tool`: call and describe |
  | a look | a look cartridge's tokens ([gui.md](gui.md), Looks) |

- **Names say what a thing is**, the same word everywhere: a "screen" is
  always a Stage screen, a "pane" always a region of one, a "sheet" always
  a `Sheet`.
- **A widget behaves the same on every screen.** If one screen needs it
  to behave otherwise, that is a new widget with its own name.
- **Fix the shared piece, not the caller.** If an app works around a
  framework widget (its own scroller, its own tab strip, menus built from
  confirms), the workaround is a bug against squared, filed in
  [docs/todo.md](../todo.md), and the app moves to the fix when it lands.

## 4. Language and tools

- **C++23** with named modules: one type, one file, `sq.<module>`; libc++.
  Style: [code-style.md](../../packages/package.squared-core/tree/squared/docs/developer/code-style.md).
- **clang for everything**, Jesse 2026-12-14: "i use clang for everything
  including debugging. I like synergy bonuses." Build with clang, debug
  with lldb, format with clang-format, lint with clang-tidy. Do not add
  a tool from another toolchain when a clang one does the job.
- **Lua 5.4** for what people write: build scripts (`build.lua`),
  recipes, plugin logic. One sandbox, shared by every app that runs Lua
  (today sqedit and sqmake each have their own; see the extensions plan).
- **JSON** for what tools write and read: layouts, settings, tool
  descriptions.
- **Errors**: `sq.errors`. A `Result` is tested with `has_value()`; its
  `operator bool` is deleted on purpose. squared is moving to
  `-fno-exceptions`. Jesse, 2026-12-14: "dont reinvent exceptions unless
  tests prove you can do better." So: no new `throw`; no hand-rolled
  unwinding, error codes threaded through globals or longjmp; a new error
  mechanism needs a benchmark and a test that show it beats `Result`.
- **sqmake** builds everything. No CMake, no make, no shell build steps
  that sqmake cannot see.
- **A struct's fields say what they start as** (Jesse, 2026-12-27, from
  the ZII research, [zii.md](../design/research/zii.md)): every data member
  has a default member initializer, `= 0`, `{ true }` or `{}` for a class
  type, so a struct's zero is a ready value and a designated initializer
  may leave out what it does not set. clang's
  `-Wmissing-designated-field-initializers` stays on and catches a field
  written without one. Where zero is a real value (file descriptor 0), the
  field says its "none" beside it.
- **No warnings.** A build prints none ([warnings-audit.md](../design/research/warnings-audit.md)).

## 5. No third-party repositories

Jesse, 2026-12-14: "No third party repos. if you need it write."

- Write it. What is already vendored in `third_party/` (yyjson, zstd,
  stb, freetype) stays, and is reached only through a squared module, so
  it can be replaced without touching callers.
- Reading another project's source for research is fine and encouraged
  ([planning.md](planning.md)). Copying it in is not.
- A licence boundary is a process boundary: code under a licence squared
  does not use (for example CDDA's CC BY-SA) runs as its own program,
  spoken to over a protocol, never linked in.

## 6. Where code goes

Jesse, 2026-12-14: "if its an invariant that could be useful to several
squared apps push it into squared."

- **squared** gets anything a second app would need: widgets, input,
  text, files, errors, the Lua sandbox, the tool protocol. It lands in
  squared first, then the apps vendor the new squared.
- **An app** keeps what only it does.
- **One type, one file**; a module is a folder.
- **Extension points**: none until a second concrete use exists. A closed
  set of kinds is a tagged union, not an interface.
  Vendored source is the escape hatch for anything else.
  ([extension-policy.md](../../packages/package.squared-core/tree/squared/docs/developer/extension-policy.md),
  [design-patterns.md](../../packages/package.squared-core/tree/squared/docs/developer/design-patterns.md)).
  The shared plan for plugins, recipes and data files is
  [../plans/extensions.md](../plans/extensions.md).

## 7. GUI: layers, commands and component contracts

The Motif research splits a GUI into four layers. In squared:

| Layer | What it holds | In squared |
|---|---|---|
| Application | screens, the model, what the app means | the app's screens on `Stage`, its model on `Telegraph` |
| Component | widgets with one behaviour each | `sq.gui`, `sq.dialogs`, `sq.settings`, `sq.code` |
| Interaction | focus, keys, pointer, touch, Back | `Ui`, `Stage`, the platform layer |
| Theme and platform | colours, sizes, fonts, the window | look cartridges, tokens, `Painter`, the Android and desktop entry points |

A layer uses only the one below it. A widget never reads a colour that is
not a token; an app never paints a widget's parts itself.

The visual and behaviour rules are in [gui.md](gui.md). These are the
rules for building to them.

### 7.1 One key, one act

A key, a tap or a click does exactly one thing, once. The platform layer
must not deliver the same press twice (for example as a key and again as
a navigation event), and a widget must not act on both.

Today Android delivers Enter, Tab, the arrows and Escape twice: as a key
and again as navigation
(`templates/template.android.cpp/tree/sq_android/entry.cpp:2248-2257`,
which `Ui::navigation` turns back into a key in
`packages/package.squared-core/tree/squared/gui/src/ui.cpp:1150-1176`). This is likely related to Enter skipping
lines in sqIDE. Every input route gets a test: hardware key, soft
keyboard, numpad Enter, a pasted `"\r\n"`, desktop.
See [../design/research/gui-components-today.md](../design/research/gui-components-today.md).

### 7.2 One command model

Every action an app offers is a command: an id, its words, its key, its
icon, whether it can run now. A button, a menu row, a key and a tool call
all run the command by id. The table is in squared, shared by every app,
so a key means one thing and a command has one name everywhere. (Missing
today; see the GUI components plan.)

### 7.3 Back, Escape and Cancel

- **Back and Escape** close the top-most thing that is open: a popup,
  then a drawer or sheet, then a dialog, then the screen. One press, one
  close.
- **Cancel** leaves things as they were, and the owner is told it was
  cancelled. A dialog closed by Back is a cancel, never a silent close.
- Focus goes back to where it was before the popup opened.

### 7.4 Shared numbers

Touch slop, long-press time, double-tap time and the minimum hit area
(the look's `touch`, 48 units) come from one place, not from each widget.
The hit area may be larger than the drawn size, never smaller.

### 7.5 Every component has a contract

Before a widget is added or changed, its contract is written next to it,
with these fields:

1. Purpose: what it is for, in a sentence.
2. API: how an app makes and listens to it.
3. States: normal, focused, pressed, chosen, disabled, error.
4. Touch: tap, long press, drag, and what each does.
5. Hit area: at least the look's `touch`.
6. Keys: which keys it takes when focused.
7. Pointer: click, right-click, wheel, hover.
8. Focus: whether it takes focus, and where focus goes after.
9. Activation: what counts as choosing it.
10. Dismissal: how it closes (Back, Escape, a tap outside).
11. Commit: when its value is written (at once, or on OK).
12. Feedback: what a person sees on the frame of a press.
13. Disabled: how it looks and that it still shows.
14. Command: the command it runs, by id.
15. Style tokens: which roles it uses.
16. Motion: what moves, and that reduced motion stops it.
17. Memory and cost: bytes per instance, allocations per frame (none).
18. Tests: one per input route.
19. Known gaps: what it does not do yet.

## 8. Performance

- **Idle means asleep.** An app that is not being touched draws no frames
  and runs no timers.
- **Wake on events, never poll.** Wait on a file descriptor with
  Telegraph's watched descriptors (as sqterm does for its pty), not a
  timer that checks. The sqIDE editor's latency came mostly from polling
  neovim's pipe a few times a second.
- **No allocation at frame time.** The lint frame-allocation counter
  treats it as a bug ([lint.md](../../packages/package.squared-core/tree/squared/docs/developer/lint.md)).
  A test holds it: a frame between `sq::dev::frame_begin()` and
  `frame_end()` counts zero (`code/test/cell_view_test.cpp`,
  `stage/test/stage_test.cpp`). On the phone, a debug build's Console
  names any site that allocates on a frame.
- **No work on the UI thread that can be done elsewhere**: decoding,
  parsing, file reads.
- **No process per edit.** Link a library in rather than start a program
  for each change (the GUI editor ran sqgui once per edit).
- **Measure, with a target.** Each sprint that touches input states its
  latency budget (key to pixel) and memory budget, measures both on the
  phone, and records the numbers in its plan.

- **A change to an interface is paid for by what uses it.** Everything that
  imports a `.cppm` can see it, and through an `export import`, everything that
  imports that. sqmake (0.15.0) compiles again, in a debug build, only the
  sources that use what changed, and every interface above it
  ([rebuild-size.md](../plans/rebuild-size.md)). So:
  - a function's body belongs in a `.cpp`. In the interface, a repair to it is
    a change to everyone who calls it;
  - lines added at the top of an interface move every line under them, and the
    debugger's lines with them: everything that uses those is compiled again.
    A new declaration goes at the end when its place does not matter;
  - `export import` passes a module on to everyone. Without it, only the file
    that says `import` sees it;
  - a size or a switch one module reads is that module's flag alone, not every
    command's;
  - `sqmake --debug --explain` says why each file would be compiled, by file
    and line, before a build; `sqmake reach` says how many files see each
    interface.

## 9. The person stays in control

From the Motif research and [gui.md](gui.md), section 8:

- Nothing changes without a visible cause. An error says what failed and
  what was kept.
- What can be undone is undone the same way everywhere; what cannot is
  asked first, with the `danger` style.
- A person's files are read and written only where they chose.

## 10. Tests

- A test for every input route a feature takes (7.1).
- A test that fails before a bug fix and passes after it.
- A benchmark for any change made for speed or memory, with the number
  before and after in the pull request.

## 11. Documents

- Research and plans: [planning.md](planning.md).
- A framework module's developer doc is updated in the same pull request
  as the module.
- A guideline that is still a draft says so in its first lines.

## 12. Git and pull requests

- Jesse's standing words: merge pull requests once checks pass; never
  delete repositories or git history; stale builds are cleared by a
  script; overwriting code is fine, git keeps it.
- A change to squared lands first; the apps then vendor the new squared.
- A pull request says what a person would see before and after.

## Review checklist

- [ ] There is a plan for this work, with a confirmed vision (2).
- [ ] It does each thing the one existing way (3), or changes that way for
      everyone in squared.
- [ ] No new third-party code, no new `throw` (4, 5).
- [ ] It lives where a second app can use it, if a second app would (6).
- [ ] Every press acts once, on every input route, with a test (7.1).
- [ ] Back, Escape and Cancel close one thing and tell its owner (7.3).
- [ ] New or changed widgets have their contract written (7.5).
- [ ] Idle is asleep, events wake it, nothing allocates per frame (8).
- [ ] A repair's `sqmake --debug --explain` names the files you expect (8).
- [ ] Latency and memory were measured on the phone against a target (8).
- [ ] The screen passes [gui.md](gui.md)'s checklist.
