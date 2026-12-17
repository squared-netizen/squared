# squared's GUI components today: an inventory (Stage 1)

Status: research, 2026-12-17. Read from the code at squared `68d8cbb`
("sq.code: one Enter, not two, in CodeView on Android", #224) and sqIDE's
`sq_app/src` as checked out beside it. Nothing here was run on a phone: where
a behaviour is inferred from reading and needs a device to confirm, it says so.

Paths: `gui/src/...`, `dialogs/src/...` and the like are under `packages/package.squared-core/tree/squared/`; `android/entry.cpp` is `templates/template.android.cpp/tree/sq_android/entry.cpp`.


This is Stage 1 of the Motif research's order of investigation
(`docs/design/research/motif-mobile-gui.md` §13): what each foundational
component does now, so Stage 2 can write contracts against a known baseline.
The checklist it is measured against is `docs/guidelines/gui.md` §4, §5 and §7.

Paths: `gui/`, `stage/`, `dialogs/`, `app/` are under
`packages/package.squared-core/tree/squared/` in the squared repo. `android/`
is `templates/template.android.cpp/tree/sq_android/` in the squared repo.
`sqide/` is `sq_app/src/` in the sqIDE repo.

---

## Summary

| Component | Touch | Keys | Pointer (mouse) | States drawn | Dismissal / cancel |
|---|---|---|---|---|---|
| Button | tap on lift inside; cancel lets go | Enter, Space | click = tap; right-click = tap too | normal, pressed, hover (= pressed look), disabled, focus ring (keys only) | lift outside or a scroll's cancel: nothing |
| ToggleButton / CheckBox / RadioButton | tap toggles | Enter, Space toggle | as Button | checked, unchecked, disabled; **no pressed look**; ring always | as Button |
| List | drag scrolls (8-unit slop); rows' own widgets tap | none | no wheel | none of its own (no selection) | n/a |
| Tree | tap chooses and activates; hold 0.5 s = `held`; drag scrolls | arrows, PgUp/PgDn, Home/End, Enter, Space, h j k l g G | no wheel; right-click = tap | selected, pressed row, focus ring (keys only); no disabled look | lift elsewhere: nothing |
| TextField | tap focuses, caret to the **end** | Left/Right/Home/End, Backspace, Delete, Enter commits | click = tap | normal, focused box; no disabled look | blur commits if edited; Escape not handled |
| TextArea | tap puts caret; drag scrolls (12 slop); hold 0.5 s selects word | arrows (+Shift), PgUp/PgDn, Home/End, Enter = newline | no wheel | caret, selection; no disabled look | n/a (no commit) |
| NumberField | − / + step; drag along changes (12 slop); tap value types | Left/Right step; Enter types; Escape cancels typing | as touch | normal, active, disabled, step pressed, ring | Escape keeps old value; blur takes typed |
| Sheet (popup) | tap outside closes, telling nothing | Enter in a one-line field or Ctrl+Enter runs the first action; Escape closes | as touch | panel only; main action not drawn apart | Escape, Back, tap outside, a close action: nothing told |
| Modal pane (PaneFrame) | taps outside go nowhere | Tab cycles inside; Enter = first focusable | as touch | shade behind | Back closes (Stage); Escape does nothing |
| FileDialog | buttons in a scroll pane | as its buttons | as touch | selected file shown by a "> " prefix | Cancel tells "" ; Back closes the pane but **tells nothing** (read, see 2) |
| ContextMenu | tap item on lift; drag scrolls a long one | Up/Down/Tab, PgUp/PgDn, Home/End, Enter/Space/Right, Escape/Left/q, j k g G l h, item letter | as touch | lit item (pressed token), disabled, danger, hints | tap outside, Escape, Back (key down), choosing |
| Choice | tap opens list; tap item chooses | Enter/Space opens; Up/Down/Enter/Escape **only if the Choice has the focus** | as touch | normal, open, disabled, chosen, highlighted (raised token), ring | tap outside, Escape: unchanged |
| ScrollPane | drag past 8 units claims the finger; nested panes pass on | none | **no wheel** | nothing (no scrollbar) | n/a |
| TabbedPane | tap a tab; tap its "x" tells `on_close` | **none; not focusable** | as touch | tab, selected, pressed, indicator (quiet) | lift elsewhere: nothing |
| Drawer | tap/pull tag opens; tap shade or swipe back closes | **none** | as touch | panel, shade, tag, tag pressed | tap beside, swipe; **not Escape, not Back** |
| Focus (Ui) | a tap focuses only what takes text | Tab/Shift+Tab, arrows by geometry, keys to the top popup | n/a | ring when keys moved it | Escape closes the top popup |

The two findings that most affect a person today, ahead of the rest:

1. **On Android every Enter, Tab, arrow and Escape reaches the stock widgets
   twice**: once as a key and once as a navigation. Only `CodeView` (and, in
   the apps, sqterm's `TerminalView` and sqIDE's grid editor) swallows the
   second. A focused Button activates twice, a TextArea gets two new lines,
   Tab skips a widget, an arrow in a TextArea moves the focus out of it. This
   is the same bug #224 fixed for `CodeView` alone. See "Input as it reaches
   a widget" and item 1 of the ranking.
2. **Back is two events on Android**, and the second goes past the popup the
   first closed: a context menu or sheet closed by Back is followed by the
   Stage going back (a pane closed, a screen popped, or the app sent to the
   background). Read from the code; needs a phone to confirm.

---

## Input as it reaches a widget (shared by every component)

**Pointer.** The platform event has no button, wheel or hover:
`app/event.cppm:20-36` lists PointerDown/Move/Up and nothing else, and
`Ui::event` passes button 0 for all three (`gui/src/ui.cpp:841-846`). The
Android template reads no `ACTION_SCROLL`, `ACTION_HOVER_*` or button state
(`android/entry.cpp`, around 1091-1160). So today a mouse is a finger: a
right-click is a left tap, a wheel does nothing, and hover is only seen as
moves while pressed. `PointerEvent::button` exists (`gui/src/pointer_event.cppm:25`)
but no widget reads it.

**Keys on Android.** `on_key` sends every key as `KeyDown`/`KeyUp`
(`android/entry.cpp:2190-2205`), and then, for Enter, Tab, the D-pad (which
a hardware keyboard's arrows are) and Escape, sends a `NavigationInput` too
(`android/entry.cpp:204-217`, `2248-2257`). `Ui::navigation` offers it to the
focused widget as an `InputType::navigation` event; when nothing handles it,
it turns it back into `key_down(enter)`, `focus_next`, `focus_direction` or
`key_down(escape)` (`gui/src/ui.cpp:1150-1176`). With a key-taking popup open
it becomes the popup's key again (`gui/src/ui.cpp:1127-1148`). Only
`CodeView::input_event` swallows navigation (`code/src/code_view.cpp:816`);
`grep InputType::navigation` finds no gui widget that does.

**Back on Android.** Key down gives `Navigation::cancel` (Escape semantics:
closes the top popup, or a NumberField's typing). Key up gives
`BackRequested` (`android/entry.cpp:2260-2264`). `Ui::event` does not handle
`BackRequested` (`gui/src/ui.cpp:838-865`, the default returns false), so
`Stage::event` calls `Stage::back()` (`stage/src/stage.cpp:1038-1040`,
`1497-1505`): close the top pane, else pop a screen, else
`App::handle_event` sends the app to the background (`stage/src/app.cpp:197-206`).
Nothing remembers that the key down already did something.

**Escape on a desktop or other template.** Only the Android template sends
`BackRequested`. Escape there closes the top popup (`gui/src/ui.cpp:1082-1091`)
and nothing else: it does not close a pane or go back.

**Slop and hold.** `Widget::touch_slop` is 8 units (`gui/widget.cppm:42`), used
by ScrollPane, List, Tree, ContextMenu and the Ui's claim. Others keep their
own: ChoiceList 8 (`gui/src/choice.cpp:155`), TextArea 12
(`gui/src/text_area.cpp:15`), NumberField 12 (`gui/number_field.cppm:41`),
Drawer 12 (`gui/src/drawer.cpp:14`). A long press is 0.5 s in Tree
(`gui/tree.cppm:145`) and TextArea (`gui/src/text_area.cpp:17`); Button has none.

**When callbacks run.** Every widget calls its callback synchronously inside
the event (a lift, a key). What is deferred is the *consequence*: a popup
close asked during delivery waits until delivery ends (`Ui::close`,
`gui/src/ui.cpp:187-252`); Stage navigation (`push`, `back`, `open`) waits
for the tap (`stage/stage.cppm:131-134`); a Sheet's action holds closes until
it returns (`gui/src/sheet.cpp:116-157`). Apps add their own deferral where
this is not enough (sqIDE's FileTree stores the chosen menu id and acts in
`act()`, `sqide/ide/file_tree.cpp:251-262`).

**Callback styles.** Two kinds, by age:

| std::function | function pointer + context |
|---|---|
| Button `set_on_click`, ToggleButton/CheckBox `set_on_change`, Slider, Card | TextField commit, TextArea change, NumberField, Choice, TabbedPane, Drawer, ContextMenu, Sheet, List rows, FileDialog |

Tree uses virtuals on a `TreeModel` (`activated`, `held`, `toggled`).

**Focus.** A tap focuses only what takes text (`Widget::focus_on_touch`
defaults to `wants_text_input`, `gui/src/widget.cpp:154-157`; applied at
`gui/src/ui.cpp:963-975`). Keys focus anything `focusable()`. Whether the
ring shows is one flag on the root, true when keys moved the focus, false
after a touch (`gui/src/ui.cpp:972`, `1358`, `1421`), read by
`focus_visible()` (`gui/src/popups.cpp:45-53`).

---

## 1. Button (Button, ToggleButton, CheckBox, RadioButton, ButtonGroup; Card)

**Purpose.** Something to press. `Button` is the base; `ToggleButton` adds
checked; `CheckBox` draws a box and a label; `RadioButton` is a CheckBox with
the `radio` style meant for a `ButtonGroup`. `Card` is a separate widget that
is "tapped as a whole as a button is".

**API.** `Button(text, callback)`, `set_text`, `set_on_click(std::function)`,
`set_style("default" | "accent" | "danger" | "plain")`, `set_icon`,
`set_glyph`, `pressed()`, `hovered()`, `focused()`, virtual `activate()` and
`selected()` (`gui/button.cppm:18-170`). ToggleButton: `set_checked`,
`checked`, `set_on_change(std::function<void(bool)>)`. ButtonGroup:
`add`, `remove`, `set_limits(min, max)` (`gui/button_group.cppm:29-83`).

**States.** pressed, hovered, focused, enabled (from `Widget`), and selected
(checked for a toggle). Paint order: disabled, then pressed-or-selected, then
hovered, then normal (`gui/src/button.cpp:84-102`).

**Touch.** Down inside sets pressed; up inside while pressed activates; up
outside does nothing; a cancel (a scroll pane or list claiming the finger)
clears pressed and hovered (`gui/src/button.cpp:128-157`). The minimum and
preferred height are at least `skin.minimum_touch_size` (the `touch` token,
48) (`gui/src/button.cpp:60-82`). The hit area is the drawn bounds.

**Keys.** Enter or Space activates, modifiers ignored
(`gui/src/button.cpp:159-166`). Focusable while enabled.

**Pointer.** Same as touch. Any button index activates, so a right-click is a
click. Hover is set by moves, but no platform sends moves without a press.

**Activation.** `activate()` runs the callback during the lift or key event.
ToggleButton's `activate` toggles and then calls the click callback
(`gui/src/toggle_button.cpp:63-67`); in a ButtonGroup whose minimum refuses
the uncheck, the toggle stays but the click callback still runs.

**Feedback.** Pressed style on the down event, so on the next drawn frame.
CheckBox and RadioButton draw no pressed state at all (their paint reads only
enabled and checked, `gui/src/check_box.cpp:38-54`).

**Focus.** Button draws a 2-unit accent ring only when `focus_visible`
(`gui/src/button.cpp:100-102`). CheckBox draws it whenever focused, touch or
keys (`gui/src/check_box.cpp:51-53`).

**Style and tokens** (`gui/src/tokens.cpp:276-292`):

| Field | Token |
|---|---|
| normal | `raised` (bevelled raised when `bevel` > 0) |
| pressed | `pressed` (sunken) |
| hovered | `pressed` (the same drawable as pressed) |
| disabled | `surface`, text `muted_text` |
| text | `text` (`accent_text` on accent) |
| minimum_height | `touch` |
| horizontal_padding | `padding` |

Styles `accent` (face `accent`), `danger` (face `danger`), `plain` (no face
until pressed). CheckBox: unchecked a sunken field (`background`/`border`),
checked `accent`, disabled a `muted_text` outline, `minimum_touch_size` from
`touch` (`gui/src/tokens.cpp:303-311`). CheckBox's disabled text stays `text`.

**Card.** Same press logic copied rather than inherited
(`gui/src/card.cpp:110-146`): down inside presses, up inside calls a
`std::function`, Enter/Space call it, ring when `focus_visible`. Pressed
style from `pressed` (`gui/src/tokens.cpp:412-418`). Its cancel returns
false where Button's returns true.

**Gaps.** No long press on Button (sqIDE wraps it, see "What apps build
themselves"). No disabled-but-explained state. RadioButton has no arrow-key
movement within its group (`gui/src/radio_button.cpp:12-16`); arrows move the
focus by geometry like anything else. No default button concept.

---

## 2. List and selection (List, Tree)

### List

**Purpose.** A long list of identical rows built from one layout node; only
the rows on screen (plus one) exist, reused as it scrolls. What a layout's
`list` node builds and the Stage binds to a model (`gui/list.cppm:37-210`).

**API.** `set_count`, `set_on_row(RowShown, context)`, `row_at(slot)`,
`slot_showing(row)`, `set_scroll_y`, `restore_scroll`, `first_row`,
`rows_on_screen`, `short_of_rows` (more than 64 rows would show).

**States.** Scroll offset only. **No selection, no current row, no focus.**
A row's widgets (buttons, labels) carry whatever state they have.

**Touch.** A drag anywhere scrolls: on a row's button it takes the finger
once it has moved 8 units up or down (`intercept_pointer`,
`gui/src/list.cpp:276-317`; `keeps_drag` `319-322`), and the button gets a
cancel. At its end the rest of the drag goes to the scroll pane around it
(`scroll_by`, `gui/src/list.cpp:117-127`). No fling. Rows are one height, the
first row's.

**Keys, pointer.** None. Not focusable. No wheel. Tab walks into the row's
own focusable widgets, but scrolling does not follow the focus.

**Feedback.** None of its own; no scroll position shown.

### Tree

**Purpose.** Rows that open and close (files, an outline). One widget draws
every row; a branch's children are asked of the app's `TreeModel` when it
opens (`gui/tree.cppm`, programmer page "A tree").

**API.** `TreeModel::children/activated/held/toggled`; `Tree::expand`,
`collapse`, `toggle`, `reveal(path)`, `select`, `move_selection`,
`scroll_to_row`, `reload(id)`, `set_style("default" | "dense")`, `add_icon`.

**States.** selected row (one), pressed row, open branches, scroll.

**Touch.** Down on a row presses it and arms a 0.5 s hold
(`gui/src/tree.cpp:784-802`). Moving past 8 units drops the press and, if
along the tree with room to scroll, scrolls (`804-822`). A lift with no drag
and no hold on the same row is a tap: choose, then `activate` (a branch
toggles, a leaf tells `activated`) (`824-837`, `396-417`). Held still 0.5 s:
the row is chosen and `held(id, x, y)` is told from `act()`, not from an
input event, and the lift does nothing (`852-871`).

**Keys** (`gui/src/tree.cpp:873-937`): Up/Down move the selection (not used at
the ends, so the focus moves on); PgUp/PgDn, Home/End; Left closes or goes to
the parent, Right opens or goes in; Enter activates (returns true even with
nothing chosen); Space toggles a branch; `j k h l g G` as text. Focusable
while enabled.

**Pointer.** As touch; no wheel; right-click = tap. A context menu needs the
hold.

**Feedback.** Pressed row filled with `pressed` while the finger is down;
chosen row `accent` with `accent_text`; ring when `focus_visible`
(`gui/src/tree.cpp:639-648`). No disabled look.

**Style and tokens** (`gui/src/tokens.cpp:446-469`): selected `accent`,
pressed `pressed`, text `text`, mark `muted_text`, row height `touch`,
padding `padding`, spacing `spacing`. `dense`: row height
`max(24, touch / 2)`, indent 12, guides at 10 % of `text`.

**Hit area.** The drawn row. A `dense` tree is 24 units to touch as well as
to see, which `docs/guidelines/gui.md` §5 says should not happen ("drawn
small and still take 48 units of touch"). `audit` does not check trees.

### Selection across squared

Selection exists in three places, each its own: Tree's chosen row, Choice's
chosen item, ContextMenu's lit item. List has none. sq.dialogs' FileDialog
shows a chosen file by putting "> " before its name on a plain Button
(`dialogs/src/file_dialog.cpp:122-127`). Each draws it with a different
token: Tree `accent`, Choice chosen `accent` but keyboard-highlighted
`raised`, ContextMenu lit `pressed` (`gui/src/tokens.cpp:339-340`, `451`,
`474`).

---

## 3. Text field (TextField, TextArea, NumberField)

### TextField

**Purpose.** One line of text (`gui/text_field.cppm`).

**API.** `text`, `set_text`, `restore_edit`, `set_on_commit(fn, context)`,
`focused()`, `edited()`.

**States.** focused, edited (changed since the last commit), cursor,
composition (IME pre-edit).

**Touch.** A down inside focuses it (via the Ui, since it wants text) and puts
the cursor at the **end** (`gui/src/text_field.cpp:82-89`). No caret placement
by tap, no selection, no drag handles, no long press.

**Keys** (`gui/src/text_field.cpp:105-145`): Left/Right by code point,
Home/End, Backspace, Delete; Enter commits and keeps the focus. Escape is not
handled (it falls through to the Ui, which closes the top popup if any). No
Ctrl-C/V/X/A (`key_text` default false), no undo. Paste on Android comes from
the platform as typed text (`android/entry.cpp:2214-2218`).

**Pointer.** As touch.

**Commit and cancel.** Enter commits; losing the focus commits only if
edited (`gui/src/text_field.cpp:169-178`). There is no cancel: Escape does not
put back the text the field had, unlike NumberField.

**Feedback.** Focused box (`accent` ring, sunken when bevelled) and caret.
No disabled look (`TextFieldStyle` has `normal` and `focused` only,
`gui/src/text_field_style.cppm:13-26`).

**Style and tokens** (`gui/src/tokens.cpp:294-301`): normal a field box on
`background` edged `border`; focused edged `accent`; cursor `accent`;
minimum height `touch`; padding `padding`.

### TextArea

**Purpose.** Lines of text to read or edit; its own `TextBuffer` or an app's
read-only `TextModel` (`gui/text_area.cppm`).

**API.** `set_model`, `set_read_only`, `undo`, `redo`, `select_all`,
`selected_text`, line numbers, `set_on_change(fn, context)`.

**Touch** (`gui/src/text_area.cpp:483-530`): a tap puts the caret where it
lands; a drag past 12 units scrolls both ways; a hold of 0.5 s selects the
word (`397-415`). It says `keeps_drag` true, so a scroll pane around it never
takes the drag.

**Keys** (`gui/src/text_area.cpp:532-630`): arrows (Shift extends the
selection), PgUp/PgDn, Home/End, Enter inserts a new line, Backspace and
Delete across lines. Not Tab (it moves the focus). No Ctrl shortcuts:
undo, redo, select all and copy are calls for a screen's buttons, not keys.

**Commit.** None: `set_on_change` on each change.

**Style.** Drawn with the text field style.

### NumberField

**Purpose.** A number stepped, dragged or typed (`gui/number_field.cppm:15-31`).

**Touch.** − and + step; a drag along the value changes it a step per 12
units (a tenth with a second finger); a tap on the value starts typing with
the number keyboard.

**Keys** (`gui/src/number_field.cpp:309-345`): Left/Right step; Enter starts
typing; while typing, Enter takes it, **Escape keeps the old value**,
Backspace edits, Tab moves on, every other key is swallowed.

**Commit and cancel.** Leaving the field takes what was typed
(`gui/src/number_field.cpp:346-353`). What is not a number keeps the value.
This is the only field with a real cancel.

**Style and tokens** (`gui/src/tokens.cpp:345-358`): normal and active field
boxes, disabled outline, steps `raised`/`pressed`, `step_width` = `touch`.

### Across the three

Three Enter meanings (commit; new line; start typing), two cancel meanings
(none; keep the old value), two tap meanings (caret to end; caret where
tapped), two slops (TextArea 12; TextField none), clipboard nowhere by key.
In a Sheet, Enter in a TextField or a NumberField (even one not typing) runs
the sheet's main action instead (`gui/src/sheet.cpp:235-249`).

---

## 4. Dialog (Sheet, modal pane, sq.dialogs)

squared has no `Dialog` widget: it was removed in 7.7 ("a question is a pane
layout with buttons", programmer `gui.md`, "Panes and the host"). What plays
the part:

### Sheet (a popup at the screen's foot)

**Purpose.** A small task: Rename to, Go to line, Find, a note
(`gui/sheet.cppm`; programmer page "A sheet").

**API.** `Sheet::open(sheet, owner)`, `set_title`, `body()` (a Table),
`add_action(id, label, {.stays})`, `add_close(label)`, `set_on_run(fn,
context)`, `field()`, `action_at`; `SheetSlot` holds one open sheet per
owner and closes the last when another opens.

**States.** open, closed. Actions are plain Buttons; disabling the first
makes Enter do nothing.

**Opening.** `PopupPlace::sheet`: full width at the bottom
(`gui/src/sheet.cpp:46-63`). Its first TextField gets the focus as a tap
would (no ring), so the keyboard comes up. A NumberField is not focused.

**Activation** (`gui/src/sheet.cpp:116-157`, `235-249`): the first action is
the main one; Enter in a one-line field, or Ctrl+Enter anywhere in it, runs
it. Enter on a focused button presses that button. The action is told with
the sheet still open; the sheet closes after unless the action `stays`.

**Dismissal.** Escape, Back (key down), a tap outside (that tap does nothing
else), or a `add_close` button: closes it, telling nothing. Text typed into
its fields is lost.

**Focus.** Popups are children of the root, so Tab from the sheet's field
walks on into the screen under it (`Ui::focusable_widgets` scopes only to a
modal pane, `gui/src/ui.cpp:1427-1451`). When it closes, the focus inside it
is cleared (`Ui::forget`, `gui/src/ui.cpp:162-164`) and **not put back** where
it was; panes do put it back (`gui/src/ui.cpp:125-140`).

**Feedback and style.** The skin's `default` panel (`surface`). The main
action is drawn like every other action: `add_button` sets no style
(`gui/src/sheet.cpp:86-98`), so "the first is the main one" is not visible.

### Modal pane (PaneFrame)

**Purpose.** A layout of kind `pane`, or a C++ screen opened as one, over the
top screen (programmer `stage.md`, "Panes"). `modal` dims behind with the
window style's `modal_overlay` (`shade`) and takes every tap.

**Focus.** Opening a modal pane clears the focus and calls `focus_next`
(`gui/src/ui.cpp:110-113`), which turns the ring on (`1358`): a pane opened
by a tap shows a keyboard ring on its first focusable widget. Enter then
presses whatever that is. Tab is confined to the pane. Closing restores the
previous focus.

**Dismissal.** Back (Android) closes the top pane through `Stage::back`. On
other templates Escape does nothing to a pane. A tap outside a modal pane
goes nowhere; outside a non-modal pane it reaches the screen and the pane
stays. The optional title bar's close button is `touch - spacing` (40) units
(`gui/src/tokens.cpp:505`).

### sq.dialogs: FileDialog

**Purpose.** Pick a file, a folder, or a name to save as
(`dialogs/file_dialog.cppm`). `FileDialog::show(stage, options)` opens
`FileDialogPane` (modal, centred).

**Behaviour** (`dialogs/src/file_dialog.cpp:70-198`): places as buttons, Up,
the folder's entries as Buttons in a ScrollPane (not a List or Tree), a Name
field in save mode, Cancel and Open/Save/Use this folder. Every tap that
changes the folder closes the pane and opens it again, rebuilt
(`show_again`, `55-59`). "Replaces the file there" is shown as a label; there
is no confirmation step before overwriting.

**Cancellation.** Cancel calls `finish(stage, false)`, which tells the app an
empty path (`424-441`). **Back closes the pane through the Stage without
`finish`**: the app is never told, and `the_dialog` stays set, so every later
`FileDialog::show` returns false (`208-212`). Read from the code; no test
covers Back (`dialogs/test/`).

---

## 5. Menu (ContextMenu, Popups, Choice, HelpMarker)

### Popups (the mechanism)

What a widget opens over everything: Choice's list, HelpMarker's card,
ContextMenu, Sheet (`gui/popups.cppm`; `Ui::open`, `gui/src/ui.cpp:173-185`).
Placed `below` the anchor (else above, else as a bottom sheet) or always as
a `sheet`.

- **Tap outside** closes every popup above the one hit and does nothing else
  (`gui/src/ui.cpp:877-886`).
- **Escape** closes the top one if the focused widget (or the key-taking
  popup) did not use it (`1082-1091`).
- **Keys** go to the top popup if it is `focusable()`, wherever the focus is
  (`key_popup`, `304-311`; `1080-1086`; text too, `1184-1196`). Only
  ContextMenu is focusable among the stock popups.
- **Close during input** waits until delivery ends; a popup whose owner is
  in a closing popup closes with it (`187-252`).
- **Focus** is not saved when a popup opens and not restored when it closes.

### ContextMenu

**Purpose.** What a long press offers: a short list at the finger or under a
row (`gui/context_menu.cppm`; programmer page "A context menu").

**API.** `add(id, label, hint, flags{disabled, danger}, letter)`,
`add_separator`, `set_title`, `set_enabled(id, bool)`,
`set_on_choose(fn, context)`, `set_style("dense")`, static `open(menu,
owner, x, y)` or `open(menu, owner, anchor, place)`. The Ui owns it while
open; it exists only then.

**States.** lit item (pressed or keyboard-highlighted), disabled and danger
items, scroll.

**Touch** (`gui/src/context_menu.cpp:586-641`): a down anywhere on it is the
menu's; a lift on the same choosable item chooses; past 8 units a long menu
scrolls and nothing is chosen.

**Keys** (`650-730`): Up/Down and Tab/Shift+Tab move, PgUp/PgDn, Home/End,
Enter/Space/Right choose the lit item (or light the first), Escape/Left close,
`j k g G` move, `l` chooses, `h` and `q` close, an item's letter chooses it.
Opened after keys moved the focus, its first item is lit (`78-81`). The menu
keeps the keys; the focused editor keeps the focus and the soft keyboard.

**Activation.** `choose` closes the menu first, then tells the callback,
synchronously (`288-301`). The hint (":rename", a key) is only drawn; it does
not bind the key.

**Style and tokens** (`gui/src/tokens.cpp:471-492`): background a raised card
edged `border`, lit `pressed`, danger `danger`, hints `muted_text`, item
height `touch`. `dense`: items `max(24, touch / 2 + 4)` = 28, title 24,
minimum width 120. Dense items are 28 units to touch, too.

### Choice

**Purpose.** One value from a short list: a box that opens its list as a
popup (`gui/choice.cppm`).

**API.** `set_items`, `set_selected` (tells the callback too),
`set_placeholder`, `set_on_change(fn, context)`, `open`, `close`, `is_open`.

**Touch.** Tap (down and lift inside) opens (`gui/src/choice.cpp:331-352`).
In the list, a lift on the pressed row chooses; past its own 8-unit slop the
list scrolls; it does not use the framework's claim (`88-121`).

**Keys** (`354-400`): Enter or Space opens. While open, Up/Down highlight,
Enter/Space choose the highlight (or close if none), Escape closes. **These
reach the Choice only if it has the focus.** A Choice opened by a tap does
not take the focus (touch mode), so with a hardware keyboard the arrows go to
whatever had it (a field) and Escape is the only key that acts on the list.
No `j k`, no Home/End, no letters.

**Activation order.** `choose` sets the value and tells the callback, then
asks to close (`281-285`): the opposite order to ContextMenu.

**Style and tokens** (`gui/src/tokens.cpp:331-344`): closed box a field box
(or Motif's raised option button), open `accent` edge, list a framed card,
chosen `accent`, highlighted `raised`, item height `touch`.

### HelpMarker

A "(?)" whose tap opens a card popup, closed by a tap outside
(`gui/src/help_marker.cpp:201-222`). **Not focusable**: no key opens it.
Marker `raised`, open `accent` (`gui/src/tokens.cpp:360-367`).

---

## 6. Scroll pane (ScrollPane; scrolling in List, Tree, TextArea, ContextMenu)

**Purpose.** Clip a taller (or wider) child and scroll it
(`gui/scroll_pane.cppm`).

**API.** `set_content`, `set_axes(vertical | horizontal | both)`,
`set_scroll_x/y`, `scroll_x/y`.

**Touch.** It watches each finger on its way to a child; once it has moved
more than 8 units along an axis it scrolls and has room to, it claims it and
the child is cancelled (`gui/src/scroll_pane.cpp:110-146`). A drag that starts
the other way is the child's (a slider). What it cannot scroll goes to the
pane around it, the nearest first (`scroll_outer`, `182`). It scrolls by the
finger's whole movement, so content stays under the finger. **No fling**
(stated in developer `gui.md`, "Taking a pointer"). A widget that says
`keeps_drag` (TextArea, Slider across, NumberField on its value, Joystick,
TrackPad, LayoutView) keeps the drag.

**Keys.** None: not focusable, no PgUp/PgDn/Home/End, and the focus moving
to a widget out of view does not scroll it into view (no such code in gui or
stage).

**Pointer.** No wheel (no wheel event exists).

**Feedback.** No scrollbar or position indicator in ScrollPane, List or Tree.

**Five scroll implementations.** ScrollPane, List and Tree share the slop and
the claim. ContextMenu and ChoiceList scroll themselves with their own
pointer code. TextArea scrolls itself (12-unit slop, both axes). sqIDE's
`Scroller` is a sixth (below).

---

## 7. Tab (TabbedPane)

**Purpose.** Pages, one shown, chosen by tabs along the bottom
(`gui/tabbed_pane.cppm`).

**API.** `add_tab`, `remove_tab`, `set_title`, `select`, `set_on_change(fn,
context)`, `set_closable`, `set_on_close(fn, context)`, `set_style("default"
| "quiet")`.

**States.** selected tab, pressed tab, pressed close mark.

**Touch** (`gui/src/tabbed_pane.cpp:238-279`): down on a tab presses it; the
press lasts until the lift; a lift on the same tab selects it, or on its "x"
tells `on_close`, which decides whether to remove it. A lift elsewhere does
nothing.

**Geometry.** Tabs share the width equally, whatever their titles
(`100-109`). The strip does not scroll: many tabs make each narrow. The "x"
is `min(strip height, tab width / 3)` wide (`111-119`), so past a few tabs it
is under 48. The `quiet` style draws a 24-unit band but is touched in the
whole 48-unit strip (`gui/src/tokens.cpp:383-396`), one of the two places
squared separates the drawn size from the hit area.

**Keys.** **None, and not focusable.** No Ctrl+Tab, no arrows between tabs,
no key to close a tab.

**Pointer.** As touch; no middle-click close, no right-click menu.

**Style and tokens** (`gui/src/tokens.cpp:369-396`): strip `surface`, tab
`raised`, chosen `accent` with `accent_text`, pressed `pressed`, height
`touch`. `quiet`: no strip or tab faces, chosen tab in `text` with an
`accent` indicator, other tabs `muted_text`, `hide_single`.

---

## 8. Drawer

**Purpose.** A panel waiting at the left or right edge behind a small tag
(`gui/drawer.cppm`).

**API.** `open`, `close`, `is_open`, `set_pinned`, `set_pin_from(WidthClass)`,
`set_tag_position`, `set_on_change(fn, context)`, `set_style`.

**States.** closed, opening/closing (animated `progress`), open, pinned.

**Touch** (`gui/src/drawer.cpp:257-310`): closed, only the tag takes touches
(`hit`, `150-172`); a tap on the tag, or a pull of 12 units out, opens it.
Open, a tap on the shade beside it or a swipe of 24 units back toward its
edge closes it. Never opened by an edge swipe (Android's back gesture is left
alone).

**Hit area.** The tag is drawn 21 by 60 and touched at least 48 by 48
against the edge (`tag_touch_bounds`, `105-125`). This is squared's clearest
example of a hit area larger than the drawn size.

**Keys.** **None.** The tag is not focusable, so a keyboard cannot open it;
an open drawer is not closed by Escape, and Back goes past it to
`Stage::back` (a screen popped). Not a popup, so the Ui's tap-outside and
Escape rules do not apply; the shade tap is the drawer's own.

**Motion.** Slides at `speed`; `reduce_motion` makes it instant
(`gui/src/drawer.cpp:216`).

**Style and tokens** (`gui/src/tokens.cpp:398-408`): panel a raised
`surface`, tag `raised` at 45 % alpha, tag pressed `pressed`, arrow
`muted_text`. The `scrim` is not set from the `shade` token: it keeps the
struct default `rgba(0,0,0,96)` (`gui/src/drawer_style.cppm:15`).

---

## 9. Focus and navigation

**Who can be focused.** Button and its subclasses, Card, Choice, NumberField,
Slider, TextField, TextArea, Tree, ContextMenu (as a popup), each while
enabled. Not: List, ScrollPane, TabbedPane, Drawer (and its tag), HelpMarker,
Sheet, Label, LayoutView.

**Moving it** (`gui/src/ui.cpp`):

- Tab / Shift+Tab: `focus_next`, in tree order, wrapping (`1341-1362`). The
  candidates are collected into a new `std::vector` on every press
  (`1427-1451`): an allocation per key, against priority 1.
- Arrows not used by the focused widget: `focus_direction`, the nearest
  centre that way, weighting off-axis distance double (`1364-1425`).
- A tap focuses only a text-taking widget, and clears the focus if it lands
  on nothing (`953-975`).
- A modal pane's opening focuses its first widget; its closing restores the
  previous one (`94-141`). Popups do neither.
- Hidden widgets are skipped; disabled ones are skipped only because each
  `focusable()` checks `enabled()`.

**Seeing it.** The ring shows after keys, not after a touch, except that a
modal pane's `focus_next` turns it on even when a tap opened it. Who draws
it: Button, Card, Choice, NumberField, Slider and Tree when `focus_visible`;
CheckBox always; TextField and TextArea by their focused box and caret; the
others have no focus.

**Keys and the top popup.** A focusable popup gets every key and typed letter
while open; no key reaches the focused widget or moves the focus
(`1070-1091`, `1178-1203`).

**Back and Escape.** Escape: the focused widget, then the top popup closes.
Back (Android): Escape on key down, then `Stage::back` on key up (see "Input
as it reaches a widget"). Stage navigation asked during a tap is applied
after the tap (`stage/stage.cppm:131-134`).

**D-pad and remote.** `Navigation` events map onto the same keys
(`gui/src/ui.cpp:1114-1176`), which on Android is where the double delivery
comes from.

**Gaps.** No focus scope for a Sheet; no scroll to the focused widget; no
access keys (mnemonics) outside ContextMenu's item letters; no way to reach
tabs, drawers or help markers by keys.

---

## Is there a shared command table?

**No, in squared or sqIDE.** What comes closest:

- **A layout's `tap`** (`gui/layout.cppm:379-407`): a button's act as data,
  `telegram` (to the model), `push`, `replace`, `back`, `open`, `close`,
  `quit`. It names an operation, but only a button in a layout file reads it;
  it has no label of its own, no key, no enabled state, and a menu item
  cannot use it. The only extra key a node has is `tooltip` (`gui/layout.cppm:236-238`).
- **ContextMenu's items**: an id, a label, a hint drawn at the right (a key,
  an Ex command), a letter that chooses it, enabled and danger flags. The
  right fields, but per menu, filled by hand each time, and the hint is not
  bound to the key.
- **The console's `Command`** (`console/src/command.cppm:19`): the developer
  console's commands, not the GUI's.
- **sqIDE's `Command`** (`sqide/ide/commands.cppm:31-41`): an Ex name
  (`SqBuild`), a `std::function` run, an optional run-with-arguments and a
  first-argument completion list. No label, no key, no enabled state. The
  Commands pane, pins and `:` all read it by name, and Neovim supplies its
  own commands and keys; but sqIDE's buttons and context menus do not read
  it, and its drawers' items are a separate `Item` list
  (`sqide/ide/ui.cppm:113-117`).

So each act an app offers is written once per surface: a Button's lambda, a
ContextMenu's id and switch, a drawer Item, a Commands entry. What
`docs/guidelines/gui.md` §4 asks for (an id, its words, its key, whether it
can run now, read by a button, a menu and a shortcut) does not exist yet.

---

## What apps build themselves instead of using squared

| App code | What it is | squared equivalent and why it was not used |
|---|---|---|
| `sqide/ide/scroller.cppm`, `.cpp:15` | `Scroller`: one-axis scroll of a widget, 10-unit slop, hands a finger dragged across to an owner (the GUI editor's palette to the canvas) | ScrollPane; Scroller predates the claim (1.64.0) and still uses a capture listener with a `std::function`; ScrollPane has no drag-out |
| `sqide/ide/file_tree.cppm:33-95` | `Held<Base>`: a 0.5 s, 12-unit long press on any widget, cancelling the tap after | Button has no long press; Tree has one but FileTree builds rows of Cards in a Table, not a Tree |
| `sqide/ide/native_code.cppm:453`, `566-571` | Code's file tab strip on a `Scroller` | TabbedPane cannot scroll, sizes tabs equally, has no keys, and owns the pages |
| `sqide/ide/native_code.cppm:545-559` | ContextMenus used as questions: unsaved changes before closing a tab, saving over a file changed on disk, the grid question | No confirm dialog component; a menu stands in |
| `sqide/ide/properties.cppm:1-12`, `new_layout.cppm:1-25`, `editor.cpp:1801-1822` | PropertiesSheet, NewLayoutSheet, NameSheet: Widgets opened as popups at the **top** (the keyboard covers the foot) with Save/Make and Cancel | Sheet always opens at the foot; these lack Sheet's Enter/Ctrl+Enter main action and `SheetSlot` |
| `sqide/ide/commands.cpp:321-340` | The quickref card: a popup at the finger, closed by a tap away, with action buttons | Closest is HelpMarker's card or ContextMenu |
| `sqide/ide/home.cpp:16`, `86-97` | OutputArea re-detects tap versus drag (10 units) over TextArea's own | TextArea gives no "tapped at line" callback |
| `sqide/ide/commands.cppm:31-41` | `Command` table (above) | none in squared |
| sqterm `sq_app/src/terminal_view.cpp:101-103`, `program_pane.cpp:25-32` | Long press 0.45 s, slop 10, and a fling for program output | No fling anywhere in squared |
| sqterm TerminalView, sqIDE grid editor | Swallow `navigation` so Android's second Enter/arrow is not delivered | Should be the Ui's, not each widget's |

sqIDE does use squared's Drawer (both drawers, `sqide/ide/ui.cppm:126-140`),
Sheet and SheetSlot (Code, Settings), ContextMenu (files, tabs, depth), Card
(workspaces), Choice and NumberField (properties) and TabbedPane (the GUI
editor's Screens/Tree/Model, `sqide/ide/editor.cpp:2421`).

---

## Inconsistencies and gaps, ranked by how much they surprise a person

1. **Enter, Tab, arrows and Escape act twice on Android** for every stock
   widget. A Button or Card activates twice (unless the first press moved to another screen); a TextArea inserts two lines; a
   TextField commits twice; a Sheet action that `stays` (Find's Next) runs
   twice; Tab skips a widget; an arrow in a TextArea moves the caret and
   then the focus out; a ContextMenu's highlight moves two; a physical
   Escape can close two popups. Cause: `android/entry.cpp:2248-2257` plus
   `gui/src/ui.cpp:1150-1176`; fixed per widget only (#224). The fix belongs
   in one place (the Ui or the platform), not in each widget.
2. **Back does two things.** Key down closes the top popup (or ends a
   NumberField's typing); key up then goes back a pane or a screen, or sends
   the app to the background. A drawer that is open is not closed by Back at
   all: the screen goes instead. A FileDialog closed by Back never tells the
   app and blocks every later file dialog. (Read from code; confirm on a
   phone.)
3. **A mouse is a finger.** Right-click activates like a left click instead
   of opening what a long press opens; the wheel scrolls nothing; hover never
   happens. `docs/guidelines/gui.md` §4 promises all three.
4. **Choice and ContextMenu, two menus, two contracts.** ContextMenu takes
   the keys wherever the focus is; Choice's list does not (it is not a
   focusable popup), so keys work only if the Choice had the focus.
   ContextMenu closes then tells; Choice tells then closes. ContextMenu has
   j/k/g/G and letters; Choice has neither. Lit item: `pressed` in one,
   `raised` in the other, `accent` in Tree. ChoiceList keeps its own slop and
   pointer code.
5. **Tabs, drawers and help markers cannot be reached by keys.** TabbedPane,
   Drawer and HelpMarker are not focusable and handle no keys.
6. **Focus is lost after a popup.** Panes save and restore the focus; popups
   (Sheet, Choice, ContextMenu) do not, and Tab can leave a Sheet into the
   screen behind. A modal pane opened by a tap shows a keyboard ring, and
   Enter presses its first widget whatever it is (there is no default
   button).
7. **Cancel is not uniform.** NumberField's Escape keeps the old value;
   TextField's Escape does nothing to the text and blur commits; a Sheet's
   cancel discards what was typed; FileDialog's Cancel tells "" but Back
   tells nothing; ContextMenu and Choice dismissal change nothing (correct).
8. **The hit area is the drawn size almost everywhere.** Only the Drawer's
   tag and TabbedPane `quiet` keep 48 to touch while drawing less. `dense`
   Tree rows (24) and menu items (28) shrink to touch as well; TabbedPane's
   "x" falls under 48 with a few tabs; a pane's close button is 40. `audit`
   checks layout nodes' drawn bounds only, and not trees, menus or tabs.
9. **Long press and slop are per widget.** Long press exists in Tree and
   TextArea (0.5 s) and not in Button, so sqIDE wrapped Button
   (`Held<Base>`, 0.5 s, 12 units) and sqterm has its own (0.45 s). Slop is
   8, 10 or 12 depending on who wrote it.
10. **Pressed and disabled looks are missing in places.** CheckBox and
    RadioButton have no pressed look and their disabled text is not muted;
    TextField, TextArea, Tree, Card, TabbedPane and HelpMarker draw nothing
    different when disabled, although `Widget::set_enabled` says it "dims
    rendering". Hover uses the pressed drawable (`gui/src/tokens.cpp:281`),
    so where hover does happen it looks like a press.
11. **Scrolling shows nothing and takes no keys.** No scrollbar or position
    mark, no PgUp/PgDn in ScrollPane or List, no scroll-to-focus, no fling;
    six separate scroll implementations.
12. **Selection has no shared model.** Tree, Choice and ContextMenu each keep
    their own; List has none; FileDialog marks a chosen file with "> ".
13. **TextField is thin.** Tap puts the caret at the end; no selection, no
    clipboard keys, no undo. TextArea has selection and undo but only
    through calls, not keys.
14. **A Sheet's main action looks like the others**, and sqIDE's top-of-screen
    sheets do not run it on Enter.
15. **Toggles in a group** call their click callback even when the group
    refused the change; radio buttons do not move with the arrows.
16. **Callback styles are mixed**: `std::function` in Button, the toggles,
    Slider and Card (32 bytes each, and the older debt noted in developer
    `gui.md`, "A text field's commit"); a function pointer and a context
    everywhere since.
17. **Tokens not applied**: the Drawer's scrim ignores `shade`;
    `ButtonStyle`, `TextFieldStyle`, `ChoiceStyle` and others default to 44
    before `apply_tokens` sets 48.
18. **Small costs on the input path**: `focusable_widgets()` allocates a
    vector per Tab or arrow; sqIDE's Scroller allocates through its capture
    listener's `std::function`.

---

## Proposed contract checklist (the fields every component page states)

Each component's page in `docs/programmer/gui.md` (or its own page) should
state these, in this order, so two pages can be compared line by line. The
fields extend `docs/guidelines/gui.md` §7 with what this inventory found
missing.

1. **Purpose and non-purpose.** What it is for; what to use instead for the
   near misses (Choice versus ContextMenu versus Sheet).
2. **API in brief.** Constructor, setters, the callback and its signature
   (function pointer and context), what it owns.
3. **States.** Each state (normal, pressed, hovered, focused, selected or
   checked, open, disabled, busy) and what moves it between them, as a small
   table.
4. **Touch.** Tap (on lift, inside, same target), long press (the shared
   duration), drag (who claims it, the shared slop, which axis), what a
   cancel does, two fingers.
5. **Hit area.** Drawn size versus touched size, and the token for each;
   whether `audit` checks it.
6. **Keys.** Every key it uses, with and without modifiers; which keys it
   deliberately leaves so the focus moves; whether it swallows the platform's
   duplicate navigation (it should not need to, once the Ui does).
7. **Pointer.** Click, right-click (what a long press opens), wheel, hover,
   double-click if any.
8. **Focus.** Focusable or not; whether a tap focuses it; how the focus is
   drawn and when (`focus_visible`); where the focus goes when it opens,
   closes or is removed.
9. **Activation.** What runs it (tap, Enter, Space, a letter), when the
   callback runs (during the event or after), and in which order relative to
   a close or a navigation.
10. **Dismissal and cancellation.** What Escape, Back, a tap outside and a
    Cancel button each do, and the promise that they leave the state as it
    was (or the stated exception).
11. **Commit.** For anything editable: when an edit counts as finished (Enter,
    blur, a button) and what is kept on a failure.
12. **Feedback.** What the person sees on the frame the finger lands, while
    it works, on success, and on an error.
13. **Disabled.** How it looks, whether it is still focusable, whether it
    still explains itself (a tooltip or hint).
14. **Command.** Which shared command it can be bound to (once the table
    exists): label, key and enabled state read from the command, not set by
    hand.
15. **Style fields and tokens.** Each style field and the token it comes from,
    for the flat and the bevelled look; which states share a drawable.
16. **Motion.** Any animation, its length, and what `reduce_motion` does.
17. **Memory and cost.** Its size, what it allocates while idle and per
    input event (priority 1 and 2).
18. **Tests.** Which test covers each of touch, keys, Back/Escape and the
    duplicate-navigation case.
19. **Known gaps.** What it does not do yet, so a reader does not assume it.
