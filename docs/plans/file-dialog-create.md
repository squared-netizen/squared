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

- [ ] The app gives the dialog its kinds: a name, an extension, and the
      first lines with the new name filled in. One kind is a folder; one
      is any file (any extension, empty).
- [ ] The dialog shows a Kind choice, the Name field, the folder (places
      and the tree) and a preview of the first lines, then creates it.
- [ ] Tests without a window, as FileDialog's are.
- [ ] docs/programmer/dialogs.md.

## Sprint B: Files' cards in sq.dialogs (after A)

Dec 28: done ahead of A, as [search-and-files.md](search-and-files.md)'s
Sprint 2 (`sq::FilesView`); Sprint A's create mode goes into FilesView.

- [x] The tree of cards, icons and the ls line move from sqIDE's Files pane
      into sq.dialogs; the i card went (a chosen card shows its path and
      type), and the hold menu is squared's `gui::ContextMenu`, with the
      buttons an app gives (`FilesViewOptions::folder_actions`).
- [ ] What the menu does (New file, New folder, Import, Rename, Delete) is
      still sqIDE's (`file_tree.cpp`), so another app's dialog has none of
      it. It goes with Sprint A, which makes files too.
- [x] FileDialog and sqIDE's Files tab both use it. RAM: cards are made
      only for the folder in view.
