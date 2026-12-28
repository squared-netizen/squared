# dialogs

Dialogs any app shows over its screen. `import sq.dialogs;`, and link
`squared.dialogs` (it is not part of `import squared;`). Design:
docs/design/preferences.md in the squared repository, "The file dialog".

## The file dialog

Where a file comes from or goes: a modal pane in the middle of the screen,
the same in every app.

```cpp
import sq.dialogs;

void exported( void *context, std::string_view path ) noexcept
{
    if( path.empty() ) {
        return; // Cancel
    }
    // write the file at `path`
}

sq::FileDialogOptions options;
options.mode = sq::FileDialogMode::save;   // open, save or folder
options.title = "Export";
options.name = "notes.sq";                 // to start with; the person can change it
options.extensions = { ".sq" };            // what is shown, and the ending a saved name gets
options.chosen = &exported;
options.context = this;
sq::FileDialog::show( app.stage, std::move( options ) );
```

| Mode | Shows | Chooses |
|---|---|---|
| `open` | folders, and the files with one of `extensions` (all, when none) | a file tapped, then Open (or the file tapped again) |
| `save` | the same, and a Name field; says when the name would replace a file | the folder chosen (or the top) and the name, with the first ending when it has none of them |
| `folder` | folders only | the folder chosen, or the top (Use this folder) |

The pane is squared's file widget, `FilesView` (below), with a line that
says what would be chosen now (`Chosen: App/journal/`), the Name field when
saving, Cancel and the choice. It is made once: a tap changes it in place
and never closes and opens the pane again.

- **Places**: a row of buttons, `options.places`, or the app's own
  (`FileDialog::places_of`): App (its files), Shared (shared storage),
  Given (the files it was given), each where the platform has one, and Top.
- **Where it starts**: `options.folder`, else the first place.
- **The list**: folders first, then files, each by name in any case. Names
  that start with a dot are left out unless `options.hidden`. A folder that
  cannot be read says why; past 2,000 entries the rest are counted, not shown.
- **What the app is told**: `chosen( context, path )` once, as the dialog
  closes, on the UI thread: the whole path, or empty for Cancel. A callback
  may show another dialog.
- **One at a time**: `show` is false when one is showing.

It reads real paths with `std::filesystem` (the app's own folders and shared
storage, as the platform names them), when a folder is entered; it does not
watch one.

Its state is a `FileDialog` (`go`, `enter`, `up`, `set_name`, `choice`,
`replaces`, `finish`), which the pane shows and a test can drive without a
window (`dialogs/test/file_dialog_test.cpp`).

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
- **Paths** read from their place: `place_path(path)` (`App/journal/`), and
  whole at the top.

```cpp
sq::FilesViewOptions options;
options.root = workspace;
options.skipped = { "build" };
options.file_actions = { "Open", "Copy path", "Rename" };
options.icons = []( void *stage, std::string_view name ) {
    return static_cast<sq::Stage *>( stage )->icon_named( name );
};
options.icons_context = &app.stage;
auto files = std::make_unique<sq::FilesView>( std::move( options ) );
files->set_on_open( &open_file, this );        // ( context, view, path )
files->set_on_action( &file_action, this );    // ( context, view, path, index )
```

A test drives it without a window: `dialogs/test/files_view_test.cpp`.

## In Settings

The Settings screen's Export... and Import... use it. What they do with the
file chosen is, until the app says otherwise with
`sq::Settings::set_transfer` (`sq.settings`), the preferences' own:
`Preferences::export_to` packs them (settings and files) into one cartridge,
and `Preferences::import_from` takes one back, refusing another app's or
another kind, replacing them whole (`ImportMode::merge` lays it over them
instead). Both go through `sq.drive`, vendored in `third_party/sqdrive` with
the sqcart it builds with (`tools/vendor_sqdrive.sh`).
