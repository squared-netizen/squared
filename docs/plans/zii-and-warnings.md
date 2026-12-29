# Plan: ZII, arenas and zero warnings

Status: **decided 2026-12-27**: three pieces are squared work, the rest
stays research. Research: [zii.md](../design/research/zii.md),
[warnings-audit.md](../design/research/warnings-audit.md). His note, in his
words: [zii-note.md](../design/research/zii-note.md).

## What Jesse decided (2026-12-27)

Jesse, 2026-12-27: "I only mentioned ZII as a direction of reaearch. Does
it contribute to squared?" Answered that the cheap parts help now and the
arenas are unproven, he chose: "Take the first three". So:

| Piece | Status |
|---|---|
| Every field has a default (`{}` for class types): the ZII type rule, and the last of the designated-initializer warnings | rule in [developer.md](../guidelines/developer.md) section 4; fields given defaults |
| No allocation on a frame, held by tests | `code/test/cell_view_test.cpp` and `stage/test/stage_test.cpp` count zero; sqterm's per-frame `std::function` gone (sqterm 222) |
| One non-owning callback type | `sq::FunctionRef` in `sq.function` (16 bytes, never owns or allocates); `sq::code::paint_cells` takes it |
| Arenas (process, window, screen, frame), handles for skin resources, interned names, subsystem budgets (Sprints 1 to 5 below) | **research only**: not built until a measurement on the phone shows they pay off |
| The arena, the frame's scratch and frame budgets (Sprints 1 and 2 here, and budgets) | **taken up 2026-12-28**: [frame-memory.md](frame-memory.md), its decisions logged in [frame-memory-decisions.md](frame-memory-decisions.md); handles and screen arenas still research |

The draft vision in section 1 is kept as the record of what was researched.
It is not squared's vision; the questions in section 4 after the first are
not asked unless the arenas come back.

## 1. The vision (draft, not adopted)

Jesse, 2026-12-25: "ZII could support those priorities, particularly if you
combine it with: Arena-based allocation. Plain data-oriented structures.
Explicit subsystem lifetimes. Minimal per-object initialization. Bulk
cleanup. Explicit resource handles. ... There are an increasing number of
warnings. i would like to eliminate all of them without sacrificing my
priorities."

**Draft vision, for Jesse to confirm:**

> In squared, a struct's zero is its default: every field says what it
> starts as, and memory that is zero is a ready object. Things that live
> and die together are allocated together, from an arena named for that
> lifetime (the process, a window, a screen, a frame), and are freed
> together when it ends; nothing allocates on a frame. Plain data lives
> in arenas; the few things that own a resource (a file, a GPU object, a
> thread) sit at a subsystem's edge and hand out handles, never pointers
> that can dangle. A build prints no warnings, and CI keeps it that way.

## 2. End goal

Checked against the priorities, in order: RAM, speed, ergonomics,
extensibility.

**Must**

1. Zero warnings in squared's build, its tests, and in sqterm's and sqIDE's
   builds; CI fails on a new one. (Ergonomics: a warning that matters is
   seen. Costs nothing.)
2. Zero allocations a frame in sqterm and sqIDE once they are on screen,
   held by a test. (RAM and speed.)
3. The ZII rule for plain data, written in the developer guidelines: every
   field has a default member initializer, zero or "none"; a field where
   zero is a real value (a file descriptor) keeps its own sentinel, said
   beside it. (Ergonomics, no run-time cost.)
4. `sq::Arena`: reserve address space once, commit pages as it grows,
   push zeroed, mark and rewind, reset in bulk. No destructors run, so only
   plain data goes in. (RAM: one block a lifetime, untouched pages cost
   nothing. Speed: a bump, not a search.)
