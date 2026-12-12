# squared's widgets, beside Dear ImGui's and scene2d's

Draft, 2026-12-01. Before sqIDE's GUI editor gets its toolbar (icons, a
context strip, a wrench pane: task D), squared's widgets are compared with
the two toolkits squared's own owes most to: libGDX's **scene2d.ui** (its
shape: actors, a Table of cells, a Skin of named styles; squared's default
skin is libGDX's) and **Dear ImGui** (the widget set every tools
programmer knows, and its habits for dense editors). What each has that
squared lacks, what to take, what to leave, and what it asks of skins.

## What squared has

| squared (sq.gui, sq.stage, sq.dialogs) | scene2d.ui | Dear ImGui |
|---|---|---|
| `Actor`, `Group`, `Widget` | `Actor`, `Group`, `Widget`, `WidgetGroup` | (immediate mode: no objects) |
| `Table`, `Cell`: span, grow (x, y), fill, pad (insets), align | `Table`, `Cell`: colspan, expand, fill, pad, **space**, align, **uniform**, **min/pref/max size**, **defaults()** (table, row, column) | `BeginTable`: columns, sizing policies, sort, resize, freeze rows |
| `LinearLayout` | `HorizontalGroup`, `VerticalGroup` (wrap) | `SameLine`, `BeginGroup` |
| `Stack` | `Stack` | (none) |
| `MarginContainer`, `Panel` | `Container` (background, size, fill) | `BeginChild` (a framed region) |
| `ScrollPane` | `ScrollPane` (flick, overscroll, fade bars) | child windows scroll |
| `Space` (1.7.0) | an empty `Cell` (`add()`) | `Dummy`, `Spacing` |
| `Separator` | (an Image) | `Separator`, **`SeparatorText`** |
| `Label` | `Label` (wrap, ellipsis, font scale) | `Text`, `TextColored`, `TextWrapped`, `LabelText`, `BulletText` |
| `Button` (label, icon drawable or **glyph**) | `Button`, `TextButton`, `ImageButton`, `ImageTextButton` | `Button`, `SmallButton`, `ArrowButton`, `ImageButton`, `InvisibleButton` |
| `ToggleButton`, `CheckBox`, `RadioButton` + `ButtonGroup` | `CheckBox`, `ButtonGroup` (min, max checked) | `Checkbox`, `CheckboxFlags`, `RadioButton` |
| `TextField` (one line) | `TextField`, **`TextArea`** | `InputText`, **`InputTextMultiline`**, `InputInt/Float` (with **± steps**) |
| `Slider`, `ProgressBar`, `NumberField` (1.11.0) | `Slider`, `ProgressBar` | `Slider*`, **`Drag*`** (drag a number to change it), `ProgressBar` |
| `Image` | `Image` (scaling, align) | `Image` |
| `List` (bound, virtual rows) | `List` (selection) | `ListBox`, **`Selectable`** |
| `Joystick`, `TrackPad` | `Touchpad` | (none) |
| stage panes: center/side/top/bottom, modal (`PaneShape`), `PaneFrame` | `Window` (title, movable, modal), `Dialog` (content and button rows, result) | windows, **`BeginPopupModal`** |
| `FileDialog`, the Settings screen | (none) | (none; ImGuiFileDialog is a separate project) |
| `LayoutView` (an editor's preview) | (none) | (none) |
| `Choice` (1.10.0) | **`SelectBox`** | **`Combo`** |
| (none) | **`Tree`** (nodes, expand, select) | **`TreeNode`**, **`CollapsingHeader`** |
| (none) | **`Tooltip`**, `TooltipManager` | **`SetTooltip`**, the "(?)" help marker |
| (none) | (none) | **`TabBar`**, `TabItem` |
| `ContextMenu` (1.67.0) | (none) | **`BeginPopupContextItem`** (a context menu), `MenuBar`, `MenuItem` |
| (none) | **`SplitPane`** | (docking) |
| (none) | (none) | **`ColorEdit`**, **`ColorPicker`**, `ColorButton` |
| (none) | (none) | `PlotLines`, `PlotHistogram` |
| ad hoc (the GUI editor's palette) | **`DragAndDrop`** (source, target, payload) | `BeginDragDropSource/Target` |
| (none) | `Actions` (fades, moves, sequences) | (none) |

## What to take

In the order the GUI editor's toolbar needs them (task D), then the rest.

1. **`Choice`**: a value from a short list, shown closed as its value and
   opened as a list under it (scene2d's `SelectBox`, ImGui's `Combo`). On a
   phone the open list is a pane at the bottom when it would not fit. The
   wrench pane's "Onion skin: Disabled" is one.
2. **`NumberField`**: a number you can type, step (− and +) and drag
   sideways to change (ImGui's `Drag*` and `InputFloat` steps; Pixel
   Studio's slider beside a value box is a `Slider` and a `NumberField` in a
   row). Dragging suits a finger better than a thin slider: coarse by
   default, fine with a second finger down.
3. **Icons**: `Button` already shows a glyph in any font. What is missing is
   the font and the names: Nerd Font's symbols (sqterm carries them), a
   name to codepoint table made from Nerd Fonts' `glyphnames.json` at build
   time, an `"icon": "md-pencil"` key on `button` and `label` (and an `icon`
   node, a glyph alone), and **`IconPicker`**: a searchable grid of them, by
   name and set (md, fa, cod, dev, ...), which the GUI editor's properties
   sheet opens for an `icon` key and an app may show too.
4. **`HelpMarker`**: ImGui's "(?)": a small round button that opens a
   tooltip-like card of text, closed by a tap anywhere. Pixel Studio's "?"
   beside a field. With it, **tooltips** on a long press (scene2d's
   `Tooltip`, ImGui's `SetTooltip`): a phone has no hover.
5. **`ContextStrip`**: a row of items (thumbnails, or a name each), one
   selected, scrolled sideways, with **+** and a **wrench** at its end
   (Pixel Studio's frames and layers). A horizontal `List` and two icon
   buttons; the wrench opens the item's pane.
6. **Titled panes**: a pane's frame with a title and a close button
   ("Animation / Frame 1 ×"), scene2d's `Window` title bar on squared's
   panes; `Dialog`'s split of content and a row of buttons with a result.
7. **Table, as scene2d's**: `space` (a gap between cells, not around the
   outer ones), `uniform` (cells of a row or column the same size), `min`,
   `pref` and `max` sizes, and **`defaults()`** for a table, a row and a
   column (`"defaults": { "pad": 8 }` in a layout file): the GUI editor's
   step 5, which waited for this.
8. **`Tree`**: nodes that open and close, one selected (scene2d's `Tree`,
   ImGui's `TreeNode`), and **`CollapsingHeader`**, a section of a sheet
   that folds. The GUI editor's tree sheet and the Settings screen's
   sections are both.
9. **`Tabs`**: a row of tabs with the pages they show (ImGui's `TabBar`):
   sqIDE's Code, GUI and Terminal could be one. Done as `TabbedPane`
   (1.16.0): the tabs along the bottom, as every exit is, in a thumb's
   reach; a tab's "x" (closable) tells its owner. A layout node for it
   comes when a layout needs one.
9b. **`Drawer`** (done, 1.18.0): a panel behind a small tag at an edge,
   opened by a tap or a pull on the tag, never by an edge swipe; pinned
   beside the content when there is room. The rebuild's "quiet by default".
10. **Context menus** (done, 1.67.0: `ContextMenu`): a long press opens a
    small menu at the finger (ImGui's `BeginPopupContextItem`), a popup
    that has the keys while it is open. sqterm made one for its sessions;
    it belongs in squared.
11. **`TextArea`**: more than one line (scene2d's `TextArea`, ImGui's
    multiline input).
12. **Drag and drop**: a source, a target and a payload (scene2d's
    `DragAndDrop`), in place of the GUI editor's own.
13. Later, when an app asks: `ColorPicker` and `ColorButton` (a palette like
    Pixel Studio's), `SplitPane`, `SeparatorText`, plots, actions.

## What to leave

- **Immediate mode.** ImGui rebuilds the UI each frame from code; squared's
  is retained, made from layout files and C++ writers, bound to the model
  through the telegraph. ImGui's widgets and habits are taken; its way of
  building is not.
- **Docking and free windows.** A phone shows a screen and its panes.
- **Hover.** Every hover state becomes a long press or a tap.

## Skins

Every new widget needs a style, and every style needs what to draw. Today's
default skin is libGDX's test skin, "uiskin": a 2013 desktop look, drawn at
one size, from an atlas whose pictures (`default-round`, `default-select`,
`tree-plus`, `default-window`, ...) cover scene2d's own widgets and nothing
else: no tooltip, tab, strip, help marker, number field or icon picker.

So: **a new default skin is needed.** The proposal:

- **Drawn from tokens, not pictures.** A skin is a palette (background,
  surface, raised, accent, text, dim, danger), a corner radius, a stroke
  width, spacing (padding, gaps) and fonts (text, mono, icons); each
  style's drawables are made from them (rounded rectangles, outlines,
  nine-patches drawn once) when the skin loads. Every widget, new or old,
  gets a style from the same tokens, so nothing is ever missing art.
- **Touch sizes.** 44 to 48 units for anything tapped (ButtonStyle's 44
  already); text at a phone's reading size.
- **Dark first, with a light variant**: the same tokens, other colours.
  sqterm's cyberpunk palette is a dark one already.
- **Icons in the skin**: the icon font is a skin font, like the text one.
- **uiskin stays**, as an optional skin (and a test that an atlas skin
  still loads), no longer the default.

The GUI editor's preview draws a layout with the app's skin, so an app that
keeps uiskin sees its own look there.

## Looks: a cartridge (decided 2026-12-01)

More than a skin: a **look** is a cartridge (sqcart, `"kind": "look"`) of
everything an app's appearance is, chosen in Settings like any preference,
kept packed (`.sq`), installed by pkg or opened from shared storage.

| In the look | What |
|---|---|
| `look.json` | its tokens (the palette, radius, stroke, spacing, touch size), and its fonts and icons by role |
| `fonts/` | `.ttf` (sq.font, FreeType) or `.fnt` (bitmap) for text, mono and icons |
| `icons/` | the icon font's names (Nerd Font's `glyphnames.json`, or a look's own set) |
| `skin/` | optional: a libGDX skin (`skin.json`, an atlas) over the tokens, for art tokens cannot draw |
| `shaders/` | later: a style's effects (a glow, a blur behind a pane) |

- **Layers.** squared's built-in tokens (the default look, compiled in: an
  app always has one, offline, with no cartridge) → the look's tokens → the
  styles drawn from them → the look's skin, over them → the app's own
  styles. Each layer changes only what it names.
- **What it needs.** A look's manifest `requires` what it does not carry (a
  font package, an icon set): pkg installs those, and a look whose needs are
  not met is listed as such in Settings, not loaded.
- **Choosing one.** A preference (`look`, the cartridge's id), read as the
  Stage loads its skin; changing it builds the skin again, as a lost
  context does.
- **Apps can pin one** (their own look in their assets) or leave it to the
  user.
- **Safe to load.** Data only: no code. Shaders, when they come, are
  checked and compiled by squared, a failed one dropped for the style's
  plain look.

## Hand-made widgets: one standard for the palette (decided 2026-12-01)

The GUI editor's palette lists squared's widgets and every hand-made one
that conforms to this standard: a **widget descriptor**, a JSON file beside
the widget. Two kinds share it:

- **Code widgets**: a C++ `gui::Widget` the app registers by name
  (`stage.custom("swatch", make)`), used in a layout as a `custom` node.
- **Components**: no C++ at all, a layout fragment with parameters, built
  from nodes that exist (a labelled slider, a card). Previewed exactly.

### Where they come from

- The workspace's own: `widgets/<name>.json` (a code widget's sources beside
  it, in `sq_app/src/widgets/` as any other).
- Packages: sqcart cartridges of kind `widget`, installed with pkg, carrying
  the descriptor and, for a code widget, its sources (built into the app as
  `uses` builds squared's modules). A workspace's own wins over a package's
  of the same name, which is said.

### The descriptor

```json
{
  "name": "swatch",
  "label": "Swatch",
  "icon": "md-palette",
  "group": "Pickers",
  "note": "A colour, in a square.",
  "keys": {
    "size":  { "type": "number", "min": 16, "max": 128, "default": 48, "note": "Its side" },
    "round": { "type": "bool", "default": true },
    "shape": { "type": "text", "one_of": ["square", "circle"], "default": "square" }
  },
  "preview": { "type": "image", "text": "white" }
}
```

| Key | What |
|---|---|
| `name` | Its node's name: lowercase words, digits and `_`; unique in the app |
| `label`, `icon`, `group`, `note` | The palette's entry: its words, a Nerd Font icon (sq.icons), the group it is listed under, and what a long press says |
| `keys` | Its properties, each with a `type` (`bool`, `int`, `number`, `text`, `icon`, `style`), a `default`, and `min`/`max` or `one_of` when it has them: the editor's properties sheet edits them with the right control (a check box, a NumberField, a Choice, the IconPicker), and the build checks a layout's against them |
| `preview` | A code widget's stand-in for the editor, which cannot run the app's C++: one node of squared's own (a table of them for more), drawn at its place. `{"key": "size"}` in a number's place takes that key's value |
| `layout` | A component's whole: one node of squared's own, `{"key": "label"}` where a parameter goes. Instead of `preview` (it is its own) |

A layout uses either kind the same way:

```json
{ "type": "custom", "name": "swatch", "size": 64, "grow": true }
```

### What squared does

- **A custom node carries its keys.** The layout keeps them (beside the
  node's words), the build checks them against the descriptor (unknown key,
  wrong type, out of range: refused by name, as built-in nodes' are), and
  the widget's maker reads them: `make(stage, keys)`, `keys.number("size",
  48)`.
- **A component is expanded** where it is used, by the build: its `layout`
  with the node's keys in place, its cell keys the node's. The app needs no
  registration.
- **sqgui-gen** reads `widgets/` and installed widget packages; the editor
  reads the same.
- **Binding** (a hand-made widget showing a model's value and sending
  `set`) comes later: an interface a widget implements, `bind` in the
  descriptor saying which value types it shows.

### The editor

- The palette: squared's widgets, then the workspace's, then packages', by
  `group`; scrolled sideways when they do not fit.
- The properties sheet: a widget's cell keys, then its descriptor's keys.
- A code widget is drawn from its `preview`, outlined as hand-made; a
  component from its `layout`.
- A descriptor that is wrong is listed with its problem, not offered.

## Order

1. The new default skin (tokens), with every existing widget's style
   (done: `gui::Tokens`, `make_token_art`, `apply_tokens`; the Stage draws
   with it). Then looks as cartridges, chosen in Settings.
2. Icons: the Nerd Font symbols, the names, the `icon` key, `IconPicker`.
3. `Choice` (done, 1.10.0: on popups, `gui::Popups`, which a help marker's
   card and context menus will use too), `NumberField` (done, 1.11.0),
   `HelpMarker` (done, 1.13.0; long-press tooltips were the Ui's already),
   titled panes.
4. `ContextStrip`; then the GUI editor's toolbar (D) from these.
5. Table's `space`, `uniform`, sizes and `defaults()`.
6. `Tree`, `CollapsingHeader`, `Tabs` (done, 1.16.0: `TabbedPane`), context menus (done, 1.67.0), `TextArea`, drag and
   drop, as the editors need them.
7. Hand-made widgets: descriptors, custom nodes' keys, components, the
   palette from them (above); then binding them.
