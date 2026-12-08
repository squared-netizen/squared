# One screen for every size

A guide to the four pieces that let one layout fit a phone held upright, a
phone on its side and a tablet, without code that measures the screen:

| Piece | What it does | Reference |
|---|---|---|
| `flow` (`Flow`) | Buttons in a row that wraps to the next line when the screen is narrow | [gui.md](gui.md#containers), [layouts.md](layouts.md#a-layout-file) |
| `TextArea` | Lines of text to read or edit, its own or the app's (`TextModel`) | [gui.md](gui.md#controls) |
| `"kind": "pane"` | A layout over the screen: a side panel, a sheet, a question | [stage.md](stage.md#panes) |
| `when` | A cell's keys by the window's width class: hidden on a phone, wide on a tablet | [layouts.md](layouts.md#a-layout-file) |

The example is a notes screen: a toolbar, the note being written, and the
list of notes. On a tablet the list stands beside the note; on a phone it is
a pane the toolbar opens.

## The width classes

squared's logical units make every screen's shorter side 720, so a tablet
would read as a big phone. The classes are measured in dp instead, as
Android's window size classes are (`squared/gui/layout_class.cppm`):

| Width class | dp | Usually |
|---|---|---|
| `compact` | under 600 | a phone held upright |
| `medium` | 600 to 840 | a phone on its side, an unfolded foldable |
| `expanded` | 840 and up | a tablet, a desktop window |

The Stage works them out from the window after the safe area, and again on
every turn or resize; a layout's `when` and a widget's
`layout_class_of( *this )` read the same answer.

## The screen

`layouts/notes.json`:

```json
{
  "kind": "screen",
  "rows": [
    [ { "type": "flow", "grow_x": true, "fill_x": true, "nodes": [
          { "type": "button", "text": "New", "icon": "md-file_plus", "tap": "do notes.new" },
          { "type": "button", "text": "Save", "icon": "md-content_save", "tap": "do notes.save" },
          { "type": "button", "text": "Share", "icon": "md-share", "tap": "do notes.share" } ] },
      { "type": "button", "text": "Notes", "tap": "open notes_list",
        "when": { "expanded": { "hidden": true } } } ],
    [ { "type": "custom", "name": "note_text", "grow": true, "fill": true },
      { "type": "list", "bind": "notes", "fill_y": true,
        "row": { "type": "table", "rows": [ [
          { "type": "label", "bind": "note.title", "grow_x": true },
          { "type": "button", "text": "Open", "tap": "do note.open" } ] ] },
        "when": { "compact": { "hidden": true }, "medium": { "hidden": true },
                  "expanded": { "pad": 8 } } } ]
  ]
}
```

What each part does:

- **The toolbar is a `flow`.** It asks for one line. Laid out narrower than
  that, it wraps its buttons onto a second line and asks for the height of
  both, so the row below gets less room and nothing is cut off. No break
  points, no code: the buttons are at their preferred size wherever they
  land.
- **Notes is hidden on a tablet** (`"expanded": {"hidden": true}`): there
  the list is on screen already. A hidden cell takes no room; its row's
  other cells share it.
- **The list is hidden on a phone**, compact and medium, and padded on a
  tablet. Its cell's keys are the node's own (`fill_y`) with the class's laid
  over them: `hidden`, `grow`, `grow_x`, `grow_y`, `fill`, `fill_x`,
  `fill_y`, `pad` and `align` can change by class; `span` cannot, since the
  columns are the table's.
- **The note is a custom node**, since a layout file has no type for a
  TextArea; the app makes it (below). It grows into whatever the list does
  not take.

`when` is a cell's, so it is on a node in a table's cell. A button inside
the `flow` is not in a cell; a node that should come and go with the width
gets a cell of its own, as Notes does here.

## The pane, for the phone

`layouts/notes_list.json`:

```json
{
  "kind": "pane", "place": "left", "fit": true, "title": "Notes", "close": true,
  "rows": [
    [ { "type": "list", "bind": "notes", "grow": true,
        "row": { "type": "table", "rows": [ [
          { "type": "label", "bind": "note.title", "grow_x": true },
          { "type": "button", "text": "Open", "tap": "do note.open" } ] ] } } ]
  ]
}
```

The same list, in a pane down the left edge, as wide as it needs (`fit`),
with a title bar and a close button along its foot, in reach of a thumb.
Notes opens it (`"tap": "open notes_list"`); its close button, or back,
closes it. It is not modal: a tap on the note beside it still reaches the
note. On a tablet nothing opens it, since Notes is hidden there.

## The note: a TextArea

The custom node, registered once in `squared_main`:

```cpp
// The note being written: a TextArea of its own text. A model's change
// (another note opened) is set into it; its change goes to the model.
std::unique_ptr<sq::gui::Widget> make_note_text( sq::Stage &stage )
{
    auto area = std::make_unique<sq::gui::TextArea>();
    area->set_line_numbers( false );
    // static void note_changed( void *stage, sq::gui::TextArea &area ) noexcept
    area->set_on_change( &note_changed, &stage );
    return area;
}

app.stage.custom( "note_text", &make_note_text ); // before the screen is pushed
app.stage.push( layouts::notes );
```

A TextArea edits its own `TextBuffer`: a drag scrolls, a tap puts the caret,
a long press selects a word, keys move the caret and edit across lines,
with 256 steps of undo (`undo`, `redo`, `select_all` and `selected_text` for
a screen's own buttons). Only the lines in view are drawn, so a long note
costs no more than a short one.

To show text the app keeps and the person only reads (a build's output, a
log), give it the app's `TextModel` instead, read-only:

```cpp
class Output final : public sq::gui::TextModel {
public:
    [[nodiscard]] std::size_t line_count() const noexcept override { return lines_.size(); }
    [[nodiscard]] std::string_view line( std::size_t i ) const noexcept override { return lines_[i]; }
    [[nodiscard]] std::uint64_t version() const noexcept override { return version_; }
    void add( std::string line ) { lines_.push_back( std::move( line ) ); ++version_; }
private:
    std::vector<std::string> lines_{ "" };
    std::uint64_t version_ = 0;
};

area->set_model( &output ); // read-only; drawn again when version() moves
```

The model must outlive the area, and is read on the UI thread only: a model
fed from another thread (the Telegraph's model thread) is copied into it in
the widget's `act`.

## A widget that changes with the width

A layout's `when` covers most screens. A widget of the app's own that
changes how it lays itself out asks in its `layout`:

```cpp
void NoteView::layout( sq::gui::Painter &painter, const sq::gui::Skin &skin )
{
    const bool wide = sq::gui::layout_class_of( *this ).width == sq::gui::WidthClass::expanded;
    // wide: the list beside the note; else the note alone
    ...
}
```

`layout` runs again on a turn or a resize, so the answer is always the
window's as it is now.

## Checking it

- **Turn the phone.** Upright is compact; on its side most phones are
  medium. The toolbar wraps when its buttons do not fit on one line
  (upright, more likely); the list stays hidden on both.
- **A tablet, or a desktop window wider than 840 dp,** is expanded: Notes
  gone, the list beside the note.
- **sqIDE's GUI editor** shows a layout at a phone's size, and on its side
  (Turn), with `when` applied for the class that size is, so a layout can be
  checked turned without turning the phone.
- `audit_layout` ([gui.md](gui.md#accessibility-audit)) at each size finds a
  button squeezed under a touch's size, and Back left at the top of a phone.
- `sqgen` and `check` report a `when` on a node outside a table's cell, a
  class that does not exist, and `span` in one: a typo cannot silently do
  nothing.
