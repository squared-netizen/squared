# One search bar, one file widget, and widgets that stay put: research

For [../../plans/search-and-files.md](../../plans/search-and-files.md) (Dec 28, 2026). Pages read on Dec 28, 2026.

## The problem, from Jesse's report (Dec 28, 2026, with 11 screenshots)

His words:

> lets tighten up squared. Some apps need specific components, but settings and files are invariants. So, they should be consistent.

> 2. make the search bar a standard squared widget. with the sqedit peg commands.
>
> 3. Standardize the sqfiles dialog. For reference look at how other os's handle file dialogs. Windows does this well, Android has some good foss examples. We dont want to blindly copy, we are looking to support squared users, which will be domain experts and other professionals. A certain level of complication is fine. Power and usability are more important.

> the squared file dialog should be a sqFiles. That way we can have one file widget, pane screen, whatever. It also needs a search bar that accepts sqedit peg commands. note: all search bars shouls work the same way.

> sqfiles still needs some polish, besides the fact thet the cards move after i press one. The current path relative to the apps root should be displayed at the top. This path should be on a header that follows the user as they scroll down or up. That way a user can keep their orientation. The only unarguably useful feature of a gui.

> The gui editor needs a lot of work. Its clunky with jerky graphics. Not a big deal but the widgets move afterwards, inatead of staying where my eyes and fingers are.

> The gui editor doesnt display the hub widgets, even if a placeholder is puy instead of the tilemap, the hub is simply gui widgets.

What his screenshots show:

1. **sqIDE's Files** (player's tree): each card's name and icon are centred in the card. An open folder has another icon (`sq_app/` is open), so its name shifts sideways when it opens. The path shown is the workspace's name alone (`player/`) and it scrolls away with the cards.
2. **player's Export crash logs dialog** (squared's `FileDialog`): place buttons (App, Shared, Top), an Up button, the full path (`/data/user/0/dev.squared.sqgame/files`), a list of folder buttons and Cancel / Use this folder. It has no search, no file details, no path relative to anything, and no tree.
3. **player's Settings** (squared's searchable cards): a search line pinned with Back and a cross. Typing `look` shows the Look card's rows.
4. **The GUI editor** on `play.json` draws one grey box reading `no custom type play`; on `title.json` the custom widgets read `no custom type continue_button` and `no custom type watch_title`, as labels that push the buttons down.

## What squared and its apps do today

Read from squared main at 97c055f, sqIDE main at 436b3c8, sqgame main at 2689981.

**Search lines: three ways of matching.**

| Where | Code | How it matches |
|---|---|---|
| Settings | squared `settings/src/settings.cpp:926` (the header), `text/search.cppm` `words_match` | each typed word starts a word of the entry, any case |
| sqIDE's Commands pane | sqIDE `sq_app/src/ide/commands.cpp:206-217` (`words_of`, its own `contains`) | each typed word anywhere inside the command's name or its group's, any case |
| squared's icon picker | squared `icons/src/icon_picker.cpp:44` | its own search over icon names |
| sqgui's and sqIDE's pkg search | sqgui `src/main.cpp`, sqIDE `sq_app/pkg/pkg.cpp` | their own |

The same word finds different things in different places ("idth" finds `width` in Commands, not in Settings). None of them takes a PEG pattern, though squared has sqedit's engine (`text/pattern.cppm`, moved there so that "every squared tool reads a pattern the same way").

Settings' search line sits inside the scroll pane (`settings.cpp:926-940`: the header is the column's first row), so it scrolls away with the cards. player's Settings looks pinned only because the screen is short.

**FileDialog rebuilds itself on every tap.** `dialogs/src/file_dialog.cpp:56` `show_again` closes the pane and opens it again; `make_view` (`:71`) makes every widget anew. So every tap on a folder or a file throws the view away, its scroll goes back to the top, and the list is drawn again from nothing. That is the jerk, and why what was under the finger moves.

**sqIDE's Files rebuilds the whole tree on every tap.** `file_tree.cpp:269` `fill()` makes a new table of every open folder's cards and hands it to the scroller (`set_content`); the old cards and their places are gone. The name is a `Button` that grows across the card (`file_tree.cpp:335-365`), and a Button centres its icon and label (squared `gui/src/button.cpp:124`), which is why names sit in the middle and slide when the icon changes.

