# dialogs

Dialogs any app shows over its screen. `import sq.dialogs;`, and link
`squared.dialogs` (it is not part of `import squared;`). Design:
docs/design/preferences.md in the squared repository, "The file dialog".

## The file dialog

Where a file comes from or goes: a modal pane in the middle of the screen,
the same in every app.

```cpp
import sq.dialogs;

sq::FileDialogOptions options;
options.mode = sq::FileDialogMode::save;   // open, save, folder or create
options.title = "Export";
options.name = "notes.sq";                 // to start with; the person can change it
options.extensions = { ".sq" };            // what is shown, and the ending a saved name gets
options.chosen = [this]( std::string_view path ) {
    if( !path.empty() ) {                  // empty: Cancel
        write( path );
    }
};
sq::FileDialog::show( app.stage, std::move( options ) );
```

| Mode | Shows | Chooses |
|---|---|---|
| `open` | folders, and the files with one of `extensions` (all, when none) | a file tapped, then Open (or the file tapped again) |
| `save` | the same, and a Name field; says when the name would replace a file | the folder chosen (or the top) and the name, with the first ending when it has none of them |
| `folder` | folders only | the folder chosen, or the top (Use this folder) |
| `create` | a Kind choice, a Name field and the new file's first lines | a kind, a name and a folder; Create makes the file or folder, then tells the app its path |

The pane is squared's file widget, `FilesView` (below), with a line that
says what would be chosen now (`Chosen: App/journal/`), the Name field when
saving, Cancel and the choice. It is made once: a tap changes it in place
and never closes and opens the pane again.

- **Places**: a row of buttons, `options.places`, or the app's own
  (`FileDialog::places_of`): App (its files), Shared (shared storage),
  Given (the files it was given), each where the platform has one, and Top.
- **Where it starts**: `options.folder`; else, with a `purpose` (`export`),
  the folder the last dialog for the same purpose ended in, kept across
  starts; else the first place.
- **The list**: folders first, then files, each by name in any case. Names
  that start with a dot are left out unless `options.hidden`. A folder that
  cannot be read says why; past 2,000 entries the rest are counted, not shown.
- **What the app is told**: `chosen( path )` once, as the dialog
  closes, on the UI thread: the whole path, or empty for Cancel, and for Back
  (1.85.0; before, Back told nothing). A callback may show another dialog.
- **One at a time**: `show` is false when one is showing.

It reads real paths with `std::filesystem` (the app's own folders and shared
storage, as the platform names them), when a folder is entered; it does not
watch one.

Its state is a `FileDialog` (`go`, `enter`, `up`, `set_name`, `choice`,
`replaces`, `finish`), which the pane shows and a test can drive without a
window (`dialogs/test/file_dialog_test.cpp`).

### A model asks for a file

A model has no Stage, and needs none. In `squared_main`, once:

```cpp
sq::FileDialog::provide( app.stage );
```

