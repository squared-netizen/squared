# gui

The libGDX-flavoured widget set and skinning, on top of the scene graph they're built from: `Actor`, `Group`, `Widget` and input routing. `sq::Stage` holds the widgets of an app's screens and panes ([stage.md](stage.md)); the host types under it are internal since 7.7 ([Panes and the host](#panes-and-the-host)).

`import sq.gui;` gives every type here, and the `sq::graphics` and `sq::app` types the widgets' interfaces name. Each type is written in a file of its own, a partition of the module: the ones at the module root (`squared/gui/*.cppm`) are the everyday ones, those under `squared/gui/src/` the supporting types they are made of. See [include-layout.md](include-layout.md).

Developer counterpart: [../developer/gui.md](../developer/gui.md)

Screens and panes as data &mdash; the node table, writing one from C++, layout files and `names.json` compiled by `sqgen`, and building widgets from it &mdash; are on their own page: [layouts.md](layouts.md).

## Scene graph

| Type | Header | Purpose |
|---|---|---|
| `Actor` | `squared/gui/actor.cppm` | Base node with parent-relative bounds and frame traversal |
| `Group` | `squared/gui/group.cppm` | Actor that owns children in deterministic insertion order |
| `ActorInterfaceId` | `squared/gui/src/actor_interface_id.cppm` | Stable identifier for one layer's Actor-derived interface |

**What you subclass is `Widget`**: a custom node (`app.stage.custom( "minimap",
make )`) is one. `Actor` (position, size, parent, input listeners) and `Group`
(children) are its bases, kept apart because a widget's children are actors
of any kind; an app does not make an `Actor` or a `Group` of its own (decided
in 7.7).

## Input routing

| Type | Header | Purpose |
|---|---|---|
| `InputEvent` | `squared/gui/src/input_event.cppm` | Mutable event routed along the widget tree, root to target and back |
| `InputType` | `squared/gui/src/input_type.cppm` | Event kind carried by one InputEvent |
| `InputPhase` | `squared/gui/src/input_phase.cppm` | Dispatch phase of an event: capture, target, bubble |
| `InputListener` | `squared/gui/src/input_listener.cppm` | Callback invoked for each phase during input dispatch |
| `InputListenerId` | `squared/gui/src/input_listener_id.cppm` | Stable actor-local listener identifier; insertions increase it |

Keys, modifiers and navigation are `sq::app` types, shared with the platform
layer: `app::Key`, `app::KeyModifiers` and `app::Navigation`
([app.md](app.md#keys-modifiers-and-navigation)). `InputEvent` carries them
as they arrived, and `squared/gui/input.cppm` and `module.cppm` include them.

## Geometry

| Type | Header | Purpose |
|---|---|---|
| `Size` | `squared/gui/src/size.cppm` | Two-dimensional extent in logical units |
| `Rectangle` | `squared/gui/src/rectangle.cppm` | Axis-aligned rectangle in logical units |
| `Insets` | `squared/gui/src/insets.cppm` | Insets from the edges of a rectangle, in logical units |
| `SizeHints` | `squared/gui/src/size_hints.cppm` | Proposed minimum, preferred, and maximum sizes for one widget |

## Drawing boundary

| Type | Header | Purpose |
|---|---|---|
| `Painter` | `squared/gui/src/painter.cppm` | Portable drawing boundary, implemented over `sq::graphics` by `BatchPainter` |
| `Drawable` | `squared/gui/src/drawable.cppm` | Skin image abstraction; it never exposes SDL or another backend type |
| `DrawablePtr` | `squared/gui/src/drawable_ptr.cppm` | Shared ownership of an immutable drawable |
| `ColorDrawable` | `squared/gui/src/color_drawable.cppm` | Drawable that paints a flat, optionally inset color |
| `RegionDrawable` | `squared/gui/src/region_drawable.cppm` | Drawable that samples one texture region |
| `NinePatchSplits` | `squared/gui/src/nine_patch_splits.cppm` | Scissor amounts used by nine-patch scaling |
| `NinePatchDrawable` | `squared/gui/src/nine_patch_drawable.cppm` | Scalable drawable that preserves corners and stretches edges and center |
| `BatchPainter` | `squared/gui/batch_painter.cppm` | The `Painter` that draws widgets through a `graphics::SpriteBatch` |
| `ScaledPainter` | `squared/gui/scaled_painter.cppm` | A `Painter` that draws through another, moved and scaled: text measured unscaled, drawn scaled |
| `TextReader` | `squared/gui/text_reader.cppm` | A `Painter` that draws nothing and keeps the words that would show, and where: what a test reads the screen with (`Stage::texts()`, the Console's `screens read`) |

`paint_tree( actor, painter, skin, x, y )` paints an actor and what is in it
as the Ui does: what a widget keeping widgets outside the tree paints them
with, through a `ScaledPainter` of its own (`LayoutView`'s camera).
`Painter::default_font()` names the font text without one is drawn in, so a
painter wrapping another can draw it.

## Fonts

| Type | Header | Purpose |
|---|---|---|
| `FontResource` | `squared/gui/src/font_resource.cppm` | Immutable portable bitmap-font resource selected by GUI styles |
| `FontPtr` | `squared/gui/src/font_ptr.cppm` | Immutable shared ownership of one GUI font resource |

## Styles

| Type | Header | Purpose |
|---|---|---|
| `PanelStyle` | `squared/gui/src/panel_style.cppm` | Style data for a Panel widget |
| `LabelStyle` | `squared/gui/src/label_style.cppm` | Style data for a Label widget |
| `ButtonStyle` | `squared/gui/src/button_style.cppm` | Style data for a Button widget |
| `TextFieldStyle` | `squared/gui/src/text_field_style.cppm` | Style data for a TextField widget |
| `CheckBoxStyle` | `squared/gui/src/check_box_style.cppm` | Style data for a CheckBox widget |
| `SliderStyle` | `squared/gui/src/slider_style.cppm` | Style data for a Slider widget |
| `ProgressBarStyle` | `squared/gui/src/progress_bar_style.cppm` | Style data for a non-interactive ProgressBar widget |
| `ChoiceStyle` | `squared/gui/src/choice_style.cppm` | Style data for a Choice: its closed box (normal, open, disabled), the list it opens, the chosen and the highlighted item, the arrow (1.10.0) |
| `NumberFieldStyle` | `squared/gui/src/number_field_style.cppm` | Style data for a NumberField: the value's box (normal, active, disabled), − and + (normal, pressed), the text and the caret (1.11.0) |
| `HelpMarkerStyle` | `squared/gui/src/help_marker_style.cppm` | Style data for a HelpMarker: its "?" (normal, open), and the card it opens (1.13.0) |
| `TabbedPaneStyle` | `squared/gui/src/tabbed_pane_style.cppm` | Style data for a TabbedPane: its strip, a tab (normal, shown, held), the titles' colours, the strip's height (1.16.0); `drawn_height`, `indicator`, `hide_single` (1.19.0) |
| `WindowStyle` | `squared/gui/src/window_style.cppm` | Style data for a pane's frame: its background, insets and the dim behind a modal one (a skin's `Window$WindowStyle`) |
| `Skin` | `squared/gui/skin.cppm` | Named, reusable skin resources and widget styles |

## Input

| Type | Header | Purpose |
|---|---|---|
| `PointerAction` | `squared/gui/src/pointer_action.cppm` | Pointer action delivered to widgets |
| `PointerEvent` | `squared/gui/src/pointer_event.cppm` | Portable pointer event payload in widget-local logical units |
| `PinchPhase` | `squared/gui/src/pinch_event.cppm` | Where a two-finger pinch is: `begin`, `change`, `end` |
| `PinchEvent` | `squared/gui/src/pinch_event.cppm` | A pinch offered to a widget: its phase, its scale, its middle in widget-local units |

A widget of your own takes keys by overriding `key_down`, with the `sq::app`
types:

```cpp
bool key_down(sq::app::Key key, sq::app::KeyModifiers held) override
{
    if (key != sq::app::Key::enter || held.any()) return false;
    activate();
    return true;
}
```

**What a key types with Ctrl, Alt or Meta held** goes to `key_text`, not
`text_input` (12.3d): Ctrl-C arrives as `key_text( "c", {.control = true} )`.
A text field leaves it (the default returns false), as a desktop's does; a
terminal turns it into a control character (`sq::term::key_text_bytes`).
Shift alone is typing, and goes to `text_input`.

```cpp
bool key_text(std::string_view text, sq::app::KeyModifiers held) override
{
    if (!held.control || text != "s") return false;
    save();
    return true;
}
```

### Pinch

A two-finger pinch zooms the whole UI in every squared app
([stage.md](stage.md#zoom-the-pinch)). A widget that has a better use for it
(a terminal's font, a map's view, an image) takes it by overriding
`pinch`. As the second finger lands, the widget under the fingers' middle is
offered `begin`, then its parents, until one returns true; that one gets the
`change`s and the `end`, and the UI does not zoom. `scale` is the fingers'
distance over what it was as they started to move (1 at `begin`, 2 with them
twice as far apart; `end` carries the last). The first finger's press was
cancelled before `begin` (`PointerAction::cancel`), and neither finger
reaches `pointer_event` until both are up. The return value after `begin`
is ignored.

```cpp
bool pinch(const sq::gui::PinchEvent& event) override
{
    if (event.phase == sq::gui::PinchPhase::begin) start_ = zoom_;
    else zoom_ = std::clamp(start_ * event.scale, 0.5F, 4.0F);
    return true;  // mine: the UI stays as it is
}
```

A widget that leaves it (the default, false) changes nothing: the UI zooms
over it as over anything else.

A widget whose fingers are each its own (two joysticks, two pads held at
once) says so where a finger is down: `keeps_fingers( x, y )` true there,
and a second finger is a press of its own (`pointer_event`, its own
`pointer_id`), not a pinch; the first is not cancelled. The Ui asks the
widget under the first finger, then its parents.

### A drag that scrolls

A finger that goes down on a button in a `ScrollPane` or a `List` and moves
more than `drag_slop` (8 units, `Widget::touch_slop`) along the way it scrolls scrolls
it, and the button is sent `PointerAction::cancel`: it lets go, unclicked,
wherever the finger is lifted. A tap, a finger that moves less, is the
button's as before. A widget of your own needs nothing for this, if it lets
go on a cancel as the framework's do.

A pane scrolls up and down until told otherwise:

```cpp
auto strip = std::make_unique<sq::gui::ScrollPane>();
strip->set_axes(sq::gui::ScrollAxes::horizontal);  // or ScrollAxes::both
```

A pane in a pane works as on a phone: each takes the drags its own way (a
row of cards across, in a page up and down), and a pane that has scrolled
as far as it goes passes the rest of the drag to the one around it.

A container of your own that scrolls (or drags what is in it) takes a
finger the same way, by overriding `intercept_pointer`: it is shown each
pointer event on its way to a widget inside it, before that widget, and
true takes the rest of that pointer, to its `pointer_event`.

```cpp
bool intercept_pointer(const sq::gui::PointerEvent& event) override
{
    if (event.action == sq::gui::PointerAction::down) {
        down_x_ = event.x;  // a tap, maybe: the widget's
        return false;
    }
    // Far enough across: mine, and the widget under the finger is cancelled.
    return event.action == sq::gui::PointerAction::move &&
           std::abs(event.x - down_x_) > slop;
}
```

A widget a finger drags itself (a pad, a stick, a text area) says so with
`keeps_drag( dx, dy )`, told how far the finger has gone since it went down:
true, and a container around it is shown a cancel for that move instead.
Say true only for the drags that are yours (a slider: `|dx| > |dy|`), and
a pane around takes the others.

## Widget base

| Type | Header | Purpose |
|---|---|---|
| `Widget` | `squared/gui/widget.cppm` | Base class for every GUI node. Widgets may own other widgets |
| `TooltipConfig` | `squared/gui/src/tooltip_config.cppm` | Timing and placement policy for transient Ui tooltips |

### Sizes: height for width

A widget says its `minimum_size`, `preferred_size` and `maximum_size`, and,
when its height depends on its width, `height_for_width(painter, skin,
width)`: a `Card`'s lines and a row `Flow`'s widgets wrap, so they are taller
narrower. A container decides a child's width first, asks its height at that
width, and lays it out there, in the same pass: `Table` (its columns fitted to
its width, then each row as tall as its cells at their columns), a vertical
`LinearLayout`, `MarginContainer` and `Stack` do, and answer it for
themselves. The default is the preferred height, so a widget whose height
does not depend on its width needs nothing (1.47.0; before, `Card` and `Flow`
asked for their wrapped height a frame late). A `Label` set to
`TextOverflow::wrap` is one of them (1.49.0).

A column `Flow` wraps by its height, not its width: it is still laid out
again the next frame when its columns change.

### When a widget is laid out again

A widget is laid out again when its size changes (`set_size`, `set_bounds`),
or when it calls `invalidate_layout()` because something its layout reads
changed (its text, its children, its style). Moving it, or giving it the
size it has, does not: a scroll moves every row without laying any out. A
container lays out its children by setting their bounds and calling
`validate_layout`; it needs no `invalidate_layout()` on them.

What every widget reads and none owns — the skin after it is changed, the
layout classes — is invalidated with `invalidate_tree()`, which reaches every
widget inside (`Ui::set_layout_class` and `LayoutView` call it) (1.48.0).

### When the screen is drawn (1.65.0)

The screen is drawn only when something on it changed, and only where it
changed; between, the app sleeps until a touch, a timer a widget asked for,
or the model sends. A widget needs nothing to be part of this: what it draws
is compared frame to frame (the Ui hashes its painter calls), so a label
given new text, a button pressed, a page scrolled or a panel moved is found
and drawn again by itself, where it was and where it is.

Three calls on `Widget`, all allocation-free, cover the rest:

| Call | When |
|---|---|
| `request_frame()` | It changes with time and nothing else wakes the app: an animation's next step, from `act()` |
| `request_frame_in( seconds )` | A timer: a long press, a caret's blink. The frame's `act()` asks again if it wants more |
| `repaint()` | It draws differently with the same painter calls: a texture's pixels changed in place |
| `changed_part()` (override) | It draws many rows and knows which changed: return that part, in its own units, and only it is drawn again (nothing: all of it). `Tree` does (1.66.0) |

A frame that drew is followed by one more, so an `act()` that moves
something a little each frame keeps the frames coming without a call; ask
when the change is not drawn yet (a timer counting down). A hidden widget
(a tab not chosen, a closed drawer's panel, its own `set_visible(false)`) or
one off the screen asks for nothing, and draws nothing: switching tabs draws
the pane again, not the screen around it.

`act( delta )` is told the real time since the last frame. After the app
slept, the time asleep is given before the touch that woke it, so what a
touch starts (a long press) starts from the touch.

## Leaf widgets

| Type | Header | Purpose |
|---|---|---|
| `Label` | `squared/gui/label.cppm` | Read-only text widget. `set_overflow`: `TextOverflow::none` (one line, cut at the edge), `wrap` (lines broken between words, as tall as they are at its width) or `ellipsis` (one line ended with "…") (1.49.0) |
| `Image` | `squared/gui/image.cppm` | Widget rendering one shared drawable |
| `Separator` | `squared/gui/separator.cppm` | Thin vertical or horizontal divider line |
| `Space` | `squared/gui/space.cppm` | An empty cell: shows nothing, keeps a place in a table (a layout's `space`) |
| `ProgressBar` | `squared/gui/progress_bar.cppm` | Read-only determinate progress indicator |

## Containers

| Type | Header | Purpose |
|---|---|---|
| `Direction` | `squared/gui/src/direction.cppm` | Main stacking axis of a linear layout |
| `Alignment` | `squared/gui/src/alignment.cppm` | Per-cell alignment relative to the cell box |
| `Panel` | `squared/gui/panel.cppm` | Container painting a single style background |
| `Cell` | `squared/gui/cell.cppm` | Per-child constraints returned by Table::add for fluent configuration |
| `Table` | `squared/gui/table.cppm` | Grid layout with libGDX-style rows and chainable cell constraints |
| `LinearLayout` | `squared/gui/linear_layout.cppm` | Container stacking children along one axis with optional growth |
| `Stack` | `squared/gui/stack.cppm` | Container overlaying children into the same box, later on top |
| `MarginContainer` | `squared/gui/margin_container.cppm` | Container adding fixed insets around one child |
| `ScrollPane` | `squared/gui/scroll_pane.cppm` | Container clipping and vertically scrolling a taller child. The child is as wide as the pane (its minimum, if that is wider), never its preferred width, and as tall as it is at that width (`height_for_width`): what wraps, wraps (1.47.1). Dragged from anywhere in it: a finger that moves up or down more than `drag_slop` on a button scrolls, and the button lets go unclicked (1.64.0). `set_axes( ScrollAxes::horizontal )` (or `both`) scrolls it across too, the child at its preferred width; a pane in a pane passes on what it cannot scroll (1.64.0) |
| `List` | `squared/gui/list.cppm` | A list of any length holding widgets only for the rows it shows, reused as it scrolls |

**`List`** is what a layout's `list` node builds; the Stage binds it to a
model's list ([stage.md](stage.md#bound-lists)), and an app rarely touches
it. Its rows are one node of a layout, copied, and built as a `Table` for
each row on screen and one more; all are one height, the first row's.
`set_count(n)` says how many rows there are; `set_on_row(shown, context)`
is told each time a row's table starts showing another row
(`row_at(slot)`, `slot_showing(row)`); `set_scroll_y(offset)` scrolls it,
and a drag does, anywhere in it: once a finger has moved `drag_slop` (8
units) on a row's button, the button lets go and the list scrolls.
`first_row()` and `rows_on_screen()` say what shows. At most
`max_rows_built` (64) row tables; a list that would need more leaves the
rest empty (`short_of_rows()`). `Button::pressed()` is public now, so a
button a list took the finger from can be seen to have let go.
`restore_scroll(offset)` scrolls to `offset` once the rows reach it: as far
as they go until then (the count may not have come yet), and forgotten by
any scroll since. What the Stage puts back when a screen comes back.

**A `Table` lays out without allocating**, once each depth of tables has
been laid out at its largest: its working sizes are kept between layouts.
`Table::release_kept()` frees them (on low memory; the next layout makes
them again), and `Table::kept_count()` says how many sets there are, one a
depth.

**A child taken out comes out of its container's layout too.**
`remove_actor(child)` or `clear()` on a `LinearLayout`, `Table`,
`ScrollPane` or `MarginContainer` drops the child's slot, cell or content
along with it, and lays out what is left. A game that rebuilds a list each
turn can take the old rows out this way. Before this, the container kept
pointers to the freed children and laid them out on the next frame (found by
sqgame's look pane, December 2026).

`ScrollPane`, `TextField`, `List`, `Stack`, `Button` and other types answer
`actor_cast` (below) by their own type.

## Controls

| Type | Header | Purpose |
|---|---|---|
| `Button` | `squared/gui/button.cppm` | Clickable, focusable control with an optional label and icon |
| `ToggleButton` | `squared/gui/toggle_button.cppm` | Two-state button that reports changes through a callback |
| `CheckBox` | `squared/gui/check_box.cppm` | Toggle button rendering a checkbox glyph and label |
| `RadioButton` | `squared/gui/radio_button.cppm` | CheckBox-shaped choice intended for a one-of-many ButtonGroup |
| `RadioGroup` | `squared/gui/radio_group.cppm` | One of a few items, each a radio button in sight, in a column or across (HTML's radio buttons; `Choice` when there are more). `set_on_change` with a function and a context (1.79.0) |
| `ButtonGroup` | `squared/gui/button_group.cppm` | Non-owning coordinator for toggle buttons and radio-style choices |
| `TextField` | `squared/gui/text_field.cppm` | Single-line editable text input with cursor and composition support; selection and the clipboard (below) |
| `TextArea` | `squared/gui/text_area.cppm` | Lines of text to read or edit: its own `TextBuffer`, or the app's `TextModel` (`set_model`), shown read-only. Only the lines in view are drawn; a drag scrolls, a tap puts the caret, a long press selects a word with handles (as every text does: below); keys move the caret (Shift selects), Enter, Backspace and Delete edit across lines; `undo`, `redo`, `select_all`, `selected_text` for a screen's buttons; optional line numbers; `set_on_change` with a function and a context. Drawn with the text field style (1.25.0) |
| `SelectableText` | `squared/gui/selectable_text.cppm` | Text to read and copy, wrapped at spaces to its width, never cut or edited (a build's output, a note, a status or error line); selects as every text does, and a tap outside the selection says which byte it landed on (`set_on_tap`), for links; `set_muted` draws it in the muted colour, as a muted `Label` |
| `TextSelection`, `SelectionHost`, `SelectionCommand` | `squared/gui/text_selection.cppm` | How every text that is not a Label selects: a hold selects a word with a handle at each end, handles move the ends, a tap inside grows it to the line then all, a menu with Copy and Select all (Cut and Paste where editable). See [Selecting, copying and pasting](#controls) (2026-12-22) |
| `TextModel`, `TextBuffer`, `TextPosition` | `squared/gui/text_model.cppm` | Text as lines: the model a TextArea reads (line count, a line, a version that changes with it); `TextBuffer` the editable one, with insert and erase across lines and 256 steps of undo (1.25.0) |
| `Choice` | `squared/gui/choice.cppm` | One value from a short list: a box showing it, which opens the list as a popup (scene2d's `SelectBox`, ImGui's `Combo`; 1.10.0) |
| `NumberField` | `squared/gui/number_field.cppm` | A number stepped (− and +), dragged along (finer with a second finger) and typed (a tap; the number keyboard), clamped and snapped (ImGui's `DragFloat`; 1.11.0) |
| `HelpMarker` | `squared/gui/help_marker.cppm` | ImGui's "(?)": a tap opens a card of its text (a popup), closed by a tap anywhere; `wrap_text` wraps words to a width (1.13.0); `WrappedText` keeps the lines in one string, reused at each new width, as Label and Card do (1.71.0) |
| `Card` | `squared/gui/card.cppm` | A panel with a title over quieter lines, each a paragraph wrapped to its width, tapped as a whole as a button is (Enter or Space while focused): a list of things to choose from, a column of them. Prefers its lines unwrapped; its height at a width (`height_for_width`) is what they wrap to (1.30.0, 1.47.0). `set_picture( drawable, size )` puts a picture at its left, a square `size` across (the touch size when 0), the text beside it and the card at least as tall (1.68.0) |
| `CardStyle` | `squared/gui/src/card_style.cppm` | Style data for a Card: its panel and its pressed panel, the title's and the lines' colours, the padding, the spacing (1.30.0) |
| `Tree`, `TreeModel`, `TreeItem` | `squared/gui/tree.cppm` | Rows that open and close: files, an outline, a scene. One widget draws every row; a branch's children are asked of the model when it opens and dropped when it shuts. Tap, hold, drag and keys (j, k, h, l, g, G too); `reload( id )` when the model's data changes, keeping what was open and chosen (1.66.0). A row's detail on a second line, `set_detail_lines` (1.67.0). See [A tree](#a-tree) |
| `TreeStyle` | `squared/gui/src/tree_style.cppm` | Style data for a Tree: the chosen and pressed rows, the expander marks or drawables, the colours, the row height, the indent; `default` touch-high, `dense` for a keyboard (1.66.0) |
| `ContextMenu`, `MenuFlags` | `squared/gui/context_menu.cppm` | What a long press offers: a short list that opens at the finger (or under a row) as a popup and closes when an item is chosen, on a tap outside, or on Escape or Back. One widget draws every item; it exists only while open. Items with a hint (a key, an ex command), disabled or danger, separators, a title; taps, a drag in a long one, keys (j, k, g, G, an item's own letter) wherever the focus is (1.67.0). See [A context menu](#a-context-menu) |
| `MenuStyle` | `squared/gui/src/menu_style.cppm` | Style data for a ContextMenu: its background, the lit item, the colours of items, disabled, danger and hints, the line between groups, the item height; `default` touch-high, `dense` for a keyboard (1.67.0) |
| `Sheet`, `SheetFlags`, `SheetSlot` | `squared/gui/sheet.cppm` | A small task at the screen's foot (Rename to, Go to line, a note, a list): a title, a body the caller fills, a row of actions. One way everywhere: the first action is the main one, run by Enter in a one-line field or Ctrl+Enter; an action is told while the sheet is open (its fields read), then the sheet closes unless the action stays; it opens with its first field focused. A popup, freed when it closes; an owner holds its one open sheet in a `SheetSlot`. See [A sheet](#a-sheet) |
| `Drawer` | `squared/gui/drawer.cppm` | A panel waiting at the left or right edge behind a small tag (an arrow button, drawn small, touched at a finger's size, 48 dp whatever the zoom: 1.79.0). `set_tag_shown( false )`: no tag, a button of the screen's own opens it. Closed, every other touch passes through; a tap or a pull on the tag opens it and the tag is gone; a tap beside it or a swipe toward its edge closes it. Never opened by an edge swipe, so the system's back gesture is left alone. `set_pinned( true )`: open beside the content (a tablet); `set_pin_from( WidthClass::expanded )`: pinned whenever the window is that wide, behind its tag below it (1.24.0). Put it over the content in a `Stack` (1.18.0) |
| `DrawerStyle` | `squared/gui/src/drawer_style.cppm` | Style data for a Drawer: the panel, the shade, the tag and its arrow, the tag's drawn size (21 by 60 since 1.31.0), the panel's largest share, the slide's speed (1.18.0) |
| `Flow` | `squared/gui/flow.cppm` | Widgets in a row that wraps to the next line (or a column that wraps to the next), each at its preferred size: tool buttons that fit any width with no code measuring the screen. Prefers one line; a row's height at a width (`height_for_width`) is the lines it wraps to there, and a widget longer than a line takes the line's width (1.20.0, 1.27.0, 1.47.0) |
| `LayoutClass` | `squared/gui/layout_class.cppm` | The window's size classes, as Android's: width compact (under 600 dp), medium (to 840), expanded; height compact (under 480), medium (to 900), expanded. In dp from the screen's density, not squared's units (every shorter side is 720 of those, so a tablet reads as a big phone). A widget reads `layout_class_of( *this )` in its layout; the Stage sets it, and a change lays the content out again (1.17.0). In the same units, `units_per_dp( *this )`: how many logical units a dp is as the window is zoomed now, so `finger_dp * units_per_dp( *this )` is the 48 dp (9 mm) a finger needs, on any screen at any zoom (1.79.0) |
| `TabbedPane` | `squared/gui/tabbed_pane.cppm` | Pages, one shown, chosen by tabs along the bottom (a thumb's reach); `add_tab`, `remove_tab`, `select`, `set_on_change`; `set_closable`: an "x" on each tab tells `set_on_close`'s callback, which removes it or not (1.16.0). The skin's `quiet` style (1.19.0): words in a thin band at the foot, touched in the whole strip, the shown tab lit and lined, no strip for one tab |
| `Slider` | `squared/gui/slider.cppm` | Draggable one-axis value selector with an optional gradient fill |
| `Joystick` | `squared/gui/joystick.cppm` | A knob dragged from the centre: a rate, told each frame while held (in steps with motion reduced); or a pad of 4 or 8 directions that steps, repeats held, and taps. `set_on_change`: where it is held each time that changes, `(0, 0)` as it is let go (1.79.0) |
| `SwipeKey` | `squared/gui/swipe_key.cppm` | A key that is nine keys: a tap its centre's, a swipe one of eight directions'; every label laid out so none meets another |
| `TrackPad` | `squared/gui/track_pad.cppm` | A laptop's track pad: movement times a speed, and taps (counted, for double taps). `moved_x()`, `moved_y()`: how far it was moved in all, a value it edits (`set_on_change`, `set_moved`; 1.79.0) |
| `LayoutView` | `squared/gui/layout_view.cppm` | A layout shown for an editor: inert widgets on a screen of their own size, a camera, a pointer, the selected node outlined, empty cells checkered; the selected node dragged (`set_on_grab`); `set_preview`: as the app shows it (1.14.0) |

**When an edit is finished.** `TextField::set_on_commit( callback, context )`
calls `callback( context, field )` on Enter (the keyboard's Done), and when
the field loses the focus after its text changed; `field.text()` is the
edit. A function pointer and a context, so it allocates nothing; nullptr
for none. `focused()` says whether the field has the focus now, and
`edited()` whether its text changed since the last commit: an edit not
finished. `restore_edit( text )` puts one back, as `set_text` with
`edited()` true: committed, as any edit, on Enter or on leaving the field.

```cpp
void named( void *context, sq::gui::TextField &field ) { /* field.text() */ }

field.set_on_commit( &named, &player );
```

**Selecting, copying and pasting** (2026-12-22). Every text that is not a
`Label` selects the same way: `SelectableText`, `TextField` and `TextArea`,
read-only or not, each keep one `TextSelection` (`squared/gui/text_selection.cppm`)
and tell it about their text through `SelectionHost` (where a point falls,
where a place is drawn, what a word and a line are). Jesse's rule: "when
squared app displays text that is not a static label then they should be
able to highlight individual, words, lines, or the entire text. In a
consistent manner across apps."

- A finger held still for `TextSelection::long_press` (half a second)
  selects the word under it and shows a handle at each end; a drag before
  the lift grows the selection a word at a time; the lift shows the menu.
  Nothing is copied until Copy is chosen.
- Each handle (a round knob under the end, `TextSelection::handle_radius`,
  in the skin's accent) drags its end a character at a time; the menu comes
  back when it is let go.
- A tap inside the selection grows it: the word, then its line (to the line
  break, not a wrapped row), then all of it, and shows the menu again.
- The menu: Copy and Select all; Cut and Paste too where the widget offers
  them (`SelectionHost::selection_offers`). A read-only `TextField` with
  `set_on_paste` offers Paste.
- A tap outside the selection clears it and is the widget's: a field's or
  an area's caret, a `SelectableText`'s `set_on_tap` (a link).
- A selection stays inside one widget (Jesse: "One block"); it never runs
  into labels, buttons or the next text.

Text that only reads (`SelectableText`, a read-only `TextField`) never
takes the focus from a touch, so selecting in it leaves the keyboard of
the field being typed in up (Jesse, 2026-12-23); keys can still bring the
focus to it. Keys, where the widget has the focus: Shift with the arrows,
Home and End selects, and Ctrl+A, C, X and V do what the menu does (a `TextArea` adds Z
and Y, undo and redo). Typing, pasting and deleting replace the selection;
a pasted line break becomes a space in a `TextField`, since Enter ends the
edit. `select( from, to )`, `select_all()`, `selected_text()`,
`set_cursor( at )` / `set_caret( at )`, `copy()`, `cut()` and `paste()` are
for a screen's own buttons; `selection()` gives the `TextSelection` itself.
The clipboard is the Ui's (`Ui::set_clipboard_service`, which the Stage sets
from the platform's; a widget finds it with `clipboard_of( actor )`), unless
`set_clipboard( board )` gives the widget another. A `TextField` whose text is replaced
more often than mended (a property, a name) is `set_select_on_focus( true )`:
its first tap chooses all it has, the next puts the caret where it lands
(1.78.0). A field that shows
another's text (sqIDE's `:` line shows nvim's) is `set_read_only( true )`:
it takes no typing, and a touch on it leaves the focus and the keyboard
where they were (as on a `SelectableText`), but it selects and copies,
`set_caret_shown( true )`
draws the other's cursor, and `set_on_paste( callback, context )` hands a
Paste to its owner. `SelectableText::set_on_copy` is told what Copy copied
(sqIDE says "Copied").

A text widget of your own selects the same way by keeping a
`TextSelection{ *this, *this }`, deriving from `SelectionHost`, and calling
the selection from its `pointer_event` (first), `act`, `layout` (a tap
outside the selection comes back as a place) and `paint` (`paint_handles`,
over its text); `keeps_drag` is the selection's.

`Label::set_text` and `TextField::set_text` take a `std::string_view` and
copy it into the widget's own text, which keeps its storage: setting a text
no longer than one the widget held allocates nothing.

`Slider::dragging()` is true while a pointer holds the knob: what the Stage
uses to keep a model's value off a slider being moved
([stage.md](stage.md#bound-values)).

**Steering something else.** A `Joystick` is a rate: `set_on_held( held,
context )` calls `held( context, x, y, seconds )` each frame the knob is out
of its dead zone (`set_dead_zone`, a fraction of its travel), `x` and `y`
inside the unit circle, right and down positive; let go, it springs back.
With the skin's `reduce_motion` it is told in steps instead: at once with
`Joystick::reduced_step` (0.4) seconds' worth, then every 0.4 seconds with
the time since, so what it moves jumps as far as it would have glided. A
`TrackPad` is a distance: `set_on_move( moved, context )` hears the finger's
movement times `speed()` (1.5), but only once it is past `tap_slop`, when all
of the way it came is reported; a lift inside the slop is a tap,
`set_on_tap( tapped, context )` counting taps closer together than
`multi_tap_seconds` (1, then 2 for a double). Both are styled by the skin's
`Touchpad$TouchpadStyle` (`background`, `knob`), libGDX's name.

A `Joystick` with `set_directions( 8 )` (or 4) is a pad, a game's
direction keys: `set_on_step( step, context )` calls `step( context,
direction, repeat )`, 0 north and on clockwise, at once when the knob leaves
the dead zone or crosses into another direction (a slide from east to
north-east steps north-east without a lift; a direction pointed holds until
the knob is `Joystick::direction_hold`, a quarter of a slice, past its edge,
so a thumb on the line between two does not flip between them), then held,
`repeat` true, after
`set_repeat( delay, interval )` (0.3 and 0.15 seconds) and every interval.
In the dead zone a lift is a tap (`set_on_tap`), unless it had stepped or
been held `Joystick::long_press` (0.4) seconds (`set_on_long_press`, told
once). `set_label( direction, text )` draws a word at each direction and
the centre (-1); the one pointed at in the skin's `text`, the rest muted.
`set_directions( 0 )` makes it a rate again.

A `Button` whose text is wider than it cuts it at its edge; with
`set_shrink_text( true )` the text is drawn smaller to fit, down to
`Button::least_shrink` (0.6 of its size), and cut past that
(`text_scale()` says how it was last drawn). With `set_tooltip( text )`
too, a long press shows all of it: a game's list of attacks does both.

A `SwipeKey( centre )` is a key with up to nine actions: `set_label(
direction, text )` for each of eight swipes (0 north, clockwise) and the
tap (-1), and `set_on_chosen( chosen, context )` hears `-1` for a tap or
the direction swiped, a drag of `SwipeKey::swipe_share` (a quarter) of its
shorter side; a swipe toward a direction with no label chooses nothing.
Each direction's label sits in its edge's or corner's third, at
`edge_scale` (0.6) and smaller when it would not fit there; the centre's
takes the middle third (the whole width when no west or east label takes a
side), cut with "…" to fit, so no label meets another. Held still
`SwipeKey::hold` (0.4) seconds it shows its edge labels full size, the
centre's hidden, and a lift then chooses nothing, so a player can look
before they swipe. Its background is a button style's (`set_style`).

**An editor's view of a layout.** `LayoutView::show( layout, skin, hooks )`
builds a layout as a screen would, but nothing in it acts: the view takes
every pointer (taps send nothing), and only `hooks.custom` is used. It is
laid out on a screen of `set_design_size` (the view's own size when zero),
seen through a `Camera` (`x`, `y`: the design point at the view's top-left;
`zoom`: view units a design unit), which `pan`, `zoom_by` (about a point that
stays put) and `fit` move. One finger dragged pans, one lifted without
moving selects the deepest node under it, a pinch zooms. A pointer
(`set_pointer_shown`, `move_pointer`, `select_at_pointer`) selects from
elsewhere: a `TrackPad`'s movement, its tap. `set_on_select( selected,
context )` hears a selection a touch or the pointer changed; `select` changes
it quietly. `node_at`, `bounds_of` are in view units, `design_bounds_of` in
the layout's; a list's rows are the list's (`list_rows` of them shown), not
nodes of their own.

For an editor worked by touch (1.75.0): `set_hold_to_grab( true )` makes a
drag move a node only when it was held still first (`hold_seconds`), so a
pan never moves one; `set_on_press` hears a node held and let go (where a
menu opens), `set_on_open` one tapped twice. `fit_width` shows the screen as
wide as the view, `reveal( node )` pans no more than it must. `set_blueprint`
outlines every table's cells, and `each_cell` tells their rooms, for drawing
where a widget will go; both measure when asked and keep nothing
(`Table::each_cell` is what they ask).

```cpp
pad.set_on_move( []( void *view, float dx, float dy ) noexcept {
    static_cast<sq::gui::LayoutView *>( view )->move_pointer( dx, dy );
}, &view );
pad.set_on_tap( []( void *view, int ) noexcept {
    static_cast<sq::gui::LayoutView *>( view )->select_at_pointer();
}, &view );
```

### A search bar

`SearchBar` is every squared search line (Settings, sqIDE's Commands, the
file widget): a field, a cross that empties it, and a quiet line under it
that says what was found (`3 found`, `nothing matches`) or what is wrong
with a pattern. It reads its line as `sq::text::Query` does (words, or
sqedit's `match PATTERN`; docs/programmer/text.md). Put it above what it
searches, outside the list's scroll pane, so it never scrolls away; the
quiet line is always one line high, so nothing under it moves as it
changes.

```cpp
auto bar = std::make_unique<sq::gui::SearchBar>();
bar->set_leading( std::move( back ) );          // a screen's Back, before the field
bar->set_on_change( []( void *list, sq::gui::SearchBar &bar ) {
    auto &l = *static_cast<MyList *>( list );
    bar.set_found( l.filter( bar.query() ) );   // query().matches(...) per row
}, &list );
```

The app is told once a change, from `act()` (never inside a key press).
Back empties it first: `clear_search()` says whether there was something to
empty. `set_scope("in player/ and below")` says where it looks, after the
count; `set_hint` what it says while empty.

### A tree

`Tree` shows what a `TreeModel` gives it. The model is the app's: it keeps
its data however it likes and writes a branch's children when the tree asks,
which is only when that branch opens. The tree keeps only the rows it shows,
24 bytes each and their words; a shut branch keeps nothing.

```cpp
class Folders final : public sq::gui::TreeModel
{
    public:
        void children( sq::gui::Tree &, std::uint64_t parent,
                       sq::gui::TreeChildren &out ) override
        {
            for( const Entry &e : entries_of( parent ) ) { // parent 0: the top level
                out.add( e.id, e.name, { .branch = e.folder, .icon = icon_for( e ) } );
            }
        }
        void activated( sq::gui::Tree &, std::uint64_t id ) override { open_file( id ); }
        void held( sq::gui::Tree &, std::uint64_t id, float x, float y ) override
        {
            ask( id, x, y ); // rename, delete
        }
};

Folders folders;
auto made = std::make_unique<sq::gui::Tree>( &folders );
sq::gui::Tree &tree = *made;
page.add( std::move( made ) ).fill().grow(); // a Table cell
tree.set_style( "dense" );                   // a keyboard's; "default" is touch-high
const std::uint16_t folder = tree.add_icon( folder_icon ); // for TreeItem::icon
```

Ids are the model's own, any number but 0 (the root's). When the data
changes (a file saved, a list sent by the Telegraph) call `reload( id )` for
the branch, or `reload()` for all: it asks again only for what is open,
opens again what was open, and keeps the chosen row if it came back. A
model whose children come later adds what it has and calls `reload( id )`
when the rest arrives. `TreeItem::open` opens a branch as it is added, so a
model can restore what was open; `toggled` tells it when that changes.

A row can carry a detail beside its words (1.67.0): the numbers a row's
name needs (a pocket's fill, a file's size). Add it with the four-argument
`add( id, text, item, detail )`; with `set_detail_lines( true )` every row is
two lines high and the detail is drawn on the second, muted, so nothing is
squeezed onto one line on a phone. `detail_at( row )` reads it back; a detail
too long for the row ends with "…", as a name does, so give the whole of it
somewhere a hold opens (`held`).

```cpp
out.add( pocket_id, "left pocket", { .branch = true }, "1 item · 0.4 of 0.6 L" );
tree.set_detail_lines( true );
```

A mode's commands use the same calls the keys do: `expand`, `collapse`,
`toggle`, `reveal( path )` (opens each and chooses the last), `select`,
`move_selection`, `scroll_to_row`. At the first or last row, or on a shut
top-level row, the arrow keys are not used, so the focus moves on.

### A context menu

`ContextMenu` is what a long press offers: New file, Rename, Copy path,
Delete. Make one, fill it and open it at the finger; the Ui owns it from
then on and frees it when it closes, so a closed menu costs nothing.
Items are the caller's ids; the one chosen is told to a function with a
context (no `std::function`), after the menu has been asked to close.

```cpp
enum : std::uint32_t { rename_file = 1, copy_path, delete_file };

void held( sq::gui::Tree &tree, std::uint64_t id, float x, float y ) override
{
    auto menu = std::make_unique<sq::gui::ContextMenu>();
    menu->set_title( name_of( id ) );                   // muted, over the items
    menu->add( rename_file, "Rename", ":rename", {}, 'r' ); // a hint at the right; r chooses it
    menu->add( copy_path, "Copy path" );
    menu->add_separator();
    menu->add( delete_file, "Delete", {}, { .danger = true }, 'd' );
    menu->set_on_choose( &Files::chosen, this );        // chosen( this, id )
    held_ = id;
    sq::gui::ContextMenu::open( std::move( menu ), tree, x, y );
}

static void chosen( void *self, std::uint32_t item ) // the telegraph's commands, say
{
    static_cast<Files *>( self )->act( item );
}
```

`open( menu, owner, x, y )` puts its top left at (`x`, `y`) in the owner's
units: under the finger, over it when there is no room beneath, a sheet at
the screen's foot when there is room neither side (a long menu scrolls
there). `open( menu, owner, anchor, place )` places it by a rectangle (a
row, a "…" button) as any popup. Opened after keys moved the focus, its
first item is lit, so Enter chooses it.

While it is open the keys are the menu's, wherever the focus is: Up and
Down (j, k) move through the items, Home and End (g, G) to the ends, Enter,
Space or Right (l) choose, Escape, Left (h) or q close, and an item's own
letter chooses it. The focused widget keeps the focus (and the soft keyboard
stays as it was); what is typed while the menu is open goes to the menu, not
to the editor under it. `set_enabled( id, false )` greys an item (Paste with
nothing to paste); `set_style( "dense" )` gives it a keyboard's smaller items.

### A sheet

`Sheet` is a small task at the screen's foot: Rename to, Go to line, Find,
a list of places, a note. Make one, fill its body, give it its actions and
open it; the Ui frees it when it closes. Every sheet is used the same way,
so none surprises the person or the code:

- The first action is the main one. Enter in a one-line field of the sheet
  (a `TextField`, a `NumberField`) runs it, and Ctrl+Enter anywhere in it.
  Enter on a focused button presses that button; in a `TextArea` it is a
  new line.
- An action is told with the sheet still there, so its fields can be read.
  The sheet goes after, unless the action `stays` (Find's Next). A sheet
  the action opens (the next step) stays open: the close is asked first and
  held until the action returns (`Popups::hold_closes`), as a tap holds it.
- It opens with its first `TextField` focused (`field()`), so the keyboard
  is up for it. Escape or Back, a tap outside it, or an action from
  `add_close` closes it, telling nothing.

Actions are told to a function with a context, the sheet and the action's
id (no `std::function`), as a `ContextMenu`'s items are.

```cpp
enum : std::uint32_t { rename_it = 1 };

void Files::ask_rename( const std::string &name )
{
    auto sheet = std::make_unique<sq::gui::Sheet>();
    sheet->set_title( "Rename to" );
    sheet->body().add( std::make_unique<sq::gui::TextField>( name ) ).fill_x().grow_x();
    sheet->add_action( rename_it, "Rename" ); // the main one: Enter runs it
    sheet->add_close( "Cancel" );
    sheet->set_on_run( &Files::ran, this );   // ran( this, sheet, id )
    sheets_.open( std::move( sheet ), tree_ ); // a SheetSlot: the last one closes
}

static void ran( void *self, sq::gui::Sheet &sheet, std::uint32_t /*id*/ )
{
    static_cast<Files *>( self )->rename( sheet.field()->text() );
}
```

An owner keeps its open sheet in a `SheetSlot`, a member of the widget the
sheets open for. Opening another closes the last. The slot forgets a sheet
when the Ui frees it, not when it is asked to close: a sheet closed in a tap
stays held until the tap is done, and the next step's sheet, opened by its
action, is the one held after. The slot closes what it holds when it goes.

Disable an action with the button `add_action` returns (Go with nothing to
go to): Enter then runs nothing. The body is a `Table`, given the room the
title and actions leave: a long list scrolls in what is left when the
keyboard is up. It is drawn on the skin's "default" panel, `Sheet::margin`
inside it.

## Accessibility: `audit`

`squared/gui/audit.cppm` (1.46.0) checks what a person cannot see in a
layout file: three things, each a finding (`AuditFinding`: its `kind`, the
node, where it is, and words to show).

| Kind | Found when |
|---|---|
| `small_target` | A button, check box, choice, number or text field, slider or help marker, shown, laid out narrower or shorter than the skin's `minimum_touch_size` (48) |
| `exit_out_of_reach` | On a screen (not a pane), a compact width held upright: a button whose tap is `back`, `close` or `quit` with its middle in the top third, out of a thumb's reach. Exits go at the bottom |
| `off_screen` | A shown widget reaching past the screen's left or right (nothing scrolls sideways), or past its top or foot when no scroll pane or list holds it. Only the outermost is reported, not each widget inside it (1.50.0) |
| `low_contrast` | The skin's text on its ground under WCAG AA's 4.5:1 (`contrast_ratio`): text and muted text on the surface, the default label's colours, a button's and a text field's text on the control colour |

```cpp
// A layout file, as sqgui check runs it: built, laid out at a size and classes, audited.
for( const auto &f : sq::gui::audit_layout( layout, skin, painter, { 720, 1280 },
                                            sq::gui::layout_class_for( 411, 731 ) ) ) {
    say( f.what );
}
for( const auto &f : sq::gui::audit_skin( skin ) ) { say( f.what ); }
```

`audit( layout, widgets, skin, screen, classes )` does the same over widgets
an app built itself (`LayoutHooks::made` gives each node's). The contrast is
the skin's tokens' colours; a skin of images draws with more, and a
person's eye is the last check.

## Panes and the host

An app's panes are the Stage's ([stage.md](stage.md#panes)): a layout of kind
`pane`, or a C++ screen opened as one. Since 7.7 the types under them are
internal, in `squared/gui/src/detail/` (not part of the API, and not listed
with the rest):

| Was | Now |
|---|---|
| `gui::Ui`, `squared/gui/ui.hpp`: the host of one widget tree | internal (`src/detail/ui.cppm`); the Stage holds one per window |
| `gui::Stage`, `squared/gui/stage.hpp`: the tree's root | internal, `gui::ActorRoot` (`src/detail/actor_root.cppm`): one Stage, the app's |
| `gui::Window`, `squared/gui/window.hpp` | gone: a pane's frame is `gui::PaneFrame` (internal), the skin's `pane` window style around a table, with no title bar, dragging or resizing |
| `gui::Dialog`, `squared/gui/dialog.hpp`, `Ui::show_dialog` | gone: a question is a pane layout with buttons (`"tap": "close"`, `"tap": "quit"`, a telegram) |

The demo, which runs its own screens on the `Ui` until it moves to `sq::App`
(Sprint 9), includes the internal header by its path.

**The safe area.** The Stage keeps its screens and panes inside the part of
the screen the user can see, from what the platform says
(`Application::safe_area_changed()`): nothing for an app to do.

**Navigation waits for the tap.** A tap's `push`, `back` or `open` is applied
after the tap has been delivered, since building the next screen frees the
tapped button ([stage.md](stage.md#custom-nodes)).

## Popups

What a widget opens over everything (1.10.0): a `Choice`'s list, a help
marker's card, a `ContextMenu` (1.67.0), a `Sheet`. Not a pane: a popup has no frame of
its own, belongs to the widget that opened it, and goes when a tap lands
outside it (that tap does nothing else), on Escape (Android's Back), with the
pane or content its owner is in, or when its owner closes it.

```cpp
if (gui::Popups* popups = gui::popups_of(*this)) {          // the Ui this widget is in
    card_ = popups->open(*this, std::make_unique<MyCard>(),
                         gui::root_bounds(*this),       // placed by this
                         gui::PopupPlace::below,
                         &MyWidget::card_closed, this); // told (this) when it goes
}
// ... popups->close(*card_);
// popups->focus(field): a field in it given the focus, as a tap would (a Sheet's, on opening)
// popups->hold_closes() ... release_closes(): closes asked between held, as during a tap
```

`PopupPlace::below` puts it under its anchor, at least as wide; over it when
there is no room beneath; and when there is room neither side, a **sheet**:
the screen's width, at its bottom (a phone's way). `PopupPlace::sheet` is
always a sheet. A close asked for while input is being delivered (a list's
item tapped, which chooses and closes) waits until the input has been. A
popup that is itself `focusable()` (a context menu) has the keys while it
is on top, whatever has the focus (1.67.0).

| Type | Header | Purpose |
|---|---|---|
| `Popups` | `squared/gui/popups.cppm` | Open, close and count a Ui's popups (`popups_of(actor)` finds them) |
| `PopupPlace` | `squared/gui/popups.cppm` | Under the anchor (else over it, else a sheet), or a sheet |
| `root_bounds` | `squared/gui/popups.cppm` | An actor's bounds in its root's (the screen's) coordinates |

## Text input a widget asks for

A widget that takes text says so with `wants_text_input()`, and what kind
with `text_input_purpose()` (`normal`, `number`, `email`, `password`; the
soft keyboard's kind). The Ui raises the keyboard when such a widget takes
the focus; one whose wish changes while it has it (a NumberField types once
tapped, not when a drag starts on it) tells the Ui through
`gui::text_input_host_of(widget)->text_input_changed(widget)` (1.11.0).

## Skin loading

`load_libgdx_skin` reads a libGDX `uiskin.json`. Style tables may be keyed by
the full libGDX class name (as a stock skin has them) or by its last part:
`com.badlogic.gdx.scenes.scene2d.ui.TextButton$TextButtonStyle` and
`TextButton$TextButtonStyle` are the same table. Supported: `Color`,
`BitmapFont`, `Skin$TintedDrawable`, `Button$ButtonStyle`,
`TextButton$TextButtonStyle`, `TextField$TextFieldStyle`, `Label$LabelStyle`,
`CheckBox$CheckBoxStyle`, `Slider$SliderStyle`, `ProgressBar$ProgressBarStyle`,
`Window$WindowStyle` and `Touchpad$TouchpadStyle`; any other class in the file is reported as a warning.
Giving one class twice, once in each form, is an error.

Lua: not bound.

| Type | Header | Purpose |
|---|---|---|
| `SkinLoadSeverity` | `squared/gui/src/skin_load_severity.cppm` | Severity of one skin-loading diagnostics entry |
| `SkinLoadIssue` | `squared/gui/src/skin_load_issue.cppm` | One path-tagged diagnostics entry produced by skin loading |
| `SkinLoadLimits` | `squared/gui/src/skin_load_limits.cppm` | Explicit resource limits applied to one transactional skin load |
| `SkinLoadReport` | `squared/gui/src/skin_load_report.cppm` | Counted result of one transactional skin load |
| `SkinDrawableResolver` | `squared/gui/src/skin_drawable_resolver.cppm` | Resolves one atlas/resource name without exposing storage or backend APIs |
| `SkinFontResolver` | `squared/gui/src/skin_font_resolver.cppm` | Resolve one declared bitmap-font resource without fixing an I/O API |

## Text-entry widgets and the soft keyboard

The Stage raises, moves and stops the platform text-input service based on
`Widget::wants_text_input()`. It returns false by default; `TextField`
returns true, and `TextArea` does unless it is read-only, so a custom text-entry widget opts in by overriding it:

```cpp
class CodeEditor final : public sq::gui::Widget {
public:
    [[nodiscard]] bool focusable() const noexcept override { return true; }
    [[nodiscard]] bool wants_text_input() const noexcept override
    {
        return true;
    }
};
```

Without the override the widget still takes keyboard focus and still receives
`text_input()`, but the on-screen keyboard is not raised for it on Android.

## Downcasting an Actor

squared builds with `-fno-rtti`, so `dynamic_cast` is not available. Use
`actor_cast` instead:

```cpp
for (std::size_t i = 0; i < group.child_count(); ++i) {
    if (auto* widget = sq::gui::actor_cast<sq::gui::Widget>(
            group.child_at(i))) {
        // this child is a Widget
    }
}
```

It accepts null, returns null when the actor does not publish the requested
interface, and has a `const` overload. The target is a type that publishes an
interface of its own (`PublishesInterface`): `Group`, `Widget`, `Button` (and
what derives from it), `Stack`, `Table`, `List`, `TextField` and others. One
that does not, such as `Label`, does not compile. Until 1.72.0 it compiled
and found every widget.

To make your own `Actor` subclass reachable the same way, publish an
identifier and override both `actor_interface` overloads, delegating to your
direct base for identifiers you do not recognise:

```cpp
class MyNode : public sq::gui::Group {
public:
    static constexpr sq::gui::ActorInterfaceId
        actor_interface_id = 0x4D'59'4E'44U;

    [[nodiscard]] void* actor_interface(
        sq::gui::ActorInterfaceId id) noexcept override
    {
        return id == actor_interface_id ? this : Group::actor_interface(id);
    }

    [[nodiscard]] const void* actor_interface(
        sq::gui::ActorInterfaceId id) const noexcept override
    {
        return id == actor_interface_id ? this : Group::actor_interface(id);
    }
};
```

## Drawing the interface

Widgets draw through a `Painter`. `BatchPainter` is the one that puts them on
screen:

```cpp
import sq.gui;

// Once, after the skin's atlas and font are loaded:
sq::gui::BatchPainter painter{batch, font.get()};   // font: the skin's FontPtr
const sq::graphics::AtlasRegion* white = atlas.find_region("white");
if (!painter.set_fill_source(white != nullptr ? &white->region() : nullptr)) {
    // no fill source at all; solid fills are skipped
}
painter.set_viewport(640.0F, 480.0F, graphics.pixel_width(),
                     graphics.pixel_height());

// Every frame, between batch.begin(camera) and batch.end(): your own drawing
// (the Stage lays out and paints its widgets through the same calls).
painter.draw_text("score", 16.0F, 16.0F, font.get(), sq::graphics::Color::white());
```

Keep one painter for the life of the interface. It holds the scratch storage
text is laid out in, so a new painter per frame would allocate again.

Call `set_viewport()` again on resize. Only clipping needs it.

**Pass the skin's `white` region.** Solid fills are drawn from it, so they
share an atlas page with every other widget graphic and the interface costs
one draw call instead of one per fill. Both stock skins ship a `white` region
for exactly this. Passing `nullptr` works and costs a draw call per fill.

Clipping is handled for you: a scroll pane pushes a clip, and anything drawn
inside it is scissored to that rectangle. Nested clips intersect.
