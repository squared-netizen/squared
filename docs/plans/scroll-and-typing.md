# Plan: a scroll and a letter typed allocate nothing

Status: **built 2026-12-30** (squared 1.81.0, sqIDE). Asked for by Jesse,
2026-12-29, as the last of four pieces that bring squared's apps under
squared's own rules: "dont stop until they are all fixed."

## The problem

"Nothing changed, nothing allocated" was held for a still screen
(sqIDE's `idle_test`), and the frame counter reports a phone's frames in the
log. Nothing held the frames a person looks at most: a finger scrolling, and
typing. What those cost was known only from a log someone read.

## The test

sqIDE's `test/scroll_type_alloc_test.cpp`: the whole app, opened with no
window, worked by a finger and a keyboard. Each screen that scrolls is
scrolled, each place that takes text is typed in, once to warm up (a glyph's
picture, a list's room) and once counted, the event with its frame. A screen
where nothing moved fails, so it cannot pass by looking at the wrong thing.

It breaks a build when a scroll allocates at all, or a letter more than the
number beside it below.

## What it found, and what it is now

Allocations, over 264 frames of scrolling and over 40 keys (20 letters
typed, 20 erased):

| | Before | Now |
|---|---:|---:|
| Code, scrolled | 943 in 176 frames, up to 22 a frame | **0** |
| Files, Commands, scrolled | 25 | **0** |
| Settings, Workspaces, Home, GUI editor, Terminal, scrolled | 4, one a touch | **0** |
| Code, typed in | 608 | **1** |
| Code with Vim keys, typed in | 3,191 | **680** |
| Commands, searched | 2,295 | **2** |
| Settings, searched | 803 | **343**, only when what it finds changes |
| Terminal, typed in | 0 | **0** |

## Decisions

Made by Claude at Jesse's ask (2026-12-28: "instead of questions this time
answer them yourself and put a log of it in the docs").

1. **Code keeps two sets of coloured lines and swaps them.** Each scroll
   coloured the lines new in view into new vectors. The set before is now the
   room for the next: about 4 KB for a phone's screen.
2. **A letter goes into its line where the line is.** A typed line was split,
   put together and moved back for each letter. One already typed in is now
   changed in place; the first letter in a line of the file still copies
   the line once.
3. **A touch keeps its room.** The `Ui`'s fingers were a hash map: one node a
   touch. They are a flat map (8 bytes more in all).
4. **nvim's redraws are read where they are.** nvim answers a key with several
   messages, and each was copied into a tree of values, about 60 allocations,
   then read once. `MsgpackView` reads the bytes themselves, and `MsgpackRpc`
   shows a notification to whoever wants it before it copies one. What is left,
   17 a key, is the changed line and the cursor, which Code keeps.
5. **A search is read without splitting it** when it is only words, which is
   nearly always.
6. **Commands' rows name what the pane has, and copy nothing.** Each letter
   copied every command's name into new groups.
7. **Commands no longer asks for nvim's commands when there is no nvim.** With
   Vim keys off it asked again each second, for ever.
8. **Settings' search reads its cards, not the disk.** The Plugins card's line
   lists a folder, and each letter listed it twice.
9. **Settings still makes its rows again when a letter changes what is found.**
   They are widgets, and that is what changed. A letter that finds the same
   makes none.

## Left

- Code with Vim keys: 17 a key. Nearly all are the two messages Code keeps
  (`sq_lines`, `sq_cursor`) as values; reading them as views too would leave
  the line itself.
- A new line in Code: about 6, for the line, its undo step and its place.
