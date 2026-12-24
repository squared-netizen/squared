# gui &mdash; internals

The libGDX-flavoured widget set, skinning, the internal `Ui` host, and the
scene graph under them: `Actor`, `Group`, `Widget` and input routing. Until Sprint 1
the scene graph was its own module, `scene2d`. It merged here because `gui`
was its only user, `Widget` derives from its `Group`, and the seam had bred
duplicate key and modifier types (deduplicated in Sprint 3).

Programmer counterpart: [../programmer/gui.md](../programmer/gui.md)

Layouts (the node table, `check`, `LayoutWriter`, `instantiate`): [layouts.md](layouts.md).

- Public types: 66

## Layout

```
gui/
  module.cppm    sq.gui, re-exporting every partition (and sq.graphics,
                 sq.app, sq.data, sq.files, sq.messaging, which they use)
  *.cppm         30 partitions: the widgets, Skin, the scene graph, layouts,
                 and input.cppm (the input-routing types together)
  src/           38 supporting partitions, the internal ones in detail/, and
                 the module's implementation units
    detail/      private (7.7): ui.cppm, actor_root.cppm, pane_frame.cppm;
                 gui_detail.cppm, build_row.cppm
  test/
  Makefile
```

Types with no out-of-line definitions have no `.cpp`. Adding one means adding
its file to `SOURCES` in the module's `Makefile`. See
[file-layout.md](file-layout.md).

## Notes

`Skin` is the module's largest resident cost: ten
`std::unordered_map<std::string, T>` members, 688 bytes of object plus a heap
node per entry. See [standard-library-deviations.md](
standard-library-deviations.md).

`Ui` owns the `ActorRoot`, the content widget, and the panes shown over it.
It is the only type that knows about `sq::app`, which keeps the widget set
free of any platform dependency.

`gui/src/detail/gui_detail.cppm` holds the helpers that used to sit in
`gui.cpp`'s anonymous namespace: colour multiplication, dimension clamping,
UTF-8 cursor stepping, font-path validation, and the `style_or_default`
template. They are `inline` in `sq::gui::detail` because several
translation units now need them. The header is not installed.

**Text cut to a length** goes through `cut_text( text, most )`
(`gui/text_cut.cppm`): at most `most` bytes, never inside a UTF-8 character,
so a cut never draws half a glyph. `shortened( text, most, more )` adds
`more` ("..." by default) when it cut. Menus, trees and apps' lists (sqIDE's
Problems and History) all use it rather than a byte `resize`.