**Files and FileDialog are two widgets.** sqIDE's Files has the cards, the `ls -l` line, the i, the hold menu (New file, New folder, Import, Copy path, Rename, Delete). squared's FileDialog has places and the open, save and folder modes. squared's plan [file-dialog-create.md](../../plans/file-dialog-create.md) (Dec 23) already says Files' cards should move into `sq.dialogs` (its Sprint B); neither of its sprints is built.

**An unknown custom type is a label.** `gui/src/instantiate.cpp:333-336`: when no app hook makes the custom widget, the layout puts a `Label("no custom type NAME")` in its place, at the label's size. In the GUI editor (which has none of player's hooks), that is every custom widget of player. player's whole game screen, map and HUD, is one custom widget (`player/sq/layouts/play.json`: `{"type": "custom", "name": "play", "grow": true}`), so the editor can show nothing of the HUD however the placeholder is drawn: the HUD's widgets are made in C++ inside `play`.

## File dialogs and file managers

| Source | What it does | What people say | Lesson for squared |
|---|---|---|---|
| [Windows' Common Item Dialog](https://learn.microsoft.com/en-us/windows/win32/shell/common-file-dialog) | Open, Save and pick-a-folder (`FOS_PICKFOLDERS`) are one dialog. The app adds places (`AddPlace`), file types (`SetFileTypes`), a default extension that follows the chosen type (`SetDefaultExtension`), and a default folder. It remembers the last folder per purpose: `SetClientGuid` gives each of an app's dialogs its own memory. It asks before replacing a file (`FOS_OVERWRITEPROMPT`), and an app can check a choice before the dialog closes (`OnFileOk`). The dialog is the same shell view as Explorer: address bar, navigation pane, search box, details view. | The page itself warns that forcing a folder (`SetFolder`) "hides the user's last location". | One dialog for open, save and folder (squared has this). Remember the last folder per purpose. The dialog is the file manager's own view, not a smaller copy of it. |
| [Windows Advanced Query Syntax](https://learn.microsoft.com/en-us/windows/win32/lwef/-search-2x-wds-aqsreference) | Explorer's and the dialog's search box take `property:value` (`kind:docs`, `ext:.txt`, `date:last week`, `size:>500`), AND by a space, `OR` and `NOT` in capitals, quotes for a phrase, `..` for a range. The page notes `OR` and `NOT` cannot be mixed in one query. | | Plain words for most searches, a more powerful syntax for experts, in the same box. Properties like `ext:` and `size:` are worth having later. |
| [Dolphin's location bar](https://docs.kde.org/trunk_kf6/en/dolphin/dolphin/location-bar.html), [KUrlNavigator](https://api.kde.org/frameworks/kio/html/kurlnavigator_8h_source.html) (KDE's dialogs use the same widget) | Breadcrumb mode: each folder of the path is a button; the arrow after one lists its subfolders. Editable mode: type a path. A places menu sits before the path when the places panel is hidden. "Show Full Path" shows the path from the file system's top instead of from the place. Back, forward, up and home keep a history. | [Bug 164290](https://bugs.kde.org/show_bug.cgi?id=164290): the switch to editable mode appeared only on hover, and going back worked differently from going in; people asked for a switch that is always there. Closed in 2020 as "Ctrl+L and a hover tooltip" are enough. | The path as buttons, each a place to go back to, shown from the place's root (Jesse's "relative to the apps root"). The way to type a path must be visible, not hover-only: a phone has no hover. |
| [Material Files](https://github.com/zhanghai/MaterialFiles) (FOSS, F-Droid) | Breadcrumbs, root, archives (view, extract, create), FTP/SFTP/SMB/WebDAV, "Linux-aware (symbolic links, file permissions, SELinux context)", system calls rather than parsing `ls`. | Its stated goals: "Lightweight, clean and secure", handle names that are not valid UTF-8. | A file manager for experts shows permissions and links, as Files' `ls -l` line does. Read the file system with system calls (squared does, `std::filesystem`). |
| [Android's DocumentsUI](https://source.android.com/devices/architecture/modular-system/documentsui?hl=en) | The system picker (`GET_CONTENT`), one module updated for every device. "Starting in Android 12, file browsing through DocumentsUI is disabled." | | An app cannot count on the system picker to browse; squared's own dialog is the way to reach its own and shared files. |
| [GTK's file chooser](https://gitlab.gnome.org/GNOME/gtk/-/issues/3371) | Typing in the list starts a search. | Issue 3371: typing in the location entry (Ctrl+L) is taken by the search instead. Long-standing complaints that type-ahead and the location entry fight over the keyboard. | One field per job, and it is clear which has the keyboard: the search bar searches; typing a path is a separate, visible act. |

## Search bars

| Source | What it does | Lesson for squared |
|---|---|---|
| [Carbon's search pattern](https://carbondesignsystem.com/patterns/search-pattern) | "Active" search filters as each character is typed, for small sets; an X clears; no Go button. Always say how many were found, zero included; never a dead end. | Every squared list is small enough to filter as typed. A count and a "nothing matches" line are part of the bar. |
| [NN/g: scoped search](https://www.nngroup.com/articles/scoped-search/) | People forget a scope is on, and expect search to cover everything; say the scope next to the box and in the results, with one tap to widen it. | The file bar says what it searches (this folder and below) where the results are. |
| squared's settings search (ours, [settings-screens.md](settings-screens.md)) | Word starts, any case; matching cards open with only their matching rows. | Keep word starts as the default: what people type is the start of what they look for. |
| sqedit (ours, its README) | `sqedit match PATTERN` prints lines a PEG matches anywhere; `-v` the others, `-x` the whole line, `-F` the pattern is literal. A pattern's literal is quoted (`"text"`), so plain words are not a pattern. | A search bar can read the same command line: the same pattern finds the same things in the terminal and in an app. |

## Widgets that stay put

| Source | What it says | Lesson for squared |
|---|---|---|
| [web.dev: Cumulative Layout Shift](https://web.dev/articles/cls) | "A layout shift is only bad if the user isn't expecting it." Shifts within 500 ms of a tap are counted as expected, but content that moves while someone is about to tap makes them hit something else. | What a tap changes may move what is *below* it; the thing tapped, and everything above it, stays where it was. Nothing moves later, on its own. |
| squared's GUI guideline 6 ([../../guidelines/gui.md](../../guidelines/gui.md)) | Already rules out "anything that shifts a control under a finger" for animation. | Extend it from animation to layout: a rebuild keeps what was under the finger in place. |

## What could not be read

- Microsoft's pages on the shell's navigation pane and address bar did not describe them; the dialog's look is from the dialog page and from Explorer's AQS page.
- DocumentsUI's source tree on android.googlesource.com was not read; its page was.
- Reddit and Stack Overflow are blocked here (Dec 17), so complaints come from issue trackers.

## Conclusions

1. **One query language for every search bar**, in `sq.text`: plain words by default (Settings' rule: each word starts a word), and sqedit's own command line, `match [-v] [-x] [-F] PATTERN`, for a PEG. The line is read as a shell reads it (quotes and `\`), and a leading `sqedit` is allowed, so a line copied from the terminal works unchanged.
2. **One SearchBar widget in `sq.gui`**: the field, its clear, a line under it with the count or the pattern's error (sqedit's message, with its column). Pinned above what it searches, never scrolled away.
3. **One file widget in `sq.dialogs`**, the tree of cards Files has today, with FileDialog's places and modes: the dialog, sqIDE's Files and any app's file screen are the same widget in a pane or on a screen.
4. **A pinned path header** that shows, relative to the place's root, the folder of the card at the top of the view: it changes as the person scrolls through open folders, and each part is a button back to that folder.
5. **Nothing tapped moves.** A tap changes the cards below the tapped one, never the tapped one or those above it; a rebuild keeps the tapped card at the same place on the screen. No pane is closed and opened again to show a change.
6. **An unknown custom type is a placeholder that keeps its place** (a box of the layout's size with the name in it), and player's HUD becomes layout widgets beside a `map` custom, so the GUI editor can show and edit it.
