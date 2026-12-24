# code

`sq.code`: code shown by squared's own widgets instead of a terminal's cells.
It is the base of sqIDE's Code screen (the reference: *sqIDE Code Screen:
Reference*). The module comes in steps, each its own release:

1. **`CodeView`, read-only** (1.56.0): `MappedText`, the gutter, the
   current-line band, indent guides, smooth scroll and fling.
2. **Smooth pinch zoom** (1.57.0): the code scales while pinching, then is
   drawn again sharp at the new size when the pinch ends.
3. **Editing** (1.58.0): `EditText`, typing, Backspace, Enter with indent,
   undo, and a save that renames over the file.
4. **Selection and the clipboard** (1.60.0).
5. **Syntax colours** (1.61.0): a line lexer, and a code palette in the look.
6. **A language server** (1.62.0): `LspClient` (clangd), diagnostics in the
   view, and the edits that keep the server's copy in step.
7. **Vim mode** (1.63.0): `NvimMode`, the view's text edited by neovim over
   its RPC channel.
8. **A debugger:** `DapClient` (lldb-dap), on the `JsonStream` it shares
   with `LspClient`.

`import sq.code;` is not part of the umbrella. An app with a code screen links
`squared.code`, which brings in gui, font, graphics, files and app.

## MappedText

A file's lines, read-only, at any size. The file is mapped
(`files::FileHandle::map`), not read in. A `std::jthread` of the model's own
walks it with `string_view::find('\n')` and records where every 64th line
starts. Finding line *n* means going to mark *n* / 64, then past at most 63
line breaks. The line found last is cached, so a view drawing lines in order
pays for one line break per line.

- **Memory.** The marks take 8 bytes per 64 lines: a 1 GB file of 40-byte
  lines costs 3 MB. Their array is sized for the most a file of that size
  could need (n / 64 + 2) but not cleared (`make_unique_for_overwrite`), so
  the system supplies pages only as the marks reach them.
- **Threads.** The indexer writes only marks the UI has not been told of
  yet. It then publishes them with a release store of the line count, every
  4,096 lines. The UI reads that count with an acquire load. Nothing waits
  or locks. `line_count()` grows until `indexed()`; `version()` moves with
  it, so a view keyed on it draws the new lines. The destructor stops the
  thread (its stop token is checked once per batch).
- **Lines.** No line keeps its '\n', or a '\r' before it. A file ending in
  '\n' has an empty last line, as `TextBuffer` has. An empty file is one
  empty line.
- **The mapping is the file as it was opened.** Editors that save by
  renaming (nvim, most) leave the mapping as it was. A file cut short in
  place would take pages from under it, so an app opens a file that may
  change again when it changes.

## EditText

A file's lines, edited, at any size. The file stays mapped (a `MappedText`),
and the edits are laid over it:

- **Segments.** The text is a run of segments, each either some of the
  file's lines in order or some typed lines. An edit replaces the lines it
  touches with new typed ones, so it costs what those lines do, not the
  file. Typed lines go into a `std::deque` that only grows until the next
  save, so `string_view`s into it stay good while an edit runs. Lines typed straight after typed lines
  extend that segment, so typing line after line doesn't grow the run.
- **Finding a line** is a binary search of the segments' cumulative ends,
  then the file's line (from its marks) or the typed line.