`Widget` publishes `actor_interface_id` so `actor_cast<Widget>()` recovers it
from an `Actor&` during tree traversal. `Ui`, `Widget` and `Stack` all walk
actor trees this way; none of them uses RTTI. See
[Downcasting without RTTI](#downcasting-without-rtti).

`Widget::wants_text_input()` decides whether focusing a widget raises the
platform soft keyboard. `TextField` returns true; everything else returns
false. `Ui` reads it in three places and no longer names `TextField` at all,
which is why `ui.cpp` does not include `text_field.cppm`. Any custom text-entry
widget can opt in by overriding it. A tap on the widget that has the focus
asks the service to start again even when it says it is active (12.3d): the
person may have put the keyboard away (back, or the keyboard's own button),
which the service is not told of, and tapping the field is how they ask for
it back. The template's service shows the keyboard once every finger is up,
not as the finger goes down: shown during the touch, Android put it away
again when the touch ended (sqterm on the phone, 2026-11-04).

**Text typed with Ctrl, Alt or Meta** (12.3d) goes to `Widget::key_text`,
not `text_input`: `Ui::text_input( text, modifiers )` picks by the event's
modifiers (Shift alone is typing). The default returns false, so a
`TextField` leaves Ctrl-C alone instead of inserting a `c`, as a desktop's
fields do; a terminal makes a control character of it. A second virtual
rather than modifiers on `text_input`: an overload would hide the other in
every widget that overrides one (`-Woverloaded-virtual`), and each existing
`text_input` would have to learn to ignore modified text. The platform sends
it (the template's `entry.cpp`): with those modifiers held, the character
the key types without them; when the key types something else with them
held (AltGr), that, as plain text.

## A text field's commit, and a slider held (7.5a)

The Stage needs to know when a text edit is finished, and whether the user
holds a widget. `TextField` gained a commit callback (a function pointer and
a `void *`, 16 bytes, over `std::function`'s 32: priority 1, and the Stage
needs no captures), an `edited_` flag set by every change the user makes
(typing, Backspace, Delete; not `set_text`), and `focused()`. Enter commits;
losing the focus commits only when `edited_`, so tapping in and out sends
nothing. `TextField` grew from 248 to 264 bytes; `edited_` fits in padding.
`Slider::dragging()` reads the existing `drag_pointer_`: no new state.

The check box and the slider keep their `std::function` change callbacks
(debt from before); the Stage's lambdas capture two pointers, which both
libraries store in place, so binding allocates nothing for them.

## The host made internal (7.7)

Decided 2026-10-27, the user's picks: the `Ui` and the tree's root internal;
`Dialog` removed; `Window` folded into a lean pane frame; the skin's own
`pane` style for it; `Actor`, `Group` and `Widget` kept apart.

**Internal** means `src/detail/`: not listed in the programmer pages. The
names stay in `sq::gui`, so the demo (on the `Ui` until Sprint 9) changes
two include lines and nothing else. Since 7b.4 they are partitions
(`sq.gui:src.detail.ui`), re-exported by `module.cppm` like the rest: a
partition is private to its module, and stage uses them. `sq::Stage::ui()` went private with it;
the stage tests reach it through `detail::StageProbe`.

**`gui::Stage` became `ActorRoot`**, so the one Stage an app sees is
`sq::Stage`. Unchanged inside: a root `Group`, `hit`, and `dispatch_input`'s
capture, target and bubble phases. `Actor` and `InputEvent` name it as a
friend.

**`PaneFrame` (168 bytes) took `Window`'s place (304)**: what a pane used of
it, a background drawn from a window style, a content table inside the
style's insets, and `modal`. Gone with it (the title bar and close button
came back in 1.15.0: drawn from the window style's `title_*` and `close_*`,
the bar at the bottom since 1.15.1 (exits are at the bottom: a thumb's
reach) with the content above it, the mark an ASCII "x" (a skin's font may
have no "×"), the button pressed and released to close): the
title and its bar, the close button and its hover and press state, dragging, resizing, the minimum-size
request, centring and keeping inside the parent (the Stage places panes),
the close request and escape-to-close (`Dialog`'s), and two `std::string`s
(the style is a `std::string_view` to a literal). The `Ui`'s overlay entry
lost its centring flag (16 bytes, from 24), and `prune_closed_windows` went:
nothing asks to close itself now. A tap on the frame between its widgets
stays on it; a modal frame takes any tap, as before.

**`Dialog` (a `Window` with two tables and a `std::function` result) and
`Ui::show_dialog` were removed**, with nothing using them: a question is a
pane layout. `WindowStyle` stays as it is: the skin loader reads libGDX's
`Window$WindowStyle` into it, title fields and all, and the frame uses its
background, insets and modal dim.

**The pane look** comes from the skin itself: `uiskin.json` gained a `pane`
window style on `default-pane`, the skin's own pane background, since
`default-window` has a title bar painted into its nine-patch (the grey band
seen on the phone in 7.3). Noted in the skin's `NOTICE.md` as a change from
libGDX's copy; embedded again (`tools/embed_files.sh`). Not done in code: a
look made by code beside the skin would not follow a skin that is changed.

**Tested** in `test/pane_frame_test.cpp` (new): a pane shown with no size
takes its preferred one (the table's and the insets); laid out, the table
sits inside the style's insets; painted, the style's background fills it, and
nothing dims behind it until it is modal; a tap on the frame between its
widgets stays there, a tap outside a non-modal pane reaches the screen, and
one outside a modal pane goes nowhere; a style the skin lacks is its
`default`; closed, the screen takes taps again. The Stage's pane tests run
on it unchanged, with the frame's `pane` style checked against the skin's.

**`Actor`, `Group`, `Widget` stay three types.** Merging them saves no bytes
(the vtable and members are the same), and a widget's children may be any
actor; the programmer pages now say that `Widget` is what an app subclasses.

## What a screen keeps (7.6)

For the Stage's kept screens (stage's developer page): `TextField::edited()`
reads the existing `edited_`, and `restore_edit( text )` is `set_text` with
`edited_` set, so the restored edit commits as a typed one does. `ScrollPane`
and `TextField` publish interface ids (`SCRL`, `TXTF`), so the Stage finds
them with `actor_cast`; no storage, two vtable slots each, as every
interface. `List::restore_scroll( offset )` keeps the offset in `wanted_`
(4 bytes, in padding: the List is 384 still) and `layout` scrolls to it as
far as the count allows, until it reaches it; `set_scroll_y`, a drag's or
the app's, clears it. A plain clamp at restore time would lose the place,
since a list shown again after the process ended has no count until the
model sends it. `Table::release_kept()` swaps the `Lines` pool with an empty
vector when none is borrowed (not from inside a layout), so low memory can
free it; `kept_count()` is for the Console and the test.

## `List` (7.5b)

`list.cppm`, `src/list.cpp`; built by `instantiate` for a `list` node, bound by
the Stage. 400 bytes (libc++, 64-bit; 384 under libstdc++, before 2026-11-02): the row's copy (a vector of nodes, the
layout's words and numbers), the hooks, the row tables and the row each
shows (two vectors), and a few floats.

- **One height.** The first row table is built when the list is first
  measured, and its preferred height is every row's. Measuring builds it, in
  `preferred_size`, which is `const`: a `const_cast`, since a `List` is never
  made `const` (one widget tree, owned by the Ui). Chosen over measuring in
  `layout`: by then the parent has laid it out at a size it did not know.
- **Tables reused.** `layout` builds tables up to the height's rows plus one
  (however it is scrolled, no more rows show at once), at most
  `max_rows_built` (64). Row `r` is in table `r` modulo the tables: scrolling
  one row moves one row to another table, the one that left the screen;
  the others are not touched, so their bindings stay. `place` tells the
  owner (`set_on_row`) when a table's row changes, positions it at
  `r * height - scroll`, and hides the tables past the count or the foot.
- **Laid out again on a new size, not on a move.** Unlike Table, Stack and
  the other containers, which mark each child stale as they place it, `place`
  marks a row table stale only when its width or height changes (a rotation,
  the list given another width). A scroll moves every row, and lays out
  only the ones whose values changed (a row coming on screen gets new
  values, which mark it stale). Until 2026-11-02 a new size did not either:
  `Actor::set_size` stores a size and nothing more, so after a rotation the
  rows not touched since kept their portrait layout, their count and button
  in mid-screen (hello's numbers). `stage_test`'s `rotation_lays_out_once`
  checks every row on screen fills the list, before and after.
  Variable heights were not taken: they need every row measured, or a
  guess the scroll corrects, for a case no app has yet.
- **Drag to scroll.** Its own `pointer_event` scrolls when no row's widget
  took the finger (a label, a row's padding). A finger on a row's button is
  the button's (Ui captures the pointer for it) until it has moved
  `drag_slop` (8 units) up or down: then the list takes it
  (`intercept_pointer`, see [Taking a pointer](#taking-a-pointer-1640)),
  the button is cancelled (it lets go: no tap), and the rest of the drag is
  the list's own `pointer_event`. Until 1.64.0 the list watched with a
  capture-phase listener (a `std::function`, copied into a vector on every
  pointer event) and turned the move into a cancel itself.
- **Copying the row**, not pointing at it: a C++ screen's layout lives in the
  Stage's scratch, which a C++ pane writes over, and rows are built later
  (a rotation adds tables). The words and numbers are copied whole (offsets
  stay valid); a screen's are a few hundred bytes.
- **Built without the check** (`detail::build_row`): the row's uids need the
  list around them, which the copy does not have, and the layout it came
  from passed `check` already.

## A `Table`'s layout allocates nothing (7.5b)

`measure` and `layout` worked in six `std::vector<float>`s made each time;
once the Stage lays out every frame that something changed (a bound value,
a list scrolled), that was an allocation a frame. They now borrow `Lines`
(columns and rows) from a pool kept in `table.cpp`: a table measured inside
its parent's measure or layout borrows the next one, so each depth of
nesting has its own, and they keep their capacity. Once each depth has been
laid out at its largest, a layout allocates nothing. The pool is a
`std::vector<std::unique_ptr<Lines>>` (pointers, so growing it never moves a
`Lines` in use), grown to the deepest nesting seen, and is the UI thread's
alone, as the widgets are. Chosen over vectors in each `Table`: 6 &times; 24
bytes in every table, a list's rows included (priority 1).

## Downcasting without RTTI

`Actor::actor_interface(ActorInterfaceId)` is the framework's replacement for
`dynamic_cast`. Each Actor-derived interface publishes a
`static constexpr ActorInterfaceId actor_interface_id` and overrides the query
to answer its own identifier, delegating to its direct base otherwise:

```cpp
[[nodiscard]] void* actor_interface(ActorInterfaceId id) noexcept override
{
    return id == actor_interface_id ? this : Actor::actor_interface(id);
}
```

Delegating up the chain is what keeps an interface published anywhere in the
chain reachable: `actor_cast<Group>` on a `Widget` still resolves, because
`Widget` hands the unknown identifier to `Group`.

`actor_cast<Interface>(actor)` supplies the identifier and restores
the pointer type. It accepts null and has a `const` overload.

Cost: one virtual call, no storage. `Actor` already had a vtable, so the two
extra slots are free, and the call is cheaper than the `dynamic_cast` it
replaced. Identifiers are four-character constants owned by the layer that
publishes the interface; the framework reserves values whose high byte is
`0x00`. `Group` uses `0x47'52'50'01`, `Widget` uses `0x57'44'47'54`.

**Adding a layer:** derive from `Actor` or `Group`, publish an identifier,
override both overloads, and delegate to your direct base. Nothing in the scene
graph needs to know your type exists.

## Scene graph notes

`Actor` and `Group` are mutually recursive: `Actor` forward
declares `Group` for its parent pointer, `Group` includes `Actor` because it
derives from it. `InputEvent` forward declares `Actor` for the same reason,
which is what lets `input_listener.cppm` stay a two-line header.

## Safe area

`Ui` keeps one `Insets` (16 bytes, no allocation) and applies it in a single
private function, `place_content()`, which `set_content()`, `resize()` and
`set_safe_area()` all call. Before it existed each of the first two set the
content's bounds to the full viewport on its own; routing them through one
place is what makes the insets survive both. The content rectangle is the
viewport minus the insets, clamped at zero so oversized insets give an empty
rectangle rather than a negative size. Pointer coordinates are untouched: a
point is still in viewport space, and widgets outside the content rectangle
simply are not hit.

Panes are not inset by the `Ui`: their owner, the Stage, places them inside
the safe area itself (`place_panes`), since a pane's place (an edge, the
middle) is the Stage's to decide.

Cost: one call to `place_content()` per resize or content change; nothing per
frame.

## The pinch's owner (12.6b)

The Stage recognises a pinch; the `Ui` only offers it. `Ui::pinch( event )`
at `begin` walks from `widget_at` (the topmost widget under the middle, the
top modal pane's rule included) up the parents, skipping disabled ones, and
asks each `Widget::pinch` with the middle made local (`stage_position`, a
walk to the root). The first to say yes is `pinch_owner_`, a plain pointer
(8 bytes of `Ui`); `change` and `end` go to it, and `end` clears it. It is
cleared, as a pointer capture is, wherever its widget can go: `set_content`
(the whole tree), `close_pane` (when it is in the pane). A pane shown over
it does not clear it: the fingers are still on that widget.

`Widget::pinch` is a virtual (one vtable slot, no bytes per widget), over a
listener on the input-event path: the pinch is not a pointer event, has no
capture or bubble phase, and is asked at most once per widget per pinch.
Chosen over a `PinchHandler` registered with the Ui (a table of pointers to
keep in step with the tree: priority 1 and 4 both say no).

## Taking a pointer (1.64.0)

A finger that went down on a button inside a `ScrollPane` was the button's
to its release: the button handled the down, so the `Ui` captured the
pointer for it and stopped the event, and the pane, a parent seeing only
the bubble phase, never saw the drag. The pane did not scroll, and a finger
lifted over the button still clicked it. `List` and sqIDE's `Scroller`
each worked round it with a capture listener of their own.

The way round is now the framework's, for any container:

- **`Actor::input_capture( event )`**, a virtual called on each actor
  between the root and the target in the capture phase, before its capture
  listeners. No listener, no `std::function`, nothing allocated.
- **`Widget::intercept_pointer( event )`**: `Widget::input_capture` makes
  the pointer event local and offers it. True takes the pointer:
  **`InputEvent::claim()`** handles and stops the event, and records the
  widget.
- **`Ui::pointer`**, seeing a claim by a widget other than the target,
  moves the pointer's capture to it, sends the target a `pointer_cancel`
  (every widget already lets go on one, unclicked: the pinch and the
  long-press tooltip send it too), and drops a long-press tooltip waiting
  on that finger. The rest of the pointer goes to the claimer's
  `pointer_event`.
- **`Widget::keeps_drag( dx, dy )`**: asked of each widget from the target
  up to the offering one, once the finger has gone more than
  `Widget::touch_slop` (8 units, a pane's and a list's `drag_slop`) from where it went down, with how far it
  went. A widget a finger drags itself (`Joystick`, `SwipeKey`, `TrackPad`,
  `TextArea`, `CodeView`, `IconPicker`, `LayoutView`) says true; `Slider`,
  and a `NumberField` pressed on its value, say true for a drag across;
  `ScrollPane` and `List` say true for a drag along a way they have
  somewhere to scroll. When one does, the offering widget is shown a
  `PointerAction::cancel` for the move instead: the pointer is not its (a
  pane stops watching it). Nearer than the slop nothing is asked: a finger's
  first wobble decides nothing. The walk is a few virtual calls per
  ancestor, as the local coordinates' walk already is.
- **`InputEvent::down_x` and `down_y`**: where the pointer went down, in
  stage coordinates, which `keeps_drag` needs. The `Ui` keeps them with the
  pointer's capture (its map's value is now a widget and a point, 16 bytes
  instead of 8, no allocation more).

`ScrollPane` takes a finger once it has moved more than the slop from where
it went down, along a way it scrolls (`set_axes`: up and down, the default,
across, or both) and has somewhere to scroll; it scrolls by all of the way
the finger went, so what was under it stays under it. A finger that moves
the other way first is not the pane's: the pane stops watching it, and it
is the widget's (a slider dragged), or a pane's around that scrolls that
way. A pane with nothing to scroll leaves every finger alone.

Scrolling across, the child has its preferred width (at least the pane's),
and the height of the pane unless it scrolls up and down too. Two floats
and a byte more (`scroll_x_`, the pointer's last x, the axes), which
padding makes 16 bytes: a `ScrollPane` is 240 bytes, from 224.

**A pane in a pane** (or a `List` in one): the inner one keeps the drags
along what it scrolls, and what it cannot scroll, at its end, goes to the
panes around it, the nearest first (`ScrollPane::scroll_outer`, a walk up
the parents with `actor_cast`, nothing allocated): a list flicked past its
last row scrolls the page on, as Android's nested scrolling does. Back the
other way, the inner one scrolls first. Only along the inner one's own
axes: a drag up a pane that scrolls up and down never moves the one around
it across. An outer pane that scrolls moves the inner one and the finger's
place in it, so the inner one adds what the outer ones scrolled to where it
last saw the finger; without that, the next move would read the outer
scroll as the finger's and scroll back. A drag that starts the inner one's
way at its end (a pane at its top, dragged down) goes out the same way.

Tested by `gui/test/scroll_claim_test.cpp`; `stage_test` still checks a
list's drag from a row's button.

Not done: a pane does not fling (a drag stops where the finger does), and
`List` scrolls up and down only, as before.

## BatchPainter

The concrete end of the widget set: every `Painter` call becomes a quad in a
`SpriteBatch`. It owns neither the batch nor the font.

**Fills come from the skin's `white` region, not a texture of the painter's
own.** That is the whole reason `set_fill_source()` exists. A painter with its
own 1x1 white texture forces a texture switch at every fill, and therefore a
draw call; taking white from the atlas means fills share a page with every
other widget graphic and a whole interface can be one call. The test measures
both: four sprites, one draw call with the skin's white, four draw calls
without.

Passing null is supported and creates an owned 1x1. It is the fallback, not
the intent.

**Text goes through one scratch layout.** `measure_text()` and `draw_text()`
lay text out into a `GlyphLayout` member, `text_layout_`, rather than a local.
Its storage grows to the longest text the painter has handled and then stays,
so painting text allocates nothing once that has happened. A local layout per
call allocated twice per text, and widgets measure and draw every frame: that
was all 8 to 10 allocations per frame the demo made (Sprint 3, task 3.0). Cost:
`sizeof(BatchPainter)` 472 → 536 bytes, plus the kept storage (56 bytes per
glyph of the longest text). The base `Painter::measure_text()` still uses a
local layout; it has no state of its own, and `BatchPainter` overrides it.

**A null font is the painter's default** (1.15.1), as `Painter` says: a
style the skin file does not name (the libGDX-format `uiskin.json` has no
class for `Choice`, `NumberField` or `HelpMarker`) has no font, and before
this `BatchPainter` drew its words as nothing, on a phone only: the tests'
painters draw no text. `ScaledPainter` takes the default first too, so it
is drawn to scale like any other.

**Made with room for 64 glyphs on 4 lines** (7.8; `k_reserved_glyphs`,
`k_reserved_lines`, through `GlyphLayout::reserve` in the constructor): 3,744
bytes, taken when the window's `Drawing` is made, not in a frame. Found on
the phone (pkg58's run, site 2): a bound value that grew as it came (a row's
"number 10" after "number 9") grew the layout to 9 glyphs, 504 bytes, in a
frame. Priority 1 traded both ways: a few KB taken up front, known before
the first frame (§4: sized at init), against an allocation in a frame. A text
longer than 64 glyphs still grows it once.

### Clipping

`push_clip`/`pop_clip` map onto `SpriteBatch::set_clip`, which takes a scissor
rectangle in framebuffer pixels.

The conversion lives here rather than in the batch because only the caller
knows its own camera and drawable size; `set_viewport()` supplies both. The
GUI measures y downwards from the top and a scissor measures upwards from the
bottom, so `bottom = pixel_height - top - height`. Getting that wrong clips
the mirror image of what was asked for, which is why the test asserts the
exact scissor values rather than that clipping "happened".

Nested clips intersect: a child may narrow what its parent allowed, never
widen it.

The stack is a fixed `std::array` of 16, not a vector: push and pop run per
frame, and a container that could allocate in the frame loop is what the
memory rules exist to prevent. Past 16 the parent's clip stays in force -
overdrawing is wrong in a way you can see, clipping to the wrong rectangle is
wrong in a way you cannot.

**Why the batch owns the scissor.** Changing it requires flushing, because it
cannot change part-way through a draw call. Anywhere else the flush and the
change could be desynchronised, and forgetting the flush does not fail loudly:
it tears, intermittently, depending on what was queued. `end()` clears any
clip, so one frame cannot restrict the next.

## An ODR violation the first link exposed

`detail::parse_record` and its siblings were defined in
`graphics/src/detail/bitmap_font_detail.cppm` without `inline`, so
`bitmap_font.o` and `glyph_layout.o` both emitted them. Archiving never
noticed; the first executable to link both objects failed.

That had been latent since the font code was written, and would have surfaced
in an application rather than here. The whole tree is now checked with

```sh
g++ main.cpp -Wl,--whole-archive build/release/lib/*.a -Wl,--no-whole-archive
```

which forces every object of every archive into one binary. It is worth
re-running after adding anything to a `detail/` header.

## Style classes are matched on their last name

A skin file keys each style table by a Java class name:
`com.badlogic.gdx.scenes.scene2d.ui.Label$LabelStyle`. The loader compares only
what follows the last dot (`Label$LabelStyle`), through `short_class_name()`
and `section()`, and no package name appears in its code. Two things follow.
A skin written for squared may use the short form; and a rename of squared's
own modules can no longer reach a libGDX name, which is how it went wrong once:
the package part used to be spelled out in the loader, a blanket rename
(`scene2d` &rarr; `gui`) rewrote it, no key matched, every style in a real
`uiskin.json` was reported as unused and a device showed backgrounds with no
text. The tests of the time built their skins in code and passed throughout.

The same class under two names in one file (`Color` and
`com.badlogic.gdx.graphics.Color`) is an error rather than a silent pick of one.
Two different libGDX packages that happen to end in the same name would be
confused; none of the supported classes has such a twin.

Cost: a scan of the file's class keys per supported class, at load time only
(about a dozen keys, eleven lookups). Nothing is retained.

`gui/test/skin_loader_test.cpp` loads a skin in both forms through the real
parser and fails unless the label, button and check-box styles come out with
their font and colour.

## libGDX skin JSON is not JSON

`load_libgdx_skin` normalizes before parsing, in two passes, because the
format the stock skin ships in is rejected by any strict parser.

**Bare tokens.** Keys and values are unquoted:
`com.badlogic.gdx.graphics.g2d.BitmapFont: { default-font: { file: default.fnt } }`.
The normalizer quotes anything that is not a number, `true`, `false` or
`null`. It also strips line and block comments.

**Trailing commas.** Nearly every block in the stock skin ends with one. That
pass is string-aware: a comma inside a string literal is content.

Together they turn the reference skin into 18 top-level sections of valid
JSON. The first was written from the format; the second was found by loading
the real file, which had not been done before.

## A test binary must depend on what it links

Three rounds of debugging a skin-loading failure went to stale binaries, not
to the bug. The fix was correct the first time; the test kept running a
previous build.

The rules listed only the sources they compiled, and named the archives in the
recipe alone. Make has no way to know a recipe mentions a file: an archive that
is not a prerequisite is not a reason to relink, so rebuilding the framework
left every test binary untouched and apparently unchanged behaviour.

This is the same shape as `sqmake` linking whatever archives happened to
exist. It is worth stating as a rule, because it fails silently in exactly the
situation where a test matters most - after a change:

**Anything a recipe links belongs in the prerequisites.**

All four `graphics` tests (then `graphics2d`'s), the `gui` painter test and the skin spike now
list their archives. Verified by touching a `files` source and a `gui` source
and confirming both binaries relink.

## Drawing only what changed (1.65.0)

Until 1.64 the Android loop polled with a zero timeout and drew every frame,
the whole screen, whether or not anything had changed: an idle screen cost
sixty full paints and swaps a second. Now a frame is drawn only when
something changed, only where it changed, and the loop sleeps between.

**Finding what changed.** `Ui::sign( painter )` walks the visible tree and
paints each widget into `Ui::Signer`, a `Painter` that draws nothing and
hashes every call and its arguments (text measured by the real painter, as
layout was). Each widget keeps the hash (`signature_`, 8 bytes), where it
was on the screen in whole logical units, clipped to its parents (`shown_`,
four `int16`, 8 bytes), and two bits (`painted_`, `repaint_`, in padding):
16 bytes a widget. A widget whose hash or place changed adds its old and new
places to the frame's damage; one hidden, clipped away or removed (through
`RootGroup::subtree_leaving`) adds its old place. `painted_` false means
nothing inside is painted either, so the walk stops there. The window's size
and a modal pane's dimming are hashed by the Ui itself: a change there
draws everything.

Hashing over dirty flags: nothing a widget author writes can forget to mark
itself, and every existing widget, sqIDE's and sqterm's included, works
unchanged. The cost is a CPU paint pass when a frame is prepared; on an
idle screen that is only when the loop wakes, and it allocates nothing.

**Drawing it.** `Ui::paint( painter, area )` clips to the area and paints
only the widgets whose `shown_` meets it. The Stage turns the area into
whole pixels and keeps the last three frames' (`Drawing::Redraw`): with
`EGL_EXT_buffer_age` the buffer about to be drawn holds a frame `age` old,
so what changed since then is drawn too (unknown age, or older than three:
all of it). It clears only that box (`Context::clear_area`, a scissored
clear) and tells the compositor what changed
(`eglSwapBuffersWithDamageKHR`, through `Context::set_damage`).

**Sleeping.** `Application` gained five hooks, defaults keeping the old
behaviour for any other platform: `idle_wait()` (0: a frame at once; max:
until something happens), `wake_fd()` and `woke()` (the Telegraph's
eventfd, watched on the looper), `needs_render()` (false: no render, no
swap) and `redraw_all()`. The App asks the Stage: 0 while a layout, a
screen change or a send to the model is waiting, and for one frame after
any frame that drew; else the soonest frame a widget asked for
(`RootGroup::frame_due`, kept until it comes), or max. A model on the UI
thread runs in the frames, so it never sleeps; one on its own thread wakes
the UI through `TelegraphUi::ready_to_sleep()` and the wake descriptor.

The template's loop waits that long in `ALooper_pollOnce`. Woken, it first
gives the App the time asleep (`catch_up`), then the input that woke it, so
timers waited for count it and what the input starts starts from now. The
Console, a new window, a resize, a redraw request and regained focus draw
everything. While the keyboard is up the safe area is measured every half
second, by time rather than by frames.

Sizes: `Drawing` +120 (`Redraw` 88, the Ui's signature and pending damage
24, the root's next frame 8); `Stage` and `App` unchanged; 16 bytes a
widget. Measured in `gui/test/redraw_test.cpp` and `stage/test/stage_test.cpp`:
an idle second draws 0 of 60 frames (was 60), a half-second blink 2, and an
idle frame allocates nothing.

### A part of a widget (1.66.0)

A widget that draws many rows of its own is one widget to the hash, so a
change in one row would draw all of it. `Widget::changed_part()` lets it
say which part changed: the Ui asks it whenever its hash changed, and if it
returns a rectangle (its own units) and the widget has neither moved nor
been asked to `repaint()`, only that part, inside where it is shown, is
damaged. `nullopt`, the default, keeps the whole widget. It is asked each
frame its hash changes, used or not, so a widget's record is of the frame
just drawn; a record that falls behind only damages more, never less.

`Tree` keeps one 8-byte key for each row on the screen (its id, words,
depth, icons, open, chosen, pressed) and one for what is around them (its
style, size, scroll, the measures and the focus ring). When only rows'
keys differ it returns their band: moving the choice draws two rows,
opening a branch draws it and the rows below. The keys are reserved at
layout, so neither the comparison nor an idle frame allocates. Measured in
`gui/test/tree_test.cpp`.

`ContextMenu` (1.67.0) needs less: only one thing in it changes without
the rest, which item is lit (held by a finger, or reached with the keys).
It keeps the item it drew lit and a key for the rest (style, size, scroll,
its items' version); when only the lit item moved it returns the band from
the old one to the new. Measured in `gui/test/context_menu_test.cpp`.

## A context menu (1.67.0)

A context menu is a popup (`Popups::open`), so it is placed, closed by a
tap outside and freed as a `Choice`'s list is: it exists only while it is
open. Its items are one vector of 24-byte records and one string of their
words, not a widget each: sqIDE's file menu was a Table of a Label and six
Buttons. What depends on the skin (each item's top, each hint's width, the
size) is measured once for each change of the style, the painter or the
items (a hash of them) and kept, so `preferred_size`, asked every frame, and
`paint` measure nothing; an idle frame with a menu open allocates nothing.

Choosing closes the menu before the callback is told: during a tap or a key
the Ui frees it only when the input has been delivered, so the callback may
open another menu, but it is told after `close()` was asked, and must not
touch the menu. The callback is a function and a context, as the rest of
squared's callbacks are.

### Keys for a popup

Before 1.67 the keys went only to the focused widget, so a popup could not
take them without taking the focus, and taking the focus from a text editor
drops its soft keyboard and its caret. Now `Ui::key_down`, `text_input` and
`navigation` give every key to the popup on top when it is `focusable()`
(no popup before 1.67 was), wherever the focus is: an Up, a `j`, an Enter.
While it is open no key reaches the focused widget or moves the focus, and
an Escape it does not use closes it as before. A d-pad's or a remote's
navigation comes to it as the arrow keys, Tab, Enter and Escape. Text is
given inside the same guard a dispatch has, so a menu that closes on a typed
letter is freed after it has answered.
