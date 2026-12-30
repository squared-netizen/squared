# FileDialog: a create mode, then Files' cards for every app

squared's half of sqIDE's plan `sq_app/docs/plans/files-tab.md` (answered
2026-12-23). Read that plan for Jesse's vision, research and answers.

## Why it is in squared

Jesse asked for sqIDE's + to open "a modified sqfiledialog", to "add all
the cool features the sqfiles has to it". He picked squared's dialog for
the wizard ("In squared's dialog") and Files' features for every app's
dialog ("Yes, after the wizard"), so every squared app can offer New and
browse the same way.

## Sprint A: create mode in FileDialog

- [x] The app gives the dialog its kinds: a name, an extension, and the
      first lines with the new name filled in. One kind is a folder; one
      is any file (any extension, empty).
- [x] The dialog shows a Kind choice, the Name field, the folder (places
      and the tree) and a preview of the first lines, then creates it.
- [x] Tests without a window, as FileDialog's are.
- [x] docs/programmer/dialogs.md.

## Sprint B: Files' cards in sq.dialogs (after A)

Dec 28: done ahead of A, as [search-and-files.md](search-and-files.md)'s
Sprint 2 (`sq::FilesView`); Sprint A's create mode goes into FilesView.

- [x] The tree of cards, icons and the ls line move from sqIDE's Files pane
      into sq.dialogs; the i card went (a chosen card shows its path and
      type), and the hold menu is squared's `gui::ContextMenu`, with the
      buttons an app gives (`FilesViewOptions::folder_actions`).
- [x] What the menu does (New file, New folder, Import, Copy path, Rename,
      Delete) is `sq::FilesView`'s own (`FilesViewOptions::acts`), so every
      app has it; it was sqIDE's alone (`file_tree.cpp`).
- [x] FileDialog and sqIDE's Files tab both use it. RAM: cards are made
      only for the folder in view.

## Choices made while building (Dec 29)

Jesse asked for the work to go on with the choices made and logged here.

1. **Kinds are data** (`sq::FileKind`: a name, an ending, first lines), not a
   callback, so a plugin can add some later. Any file and Folder are always
   offered; no app has to list them.
2. **The dialog makes the file**, and the app is told a path that is there.
   Otherwise every app writes the same twenty lines, and one of them
   replaces somebody's file. It never replaces.
3. **Three fills**: `{name}`, `{id}`, `{folder}`. A module's name has to be an
   identifier, a heading should be the name as typed. Other braces are kept:
   C++ and Lua are full of them.
4. **One option turns the acts on** (`acts`), and one gives what they need
   (`stage`), rather than a second object to make and keep beside the view.
5. **A card held shows the menu.** sqIDE's plan had it only on More… and the
   workspace's button. More… stays, so nothing is reached only by holding.
6. **In a dialog**: New folder, Copy path, Rename and Delete. New file and
   Import would open a dialog from a dialog.
7. **The top folder and the places cannot be renamed or deleted** from the
   menu: Delete on App or Shared would be every file the app has.
8. **The preview keeps the height of the longest kind** (at most 8 lines), so
   choosing a kind moves nothing.
