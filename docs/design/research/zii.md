# Research: ZII, arenas and plain data for squared

Status: research, 2026-12-26. Feeds [../../plans/zii-and-warnings.md](../../plans/zii-and-warnings.md).
Started by [Jesse's note](zii-note.md) (2026-12-25), filed in his words.
The warnings half is [warnings-audit.md](warnings-audit.md).

Paths are under `packages/package.squared-core/tree/squared/` unless they
name another repository. squared at e516971, sqterm at 0d3af19.

## What Jesse asked for

> ZII could support those priorities, particularly if you combine it with:
> Arena-based allocation. Plain data-oriented structures. Explicit
> subsystem lifetimes. Minimal per-object initialization. Bulk cleanup.
> Explicit resource handles.

Where that wording can be read two ways is listed in the note
([zii-note.md](zii-note.md#wording-that-can-be-read-two-ways)).

## The ideas, from their sources

### ZII: zero is initialization

**What it is.** A type is designed so that its all-zero bytes are a valid,
meaningful default. Memory that is already zero (fresh pages from `mmap`,
an arena's zeroed push, `= {}`) is then a ready object, with no
constructor, no `init()` and no half-made state. Popularised by Casey
Muratori's Handmade Hero and the Handmade community; the clearest written
statements are secondary:

- Luna Razzaghipour, "Systems Languages Should Support Zero Is
  Initialization", 2023-09-22, <https://blog.xoria.org/zii/>: move an enum's
  default to value 0; an arena whose zero state allocates its buffer on
  first use, so callers never call `arena_init`; a null tree read as an
  empty one. Go, Odin and Jai are ZII languages; Rust and Zig use optional
  types instead.
- Pavel Guzenfeld, "ZII and Arena Allocators in C++, Benchmarked",
  <https://pavelguzenfeld.com/posts/cpp-zii-arena-allocator/>: RAII at the
  boundary (GPU context, files, the arena's owner) and ZII inside (zeroed
  plain structs in arenas); index 0 as "none" in place of owning pointers.

I found no primary text by Muratori that defines the term; his teaching
is in Handmade Hero's videos (<https://handmadehero.org/>), not read here.

**What people say.**

- For: gingerBill (Odin's author) on Hacker News: "initialization cost is
  a lot more than you think it is", and the aim is to "make the zero value
  useful"; ZII is a default, not a maxim
  (<https://news.ycombinator.com/item?id=43972218>).
- Against, same thread (iainmerrick): "silent zero initialization
  compromises that because there isn't always a safe default"; he would
  rather be told of a problem at once, at compile time where possible.
- Guzenfeld lists the traps: zero is not always meaningful (an id of 0, a
  divisor, a quaternion), a nil object can hide a bug by answering a
  plausible zero, and file descriptors, sockets and mutexes still need an
  explicit release.

**For squared.** Take the type rule for plain data: every field has a
default, and the default is zero or "none". Keep owners (files, GL and
Vulkan objects, threads) as RAII at subsystem edges, as squared already
does. Where zero cannot mean "none" (a file descriptor, where 0 is stdin),
keep the field's own sentinel and say so beside it.

### Arenas

**Ryan Fleury, "Untangling Lifetimes: The Arena Allocator"**, 2022-09-24
(<https://www.rfleury.com/p/untangling-lifetimes-the-arena-allocator>,
read from a mirror,
<https://gist.github.com/btbytes/086dbd5520e69be77bb9a5326261bf6f>):

- an arena is "a handle to which allocations are bound"; allocation is a
  push, freeing a pop, and the whole group is freed at once;
- `ArenaPushZero` hands out zeroed memory, which is where ZII and arenas
  meet;
- reserve a large address range once, commit pages as the arena grows, so
  it never moves and pointers into it stay valid;
- save the position and restore it later: a "temporary sub-lifetime";
- per-thread scratch arenas, "which can be retrieved at any time", for
  work that ends with the function.

**Chris Wellons, "More speculations on arenas in C++"**, 2025-09-30
(<https://nullprogram.com/blog/2025/09/30/>): a typed `alloc<T>(arena,
count)` that aligns, checks room, bumps and placement-news `T[count]{}`
(value-initialised, so zero for plain data). Destructors are never run,
"by design". C++ traps he names: use the pointer `new` returns, not the
raw bytes (provenance), and array placement-new may prepend a count on
some compilers.

**gingerBill, "Virtual Memory in Practice"**, 2026-12-11
(<https://www.gingerbill.org/article/2026/12/11/memory-allocation-strategies-008/>):
reserve with no access, commit in 1 MiB chunks as the offset grows; on
Linux a committed page costs no RAM until it is first touched; "a
successful mmap is not a promise" under overcommit; query the page size
with `sysconf(_SC_PAGESIZE)` and never assume 4096; a guard page costs
address space and no RAM. He does not cover Android.

**Zig** passes an allocator to everything that allocates; there is no
global one. `ArenaAllocator` frees all at once on `deinit`;
`FixedBufferAllocator` hands out a caller's buffer with no system call;
the testing allocator reports leaks
(<https://ziglang.org/documentation/master/>; the allocator list read from
<https://www.mintlify.com/ziglang/zig/stdlib/allocators>, a mirror of the
standard library's docs).

**Odin** carries `context.allocator` and `context.temp_allocator` (an
arena that grows) implicitly into every call, and a caller can swap them
for a callee (<https://gingerbill.org/article/2025/12/15/odins-most-misunderstood-feature-context>).

**Measured cost** (Guzenfeld, GCC 14, `-O2`, 1000 allocations of 32 bytes
a frame, freed each frame): `new`/`delete` 9,774 ns a frame, `malloc` 7,650,
arena push and reset 797 (9.6x faster than `malloc`), zeroed push 928,
`std::pmr::monotonic_buffer_resource` 2,003. On a Cortex-A78AE the arena was
about 7x faster than `malloc` and zeroing cost more than on x86. With the
allocations cut from 1000 to 8 by keeping one array per field, the arena's
lead fell to 1.4x: fewer allocations matter more than a faster allocator.

**For squared.** An arena gives the "bulk cleanup" and "explicit
lifetimes" of the note in one type. On a phone the reserve-and-commit
form is right: address space is plentiful on arm64, RAM is not, and
untouched pages cost nothing. What can live in an arena is plain data:
anything with a destructor (`std::string`, `std::vector`, `unique_ptr`)
would leak when the arena is reset.

### Plain data and explicit handles

Mike Acton, "Data-Oriented Design and C++", CppCon 2014
(<https://isocpp.org/blog/2015/01/cppcon-2014-data-oriented-design-and-c-mike-acton>,
the talk itself not watched here): design for the data and how it is
transformed, many at a time, not for single objects.

Handles: a small index (and a generation, so a stale one is caught) into a
table that a subsystem owns, in place of a pointer or a `shared_ptr`. Zero
is "none", which is ZII. squared's `messaging::Name` (8 bytes) and
`Address` (16) are already this shape.

### C++'s own answer, and what it costs

- **Default member initializers and value-initialisation** (`T x{};`,
  `int n = 0;`) are C++'s ZII for a single object: no constructor written,
  the type stays an aggregate.
- **`std::pmr`** (`monotonic_buffer_resource`, `polymorphic_allocator`) is
  the standard library's arena. Its costs: a virtual call per allocation,
  an 8-byte resource pointer in every container, and the 2.5x gap to a
  plain arena in the numbers above. Jesse's rule for exceptions applies by
  analogy: "dont reinvent exceptions unless tests prove you can do
  better". So squared measures `std::pmr` against its own arena on the
  phone before choosing (plan, Sprint 1).
- **`std::function`** heap-allocates when what it holds is larger than its
  small buffer (libc++: three pointers' worth). squared already chose
  "function pointer plus `void*` (16 bytes), not `std::function` (32)" for
  widget callbacks (`docs/guidelines/developer.md`, section 3).

## squared today

### What allocates, and when

`docs/developer/memory-profile.md:166`: "Everything allocates from the
global allocator. There is no arena, no pool, and no frame allocator
anywhere in this tree." It also records that the old project rules asked
for every subsystem to allocate from an arena it owns, sized at start, and
that neither holds.

Counted in squared's sources (not tests, not third-party; 584 files,
122,338 lines):

| Kind | Lines | What it means for ZII |
|---|---:|---|
| `std::unique_ptr<` | 112 | one heap block each, freed one at a time; widgets own children this way |
| `std::shared_ptr<` | 8 | `DrawablePtr`, `FontPtr`: a control block and atomics, where a handle would do |
| `std::unordered_map<` | 34 | a node per entry, `std::string` keys (the `Skin`'s ten maps are the largest resident cost, `memory-profile.md`) |
| `std::map<` | 17 | a node per entry |
| `std::function<` | 12 | 32 bytes, plus a heap block past its small buffer |
| `std::deque<` | 8 | chunked; `Table::cells_` for stable references |
| `std::vector<` | 536 | one block; fine when sized once and kept |
| `std::array<` | 321 | no allocation |
| `std::span<` | 402 | no allocation, a view |

### Where squared is already ZII

- Scalar fields almost always have defaults (`= 0`, `{ true }`); enums are
  `std::uint8_t` with a zero value.
- Fixed, once-sized storage: the Telegraph line is static inside `sq::App`
  (92,864 bytes, `static_assert`ed); `term::Terminal` sizes its grids at
  construction and `feed` never allocates; `font::GlyphAtlas` allocates at
  construction only; `time::DeadlineQueue<T, N>` is a fixed array; the
  Stage's stack is `std::array` of 16.
- Kept scratch: `BatchPainter` keeps its text layout and grows it only for
  a longer text; `Table` keeps its line buffers per depth
  (`memory-profile.md`, "What allocates, when").
- Handles: `messaging::Name` and `Address`.
- Callbacks: widget hooks are a function pointer and a `void*`
  (`gui/text_field.cppm:98`, `gui/layout_view.cppm:100`), not
  `std::function`.

### Where it is not

- **Lifetimes are per object, not per group.** A screen's widgets are a
  tree of `unique_ptr`s built by `gui::instantiate`, each widget holding
  `std::string`s and `std::function`s; leaving a screen frees them one by
  one. The screen is a natural arena: built at once, freed at once.
- **Shared ownership where a handle would do**: `DrawablePtr` and
  `FontPtr` are `shared_ptr` into skin-owned data.
- **Name lookups by string**: the `Skin`'s maps, style names held as
  `std::string` on seven widget types (32 bytes each).
- **No frame scratch.** Code that needs a temporary buffer during a frame
  either keeps one of its own or allocates. A frame arena, reset at the
  end of each frame, would serve all of them.
- **No size budget.** `memory-profile.md` measures sizes but nothing is
  `static_assert`ed against a target, and the table was last made with g++.

### sqterm allocates on every frame

Jesse's Console log (sqterm on his phone, Mali-G57, API 36) shows, after
start-up, two allocation sites in every 120-frame summary:

```
alloc: site 62 (frame 32): libsqterm.so 0x128788 < libsqterm.so 0x25b9c4 < libsqterm.so 0x25bc9c < libsqterm.so 0x25b7b8
alloc: site 63 (frame 32): libsqterm.so 0x128788 < libsqterm.so 0x25f554 < libsqterm.so 0x25f5a0 < libsqterm.so 0x25b52c
alloc: 120 of the last 120 frames allocated: 153 allocations, 9792 bytes; most in one frame: 2
alloc: by site: 62:120 63:33
```

**How it was traced.** sqterm's debug build was made here from sqterm
0d3af19 with the SDK's toolchain (apt.llvm.org's clang 23.1.8, sqterm's
`sysroot` and `runtimes` packages). Its `.text` lies 32 bytes later than
the phone's build (probably the source paths compiled into it, which differ
in length);
with that offset, all 24 return addresses in the log land just after a
call instruction, and no other offset fits more than 9. Symbolised:

| Address (phone) | Function |
|---|---|
| 0x128788 | sqterm `TerminalView::paint` (`sq_app/src/terminal_view.cpp:427`): `operator new(64)` |
| 0x25b9c4, 0x25bc9c | squared `Ui::sign_tree` (`gui/src/ui.cpp`) |
| 0x25b7b8 | squared `Ui::sign` (`gui/src/ui.cpp:700`) |
| 0x25f554, 0x25f5a0 | squared `paint_tree` (`gui/src/widget.cpp`) |
| 0x25b52c | squared `Ui::paint` |

**What they are.** `TerminalView::paint` calls `paint_cells(..., [&] { ...
})` (`sq_app/src/terminal_view.cpp:457`), and `paint_cells` takes
`const std::function<void()>& between` (`sq_app/src/sqterm.cppm:380`). The
lambda captures seven references, 56 bytes, too big for libc++'s small
buffer, so each call heap-allocates the function object: a vtable pointer
and the captures, exactly 64 bytes, freed when the call returns.

- **Site 62** is the signing pass. `Ui::sign` runs every widget's `paint`
  into a hashing painter each frame to find what changed, so the terminal
  builds the `std::function` once a frame, every frame: 120 of 120.
- **Site 63** is the real paint, only on frames where something changed
  (the cursor blinking, new output): 8 to 116 of 120.

So about 1.3 allocations a frame, 64 bytes each, all freed at once: no
growth and no leak, but two trips through the allocator on every frame of
an app that is meant to allocate nothing per frame.

**Candidate fix (sqterm, no squared change):** `paint_cells` takes a
function pointer and a `void*` (squared's own rule for callbacks), or a
template parameter. Either removes both allocations. The plan's Task 3.

**Wider fix (squared):** squared has no general non-owning callable, so
each API writes its own pointer-and-context typedef. A 16-byte
`sq::FunctionRef<Signature>` (call pointer plus context, never allocates,
never owns) would make the rule one type everyone uses. The plan's
Sprint 1 asks whether it belongs in squared.

### Anything else in the log

Nothing else looks wrong. The seven "window destroyed / window created"
pairs with "resources preserved" are sqterm going to the background and
back (YouTube in front) with its GL resources kept; the safe-area changes
from bottom 0 to 892 and back are the keyboard. The first frame's 65
allocations (12,256 bytes) are start-up building the screen.

One thing to keep in mind: the Console's site table holds 64 sites
(`dev/src/frame_allocations.cpp:54`), and start-up used 63 of them. A new
per-frame allocation from a 65th site would be counted but not named.
The plan's Task 6 names sites again after start-up.

## What squared should take, and what to avoid

Take:

1. The ZII type rule for plain data: every field has a default, zero or
   "none" (this also clears 32 of the 43 warnings).
2. Arenas for groups that live and die together: the frame, the screen,
   the window, a model's load. Reserve-and-commit on the phone.
3. Zero allocations a frame as a tested rule, with the Console's counter
   as the measure.
4. Handles in place of `shared_ptr` for skin resources, and interned names
   in place of `std::string` keys.
5. Non-owning callables that never allocate.

Avoid:

1. Putting anything with a destructor in an arena that is reset in bulk.
2. A second way to allocate beside the arena for the same lifetime ("no
   surprises": one way per lifetime).
3. Reading zero as "none" where zero is a valid value (file descriptor 0,
   an index of 0 into a real table): such fields keep their own sentinel.
4. Replacing standard containers wholesale. Measure first, as with
   exceptions.
