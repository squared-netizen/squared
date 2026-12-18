# Plan: squared's GUI components, one behaviour each

Status: **draft, 2026-12-17.** The vision below is drafted from Jesse's
words and waits for him to confirm or correct it. Nothing in this plan is
built until it does. Jesse answered the three questions at the end on
2026-12-18. Process: [../guidelines/planning.md](../guidelines/planning.md).

Research: [../design/research/motif-mobile-gui.md](../design/research/motif-mobile-gui.md)
(the principles) and
[../design/research/gui-components-today.md](../design/research/gui-components-today.md)
(what each component does today, stage 1 of the Motif research's order).
Rules: [../guidelines/gui.md](../guidelines/gui.md) and
[../guidelines/developer.md](../guidelines/developer.md), section 7.

## Vision (draft, for Jesse to confirm)

Jesse's words this draws on:

- 2026-12-17: squared developer guidelines based on the Motif research.
- 2026-12-14: "Remember the Motif research paper. I am looking for minimal
  clutter. which is what i like about neovim."
- 2026-12-14: "A complicated piece of code is less complicated if it always
  used in a similar manner; no surprises."
- 2026-12-16: sqIDE's buttons were unequal and shifted with zoom; the GUI
  editor's pointer was jumpy, with no tap or double-tap right click.

Drafted vision:

> squared's widgets are a mobile-first set with a desktop's discipline.
> Each one does one thing, the same way in every app: a press acts once,
> Back closes one thing, a long press and a right-click open the same menu,
> every control can be reached by touch, keys and a pointer, and every
> action is a named command. An app never has to build its own scroller,
> tab strip or held button to get the behaviour it needs. The screen stays
> as uncluttered as neovim, because clear structure, not decoration, says
> what everything is.

## End goal

### Must

1. **One key, one act** on every platform and every widget.
2. **Back, Escape and Cancel** close one thing, in a fixed order, and tell
   its owner; focus returns where it was.
3. **One set of input numbers**: slop, long press, double tap, minimum hit
   area, in one place.
4. **A pointer is a pointer**: right-click opens what a long press opens,
   in every app (on text, a long press selects first, then shows the
   menu; Jesse, 2026-12-18), the wheel scrolls, hover is not drawn as a
   press.
5. **A shared command table**: id, words, key, icon, whether it can run.
6. **Every foundational component reachable by keys**: tabs, drawers, help
   markers included.
7. **A written contract** (developer guidelines 7.5) for each foundational
   component: button, list and tree, text field, dialog and sheet, menu,
   scroll pane, tab, drawer.
8. **Hit areas of at least the look's `touch`**, checked by `audit` for
   trees, menus and tabs too.
9. **Disabled and pressed looks** on every widget, from tokens.

### Should

- One menu contract for `Choice` and `ContextMenu`.
- One selection model shared by List, Tree, Choice and ContextMenu.
- One scroll implementation with a position mark, PgUp and PgDn,
  scroll-to-focus and fling.
- TextField with selection, clipboard keys and undo, like TextArea.
- A default button in a dialog; a Sheet's main action drawn as main.
- One callback style (function pointer plus `void*`) everywhere.
- A separator role and a disabled role in looks.
- sqIDE moved off its own Scroller, `Held<Base>`, tab strip and confirm
  menus once squared has the shared versions.

### Could

- A reduced-motion setting that stops all motion.
- A visible tab-order overlay for debugging.

### Extension options

- New widgets by squared's widget descriptor (exists), with their
  contract written.
- Commands added to the shared table by plugins, through the extension
  plan's data layer ([extensions.md](extensions.md)).
- Looks as cartridges (exists).

## Sprints

The order follows the ranked inconsistencies in the inventory: what
surprises a person most goes first.

### Sprint 1: One key, one act

The Android platform layer stops sending Enter, Tab, the arrows and Escape
as both a key and a navigation event (`templates/template.android.cpp/tree/sq_android/entry.cpp:2248-2257`,
`gui/src/ui.cpp:1150-1176`), so no widget needs its own guard. Remove the
per-widget guard added for CodeView (#224) once it is redundant.

- Repos: squared; sqIDE and sqterm vendor it.
- Done when: a test per input route (soft keyboard, hardware keyboard,
  numpad Enter, D-pad, paste, desktop) shows one effect per press for
  Button, Card, TextField, TextArea, Sheet, ContextMenu and focus moves.

### Sprint 2: Back, Escape and Cancel

Back is one event. It closes the top popup, then an open drawer or sheet,
then a dialog, then the screen. A FileDialog closed by Back reports a
cancel. Popups save and restore focus. Cancel means "as it was" in every
text field.

- Repos: squared.
- Done when: tests cover each closing order and each owner's callback.

### Sprint 3: Shared input numbers and a real pointer

Slop, long press, double tap and hit area from one place. Button gains a
long press (sqIDE's `Held<Base>` goes). Right-click opens the long-press
menu, the wheel scrolls, hover has its own look.

- Repos: squared, sqIDE, sqterm.

### Sprint 4: The command table

A squared module: commands by id, with words, key, icon and state. Buttons,
menu rows, keys and tool calls run commands by id. sqIDE's Commands sheet
lists the table.

- Repos: squared, sqIDE.
- sqIDE's Commands sheet searches neovim's Ex commands, squared's commands
  and plugin commands as one list (question 1).

### Sprint 5: Contracts and keyboard reach

Write the contract for each foundational component; make TabbedPane,
Drawer and HelpMarker focusable; one menu contract for Choice and
ContextMenu; a default button in dialogs.

- Repos: squared.

### Sprint 6: Hit areas, pressed and disabled

Hit area separate from drawn size where needed; `audit` checks trees,
menus and tabs; pressed and disabled looks everywhere; separator and
disabled roles; tokens applied to the Drawer's scrim and styles.

- Repos: squared, look cartridges.
- Separator and disabled colours derived from a look's other tokens, and
  a look can override them (question 2).

### Sprint 7: Scrolling and selection

One scroll implementation and one selection model, used by List, Tree,
TextArea, ContextMenu and ScrollPane; sqIDE's own Scroller goes.

- Repos: squared, sqIDE.

## Tasks

- Move Button, the toggles, Slider and Card from `std::function` to a
  function pointer plus `void*`.
- Stop `focusable_widgets()` allocating per Tab or arrow.
- Toggles in a group do not report a click the group refused; radio
  buttons move with the arrows.
- TextField: tap places the caret where tapped.
- Confirm the Back findings on a phone (they were read from code).
- A look check, in Settings or sqgui, that lists the colours a look leaves
  out (Jesse, 2026-12-18).
- Make sqterm's long press select text and then open the shared menu, so
  it follows the same rule as every app (question 3).

## Questions for Jesse

1. **Should the command table be the one list behind sqIDE's Commands
   sheet**, so neovim's Ex commands, squared's commands and plugin commands
   are searched together, or should neovim's stay separate?
   Answered 2026-12-18: one list.
2. **Separator and disabled colours**: should every look define them, or
   should squared derive them from the other tokens?
   Answered 2026-12-18: "derived can override, but i want a means in
   settings or sqgui of validating looks to determine if any are
   missing."
3. **Right-click and long press**: should they always open the same menu,
   in every app (the GUI guidelines say yes)? sqterm uses long press for
   text selection today.
   Answered 2026-12-18: same everywhere; on text, a long press selects
   first and then shows the menu.
