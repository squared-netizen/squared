// Every public type in sq::code: code shown (and, step by step, edited) by
// squared's own widgets, not a terminal's cells (docs/developer/code.md).
//
//   MappedText  a file's lines, however large: mapped, its lines found by a
//               thread of its own
//   EditText    a file's lines, edited: the edits laid over the mapping,
//               undo, and a save that renames over the file
//   lex_line    one line's keywords, types, strings, numbers, comments: the
//               colours before a language server has said
//   line_depths how deep each line is (braces, or indent): what a view
//               shown down to a depth hides
//   GitStatus   `git status` and `git log`, read from their porcelain
//   JsonStream  a program spoken to in Content-Length JSON frames on pipes:
//               the transport LspClient and DapClient share; threads of its
//               own move and parse the bytes
//   LspClient   a language server (clangd): documents opened and changed,
//               diagnostics, completions, definitions, symbols
//   Snippet     an LSP snippet read into its text and stops; shape_snippet
//               lays its blocks out as a project's style has them
//   DapClient   a debug adapter (lldb-dap): a program launched, breakpoints,
//               steps, the stopped thread's frames and locals
//   NvimMode    Vim mode: the view's text edited by neovim over its RPC
//               channel; its lines, cursor and modes mirrored
//   CodeGlyphs  the monospace glyphs a view draws with (the app's font)
//   CodeView    the widget: gutter, current-line band, indent guides,
//               smooth scroll and fling

export module sq.code;

export import :build_problems;
export import :code_glyphs;
export import :code_view;
export import :dap_client;
export import :edit_text;
export import :git;
export import :json_stream;
export import :lexer;
export import :line_depths;
export import :lsp_client;
export import :mapped_text;
export import :nvim_mode;
export import :snippet;