- **Undo and redo** keep each edit's place, what it removed and what it
  inserted, as `TextBuffer` does. `modified()` compares the state the text
  is in (its last edit's id) with the state last saved, so undoing back to
  the saved text reads as unmodified.
- **Edits wait for the index.** Until `ready()` (every line of the file
  found), it reads as the MappedText does and edits are refused. A file
  needs a second's walk at most.
- **Saving** writes `path.sqsave` beside the file, then renames it over the
  file. A crash leaves the old file or the new, never half of one. Lines are
  joined by the ending the file's first line had (CRLF or LF).
- **After a save it reads from what it wrote.** The written file is mapped
  (`files::map_descriptor`), with the line marks noted while writing
  (`MappedText::KnownLines`, so no thread walks it again), and becomes the
  text's one segment. The typed lines and the old file are let go of, so a
  long session's edits cost nothing once saved. Undo keeps its steps: each
  holds its own text.
- **Hard links stay.** A file with more than one link is written beside,
  the text moves onto that copy first (the file changes under its old
  mapping), then the copy is written into the file in place and removed.
  That write is not all at once: a crash midway leaves the copy, and `why`
  names it.

## Editing in CodeView

`set_text(EditText*)` shows a text to edit; `set_model` stays read-only.

- **The caret** goes where a tap lands, at the nearest character's edge
  (tabs expanded). It is drawn as a bar in the style's `caret` colour, with
  anything being composed (an IME's word in progress) underlined before it.
- **Keys:**
  - the arrows (Up and Down keep the column they started from, tabs
    expanded);
  - Home (to the first non-blank, then to the start), End, Page Up and
    Page Down;
  - Tab (spaces to the next tab stop);
  - Backspace and Delete (joining lines at the ends);
  - Enter: see below.
- **Enter** keeps the line's indent. After `{`, `[`, `(` or `:` it adds one
  level (a tab when the line is indented with tabs, else `tab_width`
  spaces). Between a pair (`{|}`) it puts the closer on a line of its own.
- **Ctrl shortcuts** come through `key_text`: Ctrl+Z undoes, Ctrl+Shift+Z
  and Ctrl+Y redo, and Ctrl+S calls `set_on_save` (the app saves).
- **Every change** calls `set_on_change` (an unsaved mark, autosave).

## Selection and the clipboard

- **Holding a finger still** for half a second selects the word under it (or
  the character, outside a word) and brings up the bar. Moving the finger
  while it is still held grows the selection.
- **Handles.** Each end of a selection has a square handle under it. A finger
  down on one drags that end; the finger is kept half a line above the end,
  so it doesn't cover it.
- **The bar** (Cut, Copy, Paste, Select all) is a row of the skin's buttons,
  a child of the view. It sits above the selection's first line, or below
  its last when there is no room above, kept inside the view. It goes away
  when a finger is down and after a command.
- **Keys.** Shift with an arrow, Home, End or Page grows the selection. An
  arrow without Shift collapses it to that side. Backspace and Delete take
  it out, and typing, Enter or a paste replaces it. Ctrl+A, Ctrl+C, Ctrl+X
  and Ctrl+V do what the bar does.
- **The clipboard** is the app's (`set_clipboard`: sqIDE gives it the
  Stage's, Android's). A paste drops '\r', so CRLF text keeps the file's
  own endings when it is saved.

## Syntax colours

`lex_line(language, line, state, spans)` gives one line's colours
before a language server has said, and for files it doesn't know.

- **What it finds:** keywords, types, strings (to the same quote, past
  escaped ones; one left open ends with the line), numbers, comments, C's
  preprocessor lines, and names followed by `(` (functions).
- **Languages:** C-like (C++, C, Java, Kotlin, JavaScript, TypeScript, Rust,
  Go: near enough for colours), Lua, JSON, Python and shell.
  `language_for(path)` picks one by the extension; anything else is plain.
- **One line at a time.** `state` (a `LexState`, 8 bytes) carries what a
  line leaves open to the next: a block comment (`/* */`, Lua's `--[[ ]]`
  at any level), a C++ raw string (`R"end( )end"`, its delimiter kept as a
  length and a hash), a Lua long string (`[==[ ]==]`), Python's
  triple-quoted strings and a shell's quoted ones. A view lexes only what
  it shows. To learn what the first line in view begins inside, it keeps
  the state at every 128th line from the top (8 bytes each), lexed once
  and kept across scrolling. An edit keeps the marks above it:
  `TextModel::unchanged_lines(since)` says how many lines at the start
  are as they were (`EditText` knows it for its last 16 edits), so typing in
  view re-lexes at most 127 lines above it. A file of more than 100,000
  lines is lexed only from 200 lines above the view instead, so a jump to
  its end doesn't lex it all; a comment opened further up than that is
  missed there. clangd's colours (step 6) have no such edge.
- **Colours** are the skin's code style: keyword, type, string, number,
  comment, preprocessor, function. They come from the look's tokens, which
  a look.json sets under `"code"`. Each look's are readable (WCAG AA) on
  the surface code is drawn on: Motif's are deep and quiet on its light
  grey, the dark look's bright on its violet.

## JsonStream

The transport a language server and a debug adapter share: a program on
pipes (sq.term's `PipedProcess`), spoken to in JSON messages, each in a
`Content-Length` frame. Two threads of its own move the bytes, as
`NvimClient`'s do; the reader also frames and parses, so a large message
costs the UI thread nothing. `send` queues a framed message, `take` hands
over what has been parsed; neither waits. `stop` joins the threads and
ends the program; `let_go` only tells the threads, for a stop on another
thread. What the messages mean is the client's.

## LspClient

A language server (clangd) driven over its stdin and stdout: JSON-RPC in
`Content-Length` frames (a `JsonStream`), through sq.data's JSON.

- **Threads.** The stream's. Everything else is the UI thread's: requests
  are queued, and `poll` (each frame) handles what has come.
- **Starting.** `start` spawns the server (sq.term's `PipedProcess`) in the
  workspace's root and sends `initialize` at once. Anything sent before the
  answer waits, in order, then follows `initialized`.
- **Positions** are bytes in a line, as the views keep them. The client asks
  for UTF-8 positions (`positionEncodings`, and clangd's own
  `offsetEncoding`).
- **Documents.** `open` gives a file whole. EditText then reports every
  edit, undo and redo included, through `set_on_edit` (the range as it was
  and the new text), and the app passes each one to `change`, an
  incremental `didChange` with the document's version moved on. `saved` and
  `close` tell the rest.
- **Answers:**
  - **Diagnostics** (`publishDiagnostics`) are kept by file, and
    `diagnostics_version` moves. `diagnosed` lists the files that have
    some, for a list of every file's problems.
  - **Completions** (a list, or `{ items }`) keep each item's label (without
    clangd's leading space or bullet), what it inserts (a `textEdit`'s
    `newText` before `insertText`) and its detail, under `completed_id`, in
    the server's rank (`sortText`, stable). `filter` keeps `filterText` only
    when it is not the label (`matched` gives either). `completion_matches`
    is clangd's matching for what was typed since the list was asked for:
    the characters in order, any case, the first at the name's start.
    With `Options::snippets` on, the client says it takes snippets, and
    an item's `snippet` says its `insert` is one (clangd then sends its
    `for` loop forms, and a call's arguments as stops).
  - **A definition** (a location, a list, or links) is kept under
    `defined_id`.
  - **An outline** (`outline( path )`, `documentSymbol`) is kept under
    `outlined_id` as one list of `LspSymbol`s: each symbol, then what is
    inside it, with its `depth`, at its name (`selectionRange`). An older
    server's flat answer reads too (depth 0, the enclosing name as `detail`).
  - **A symbol search** (`find_symbols( query )`, `workspace/symbol`) is
    kept under `found_id`: each symbol's file and place (line 0 when the
    server names only the file) and the name it is inside. `symbol_kind_name`
    says a symbol's kind in a word.
  - **What the server asks** (a progress token, a configuration) is answered
    with null, so it doesn't wait.
- **In the view.** `set_diagnostics` marks each problem's line at the
  gutter's left edge, in the worst one's colour, and underlines its range.
  The style's `error`, `warning` and `note` colours come from the look's
  danger, code number and accent. A tap on a mark calls `set_on_diagnostic`
  with its line, for the app to show the messages. `caret_point` is where a
  completion list goes.
- **A debugger's marks.** `set_breakpoints` takes 0-based lines (sorted and
  made unique as they come in); each one's number is drawn on the style's
  `breakpoint` colour (the look's danger). `set_execution_line` draws the
  `execution_line` band behind the line a debugger stopped at (`no_line`:
  none). A tap in the gutter calls `set_on_gutter` with its line, unless the
  line has a problem and `set_on_diagnostic` is set: that goes first. The
  view does not move breakpoints when lines are added above them; the app
  keeps them with the code.

## Snippets

`parse_snippet` reads an LSP snippet (`for (${1:init}; ${2:cond};
${3:inc}) {\n$0\n}`) into the text it puts in and its stops: each stop's
number and bytes, visited by number with `$0` last (a snippet without one
ends at its text's end). Placeholders nest, a repeated number is mirrored
(a stop for each place), a choice puts in its first item, a variable its
default or nothing, and what is not well formed stays text. `first_line`
is what ghost text shows of a snippet.

`shape_snippet` lays a snippet's blocks out as a project formats code
(`SnippetShape`: `BraceStyle::attach` or `allman`, and one level's indent),
before it is put in: each line in a block indented a level more, an
opening brace on its own line for Allman. It works on the snippet's own
text, so its stops stay stops; braces inside a placeholder or escaped are
left alone. The editor adds the indent of the line it goes in.
`brace_style_of` reads a project's `.clang-format` for its brace style
(`BreakBeforeBraces`, else `BasedOnStyle`), a plain scan with no YAML
reader.

`CodeView::put_snippet` puts a form in where there is no key sink (no
nvim): the word typed so far replaced, each line after the first at the
caret line's indent, one undo step, its first stop selected so typing
replaces it. Alt and the ghost's key (`l`) move to the next stop, Alt and
the back key (`h`, `set_ghost_key`'s second) to the one before; the last
stop (`$0`) or Escape ends it. Its stops are `EditText` marks (`add_mark`),
places that every edit moves: a stop's start stays and its end moves on as
typing fills it. With Vim keys, nvim's own `vim.snippet` does the same.

`read_snippet_file` reads a snippet file in VS Code's format (what VS Code
and nvim's mini.snippets read): named forms, each a `prefix` (or several)
and a `body` (a string or its lines), into `SnippetForm`s, one for each
prefix. An app reads such a file once and again only when it changes, so
typing never waits on it.

## DapClient

A debug adapter (lldb-dap) driven over the same kind of stream: the Debug
Adapter Protocol's requests, responses and events, matched by `seq`.

- **Starting.** `start` spawns the adapter and sends `initialize`; its
  answer sends `launch` (the program, its arguments, environment and
  directory; the adapter gets `adapter_environment`, or this process's
  own when that is empty). When the adapter says `initialized`, every file's
  breakpoints go, then `configurationDone`, and the program runs.
  Breakpoints set later go at once; each file's are sent whole.
- **Lines** are 0 first, as the views count. The adapter is told it is 1
  first (`linesStartAt1`), and each line is turned on the way in and out.
- **A stop** (`stopped`) asks for the thread's stack (64 frames at most),
  then the innermost frame's scopes, then the locals scope's variables:
  `frames` and `locals` fill in on their own. `select_frame` asks for
  another frame's; `expand` for a variable's members, kept by reference.
  `resume`, `step_over`, `step_in` and `step_out` move on from a stop and
  forget what was shown at once; an answer for a stop that is gone is
  dropped. `version` moves whenever anything does.
- **Output** (`output` events, telemetry aside) is kept to its last 64 KB.
  `exited` gives the exit code, `terminated` ends it. A reverse request
  (`runInTerminal`) is answered as refused: none is offered.
- **Stopping.** `stop` asks for `disconnect` with the debuggee ended, then
  stops the stream; `stop_later` does that on a thread of its own.

## Vim mode

`NvimMode` is the view's `KeySink`: keys, typed text and taps go to an
embedded neovim (`nvim --embed`, sq.nvim's `NvimClient`, whose threads move
the bytes) instead of the view's own editing. nvim owns the buffer, its
modes, its undo and its writes; the view only shows them.

- **The channel.** At the start the client asks nvim for its channel id
  (`nvim_get_api_info`), then runs Lua (`telling()`) that sets up
  `nvim_buf_attach` and autocommands. These notify that channel with:
  - `sq_lines`: a buffer's changed lines, as its `on_lines` says them. The
    same lines are replaced in the EditText (`replace_lines`: no undo step,
    told to `set_on_edit` like any edit, so a language server follows). A
    file is never sent whole: both sides open it from disk, and only the
    changes cross.
  - `sq_cursor`: the cursor, the mode, and visual mode's other end. The view
    shows the selection (whole lines for `V`) and the caret's shape: a block
    in normal mode, a bar inserting, a line under replacing.
  - `sq_written`: a buffer written; the text is marked saved, and the path
    kept for `take_written`, so the app takes that file's disk stamp afresh
    (an edit undone back to the file's text is no write).
  - `sq_buffer`: another buffer shown (`:e`, a tag jump), told once the
    command that showed it is done. The app opens that file and calls
    `follow` to mirror it (`switched` gives a `Shown`: path and title).
  - A buffer with no file (a quickfix or location list, `:new`, `:enew`, a
    terminal, a folder's listing) is named `nvim://<its number>`, with a
    title ("Quickfix list", "Terminal", "[No Name]", "src/"). The app shows
    it as a tab of its own over an empty `EditText`; `follow` has nvim send
    all its lines, since there is no file to read, and its edits come as
    any buffer's. Its text is always saved: there is nothing to write it
    to. `no_file(path)` tells such a name; `show(path)` has nvim show a
    tab's buffer, file or not. `sq_gone` tells one wiped, or one left with
    `:q` (below), file or not (`take_gone`), so its tab closes;
    `close_buffers` wipes one by its name, unwritten.
  - `sq_command`: one of the app's own commands run (below).
  - `sq_folds`: the closed folds of the buffer shown, outermost only, each
    its first line and the lines after it. The view hides those and no
    others (`CodeView::tell_folds`), so `j`, `za`, `zj` and `zc` move over
    what is on screen, and a tap on a fold's marker opens it in nvim
    (`KeySink::fold_opened`, `:foldopen`). nvim looks for them in full only
    after a `z` or `:` key, an edit with folds that are not manual, another
    buffer or window, or a fold option set; otherwise it checks only those
    it told, so a key costs nothing when there are none.
- **Depth as folds.** The view's depth (`set_depth`) becomes nvim's: the runs
  it would hide (`depth_folds`) are made manual folds of the line above and
  the run, closed, in place of the window's others (`zE`), when the depth
  changes or another buffer is shown at a depth. All lines removes them.
- **The command line.** An app's command line is nvim's own, so one set of
  names works everywhere. `complete(line)` asks what an Ex line completes
  to, as Tab would complete it (`getcompletion(line, 'cmdline')`); the
  answer comes to `answer` as an array of strings, and `completed_line`
  puts one into the line in place of the part it completes. `run(line)`
  types the line after ':' in Normal mode, so its messages show and it goes
  into the history. `define_commands(commands)` makes the app's commands Ex
  commands (`:SqBuild`): run in nvim, each is told back for
  `take_commands` as its name and its arguments. An `NvimCommand` that
  takes arguments (`:SqRefactor module old new`) completes its first from
  the list it was given and the rest as file names, in the command line
  and in the Commands sheet alike. They are kept and given again to an nvim
  started anew. `evaluate(code, arguments)` runs Lua with arguments as its `...`.
- **Buffers not shown.** `sq_lines` and `sq_written` for another buffer
  (`:wall`, `:bufdo`, a rename across files) go to the text the app's
  `set_text_for` finds for that file, asked as each one comes, so no
  pointer is kept for a file the app has closed. Every open file stays as
  nvim has it, and `:wall` marks each one saved.
- **Closing and moving.** `close_buffers(paths, save)` wipes the buffers of
  files the app closed, so one opened again is the disk's and a closed one
  holds no memory. With `save` each buffer with edits is written first; one
  that cannot be (a folder gone) stays, told as `Not saved: name: E…` once
  the answer has gone (an error written during a request would hold nvim at
  a press-Enter prompt), and `answer` lists the paths that stayed.
  `rename_buffers(from, to)` follows a file or folder moved on the disk: each
  buffer becomes the new file's, its edits kept. Only renaming the buffer
  would leave `:w` refusing (E13, the file is another).
- **The screen.** nvim's screen is the view's: each `poll` sizes the UI
  to the rows and columns the view shows (`rows_shown`, `columns_shown`),
  so page keys (`Ctrl-F`, `H`, `zt`) move by what is on the glass. There
  are no splits: each buffer is a tab of the app's, so a window opened
  (`:help`, `:split`, `:copen`, `:pedit`, `:new`, `:ball`, an entry opened
  from a quickfix list) has the screen alone once its command is done, the
  others hidden with their buffers kept (`WinNew`; `hidden`,
  `winminheight=0`, `laststatus=0`, no tab line). Floating windows are no
  splits and stay. `:q` in that one window, with another buffer to show,
  shows it and tells the buffer left gone, so its tab closes and nvim stays,
  as `:q` in a split did (`QuitPre`); a buffer with unsaved changes is left
  to nvim's E37. `sq_cursor` also tells nvim's top line, and the
  view shows that line at its top (`show_top_line`). A touch scroll goes
  the other way: once the finger is up and the fling has stopped, nvim's
  top line becomes the view's, the cursor kept inside it as `scrolloff`
  keeps it. `follow` asks nvim to tell its cursor and top again, so a tab
  switch doesn't push a stale scroll.
- **The rest.** The UI is attached with `ext_cmdline`, `ext_messages` and
  `ext_popupmenu`, so `grid()` has the command line, the messages and the
  completion menu for the app to draw. Its cells are not drawn, so the
  grid keeps none (`keep_cells(false)`): resizing it costs nothing.
- **Output.** What a command prints in more than a line (`:ls`,
  `:registers`, `:messages`, `:!make`, an error with its traceback) is kept
  whole as `output()` (`output_version()` moves on), for the app to show
  as the status line cannot. nvim's press-Enter prompt after it is
  answered with `<Esc>`, which moves nothing, so nvim never waits on a key
  the app doesn't know it wants.
- **Every command.** `nvim_mode_test` types about ninety Ex commands of each
  kind on a 20-row view (windows, tabs, lists, netrw, terminal, help, `:!`)
  and checks that none fails, none leaves nvim waiting, and one window
  takes the room.
- **Taps and links.** A tap sets nvim's cursor. In help, a tap on a link
  (`|tag|`, or an `'option'` nvim has) follows it as `Ctrl-]` does there,
  so `Ctrl-T` and `Ctrl-O` come back. By keys, the key row's Ctrl with `]`,
  `t`, `o` or `i` sends `<C-]>`, `<C-t>`, `<C-o>` and `<C-i>`. A tag not
  found is told after the tap's notification has gone. In a quickfix or
  location list, a tap opens the entry tapped, as Enter does there. The
  soft keyboard comes with a tap only on a buffer that is typed into
  (`keyboard_on_tap`: 'modifiable', or a terminal), never on help or a
  list, so following a link brings none.
- **Save.** `save()` writes the shown buffer when it has edits; one with no
  file yet asks for a path on nvim's command line and is written there
  (`:saveas`).
- **Cut.** The view's cut puts the selection (visual mode's) on the
  clipboard, then asks the sink's `cut`: nvim's own delete (`gvd` from normal
  mode), so the text goes into its registers and one undo brings it back.
- **Swappable.** Another editor, or one an app writes, is another
  `KeySink` with its own channel; the view doesn't know which it has.

## CodeGlyphs

The glyphs a view draws with: an interface, so the font is the app's.
sqIDE's is JetBrains Mono, shared with its terminal (sqterm's `Glyphs`); later
it comes from the look. A view calls `prepare(pixels)` at its size in the
window's pixels, looks up every glyph in view, calls `upload()`, then draws
from `texture()`. If `generation()` moves during the look-ups (the atlas
started again), it looks them up again; this is the terminal's two-pass
paint.

## FontGlyphs

`FontGlyphs( files, {regular, bold, symbols} )` is a `CodeGlyphs` from the
app's own font files (1.68.0): the regular face (needed), bold and a symbols
face if given, then the platform's fallbacks, each mapped from the app's
internal files, never read into memory. Glyphs go into one 1024 x 1024
coverage atlas as they first appear and the texture takes only the
rectangle that changed. `restore` is the Stage's surface hook;
`forget_texture` when the activity's context goes. It is sqterm's glyphs,
moved into squared (`docs/design/cell-view.md` at the repository's root).

## Cells: paint_cells and CellView

A grid of character cells (`sq::term::Cell`: a tui program's `Screen`, a
terminal's, nvim's grid) is given as `CellRows` (columns, rows, and a
function from a row to its cells, so nothing is copied).
`prepare_cells( glyphs, rows )` puts every glyph it shows in the atlas and
uploads it; `paint_cells( painter, glyphs, rows, place, cursor )` paints
backgrounds a run of one colour at a time, then the glyphs, then underlines
and lines through, then a bar cursor (a block cursor is its cell inverted).
Both are sqterm's cell painter (2026-12-08), moved here.

`CellView` is the widget: `set_glyphs( glyphs, pixels_per_unit )`,
`set_font_size( units )` (6 to 72), `set_rows( rows )` and `set_cursor`.
Its cell is the font's metrics at `round(units x pixels_per_unit)` pixels,
divided by the density, so its text follows the UI's zoom as every widget's
does. `columns_that_fit()` and `rows_that_fit()` say how large a screen the
app should draw for it. A pinch draws it bigger or smaller from the glyphs it
has while the fingers move, then makes the font at the new size when they
lift and tells `set_on_zoom`. Colours a cell leaves to the default, and the
cursor, are the look's code style's (`background`, `text`, `caret`).
`cell_view_test` holds it to all of this.

## CodeView

- **Sizes.** `set_font_size(units)` with `set_glyphs(glyphs,
  pixels_per_unit)`: the glyphs are prepared at
  `round(units × pixels_per_unit)` pixels. The cell is the font's metrics
  divided by the density, in logical units.
- **Drawing.** Only the lines in view are looked at. Each line is walked
  only as far as the view's right edge. A line that goes on past it counts
  as wide as its bytes for scrolling, rather than being walked to its end.
  Tabs go to the next multiple of `tab_width` (4). A wide character (CJK,
  most emoji) takes two cells and a combining mark none, by the terminal's
  own table (`sq::term::detail::char_width`), so the caret, a tap and the
  wrap agree with what sqterm shows. A combining mark is not drawn, as in
  the terminal. A bad UTF-8 byte is drawn as U+FFFD. A glyph wider than its
  cells is drawn smaller, about the same middle, as the terminal does.
- **The gutter** is as wide as the line count's digits (three at least) plus
  a cell either side. It stays put when the view scrolls across. The current
  line's number is drawn in `current_number`, the rest in `line_number`.
- **Indent guides.** A one-pixel rule at each `tab_width` column within a
  line's leading blanks. A blank line takes the guides of the line above
  it, so a block's rule doesn't break at an empty line.
- **Touch.** A drag scrolls pixel by pixel. On release, the speed over the
  drag's last 0.1 s (on the view's own clock, advanced by `act`) carries on
  as a fling that slows by a factor of e every 0.325 s. It stops below
  20 units a second or at either end. A finger down stops a fling. A tap
  makes its line current. The soft keyboard comes with a tap on the text
  of a view that is edited, never with a finger down, a scroll, a fling, a
  long press or a tap in the gutter (`keyboard_on_focus` is false; a key
  sink's `keyboard_on_tap` can say no, as on a link). Up, Down, Page Up and Page Down move the current
  line, and the view follows.
- **Scrolling** goes as far as the last line at the top, and across as far
  as the widest line drawn yet.
- **Colours** are all the skin's `gui::CodeStyle` (`skin.code_style(name)`):
  background, text, gutter, line_number, current_number, current_line,
  indent_guide, selection and caret. `apply_tokens` makes them from the
  look: on the background, the current line a 6% band of the text's
  colour, the guides 10%.

## Pinch zoom

A pinch over the view is the view's (`pinch` returns true at `begin`), so the
interface isn't zoomed under it.

- **While the fingers move**, the code is drawn at `zoom` times its size from
  the glyphs it already has. The cell and the gutter grow by `zoom`, and each
  glyph is drawn at `pixels_per_unit / zoom`. No new font is made until the
  fingers lift, so it follows them every frame.
- **It zooms about the fingers.** The code under their middle at `begin`
  (a column and a line, fractions kept) is scrolled to stay under their
  middle as it moves.
- **When the fingers lift**, `font_size` becomes `font_size × zoom` (kept
  within 6 to 72 units). The glyphs are prepared again at that size, so the
  code ends sharp. The next layout puts the same place back under the
  fingers, and `set_on_zoom` tells the app the size, for it to keep (sqIDE
  keeps one for each workspace).

## Build problems

`build_problem(line)` reads one line of a build's output as a `BuildProblem`
(path, line, column, severity, message), and `build_problems(output)` reads
every line of it. sqIDE's Problems list and sqterm can share it.

- **What it reads:** clang's `path:line:col: error: text`, with
  `fatal error`, `warning` and `note` (severity 1, 1, 2 and 3, as LSP counts
  them). The column, or both numbers, may be missing.
- **Colours** (`ESC[...m`) are dropped first, so coloured output reads the
  same.
- **Paths with a colon** read right: the numbers are taken from the end.
- **A tool's own problem**, like `ld.lld: error: undefined symbol`, has an
  empty path, so the app shows it without a place to open.
- **Anything else** (a compile command, a progress line, a blank) is
  `nullopt`, and `\r` line ends are stripped.

## Git

`sq.code` reads what git says for programs, so an app shows a repository
without a git library. The app runs git with `sq::term::run_to_end` (on a
model's thread) and gives the output here.

- **Status:** `git_status_arguments` (`status --porcelain=v2 --branch -z`)
  and `read_git_status`: the branch (empty when detached), its upstream,
  how far ahead and behind, the HEAD commit, and each path's `GitChange`
  (git's index and work-tree letters, renamed with its old path, unmerged,
  untracked). A record it does not know is skipped.
- **Log:** `git_log_format` (hash, short hash, author, time, subject, unit-
  and record-separated) and `read_git_log`.
- **Diffs** are coloured by the lexer (`Language::diff`, `.diff` and
  `.patch`): headers as types, hunk places as keywords, added lines as
  strings, removed ones as preprocessor lines, so every look already has
  their colours.

## Tests

`code/test/nvim_mode_test.cpp`, against a real `nvim --embed --clean`
(skipped when there is no nvim on PATH):

- `dd` and an insert mirrored, with the caret's shape following the mode;
- visual mode's selection, then Escape clearing it;
- a tap moving nvim's cursor;
- `u` mirrored;
- `:w` writing the file and marking the text saved;
- Cut over a two-byte character: on the clipboard, out by nvim's delete, back with `u`;
- writes told to `take_written`, an undo being none;
- a file moved: its edit kept, `:w` writing the new file;
- a close that saves: the file written and wiped; one that cannot be written
  stays, told, with no press-Enter prompt; a close without saving wipes it;
- nvim left alone: the grid's command line, messages, menu and tab versions,
  the mode and both texts' versions stay put, so an app that rebuilds its
  status line or lists only when they move does no work while idle.

`code/test/code_test.cpp`:

- **Git:** a status with every kind of change, a fresh repository's, a
  log; a diff's lines coloured.
- **Build output:** clang's lines, coloured, fatal and note; a path with
  colons; ld.lld; lines that are not problems.
- **EditText:** each edit told (an insert, its undo), lines put in and taken
  out across the file's lines, undo
  back to unmodified, redo, typing that keeps one segment, a save that keeps
  CRLF.
- **lex_line:** a C++ line of every kind, a preprocessor line, a block
  comment across three lines, Lua's comments, JSON, plain text,
  `language_for`, and what runs on across lines: raw strings with and
  without a delimiter, Lua's long strings and comments at two levels,
  Python's triple quotes, a shell's quotes with an escaped one.
- **LspClient:** frames whole and partial, URIs both ways, diagnostics,
  completions (in `sortText`'s rank, `filterText` kept, `completion_matches`),
  a definition, an outline (nested and flat) and a symbol
  search handled, and a server on pipes (`sh`
  printing an `initialize` answer and diagnostics) read and made ready.
- **DapClient:** breakpoints kept until `initialized`, then verified and
  moved; a stop's stack, scopes and locals asked for in turn; a member
  list; a step that forgets the stop and drops a late answer; a refusal;
  output, telemetry dropped; the exit code and the end; a reverse request
  refused. `dap_test` then runs the same against a real lldb-dap (skipped
  without one, as `nvim_mode_test` is without nvim): `dap_debuggee`
  stopped in `add`, its locals, a step over, a step out to `main`, then
  its exit code.
- **MappedText:** an empty file, CRLF, a last line with and without '\n',
  10,000 lines read from their marks forwards and back, the longest line.
- **CodeView,** on a fake font 8 × 16 at density 2:
  - the size asked for;
  - the gutter's width;
  - exactly the glyphs of the 42 lines in view drawn;
  - wide characters: two cells for one in CJK, none for a combining mark,
    for the caret's point, a tap and the glyphs drawn;
  - a drag's scroll;
  - a fling that slows and stops;
  - a tap's current line;
  - Page Down;
  - the scroll's end;
  - a pinch: drawn 1.5 times bigger from the same glyphs, the line under the
    fingers kept under them, the font made again at twice the size when it
    ends, the new size told, and no bigger than the most;
  - the soft keyboard: none from a finger down or a scroll, one from a
    tap, none from a tap that a key sink says brings none;
  - editing: a tap's caret, typing, Backspace, Enter after `{` between
    braces and on a tab-indented line, Up across a tab, Home, Backspace
    joining lines, Ctrl+Z, Ctrl+S;
  - selection: a held finger's word and the bar, Copy, Shift+Right and Left,
    typing over a selection, Cut, a CRLF paste, undo, a handle dragged,
    Select all;
  - colours: a C++ line drawn in the function and text colours, and not the
    string colour;
  - a comment opened 870 lines above the view: the lines in view drawn in
    it, as near the top, after an edit in view too, and back to code once
    it's closed above the view; `unchanged_lines` after an edit;
  - a diagnostic's gutter mark tapped.
