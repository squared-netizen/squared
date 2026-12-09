# code

`sq.code`: code shown by squared's own widgets instead of a terminal's cells.
It is the base of sqIDE's Code screen (the reference: *sqIDE Code Screen:
Reference*). The module comes in steps, each its own release:

1. **`CodeView`, read-only** (1.56.0): `MappedText`, the gutter, the
   current-line band, indent guides, smooth scroll and fling.
2. **Smooth pinch zoom** (1.57.0): the code scales while pinching, then is
   drawn again sharp at the new size when the pinch ends.
3. Editing: typing, Backspace, Enter with indent, undo and save.
4. Then selection and the clipboard, syntax colours, clangd, and Vim mode
   (the view's buffer driven by an embedded neovim over its RPC channel).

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

## CodeGlyphs

The glyphs a view draws with: an interface, so the font is the app's.
sqIDE's is JetBrains Mono, shared with its terminal (sqterm's `Glyphs`); later
it comes from the look. A view calls `prepare(pixels)` at its size in the
window's pixels, looks up every glyph in view, calls `upload()`, then draws
from `texture()`. If `generation()` moves during the look-ups (the atlas
started again), it looks them up again; this is the terminal's two-pass
paint.

## CodeView

- **Sizes.** `set_font_size(units)` with `set_glyphs(glyphs,
  pixels_per_unit)`: the glyphs are prepared at
  `round(units × pixels_per_unit)` pixels. The cell is the font's metrics
  divided by the density, in logical units.
- **Drawing.** Only the lines in view are looked at. Each line is walked
  only as far as the view's right edge. A line that goes on past it counts
  as wide as its bytes for scrolling, rather than being walked to its end.
  Tabs go to the next multiple of `tab_width` (4). A bad UTF-8 byte is
  drawn as U+FFFD. A glyph wider than its cell is drawn smaller, about the
  same middle, as the terminal does.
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
  makes its line current. Up, Down, Page Up and Page Down move the current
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

## Tests

`code/test/code_test.cpp`:

- **MappedText:** an empty file, CRLF, a last line with and without '\n',
  10,000 lines read from their marks forwards and back, the longest line.
- **CodeView,** on a fake font 8 × 16 at density 2:
  - the size asked for;
  - the gutter's width;
  - exactly the glyphs of the 42 lines in view drawn;
  - a drag's scroll;
  - a fling that slows and stops;
  - a tap's current line;
  - Page Down;
  - the scroll's end;
  - a pinch: drawn 1.5 times bigger from the same glyphs, the line under the
    fingers kept under them, the font made again at twice the size when it
    ends, the new size told, and no bigger than the most.
