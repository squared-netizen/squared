# Plan: frame arenas and frame budgets

Status: **decided 2026-12-28 (PT)**, building. Research:
[../design/research/frame-memory.md](../design/research/frame-memory.md)
(on top of [zii.md](../design/research/zii.md)). Every question this plan
raised was answered by Claude, as Jesse asked, and is logged with its
options and reasons in [frame-memory-decisions.md](frame-memory-decisions.md).

## 1. The vision

Jesse, 2026-12-28: "i imagine most of it will be hidden behind the stage
abstraction, so the api should change little." And: "I doesnt want an
unnecessarily complicated api, so automate and hide what can be hidden
without adding latency. If a general abstraction that end users can import
into their model code can be found that would be great or if the framework
can provide these things as a resources and an api that they can use it
would be a nice win."

From his words, as built:

> squared gives every frame, and every turn of the model, scratch memory
> that it takes back by itself when the next begins. Code reaches it with
> one call, `sq::scratch()`, the same in a widget and in a model; nothing
> is freed by hand, and nothing on a frame touches the heap. The same
> arena type is there for anyone to own for a lifetime of their own. A
> debug build says when a frame goes over its budget: heap allocations,
> scratch, time.

## 2. End goal

Checked against the priorities, in order: RAM, speed, ergonomics,
extensibility.

**Must**

1. `sq.memory`: `sq::Arena` (reserve once, commit 64 KiB steps as it grows,
   hand out zeroed memory, `Scope` to rewind, `reset`, `trim`), only for
   types with no destructor (compile-time check). No heap use of its own.
   (RAM: one block per lifetime, untouched pages cost nothing. Speed: a
   bump: 7.1x `new`, 1.3x `std::pmr` here.)
2. `sq::scratch()`: the UI thread's scratch for the frame and the model
   thread's for its turn, reset by squared (`App::update`, the model
   runner's loop); no `thread_local`. (Ergonomics: one call, nothing to
   free. Speed: no emulated-TLS call at API 28.)
3. Trimmed on low memory and in the background (`App`), so a burst (a
   loading frame) does not keep its pages. (RAM.)
4. squared's own kept scratch moved onto it: `Table`'s working sizes,
   `LinearLayout`'s, `SwipeKey`'s cut label, text wrapping's strings. Zero
   heap allocations a frame still held by the tests that hold it now. (RAM:
   no per-widget buffers. Ergonomics: one way.)
5. Frame budgets in the debug build: heap allocations (0, as now), scratch
   used, and the frame's own time; a frame over any is reported over the
   dev log as allocations are, and the Console's `alloc` says how the
   scratch and the budgets stand. (Ergonomics: drift is seen at once.)

**Should**

6. sqterm and sqIDE carry the new squared (they get the frame's reset
   through `App` with no change of their own).
7. sqgame's player builds each turn's published text (`publish_info`) in
   its model's scratch, with a text builder that grows in the arena.

**Could**

8. The budget's numbers settable by an app (`sq::dev::set_frame_budget`),
   for a game that wants 8 ms.

**Extension options**

- A plugin, or a level of sqgame, owns an `sq::Arena` for its lifetime and
  frees nothing itself; dropping the arena frees it all.
- A thread of an app's own with turns (a loader, an audio thread) gets
  `sq::scratch()` with a `ScratchThread` and `reset_scratch()` per turn.
- Handles (index plus generation) when sqgame's entities need them
  (decision 11).
- Screen arenas (zii.md's Sprint 3), if a measurement shows the widgets'
  own allocations matter (decision 12).

## 3. Sprints and tasks

A sprint is a hard feature. A task is self-explanatory.

### Sprint 1: the arena and the scratch

- `sq.memory` (new module, depends on nothing): `Arena` with `push<T>(n)`
  (zeroed), `make<T>(args...)`, `copy`, `format`, `grow`, `Scope`,
  `reset`, `trim`, `release`, and `used`, `peak`, `committed`, `reserved`.
- `sq::scratch()`, `sq::reset_scratch()`, `sq::trim_scratch()`,
  `sq::ScratchThread`.
- `App::update` resets the UI thread's scratch first, so a model on the UI
  thread shares the frame's. `ModelRunner`'s thread makes a
  `ScratchThread` and resets it at each turn. `App::low_memory` and
  `App::background` call `trim_scratch()`.
- Tests: `memory/test/arena_test.cpp` (zero, alignment, scopes, growth across
  a step, trim, grow in place and by copy, copy, format, release, no heap),
  `memory/test/scratch_test.cpp` (the UI's, reset, trim, a thread's own,
  slots freed, one too many); a model test that its scratch resets each
  turn; a stage test that a frame resets the UI's.
- `sqmake arena-bench`: against `new` and `std::pmr`.

### Sprint 2: squared's kept scratch moves in

- `Table`: its `Lines` stack becomes `Arena::Scope`s on the scratch; its
  sizes are `std::span<float>`. `Table::release_kept` and
  `Table::kept_count` go (nothing outside squared calls them); the Stage's
  low-memory hook and its Console line say what the scratch holds instead.
- `LinearLayout`: `hints_` and `main_sizes_` go; `layout` pushes them in a
  scope.
- `SwipeKey`: `cut_` goes; the cut label is made in the scratch.
- Text wrapping (after PR 333): `each_wrapped_line`'s `thread_local`
  strings become scratch in a scope.
- Held by the existing zero-allocation tests (`card_test`, `stage_test`,
  `screen_layout_test`, `cell_view_test`), plus `memory-profile.md`'s
  `LinearLayout` size.

### Sprint 3: frame budgets

- `sq.dev`: `FrameBudget` (allocations 0, scratch 1 MiB, time 16 ms),
  `set_frame_budget`, `frame_budget`; `frame_end` measures the scratch's
  peak and the frame's time, and `FrameAllocations` carries both.
- Over the budget: the first such frame reported at once, then a summary
  every 120 frames, as allocations are; never in a release build.
- The Console's `alloc` adds a line: the scratch's peak, committed and the
  frames over budget.
- Tests in `dev/test/`: a frame over each budget is reported, one under is
  not.

### Tasks

| # | Task | Repository | Waits on |
|---|---|---|---|
| T1 | developer.md section 3 gets the two rows: scratch for a frame or turn, an `Arena` for a lifetime of one's own | squared | Sprint 1 |
| T2 | `docs/developer/memory-profile.md`'s "no arena, no pool, and no frame allocator" corrected; `stage.md` and `messaging.md` say when the scratch resets | squared | Sprint 1 |
| T3 | sqterm and sqIDE vendor squared with Sprints 1 to 3 | sqterm, sqIDE | Sprint 3 |
| T4 | A text builder that grows in an arena (`sq::ArenaText`), then sqgame's player builds `publish_info`'s text with it (decision 13) | squared, sqgame | built 2026-12-28 |
| T5 | zii-and-warnings.md says the frame arena and budgets are built, the rest still research | squared | Sprint 1 |

Done when: `sqmake test` passes with no warning in squared; sqterm and
sqIDE build with the new squared; a debug build's Console shows the
scratch line; no squared widget keeps a buffer only to avoid allocating.
