# A cell view for character screens (plan)

Written 2026-12-24 for sqgame's in-app console.

## Why

Jesse, 2026-12-23, after playing sqgame's debug build on his phone: "I cant
see the damn terminal becuase the text doesnt zoom like other squared
widgets. So we should roll our own in app console out of squared tui."

squared's Console (`sq.console`) is the escape hatch: it draws 8x8 glyphs
from its own texture, after the frame and outside the gui, so that it works
when everything else is broken. That is why it ignores the UI's zoom and the
look. A console that is part of the app's UI wants the opposite: a widget,
drawn with the app's font at the UI's zoom, pinch to zoom, select and copy.

A tui program (`sq.tui`, package.squared-tui) draws into a `Screen` of
`sq::term::Cell`s, the same cells sqterm's emulator holds. What squared
lacks is a gui widget that shows a grid of those cells. sqterm has one, in
its own repository: `Glyphs` (a monospace font in a glyph atlas,
`glyphs.cpp`), `paint_cells` (`cell_painter.cpp`), and `TerminalView`. The
first two are general; this plan moves them into squared, so sqterm, sqIDE
and sqgame share them.

## What others do

- **sqterm** (ours): JetBrains Mono NL, regular and bold, mapped from the
  APK; Nerd Fonts symbols next; Android's fonts for the rest. Glyphs drawn
  into one 1024x1024 coverage atlas as they first appear, the texture taking
  only the rectangle that changed; backgrounds a run at a time, then glyphs,
  then underlines, then a bar cursor.
- **Termux, xterm.js, Alacritty**: the same shape: a glyph atlas, a cell
  grid, pinch or Ctrl+wheel to change the font size, the grid's columns and
  rows following the widget's size.
- **squared's CodeView** (`sq.code`): draws code from a `CodeGlyphs`
  interface (`prepare`, `glyph`, `upload`, `texture`, `generation`), with a
  pinch that scales the font. squared has no implementation of that
  interface of its own yet; sqterm's `Glyphs` is one in all but name.

## The plan

In `sq.code` (it already has gui, font, graphics, files and term):

1. **`FontGlyphs`**, a `CodeGlyphs` from fonts the app names: regular, bold
   (optional), symbols (optional), then the platform's fallbacks; mapped
   from the app's files, never read into memory. sqterm's `Glyphs`, with
   the paths as arguments and its texture recovery kept.
2. **`paint_cells`** and its small types (`CellRows`, `CellCursor`,
   `CellPlace`): sqterm's painter, taking any `CodeGlyphs`.
3. **`CellView`**, a widget: it shows a grid of cells (`CellRows`, given by
   the app: a `sq::tui::Screen`, a terminal's screen, nvim's grid), at a
   `font_size` in logical units at the window's density, so it follows the
   UI's zoom like every widget; a pinch scales it (`set_on_zoom` tells the
   app the new size to keep); `columns_that_fit()` and `rows_that_fit()` say
   how big a screen the app should draw. Colours come from the look's code
   style (background, text, caret).
4. **Tests** in `code/test`, with a fake `CodeGlyphs` as `code_test` has:
   the fit, the zoom, what is painted where, and the cursor.
5. **sqgame** (its own PR): a console screen that draws its scrollback and
   input line into a `sq::tui::Screen` and shows it in a `CellView`; the
   same commands; the bridge (`sqmake console`) untouched. The font, JetBrains
   Mono NL (SIL OFL 1.1, as sqterm ships it), goes in sqgame's assets with
   its licence.

Scrolling (2026-12-24, Jesse: "I cant scroll on the console... no text in
the game may be unreadable"): a finger dragged up or down the view is
reported to the app in whole rows (`set_on_scroll`), positive when the
finger goes down, toward older lines; the app keeps its lines and draws its
screen from further back. A view with no `set_on_scroll` leaves drags to
the widgets around it, as before.

Selection and Copy (a hold, as `SelectableText`) come with the next step,
once the view draws; sqterm and sqIDE move onto these pieces in their own
repositories when Jesse wants that.

## Open points for Jesse

- Fonts are the app's (this plan): squared ships no monospace font in its
  looks today. If he'd rather squared carry JetBrains Mono in a look so
  every app has one, that is a later, separate change.
