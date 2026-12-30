# One search bar, one file widget, and widgets that stay put

Dec 28, 2026. Research: [../design/research/search-and-files.md](../design/research/search-and-files.md).

Status: decided Dec 28 (Jesse: "choose your recommendations and get to work. Just follow the path"). Built Dec 28: Sprints 1, 2 and 3, and Sprint 5's squared half, in squared PR 329 (4c43e0c); Sprint 4 in sqIDE PR 263. Open: Sprint 5's sqgame half (player's HUD as layout widgets) and Sprint 6. Settings cards in sqterm and sqIDE (his item 1) are the settings-cards plan's, not this one's.

## His vision

Jesse, Dec 28, 2026:

> lets tighten up squared. Some apps need specific components, but settings and files are invariants. So, they should be consistent.
>
> make the search bar a standard squared widget. with the sqedit peg commands.
>
> Standardize the sqfiles dialog. [...] We dont want to blindly copy, we are looking to support squared users, which will be domain experts and other professionals. A certain level of complication is fine. Power and usability are more important.
>
> the squared file dialog should be a sqFiles. That way we can have one file widget, pane screen, whatever. It also needs a search bar that accepts sqedit peg commands. note: all search bars shouls work the same way.
>
> The current path relative to the apps root should be displayed at the top. This path should be on a header that follows the user as they scroll down or up. That way a user can keep their orientation.
>
> the widgets move afterwards, inatead of staying where my eyes and fingers are.

## Ambiguous words, and how this plan reads them

1. **"The sqedit peg commands."** sqedit has seven commands; most change files (`sub`, `wrap`, `recipe`). A search only finds, so the bar takes `match` and its finding options (`-v`, `-x`, `-F`). Plain words keep Settings' rule. Another command after `sqedit` is said to be no search, under the bar; without `sqedit`, a line such as `wrap long` is words (it finds "Wrap long lines").
2. **"Accepts sqedit peg commands"**: a pattern with no command (`"tab" %s`)? Plain words are never a pattern, and a pattern's literal is quoted, so a bare pattern would read as words. The bar needs the word `match` to know a pattern is meant. No guessing: the same line means the same thing everywhere.
3. **"Relative to the apps root."** An app has more than one root (its files, shared storage, the file system's top). The header shows the path from the root of the place in use, named by the place: `App/cartridges/`, `Shared/Download/`, `player/sq_app/` in sqIDE (the workspace is the place). Top shows the whole path.
4. **"Follows the user as they scroll."** In a tree, the folder a person is in changes as they scroll through open folders. The header shows the folder of the card at the top of the view, so it follows them, as a sticky section header does.
5. **"One file widget, pane screen, whatever."** One widget, `sq::FilesView`; FileDialog shows it in a pane, sqIDE's Files tab shows it on a screen. The widget is the same; only what is around it differs (a dialog has Cancel and its choice).
6. **"Cards move after I press one"** cannot mean nothing moves: opening a folder has to show its files somewhere. Read as: the card pressed, and everything above it, stays where it is; what opens appears under it.

## End goal

**Must**

- One query language for every search bar (`sq::text::Query`): words by default; `match [-v] [-x] [-F] PATTERN`, with an optional leading `sqedit`, read as a shell reads its quotes.
- One `sq::gui::SearchBar`: the field, a clear, and a line under it with what was found ("12 found", "nothing matches") or the pattern's error with its column. Back clears it first.
- Every search line moved onto it: Settings, sqIDE's Commands pane, the file widget.
- One file widget, `sq::FilesView`: a tree of cards (type icon, name at the left, the `ls -l` line, the i), places, a pinned path header, a SearchBar. FileDialog (open, save, folder) is it in a pane, with no close and reopen on a tap.
- A tapped card never moves, nor anything above it; a change is made in place.
- An unknown custom type in a layout keeps its place: a box of the layout's size, its name inside.

**Should**

- The file bar searches the folder in view and every folder under it, not only open ones (Windows' scope), and says so ("in player/ and below").
- Each part of the path header is a button that goes back to that folder's card.
- A dialog remembers its last folder per purpose (Windows' `SetClientGuid`): `FileDialogOptions::purpose`.
- sqIDE's Files tab is `sq::FilesView`, with its hold menu (New file, New folder, Import, Copy path, Rename, Delete) moved into squared.
- player's HUD as layout widgets beside a `map` custom, so the GUI editor shows the HUD.

**Could**

- Properties in a query, AQS's way: `ext:`, `size:`, `changed:`, as named PEG rules (`-g`) rather than a second language.
- A typed path (Dolphin's editable mode) behind a visible button in the header.
- History: back and forward between folders.
- Built Dec 29: the create mode of [file-dialog-create.md](file-dialog-create.md), Sprint A, in `FilesView`.

**Extension options**

- A plugin or an app adds grammars a query may call (`-g name`), through the extension plan's data files, not a hook.
- An app adds places and kinds of file (icons, an i card's lines) as data.

Checked against the priorities: the query allocates only when its text changes, and nothing per frame (RAM, speed); a tree makes cards only for open folders and the search reads at most `max_entries` names (RAM); one widget and one query to learn (ergonomics); grammars and places as data (extensibility).

## Sprints

### Sprint 1: the query and the SearchBar (squared)

- [x] `sq.text:query`: `Query::parse(line)`, `matches(texts)`, `problem()`; words, `match` with `-v -x -F`, shell quoting, `sqedit` prefix. Tests.
- [x] `sq.gui:search_bar`: a TextField, a clear, the line under it; `set_found(count)`; asks the app nothing per frame unless the text changed.
- [x] Settings on it: pinned above the cards' scroll pane; `card_rows` takes a `Query`.
- [x] `docs/programmer/gui.md`'s SearchBar page; the query in `docs/programmer/text.md`.

Done when: Settings' tests pass with `match '"tab"'` and words alike; a pattern error shows its column.

### Sprint 2: FilesView and FileDialog on it (squared)

- [x] `sq.dialogs:files_view`: the tree of cards from sqIDE's Files (folders first, by name; a folder's card opens in place; the i; the `ls -l` line), each a `gui::Card` (name at the left, icon as its picture).
- [x] The pinned header: places, the path of the top card's folder from the place's root, the SearchBar.
- [x] Search: the folder in view and below, at most `max_entries` names read, results as a flat list of cards with their relative paths.
- [x] A tap keeps the tapped card at its place on the screen (the scroll moves by what changed above it).
- [x] FileDialog's pane is a FilesView plus its footer (the name to save as, Cancel, the choice); no `show_again`.
- [x] Tests without a window, as FileDialog's are.

Done when: a tap in the dialog keeps its scroll and the tapped card's place (a test reads the card's place before and after); player's Export crash logs shows the header and search.

### Sprint 3: widgets stay put (squared, then the apps)

- [x] GUI guideline 6 says it for layout, not only animation: a press never moves what was pressed or what is above it; nothing moves later on its own; never close and reopen a pane to show a change.
- [x] Settings: opening a card keeps that card where it was.
- [x] The checklist gets the question.

### Sprint 4: sqIDE on squared's widgets (sqIDE)

- [x] The Commands pane on `SearchBar` and `Query` (its own `words_of` goes).
- [x] The Files tab (`:SqFiles`) and the left drawer's tree on `FilesView`; the hold menu moves into squared.
- [x] Coordinate with the sqgame channel's sqIDE work: this sprint touched neither the GUI editor nor Home.

### Sprint 5: custom widgets the GUI editor can show (squared, sqgame)

- [x] squared: an unknown custom type is a placeholder box that keeps its place and names it.
- [x] sqgame player: `play.json` holds the HUD's widgets around a `map` custom; the HUD code finds them by name (built in sqgame 282 to 285, on squared 332 and 334).

### Sprint 6: later

- [x] Properties in a query (`ext:`, `type:`, `size:`, `changed:`), remembered folders (`FileDialogOptions::purpose`), typed paths, history (`‹`), create mode.

Choices made while building it (Dec 29):

1. **The filters are the file widget's, not `text::Query`'s.** Settings and Commands have no size or date, and a filter there would find nothing and say nothing. The rest of the line reads the same everywhere.
2. **`changed:7d` is "in the last 7 days"**, and `>30d` "longer ago than that": what people mean by a bare age. A day alone is that day.
3. **A typed path is the search bar's**, not a second field in the header: one place to type, and what it leads to shows as it is typed. A `/` starts no word, so nothing that was a search changes.
4. **Back is one small button before Up**, always there and dim with nothing behind it, so it never pushes the path sideways. No forward: nothing in the plan needed it.
5. **The last folder of a purpose is a line in the app's own files** (`.file-dialog/`), so an app with no preferences has it too.

## What was decided while building (Dec 28)

- Commands: nvim has its own `:match`, so in sqIDE's Commands a line that starts with `:` is always a command line; without it, `match ...` searches. Everywhere else there is no `:` rule.
- A capital after a small letter starts a word (`build` finds `SqBuild`), so Commands lost nothing by moving from "anywhere inside" to word starts.
- Files' hold menu is also buttons on the chosen card (guideline 2: a long press is never the only way). The i card went: a chosen card shows its path and its type.
- The file dialog's choice: the chosen folder (or the file's folder), else the tree's top; a `Chosen:` line says it before the button is pressed.

## Measurements

- `Query::matches` over 2,000 names: under 2 ms on the phone (sqIDE's Commands has about 600 commands).
- Idle: a SearchBar and a FilesView ask for no frame and allocate nothing.
- A tap in FilesView: one folder read (the one opened), no other card made again.
