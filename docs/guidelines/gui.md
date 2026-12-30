# squared's GUI guidelines

Status: draft (2026-12-12). Started from the Motif research
([../design/research/motif-mobile-gui.md](../design/research/motif-mobile-gui.md)),
fitted to what squared is and does today. Each section says the rule, what
squared already gives for it, and what is still missing. Where a rule and
squared's priorities pull apart, the priorities win, in their order:

1. RAM efficiency
2. speed
3. developer ergonomics
4. extensibility

The guiding idea is the research's: **a mobile-first GUI with a desktop's
discipline**. Touch comes first; a keyboard and a pointer are never an
afterthought; the screen says what it is, what can be done, and what state
it is in, without a person having to guess.

These rules are for squared's own widgets and screens (sq.gui, sq.settings,
sq.dialogs) and for apps built on them (sqIDE, sqterm). Review a screen
with the checklist at the end.

## 1. Structure you can see

The screen's regions, what belongs together and what is a control should be
clear before anything is read.

- **Surfaces have one meaning each.** A look gives every widget its
  surface from a few roles, and a role means the same thing everywhere:

  | Role | Token | Means |
  |---|---|---|
  | Ground | `background` | the screen, behind everything |
  | Behind a screen | `screen` | what the Stage clears to, where a screen draws nothing (the default look's slate; Motif's surface) |
  | Content | `surface` | a panel, a pane, a list's ground |
  | Control | `raised` | something to press: a button, a tab, a step |
  | Held | `pressed` | a control under a finger, or a sunken field |
  | Chosen | `accent` | selected, on, focused: the look's one bright colour |
  | Edge | `border` | a field's or a box's line |
  | Danger | `danger` | destroys something, or cannot be undone |
  | Behind a modal | `shade` | over what a modal pane covers |

  A look whose `bevel` is above 0 (Motif) also raises controls and sinks
  fields with its `top_shadow` and `bottom_shadow`; the role decides which,
  never the widget's whim.
