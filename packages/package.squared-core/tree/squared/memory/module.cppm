// sq.memory: memory for things that go together, the one way: an Arena,
// which hands out zeroed memory by moving a pointer on and takes it all
// back at once; ArenaText, text built a piece at a time in one; and the
// scratch squared gives each turn of the UI thread (a frame) and of the
// model's (a turn), `sq::scratch()`, taken back when the next begins
// (docs/plans/frame-memory.md).

export module sq.memory;

export import :arena;
export import :arena_text;
export import :scratch;
