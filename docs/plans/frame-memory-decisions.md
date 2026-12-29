# Decision log: frame arenas and frame budgets

For [frame-memory.md](frame-memory.md). Jesse, 2026-12-28: "instead of
questions this time answer them yourself and put a log of it in the docs."
So each question that would have gone to him is here, with the options,
the pick and why. Any of them can be reopened; the log says what would
change.

Priorities, in order: RAM, speed, developer ergonomics, extensibility.

## 1. squared's own arena, or the standard library's `std::pmr`?

1. `sq::Arena`, squared's own.
2. `std::pmr::monotonic_buffer_resource` and `polymorphic_allocator`.

**Pick: 1.** Measured here (research, Measured): 1,721 ns against 2,178 for
1000 small blocks, with no virtual call per allocation and no 8-byte
resource pointer in every container. squared's uses need spans and views,
not standard containers in the arena. His rule for exceptions ("dont
reinvent exceptions unless tests prove you can do better") applied: the
bench is `sqmake arena-bench`. Reopen if a standard container has to live
in an arena; a `memory_resource` face can be added then.

## 2. How does code reach the frame's scratch?

1. A `thread_local` (Unreal's, Unity's way).
2. Passed down: through the `Painter` in widgets, the `Telegraph` in a model.
3. One call, `sq::scratch()`, that knows the UI thread from the few threads
   that have scratch of their own, by comparing `pthread_self()`.

**Pick: 3.** At the apps' API level, 28, a `thread_local` read is a call to
`__emutls_get_address` every time (compiled here; research). Passing it
down means two ways (painters and telegraphs), and a painter is not where
a model's helper is. One call is the same in a widget, a model and a
helper both use; it costs a comparison while only the UI and the model
have scratch.

## 3. When is the scratch taken back?

1. At the start of each frame (`App::update`), and of each model turn.
2. At the end of each frame (after render).
3. Only by hand.

**Pick: 1.** squared owns both points already, so nothing is asked of an
app. A model on the UI thread runs inside `App::update`, after the reset,
so it shares the frame's scratch with the same lifetime. What input
handling made before the frame is gone when the frame starts: what must
reach the next frame is state, kept in members. Reopen if input handling
needs scratch that survives into its frame.

## 4. What may go in?

1. Anything; the arena runs no destructors.
2. Only types with no destructor to run, checked by the compiler
   (`sq::ArenaValue`).

**Pick: 2.** A `std::string` in an arena that is reset leaks its heap
block, silently. The check makes the leak a compile error. Text goes in as
`std::string_view` (`copy`, `format`).

## 5. How much memory does it reserve and keep?

1. A fixed block (Unity's 64 KB to 4 MB per thread).
2. Address space reserved once (64 MiB), pages made real 64 KiB at a time,
   kept between frames, given back past one step on low memory and in the
   background.

**Pick: 2.** Address space is plentiful on arm64 (the only ABI the template
builds) and costs no RAM; a loading frame that needs 2 MB gets it without a
second allocator, and gives it back when memory is short. Keeping pages
between frames saves the system calls a frame would otherwise make.

## 6. What happens past the reserve?

1. Chain a second reservation.
2. End the process with a line saying so, as `operator new` failing does.
3. Fall back to the heap (Unity's way).

**Pick: 2.** 64 MiB of scratch in one frame is a bug, and the budget
(decision 10) says so at 1 MiB, long before. A heap fallback would make
the "no allocation on a frame" rule fail quietly. Reopen with a measured
frame that needs more.

## 7. Nested work inside a frame

1. A second scratch to pass to callees (Fleury's conflict pairs).
2. A scope that rewinds on leaving (Unreal's `FMemMark`):
   `const sq::Arena::Scope working = scratch.scope();`.

**Pick: 2.** Layout is nested (a table in a table), and squared's `Table`
already solved it with a stack of borrowed buffers: the scope is the same
shape, shared. Rule: return nothing made inside a scope.

## 8. Which of squared's kept buffers move onto it now?

1. All that die with the frame: `Table`'s working sizes, `LinearLayout`'s
   `hints_` and `main_sizes_`, `SwipeKey`'s `cut_`, text wrapping's
   `thread_local` strings.
2. Those, and `BatchPainter`'s glyph layout.
3. None yet.

**Pick: 1.** Each is scratch kept in a member only to avoid allocating,
which is what the arena is for; each saves bytes per widget (RAM), and the
`thread_local` an emulated-TLS call (speed). `BatchPainter`'s
`GlyphLayout` owns vectors (it has a destructor) and there is one per
painter, so it stays.

## 9. Threads other than the UI's and the model's

1. They share the UI's scratch.
2. They get none; a debug build stops `sq::scratch()` on them.
3. They make a `sq::ScratchThread` to get their own, and reset it per
   turn; or own an `sq::Arena`.

**Pick: 2 and 3.** Sharing would be a data race. A worker that wants the
same convenience makes a `ScratchThread` (eight at once); the model's
runner is the first user of it.

## 10. Frame budgets: what, where, how loud

1. Heap allocations only (today's Console report).
2. Heap allocations (0), scratch used (1 MiB) and the frame's own work
   time (16 ms), reported by the debug build like allocations: the first
   at once, then a summary every 120 frames; the `alloc` command says how
   they stand. Release builds measure nothing.
3. The same, failing an assertion.

**Pick: 2.** The allocation report already works that way and finds things
(PR 333 came from it); the same shape is "no surprises". An assertion
would stop a debug session over one slow frame, such as a screen's first.
The numbers are settable (`sq::dev::set_frame_budget`) for an app with
another target. 16 ms is one 60 Hz frame; the time measured is update and
render, not waiting for the screen. Unity's report (research) shows most
frames under 64 KB of scratch, so 1 MiB flags only outliers.

## 11. Handles now?

1. Build an index-and-generation handle type now, for the skin's resources
   and widgets' style names.
2. Not now: keep `messaging::Name` and `Address`, which are handles
   already, and let sqgame's entities show what a squared handle needs.

**Pick: 2.** Handles change how widgets and models refer to each other, so
they would change the API, which Jesse wants to change little. sqgame's
entity store is the first squared code with many items that come and go,
and it will show what generations and saving need. Reopen when that store
is designed.

## 12. Screen arenas (a screen's widgets built in one block)

1. Now.
2. Later, if measured to matter.

**Pick: 2.** Widgets own children through `std::unique_ptr` and hold
`std::string`s; moving them into an arena changes every widget, and the
API. The frame arena gives the per-frame win without that.

## 13. Do the apps change?

1. sqterm, sqIDE and the player call `reset_scratch()` themselves.
2. `App` does it; apps change nothing to get it, and use `sq::scratch()`
   where they want to.

**Pick: 2.** "Hidden behind the stage abstraction": sqterm and sqIDE get
the frame's scratch by vendoring the new squared.

Found while building (2026-12-28): the player's model keeps its log lines
(`log_lines_`, the last 100), so those are state, not scratch. What it does
make and forget each turn is `publish_info`'s text: one `std::string` built
from dozens of `std::format` and `field()` strings, sent, then freed. The
scratch fits that, but it needs a text that grows in the arena (a builder
over `Arena::grow`), and the rewrite touches most of `publish_info`. So the
player is left as it is in this round; the builder and that rewrite are
the plan's task T4.

## 14. What becomes of `Table::release_kept` and `Table::kept_count`?

1. Kept, doing nothing.
2. Removed; the Stage's low-memory hook trims the scratch instead, and its
   Console line reports the scratch.

**Pick: 2.** Two ways to say the same thing is the surprise to avoid.
Nothing outside squared calls them (searched sqterm, sqIDE and sqgame).

## 15. What does `format` cost?

Measured, not chosen: `Arena::format` is within about 10% of
`std::format` to a `std::string` (libc++'s fastest path), and writing to a
plain `char *` was as slow as the arena. So it is used where it saves a
heap block (a line longer than 22 bytes) or holds a frame to zero
allocations, not for speed.

## Round 2 (2026-12-29): what Jesse's phone logs showed

Jesse ran sqterm and sqIDE on the vendored squared 1.70.0 and sent their
Console logs. No frame allocated steadily from squared's own code; what
was left came in bursts from events (a key typed, a list sent again), and
the time budget read 17 ms on frames that did almost nothing.

## 16. What does the time budget count?

1. Wall time from frame_begin() to frame_end(), as 1.70.0 did.
2. The thread's CPU time over the same span.

**Pick: 2.** The log showed plain terminal frames at 17 to 18 ms. The
GL driver blocks inside render, before present, until a buffer is free,
so wall time counted the screen's wait as the frame's work. CPU time
counts only the work, so a frame over its budget did that much. A wait
the app causes itself (a file read on the UI thread) no longer counts;
the allocation lines and the Console's frame line still show those.

## 17. How many call sites does the allocation table keep?

**Pick: 128 (was 64).** sqterm filled 64 in one session, and a full table
names no new site. A site is 72 bytes, so the table is 9 KB, in debug
builds only.

## 18. Settings search: how are rows kept between keys?

1. Rows made again at each key (as before: 61 allocations and 44 ms a key).
2. What the search finds noted with no widget made (`card_found`), and the
   rows made again only when that differs from what they show.
3. Every row made once and hidden or shown by the search.

**Pick: 2.** Most keys after the first few find the same rows. Option 3
saves more but changes how the screen is built (rows a search found carry
their line under them), which is a larger change than this round. The
matching and the rows share one walk (`each_shown`), so they cannot
disagree. The texts a row is found by are put in the frame's scratch.

## 19. Wrapped text: one string, or one string a line?

1. `std::vector<std::string>`, a heap block a line, made new at each width.
2. `WrappedText`: the lines one after another in one string, with their
   ends, cleared and refilled at a new width.

**Pick: 2.** Label and Card used 1, so each new card or label cost a block
a line, and a layout trying widths made them again. With 2 a widget holds
two blocks whatever its line count, and wrapping again allocates only
when its text grows past any before. `wrap_text` stays for its callers.

## 20. What is left as it is?

- `TextSelection::show_menu`: it makes its menu when a selection is made,
  once, on a person's action. That is the right time to allocate.
- `GlyphLayout::set_text` from `SelectableText::preferred_size`: the
  painter's kept layout grows to the longest text measured so far, then
  never again. A first long text costs one growth.
- `SearchBar` and `Query::parse`: a query is the bar's state, kept until
  the next key; parsing it at a key is an event, not a frame.

## 21. sqterm's drawers

Jesse wrote that the side drawer "hasn't changed in a while" and is
"mostly hand-drawn widgets, ones without a look cartridge". Read against
the code, both drawers are squared widgets (Drawer, Table, Button, Label)
styled by the skin, so a look cartridge does reach them; the hand-made
part is that sqterm fills them in C++, and filled them again whenever the
model sent the sessions list. The shell sets its title at every prompt,
and each title change sent the list, so every command rebuilt both
drawers (about 35 allocations). The one hand-drawn piece is the session
menu (sqterm's own `Sheet`, painted from the skin's default panel).

**Pick:** the model sends the list only when it differs (built in its
scratch), and the view sets a changed label on its button, rebuilding the
drawers only when a session comes, goes or ends. Moving the drawers to a
layout bound to the list is a larger change, left for a plan of its own.

## 22. sqIDE: held to still frames by a test

The sqIDE log named the GUI editor (its texts and the audit made in every
act and layout, 16 allocations a still frame on the host), the terminal
(one a frame: `paint_cells` took a `std::function` that the selection's
lambda did not fit) and the drawers (sqterm's rebuild, with the Commands
panel inside). Home and Workspaces read their JSON once per new answer
from the model: a screen being made, an event, not a frame.

**Pick:** each fixed where it allocated, and sqIDE gets `test/idle_test.cpp`,
which opens Workspaces, Home, the terminal and the GUI editor headless and
holds ten still frames of each to zero allocations. A still frame that
allocates again fails a test before it reaches a phone. sqIDE is 162
commits behind sqterm's main; the two fixes it shares were brought over
by hand, and the full merge from sqterm is left to its own task.

## 23. sqIDE: where clangd starts

Jesse's second sqIDE log showed the first C++ file of a workspace taking
up to 174 ms in one frame: Code started clangd there (a fork, the client's
reader thread, its first messages, `.clang-format` read).

1. Left in the frame: once per workspace, and after a crash.
2. Started on a thread of its own; Code keeps its files without a server
   until it is ready, then gives it every C++ file kept so far.

**Pick: 2** (Jesse, 2026-12-29: "Yes, move it"). The thread holds its own
share of the start, so a restart or a closed workspace drops it without
waiting: the server it made goes when the thread ends.
`test/code_server_test.cpp` in sqIDE checks the hand-over with a stand-in
server.
