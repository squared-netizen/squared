# Text selection: one way in every squared app

Plan of Dec 22, 2026, with Jesse's answers. The working copy is a Claude Doc
("Text selection: one way in every squared app"); this is the repo's copy.

## The vision, in Jesse's words

> "It should function like an editable text widget but without the editing.
> … A text widget should be understandable base on other text widgets ive
> used before. labels do not need this complexity, but a lot of widgets do.
> webpages for example usually allow one to highlight and copy everything,
> even things that are not text. So when squared app displays text that is
> not a static label then they should be able to highlight individual,
> words, lines, or the entire text. In a consistent manner across apps."

What he saw: sqIDE's Home output selected one word, copied it on the lift
and showed a Copied toast; there was no way to grow it to a line or all.

## Where squared stood

| Widget | Long press | Lift | Grow | Menu |
|---|---|---|---|---|
| SelectableText | the word | copies at once | drag before the lift | none |
| TextField | the word | the menu | drag before the lift | Cut, Copy, Paste, Select all |
| TextArea | the word | the menu | drag before the lift | the same (Copy, Select all read-only) |

None had handles, so a selection could not be changed after the lift.

## What others do

- Android's selectable TextView and Chrome: a long press selects the word,
  two handles and a toolbar (Copy, Select all); nothing is copied until Copy.
- Material Design 1, Selection: a handle at each end (22 dp); tapping inside
  a selection again cycles word, paragraph, all; Ctrl+A selects all.
- Windows touch guidelines: read-only text selects as editable text does;
  round grippers of one size, hidden while dragged; labels are not selectable.
- Flutter's SelectionArea: one selection across many widgets, like a web page.
- Desktop browsers: double-click a word, triple-click a paragraph.

## End goal (built in sq.gui:text_selection)

1. A long press selects the word and shows both handles and the menu;
   nothing is copied yet.
2. A drag before the lift grows it a word at a time.
3. Each handle drags its end a character at a time; the menu comes back
   when it is let go.
4. A tap inside the selection grows it: word, line, all.
5. The menu: Copy and Select all; Cut and Paste where editable.
6. A tap outside clears it; on text with links, a tap still follows the link.
7. Keys where the widget has the focus: Ctrl+A, Ctrl+C, Shift with arrows.

## Answers

1. One block or the whole screen? **One block.** A selection stays inside
   one text widget and never spills into labels, buttons or the next block.
2. How to grow to a line or all? **Tap to grow:** each tap inside the
   selection grows it; the menu keeps Select all and gets no Select line.
3. sqterm's terminal? **Yes, later:** the same gestures, as its own task
   after this sprint.

## Sprint and tasks

**Sprint: one selection for every text widget (squared)**
- [x] `sq.gui:text_selection`: TextSelection and SelectionHost, handles,
      word, line and all, the menu
- [x] SelectableText onto it: no copy on the lift, the menu instead
- [x] TextField and TextArea onto it
- [x] Docs in docs/programmer/gui.md
- [x] Tests: the same gestures through all three widgets (text_selection_test)

**Tasks (sqIDE)**
- [x] Vendor the new squared; Home output, notes, problems and the `:` line
      pick it up with no code of their own
- [x] Test build for Jesse's phone (every one since 2026-12-23 has it)

**Later:** the same gestures in sqterm's terminal.
