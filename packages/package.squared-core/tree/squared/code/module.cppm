// Every public type in sq::code: code shown (and, step by step, edited) by
// squared's own widgets, not a terminal's cells (docs/developer/code.md).
//
//   MappedText  a file's lines, however large: mapped, its lines found by a
//               thread of its own
//   EditText    a file's lines, edited: the edits laid over the mapping,
//               undo, and a save that renames over the file
//   CodeGlyphs  the monospace glyphs a view draws with (the app's font)
//   CodeView    the widget: gutter, current-line band, indent guides,
//               smooth scroll and fling

export module sq.code;

export import :code_glyphs;
export import :code_view;
export import :edit_text;
export import :mapped_text;