- **Not by colour alone.** What is chosen is also shown by its shape or its
  edge (a filled tab, an outlined field, a lit row's fill), so a look with
  near colours still reads.
- **Spacing is the look's.** `padding` inside a control, `spacing` between
  widgets. A layout that needs another gap names why.
- **squared gives:** tokens and `apply_tokens` (every style from the same
  roles); `audit_skin` checks text contrast (WCAG AA, 4.5:1).
- **Missing:** a separator role of its own (today a faint line of the text's
  colour); a disabled role (today the surface and muted text).

## 2. Controls you can find

What can be done should be findable without experimenting.

- **Every essential action has a control.** A long press, a swipe or a
  context menu adds a faster way; it is never the only way. sqIDE's file
  rows: Rename and Delete in the context menu, and in the file's own screen
  or bar.
- **Icons carry words** where they are not universal (a back arrow, a
  close cross, a gear are; most are not): a label, or a hint the
  `help_marker` gives.
- **Disabled looks disabled**, and a disabled item still shows, so a person
  learns it exists (`MenuFlags::disabled`, a button's `disabled` style).
- **Destructive actions look different**: the `danger` style
  (`MenuFlags::danger`, the `danger` button), and kept apart from the
  ordinary ones (a separator, the end of a menu).
- **A press answers at once**: a pressed style on the frame the finger
  lands, not after the action's work.

## 3. Behaviour you can predict

The same act gives the same kind of result, whichever screen it is on and
however it was done.

- **Back** goes to the screen before (`Stage::back`), closes the popup on
  top first, and never commits anything.
- **Cancel leaves things as they were.** A dialog's Cancel, Escape, Back
  and a tap outside a popup all choose nothing.
- **Changes are written as they are made** where they can be undone in a
  tap (a setting); confirmed first where they cannot (a delete), unless
  there is an undo.
- **An error changes nothing silently**: what failed is said, and what was
  there is kept (as `Preferences::import_from` checks a cartridge whole
  before anything changes).

## 4. Touch, keys and a pointer: one set of commands

Every act an app offers is one command, whatever starts it: a tap, a click,
Enter, a shortcut. The widget turns input into the act; the app's code
never asks which hand did it.

- **Touch**: anything tapped is at least the look's `touch` (48 units;
  `audit` reports `small_target`); pressed feedback; a drag that scrolls
  never taps (1.64.0); nothing essential behind hover or a right-click.
- **Keys**: Tab and Shift+Tab move the focus; Enter and Space choose;
  Escape closes; arrows (and h, j, k, l) move through lists and menus; the
  focus is drawn. The Ui gives keys to the popup on top (1.67.0).
- **Pointer**: a click is a tap; a right-click opens what a long press
  opens; the wheel scrolls.
- **squared gives:** `focus_next`, keys to the top popup, ContextMenu's and
  Tree's keys, the scroll claim.
- **Missing:** a shared command table (an id, its words, its key, whether it
  can run now) that a menu, a button and a shortcut all read, so an app
  writes each act once.

## 5. Density that fits the hand and the screen

Big enough to hit, not bigger than that.

- **The hit area is not the drawn size.** A compact row can be drawn small
  and still take 48 units of touch, as long as no two hit areas overlap.
  `dense` styles (Tree, ContextMenu) are drawn for a keyboard and a pointer;
  the default ones for a finger.
- **No padding for its own sake.** Cards and gaps earn their room by
  grouping something.
- **Scroll before shrinking**, and fold away what is read rarely (a
  `HelpMarker`, a collapsible row).
- **Fit the window's class** (`layout_class`: compact, medium, expanded),
  not one phone's size.

## 6. Motion that means something, or none

The default is no animation. An app that is idle sleeps (1.65.0): every
frame drawn costs battery and wakes the CPU, so motion has to earn its
frames.

- **Allowed:** a drawer or a panel opening, a dialog appearing, progress,
  a change of place that would otherwise be lost. Short, and never delaying
  what the person asked for.
- **Not by default:** animated grounds, pulsing or bouncing controls,
  gradients that move, anything that shifts a control under a finger.
- **One switch**: a reduced-motion setting turns all of it off (planned with
  the default settings, [../design/default-settings.md](../design/default-settings.md)).
- **How:** a widget asks for frames only while it moves
  (`request_frame()`), and stops asking when it is still.
- **Nothing moves under the finger, animated or not** (Jesse, 2026-12-28:
  "the widgets move afterwards, inatead of staying where my eyes and
  fingers are"). What a press changes may move what is *below* the thing
  pressed; the thing pressed, and everything above it, stays where it was
  on the screen. A rebuild keeps it there: the scroll takes up what changed
  above it (`sq::FilesView` and Settings' cards record the pressed card's
  place, then put it back after the next layout). Nothing moves later on its
  own, and a line that comes and goes (a count, an error) keeps its room
  while it is empty. A view is changed in place: never closed and opened
  again to show a change (the file dialog did, until 2026-12-28). Research:
  [../design/research/search-and-files.md](../design/research/search-and-files.md).

## 7. One component, one behaviour

A button, a list, a menu, a field behaves the same in every app, because
squared provides the behaviour and the app only fills it. A widget's page
in `docs/programmer/gui.md` says:

- what it is for, and what it is not for;
- its states and what moves it between them;
- touch, keys and pointer, each;
- how it is chosen, and how it is closed;
- its focus;
- what a press, a choice and an error look like;
- its style's fields, and which token each comes from.

A look changes how a component draws, never what it does.

## 8. The person stays in control

- Nothing surprising happens on its own.
- What is chosen and where the person is are always shown.
- Before something that cannot be undone, what will change is said.
- Work is never lost to a failure or a Cancel.
- A modal pane only when the app truly cannot go on without an answer.

## Looks

A look is a cartridge (`kind: "look"`, [../design/widgets.md](../design/widgets.md#looks-a-cartridge-decided-2026-12-01)):
`look.json` gives its tokens, and squared draws every style from them. The
SDK's looks are in `assets/`:

| Look | Id | What |
|---|---|---|
| Dark | `look.dark` | squared's default: sqterm's dark palette, rounded corners |
| Motif light | `look.motif-light` | Motif's greys, square corners, raised controls and sunken fields |
| Motif dark | `look.motif-dark` | the same shapes, on a dark browser toolbar's gray (`#1d1b1f`) |
| Bunker | `look.bunker` | flat and square: hard black, light grey text, a hard green accent, red for danger (CDDA's colours) |

A new look keeps to the roles in section 1, passes `audit_skin`, and keeps
its code colours readable on its `surface`.

## Checklist for a screen or a widget

| | Ask |
|---|---|
| Structure | Are the regions and what is chosen clear at a glance, not by colour alone? |
| Controls | Can every essential act be found without a long press or a guess? |
| Predictable | Do Back, Cancel and Escape leave things as they were? |
| Input | Does it work by touch alone, by keys alone, and with a pointer? |
| Density | Is each target 48 units to touch, with no padding that groups nothing? |
| Motion | Would anything be lost if its animation went? Does it sleep when still? Does what was pressed stay where it was? |
| Component | Does it behave as its widget's page says? |
| Control | Can the person see what will change, cancel, and recover? |

A review notes what works, what is unfinished, what is inconsistent, what
needs a decision, and what needs a real phone to judge.