5. A frame arena, reset at the end of each frame, for any scratch a frame
   needs. (Speed; replaces each widget's kept scratch.)

**Should**

6. Screen arenas: a screen's layout, words and widget state built into its
   arena by `gui::instantiate` and freed in one step when the screen goes.
7. Handles for skin resources (drawables, fonts) in place of `shared_ptr`;
   interned names in place of `std::string` style keys.
8. A non-owning 16-byte callable (`sq::FunctionRef<Signature>`) as the one
   way to pass a callback that is not kept.
9. `static_assert` on the sizes of squared's core types, from a regenerated
   `memory-profile.md` (made with clang, not g++).
10. Each subsystem states its lifetime and its budget: what it reserves at
    start, what it may grow to.

**Could**

11. A per-subsystem memory line in the Console (`mem`): reserved, committed,
    peak, per arena.
12. Guard pages after debug builds' arenas, so an overrun faults at once.

**Extension options**

- A plugin gets an arena for its own lifetime from the host (loaded to
  unloaded) and frees nothing itself; unloading resets it. Fits the plugin
  plan's "its own copy" data rule ([extensions.md](extensions.md)).
- Arena sizes are settings (`Preferences`), not constants, where an app
  wants a different budget.

## 3. Sprints and tasks (the sprints are research only)

A sprint is a hard feature. A task is self-explanatory.

### Tasks (warnings and the per-frame allocation)

| # | Task | Repository | Waits on |
|---|---|---|---|
| T1 | Fix the 8 warnings that change nothing anyone calls: stb's include in three tests, `input_decoder.cpp`'s designator order, three unused names in tests | squared | done: squared 303, 306 |
| T2 | Fix sqIDE's three unused `this` captures | sqIDE | done: sqIDE 238 |
| T3 | sqterm's `paint_cells` takes a function pointer and a `void*` in place of `const std::function<void()>&`: the two per-frame allocations go (traced in [zii.md](../design/research/zii.md#sqterm-allocates-on-every-frame)) | sqterm | done: sqterm 222 |
| T4 | Give the 32 left-out fields `{}` in their structs (`PtyConfig`, `BridgeConfig`, `PluginName`, `SettingSection`, `ToolCommand`, `ToolDescription`, `BakedFont`, sqterm's and sqIDE's) | squared, sqterm, sqIDE | answered (option 1); squared's settings structs in squared 300, the rest with sq::FunctionRef |
| T5 | CI fails on a new compiler warning (`-Werror` in CI's builds only; a local build still only warns) | squared, sqterm, sqIDE | squared 300 (the last five warnings) |
| T6 | The Console's allocation counter names sites again after start-up, so a per-frame site is never one of the unnamed past the 64th | squared | *no question* |
| T7 | A test that a terminal frame allocates nothing after the first (the frame counter, sqterm's own tests) | sqterm | sqterm has no test suite yet; squared's `cell_view_test` holds the shared painter |

Done when: `sqmake test` prints no `warning:` line in squared, sqterm and
sqIDE, and sqterm's Console shows no `alloc: ... frames allocated` line
after start-up for 15 minutes of use.

### Sprint 1: the arena

Delivers `sq::Arena` and the ZII rule, measured.

- `sq.memory` (new module): `Arena` (reserve, commit, `push<T>(count)`
  zeroed and value-initialised, `mark` and `rewind`, `reset`), and a
  per-thread scratch arena.
- The ZII rule goes into `docs/guidelines/developer.md` section 3, as the
  one way to write a plain struct.
- Measured on the phone against `new` and `std::pmr::monotonic_buffer_resource`:
  ns per allocation, RSS after 10,000 pushes and a reset. Target: the arena
  is at least 3x faster than `new` for small blocks, and RSS returns to
  within one page of where it started after `reset`.
- Tests: zero on push; rewind; reset; growth across a commit boundary;
  an overrun caught in a debug build.

Waits on: Question 2 (own arena or `std::pmr`).

### Sprint 2: the frame arena

Delivers zero allocations a frame for every squared app, held by tests.

- `Stage` owns a frame arena; it is reset after each frame's present.
- `BatchPainter`'s and `Table`'s kept scratch move into it where the data
  dies with the frame; what must last between frames stays kept.
- The Console's counter reports any frame that allocates outside the
  arena; squared's `gui` tests assert zero.

Waits on: Sprint 1.

### Sprint 3: screen arenas and plain widgets

Delivers screens that are built in one block and freed in one step.

- `gui::instantiate` builds a screen's widgets into the screen's arena.
- Widgets hold no `std::string` or `std::function` of their own: words
  are views into the layout's text or the arena; taps are
  `sq::FunctionRef`-shaped hooks with the line.
- Leaving a screen resets its arena: no per-widget `delete`.
- Measured: bytes and allocations to push and pop sqIDE's Files screen,
  before and after. Target: one arena block a screen, and fewer bytes.

This is the hard one: today's widgets own children through `unique_ptr`
and have virtual destructors. Waits on: Sprint 2, and Question 3.

### Sprint 4: handles and interned names

Delivers skin resources as handles and style names as small ids.

- `DrawablePtr` and `FontPtr` become handles (index plus generation, 0 is
  "none") into tables the `Skin` owns.
- The `Skin`'s ten `std::unordered_map<std::string, ...>` become flat tables
  keyed by interned names; the seven widgets' style-name strings become ids.
- Measured: `Skin`'s resident bytes with the default skin, before and
  after.

Waits on: Sprint 1.

### Sprint 5: subsystem lifetimes and budgets

Delivers a stated lifetime and budget for each subsystem.

- Each subsystem names its arena's lifetime (process, window, screen,
  frame, model) and its reserve.
- `memory-profile.md` regenerated with clang; `static_assert`s on the core
  types' sizes.
- The Console's `mem` line (Could 11).

Waits on: Sprints 2 to 4.

## 4. Questions

Asked one at a time. Each changes the design.

1. **How should a struct say a field starts empty?** (T4: 32 of the 43
   warnings.) **Answered 2026-12-27: option 1**, every field gets `{}`.
   1. Give every field a default member initializer, `{}` for class types
      as squared already does for scalars. The warning stays on and still
      catches a new field with no default. No run-time cost, callers
      unchanged. **Pick: this one.** It is ZII written into the type.
   2. Turn off `-Wmissing-designated-field-initializers`. Nothing to
      change, but a new field with no default and no initializer then
      passes silently.
   3. Name every field at every use (`.directory = {}`). More typing at
      each call, and against ZII.
2. **Own arena or the standard library's?** `std::pmr` is standard, but
   adds a virtual call per allocation and 8 bytes to each container; the
   only numbers found put it 2.5x behind a plain arena. Options: squared's
   own `sq::Arena`, with a `std::pmr::memory_resource` face for the few
   standard containers that must live in an arena; or `std::pmr`
   throughout. Pick: own arena, measured against `std::pmr` on the phone
   in Sprint 1, as your rule for exceptions asks.
3. **Do widgets give up owning strings and callbacks?** Sprint 3 needs
   widgets to be plain data in the screen's arena. That changes how every
   widget is written. Options: yes, all widgets; only widgets built from
   layouts; or keep today's widgets and use arenas only for frames and
   skins. Pick: widgets built from layouts first, then the rest.
4. **Which lifetimes?** Proposed: process, window, screen, frame, model.
   Is a plugin's (loaded to unloaded) a sixth?
5. **Does a local build fail on a warning too, or only CI?** Pick: only CI,
   so a half-finished change on the phone still builds.
