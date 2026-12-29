# Research: frame arenas, frame budgets and handles

Status: research, 2026-12-28 (PT). Feeds [../../plans/frame-memory.md](../../plans/frame-memory.md);
the questions it raised are answered in
[../../plans/frame-memory-decisions.md](../../plans/frame-memory-decisions.md).
It builds on [zii.md](zii.md) (arenas, ZII, handles, `std::pmr`, the
measured costs), which is not repeated here.

Paths are under `packages/package.squared-core/tree/squared/` unless they
name another repository. squared at 7074455 with PR 333 open; sqterm at
7829706, sqIDE at 0029bf4, sqgame at its main of 2026-12-28.

## What Jesse asked for

Jesse, 2026-12-28, 7:30 PM: "Given our current state what do you suggest?
i imagine most of it will be hidden behind the stage abstraction, so the
api should change little."

Offered a per-frame arena owned by the stage, then budgets, with handles
later, he answered (7:34 PM): "yes, but instead of questions this time
answer them yourself and put a log of it in the docs. I doesnt want an
unnecessarily complicated api, so automate and hide what can be hidden
without adding latency. If a general abstraction that end users can import
into their model code can be found that would be great or if the framework
can provide these things as a resources and an api that they can use it
would be a nice win."

## The problem

A frame (and a model's turn) often needs memory that is dead by the next
one: a widget's working sizes while it lays out, a line of text cut to
fit, a message formatted to send. squared has no shared place for it, so
each piece of code solves it alone:

| Where | What it does today | Cost |
|---|---|---|
| `gui/src/table.cpp` | a hand-made stack of `Lines` (two `std::vector<float>` each), one per nesting depth, kept forever in a static vector, released by `Table::release_kept()` on low memory | its own borrowing class, its own low-memory hook, its own Console line (`Stage`, "table sizes kept") |
| `gui/linear_layout.cppm` | `hints_` and `main_sizes_`, two vectors kept in every `LinearLayout`, "kept for its storage" | 48 bytes and two heap blocks per layout, held between frames |
| `gui/swipe_key.cppm` | `mutable std::string cut_`, "reused each frame" | 24 bytes and a heap block per key |
| `gui/src/help_marker.cpp` (PR 333) | `each_wrapped_line`'s two `thread_local std::string`s | an emulated-TLS call per use on the phone (below), kept for the process |
| `gui/batch_painter.cppm` | `text_layout_`, one `GlyphLayout` per painter | one per painter: fine as it is |
| sqgame's player (`player/sq_app/src/model.cppm`) | each turn's messages and sheet lines built with `std::format` into `std::string`s, sent, then freed | a heap allocation per line longer than 22 bytes, on the model's thread |

Each kept buffer is right on its own: it stops a frame allocating. Together
they are the "one way to do each thing" rule broken five ways, and the RAM
they hold grows with the number of widgets rather than with what one frame
needs.

## How others do it

### A scratch per thread, taken back per frame

- **Unreal Engine**: `FMemStack`, a stack allocator per thread, with
  `FMemMark`: "When the marker is constructed or initialized with a
  particular memory stack, it saves the stack's current position. When
  marker is popped, it pops all items that were added to the stack
  subsequent to initialization"
  (<https://docs.unrealengine.com/4.26/API/Runtime/Core/Misc/FMemMark/index.html>).
  The mark is an RAII scope: the destructor pops.
- **Unity**: "Fast Per Thread Temporary Allocators", a stack allocator for
  each thread; when one is full, allocations "fall back to the threadsafe
  linear allocator". Its usage report shows the peak and a histogram of
  peak use per frame, for sizing it: the main thread's example has a 4 MB
  block, peaks at 2.7 MB while loading, "most frames stay under 64 KB"; a
  worker peaks at 18.6 KB
  (<https://docs.unity.com/en-us/engine/6000.3/manual/analysis/performance-memory/native-memory/allocator-examples/tls-stack-allocator>).
  So: per-frame scratch is small, a loading frame is the outlier, and the
  budget is a measured peak.
- **Odin**: `context.temp_allocator`, an arena carried implicitly into
  every call ([zii.md](zii.md#arenas)).
- **Ryan Fleury**: per-thread scratch arenas "retrieved at any time", with
  a "conflict" argument when a function is handed an arena of the caller's
  ([zii.md](zii.md#arenas)). Microsoft's `edit` (Rust) follows him: "If your
  function takes an Arena argument, you MUST pass it to scratch_arena as
  Some(&arena)", because most code needs only two arenas that "flip/flop
  between being used as interior/exterior allocator along the callstack"
  (<https://docs.rs/msedit/latest/edit/arena/fn.scratch_arena.html>).
- **Chris Wellons**, "Arena allocator tips and tricks"
  (<https://nullprogram.com/blog/2023/09/27/>): a permanent arena for what
  is returned and a scratch arena for temporaries; the scratch "is passed
  by copy", so "all allocations from a scratch arena are implicitly freed
  upon return"; a safe replacement for `alloca`.

What they agree on: one scratch per thread, reset at a point the engine
owns (the frame), a mark-and-rewind scope for nested work, and a
measured peak to size it. What differs is how code reaches it: a
thread-local (Unreal, Unity), an implicit parameter (Odin), or a value
passed down (Wellons).

### Reaching it on the phone: not `thread_local`

squared's apps build for `aarch64-linux-android28` (the template's
`min_sdk = 28`). Android has ELF TLS only from API 29
(<https://android.googlesource.com/platform//bionic/+/HEAD/docs/elf-tls.md>).
Compiled here with clang 23.1.8, a `thread_local` read at API 28 is a call:

```
android28:  adrp x0, :got:__emutls_v.cur ; ldr x0, ... ; bl __emutls_get_address
android29:  adrp x0, :tlsdesc:cur ; ldr x1, ... ; add ... ; .tlsdesccall cur
```

`__emutls_get_address` looks the variable up through `pthread_getspecific`
on every use. So squared does not reach its scratch through a
`thread_local`; it compares `pthread_self()` (a read of the thread register
on bionic) with the threads that have scratch of their own, of which an
app has at most a few (the model's).

### Frame budgets

- Unity's report above is a budget's evidence: the peak, the overflows and
  a histogram, read after a run.
- squared already has the first budget, at zero: the debug build's
  `sq.dev` counts heap allocations between `frame_begin` and `frame_end`
  and reports any frame that allocated, with its call sites
  (`dev/frame_allocations.cppm`). Jesse's Console logs are how the last
  allocation sites were found (zii.md; PR 333).
- What is not watched: how much scratch a frame used (nothing to watch
  yet), and how long a frame's own work took. A frame that drops below
  60 Hz is felt before it is measured.

### Handles

Andre Weissflog, "Handles are the better pointers", 2018
(<https://floooh.github.io/2018/06/17/handles-vs-pointers.html>, read from
a reader copy): systems own their items in pooled arrays and hand out
small integer handles, an index plus a generation counter checked on each
use; "pointers should never be stored anywhere"; "treat the array base
pointer as system-private"; a pointer from a handle is used in a short
block and not kept. The cost he names: a slot whose counter overflows is
retired, so the total is capped.

For squared: `messaging::Name` and `Address` are already this shape, and
the Telegraph's lists send uids. The candidates zii.md named (the skin's
`DrawablePtr` and `FontPtr`, widgets' style-name strings) change the
widget API. sqgame's entities (`cartridge/tree/sq_pkg/sqgame/entities.cppm`)
are the first place squared code will hold many items that come and go;
what they need (generations, how they are saved) should shape a squared
handle, not the other way round.

## Measured

`sqmake arena-bench` (`tools/bench/arena_bench.cpp`), here on an Intel Xeon
at 2.3 GHz, clang 23.1.8, libc++, -O2; three runs, the middle one:

| A frame's work | `new`/`delete` | `std::pmr::monotonic_buffer_resource` | `sq::Arena` |
|---|---:|---:|---:|
| 1000 blocks of 32 bytes, made and all freed | 12,188 ns | 2,178 ns | 1,721 ns |
| 1000 message lines (34 to 44 bytes) formatted | `std::format` to `std::string`: 109,514 ns | | `Arena::format`: 119,348 ns |

- The arena is 7.1x `new` and 1.3x `std::pmr` for small blocks: the same
  shape as Guzenfeld's numbers (9.6x `malloc` on x86, about 7x on a
  Cortex-A78AE), and with no virtual call or resource pointer.
- Formatting is not faster in the arena: the time is libc++'s formatting,
  and its own `std::string` path is its fastest (writing to a plain
  `char *` was as slow as the arena here). What the arena saves is the
  heap block each line longer than 22 bytes takes: no allocation on the
  frame, which is what the Console counts.
- On the phone, Android's allocator (scudo) costs more per call than
  glibc's, so the gap to `new` should be wider there; not measured on the
  phone in this round.

## What squared should take, and what to avoid

Take:

1. One arena type, `sq::Arena`, that anyone can own (a level, a load, a
   worker thread), and one scratch the framework owns per turn, reached
   with one call, `sq::scratch()`, reset by squared where it already owns
   the turn: the frame in `App`, the turn in `ModelRunner`.
2. A mark-and-rewind scope (Unreal's `FMemMark`), the one way for nested
   work inside a frame; the hand-made stacks become it.
3. Only what needs no destructor goes in (checked by the compiler).
4. The scratch's peak per frame as a budget beside the heap count; and the
   frame's own time.

Avoid:

1. `thread_local` on the phone's API level.
2. A second scratch per lifetime (Fleury's conflict pairs): one per turn
   is enough while a frame is the only turn, and a scope covers nesting.
3. Handles before sqgame's entities show what they need.
4. Anything in the scratch that must outlive the turn: kept state stays
   in members.
