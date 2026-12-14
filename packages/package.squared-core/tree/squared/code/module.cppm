// Every public type in sq::code: code shown (and, step by step, edited) by
// squared's own widgets, not a terminal's cells (docs/developer/code.md).
//
//   MappedText  a file's lines, however large: mapped, its lines found by a
//               thread of its own
//   EditText    a file's lines, edited: the edits laid over the mapping,
//               undo, and a save that renames over the file
//   lex_line    one line's keywords, types, strings, numbers, comments: the
//               colours before a language server has said
//   GitStatus   `git status` and `git log`, read from their porcelain
//   LspClient   a language server (clangd) on pipes: documents opened and
//               changed, diagnostics, completions, definitions; threads of
//               its own move and parse the bytes
//   NvimMode    Vim mode: the view's text edited by neovim over its RPC
//               channel; its lines, cursor and modes mirrored
//   CodeGlyphs  the monospace glyphs a view draws with (the app's font)
//   CodeView    the widget: gutter, current-line band, indent guides,
//               smooth scroll and fling

export module sq.code;

export import :build_problems;
export import :code_glyphs;
export import :code_view;
export import :edit_text;
export import :git;
export import :lexer;
export import :lsp_client;
export import :mapped_text;
export import :nvim_mode;
