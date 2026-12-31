# memory

Memory for things that go together: `sq::Arena`, which hands out zeroed
memory by moving a pointer on and takes it all back at once; and the
scratch squared gives every frame and every model turn, `sq::scratch()`,
taken back by itself when the next one starts. `import sq.memory;`

Plan and reasons: [../../../../../../docs/plans/frame-memory.md](../../../../../../docs/plans/frame-memory.md)
and its [decision log](../../../../../../docs/plans/frame-memory-decisions.md).

| Type or function | Partition | Purpose |
|---|---|---|
| `sq::Arena` | `memory/arena.cppm` | Reserve once, grow 64 KiB at a time, hand out zeroed memory, `Scope` to take back, `reset`, `trim` |
| `sq::ArenaValue<T>` | `memory/arena.cppm` | What may go in: a type with no destructor to run |
| `sq::ArenaText` | `memory/arena_text.cppm` | Text built a piece at a time in an arena (`+=`, `format`), read as a `std::string_view` |
| `sq::scratch()` | `memory/scratch.cppm` | This thread's scratch for the turn: the frame on the UI thread, the turn on the model's |
| `sq::reset_scratch()`, `sq::trim_scratch()` | `memory/scratch.cppm` | Take a turn's back (squared calls it); give pages back (squared calls it on low memory and in the background) |
| `sq::ScratchThread` | `memory/scratch.cppm` | Scratch of its own for a thread an app makes |

## The frame's scratch

What one frame needs and the next does not goes in `sq::scratch()`, and
nothing is freed by hand: the next frame (`App::update`) takes it all back.
A model's turn is the same on the model's thread (the runner resets it
before each turn); a model on the UI thread shares the frame's.

```cpp
// In a widget's paint: the label cut to fit, made without a std::string.
const sq::Arena::Scope working = sq::scratch().scope();
std::string_view shown = sq::scratch().format( "{}…", whole.substr( 0, keep ) );
painter.draw_text( shown, x, y );

// In a model: a line formatted to send. The send copies it.
std::string_view line = sq::scratch().format( "{} hits you for {} damage.", who, damage );
static_cast<void>( telegraph.event( keys::message, line ) );
```

- `push<T>( n )`: `n` zeroed `T`s as a `std::span<T>`.
- `make<T>( args... )`: one `T`.
- `copy( text )`, `format( "...", args... )`: text as a `std::string_view`.
- `grow( span, more )`: a span made longer, in place when it was the last
  thing pushed.
- `scope()`: what is pushed while it lives is taken back when it ends. Use
  one around work that would otherwise keep its memory to the frame's end
  (a layout, a loop). Return nothing made inside one.

Text made of many parts, as a model builds what it sends, is an
`sq::ArenaText`: `+=` and `format` as on a `std::string`, and it passes where
a `std::string_view` is taken. Each piece lands after the last with no copy
while nothing else is pushed between them.

```cpp
sq::ArenaText out( sq::scratch() );
out += "#date\n";
out.format( "{}\t{}\n", game_date( turn ), turn );
put_text( telegraph, info_snapshot, out ); // the send copies it
```

Only types with nothing to destroy go in: numbers, plain structs, views and
spans. `std::string`, `std::vector` and `std::unique_ptr` are refused by the
compiler, since a reset would leak what they own.

What must outlive the frame is not scratch: keep it in the object's own
members, as before.

## An arena of your own

An `sq::Arena` is a value anyone can own for a lifetime of their own: a
level's map, a file's parse, a plugin's data. Dropping it (or `reset`) frees
everything in it at once.

```cpp
sq::Arena level;                                  // reserves on first use
std::span<Tile> tiles = level.push<Tile>( width * height );
...
level.reset();                                    // the next level reuses the pages
```

It reserves address space (64 MiB unless told) and makes pages real only as
it grows into them; `trim` gives them back. One thread uses an arena at a
time.

## Threads

`sq::scratch()` is the UI thread's and the model thread's. A thread an app
makes gets scratch of its own while a `sq::ScratchThread` it made lives,
and calls `sq::reset_scratch()` at the start of each of its turns:

```cpp
std::thread loader( [] {
    const sq::ScratchThread scratch; // this thread's own, until it ends
    for( ;; ) {
        sq::reset_scratch();
        ...
    }
} );
```

Twenty-four such threads can have one at once. Without one, a debug build stops
`sq::scratch()` on any thread but the UI's.

No `thread_local` is involved: at Android API 28, which squared's apps
target, each `thread_local` read is a function call.

## Budgets

A development build's `sq.dev` reports any frame over its budget, beside
the heap allocations it already reports: 16 ms of the frame's own work and
1 MiB of scratch, changed with `sq::dev::set_frame_budget`. The Console's
`alloc` says how much scratch frames held and how many went over
([dev.md](dev.md)).