Then any model asks for the service ([messaging](messaging.md#asking-for-a-service)),
and the answer comes to it alone:

```cpp
t.request( service::file_open, ".sq", folder );        // the files that end so, from there
t.request( service::file_save, ".sq", folder + "/new.sq" ); // the folder and a name to start with
t.request( service::folder_open, "", folder );

if( received.answer && is( received, service::file_chosen ) ) {
    open( received.as_text() ); // empty: cancelled
}
```

One dialog shows at a time: a request while one is up is answered
"cancelled" at once.

### New: what a file dialog makes

`FileDialogMode::create` makes the file itself, so the app is told a path
that is there. What it offers is a list of `sq::FileKind`, data an app or a
plugin gives; Any file (any ending, empty) and Folder always come after them.

```cpp
sq::FileDialogOptions options;
options.mode = sq::FileDialogMode::create;
options.title = "New";
options.folder = workspace;
options.kinds = {
    { .name = "Module interface", .extension = ".cppm",
      .text = "export module {id};\n\nimport std;\n" },
    { .name = "Markdown", .extension = ".md", .text = "# {name}\n" },
};
options.chosen = &open_file;                // the new file's path
sq::FileDialog::show( app.stage, std::move( options ) );
```

In a kind's text, `{name}` is the name typed without its ending, `{id}` the
same as an identifier (`my-game` is `my_game`), and `{folder}` the folder it
goes in, as an identifier. The dialog shows the lines filled in as the name
is typed. A name with no ending gets the kind's. Nothing is ever replaced: a
name that is there already is said, and the dialog stays.

`sq::make_file( kind, path )` does the same without a dialog.

## The file widget: `FilesView` (sqFiles)

squared's one file widget: the file dialog's pane, sqIDE's Files tab, and
any app's file screen (docs/plans/search-and-files.md).

```
[ App ] [ Shared ] [ Top ]          places (when there are any)
[ Up ] App / journal / 2026         the folder the top card is in
[ words, or match 'PEG'      ] [x]  squared's search bar
  cartridges/                       a card a file: its icon and name at the
    drwx------  3 items  Dec 25     left, ls -l's line under it
```

- **A tree of cards.** A folder's card tapped opens or shuts it in place and
  chooses it; a file's card tapped chooses it (its path and its type show
  under it, and `file_actions` as its buttons); tapped again, it is opened
  (`set_on_open`). Cards are made only for open folders: opening one reads
  that folder alone.
- **Nothing tapped moves.** What a tap changes is done at the next frame,
  and the card tapped stays where it was on the screen: what opens appears
  under it, and nothing above it moves.
- **The header follows the scroll.** It shows the folder of the card at the
  top of the view, from its place (`App/f05/`), each part a button that
  scrolls to that folder's card. It is one line that scrolls sideways, so it
  never pushes the cards down.
- **Search** looks in the top folder and every folder under it, shut ones
  too (at most 2,000 names), as squared's search bar reads a line: words,
  or sqedit's `match PATTERN` over each name and its path from the top. A
  folder found and tapped is shown in the tree, its folders opened down to it.
  The line may also say what a file is, alone or before the words or the
  pattern (`sq::FileFilter`): `ext:cpp,hpp`, `type:folder`, `size:>1M`
  (`<`, or alone: at least), `changed:today`, `changed:7d` (in the last 7
  days; h, d, w, m, y), `changed:>30d` (not since), `changed:2026-12-24`
  (`>` after, `<` before). One that is none says how it is written.
- **A path typed** in the search bar, from `/` or a place (`App/jour`), shows
  what it leads to, a part at a time; a folder there, tapped, is gone to.
  `‹` goes back to where the tree was before a place, Up or a path.
- **Paths** read from their place: `place_path(path)` (`App/journal/`), and
  whole at the top.

```cpp
sq::FilesViewOptions options;
options.root = workspace;
options.skipped = { "build" };
options.file_actions = { "Open", "Copy path", "Rename" };
options.icons = [&app]( std::string_view name ) { return app.stage.icon_named( name ); };
auto files = std::make_unique<sq::FilesView>( std::move( options ) );
files->set_on_open( sq::bind_front<&Files::open_file>( this ) );     // ( view, path )
files->set_on_action( sq::bind_front<&Files::file_action>( this ) ); // ( view, path, index )
```

### What it does with files

With `acts` (and the app's `stage`), the view does a file manager's work
itself, the same in every app: New file, New folder, Import, Copy path,
Rename and Delete.

```cpp
sq::FilesViewOptions options;
options.root = workspace;
options.stage = &app.stage;                 // its icons and clipboard too
options.acts = true;
options.kinds = my_kinds;                   // what New file offers
auto files = std::make_unique<sq::FilesView>( std::move( options ) );
files->set_on_open( sq::bind_front<&Files::open_file>( this ) );   // ( view, path )
files->set_on_made( sq::bind_front<&Files::open_file>( this ) );   // a file New made
files->set_on_moved( sq::bind_front<&Files::file_moved>( this ) ); // ( view, from, to ); to empty: deleted
```

- A card **held** half a second shows the menu under the finger, and is not
  tapped. The chosen card's More… shows it too, and the header's More… for
  the folder at the top, so nothing is reached only by holding.
- The chosen card's buttons are the app's own (`file_actions`), then Open,
  Copy path, Rename and More… (a folder: New file, New folder, Import…, More…).
- New things go in the folder held, or beside the file held; what was made is
  shown and chosen. A folder renamed stays open.
- Delete asks once more. The top folder and the places have no Rename or
  Delete. What went wrong is said on the search bar's quiet line.
- In a dialog (`in_dialog`, which FileDialog sets) the menu has nothing that
  opens another dialog: New folder, Copy path, Rename and Delete.

Tests: `dialogs/test/files_view_test.cpp` (no window) and
`dialogs/test/file_acts_test.cpp` (on a screen, by a finger).

## In Settings

The Settings screen's Export... and Import... use it. What they do with the
file chosen is, until the app says otherwise with
`sq::Settings::set_transfer` (`sq.settings`), the preferences' own:
`Preferences::export_to` packs them (settings and files) into one cartridge,
and `Preferences::import_from` takes one back, refusing another app's or
another kind, replacing them whole (`ImportMode::merge` lays it over them
instead). Both go through `sq.drive`, vendored in `third_party/sqdrive` with
the sqcart it builds with (`tools/vendor_sqdrive.sh`).
