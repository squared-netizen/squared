# squared's default settings: a plan

The screen is cards since 2026-12-28
([../plans/settings-cards.md](../plans/settings-cards.md)); "section" below is
the word of the time only where it tells what was found or built then.

Status: plan (2026-12-12); steps 1, 2, 4, 5 and 6 built (1.68.0, 1.69.0, 2026-12-16). Follows [preferences.md](preferences.md), which
designed the preferences cartridge and the Settings screen and is mostly
built. This plan settles what every squared app gets in Settings out of the
box, the keys they are kept under, and the order to build the rest.

## Where things stand (main, 1.67.0)

- **Built and sound:** `sq.preferences` (the cartridge, typed settings,
  files, Export and Import of the whole cartridge, Replace or Merge);
  `sq.settings` with squared's Zoom, Input and Preferences sections, an
  app's own sections in code or JSON, `start_settings`, the GUI editor's
  preview.
- **Missing:** a way to choose the look. squared has looks (`Tokens`,
  `Stage::set_look`, a `look.dark` cartridge) but Settings cannot pick one,
  so sqIDE added its own Look section (`ui.look`, "Motif" or "Dark") and
  checks it on every layout. Text size, colours and installed looks are not
  there yet either.
- **Rough edges:** a choice entry steps to the next choice on each tap, so
  a list of five takes up to four taps and shows none of the others.
- **PR 136** (open, another agent's, unchanged since 2026-12-12 02:45 UTC,
  its lint failing): a "portable profile" export between squared apps and
  Settings split into two cards. Its default Export would stop backing up
  an app's own settings (sqIDE's code and terminal fonts, its look, its
  pinned commands), 23 of the 27 keys it shares are read by nothing, and a
  card opening rebuilds the whole screen. What is worth keeping is the idea:
  sharing a look and a font between squared apps. Section 6 plans that as
  an addition, so the whole-cartridge Export stays the default.

## 1. What every app gets

`sq::start_settings( stage, app_id )` gives these, in this order; an app
turns any off with `StandardSettings`, and adds its own after them, or
before Look, Zoom and Input with `Settings::set_app_first( true )` (a game's
own settings first; Jesse, 2026-12-24). `Settings::set_actions( entries )`
puts the place the screen is opened from's buttons first, under Back: a
game's Quit to title while it is opened from play, cleared when play ends.

| Card | Entries | Key | Default | Applied by |
|---|---|---|---|---|
| Look | Look: the looks squared has, then the ones installed | `ui.look` | `look.dark` | `Settings::apply` → `Stage::set_look` |
| Text | Size | `ui.font.size` | the look's | later: the Stage bakes the font again |
| Zoom | Zoom, Pinch to zoom, Least, Most | the Stage's own, `ui.zoom.pinch`, `ui.zoom.least`, `ui.zoom.most` | 100%, on, 50%, 300% | `Settings::apply` (built) |
| Look | Reduce motion | `ui.motion.reduce` | off | `Settings::apply` → `Stage::set_reduce_motion` → the skin's `reduce_motion`, read by the drawer and the code view at layout (built 2026-12-16) |
| Input | Keyboard on start | `input.keyboard_on_start` | off | the app, at its start (built) |
| Preferences | Export..., Import..., Reset all | none | | built |
| Plugins (an app asks for it) | each plugin's Remove, Import a plugin... | none (kept as `tree/plugins/<id>/`) | | `Settings::import_plugin`, `forget_plugin` (built 2026-12-16; [preferences.md](preferences.md)) |

Rules for the keys:

- **A key is written only when it differs from the default**, as now.
- **A look is kept by its cartridge's id** (`look.motif-light`), not its
  title, so a title can be translated or renamed. sqIDE's old values
  ("Motif", "Dark") are read as `look.motif-light` and `look.dark`, so
  nobody's choice is lost when sqIDE moves to squared's card.
- **Nothing is read that nothing applies.** A key goes in this table only
  with the code that applies it. `ui.skin` and `ui.theme.N` in
  preferences.md are dropped: a look is what a skin was meant to be, and a
  palette of a terminal's own stays the app's key (sqterm's `terminal.*`).

## 2. Looks: built in, then from cartridges

- **Built in** (compiled, no file read, an app always has them): Dark,
  Motif light, Motif dark, Bunker. Each is also a cartridge in `assets/`
  (`look.dark`, `look.motif-light`, `look.motif-dark`, `look.bunker`) with the same values,
  which a test keeps equal, so a cartridge is the pattern for a look of
  someone's own.
- **From cartridges** (built 2026-12-16): Import a look... (the Look
  card) opens the file dialog in shared storage, and
  `Settings::import_look(path)` keeps the cartridge through
  `Preferences::keep_cartridge(path, "look", "looks")`: exploded beside the
  preferences, checked (kind `look`, an id that names a folder), and moved
  to `tree/looks/<id>/` (its tree's files, its manifest as
  `manifest.json`). Its tokens are the file `consumers.squared.look` names
  (`look.json` when none), read by `gui::parse_look` over the dark look's;
  one that does not read is refused and nothing is kept. A built-in look's
  id chooses the built-in one. `Settings::looks()` lists the built-in looks,
  then the kept ones by their manifests' titles, and that is the Look box.
  Only the chosen look's tokens are read, at an apply that finds it
  changed: the list is names, not tokens. A kept look that stops reading
  (removed, broken) falls back to the default.
- **Cost:** a look's tokens are about 150 bytes; the Stage keeps the one in
  use (as now). A built-in look costs its constants and nothing at run time.

## 3. Choosing from a list

A choice entry is a `gui::Choice` (built 1.69.0): a box showing the
current choice that opens its list, under the entry; a tap or the keys
choose, Back closes with nothing changed. The same for the Look entry.
`gui::Choice` was already squared's one-value-from-a-list control, so the
screen uses it rather than a second way to choose (a `ContextMenu` is for
actions on a thing, not a value). This keeps to the guidelines' explicit
controls and one component, one behaviour
([../guidelines/gui.md](../guidelines/gui.md)).

## 4. Applying settings

`Settings::apply()` applies every standard key it owns, whichever cards
are on (today it returns early when Zoom is off, so nothing after Zoom
would apply). It is called at the start, after each change made on the
screen, and after an import. It does nothing when the preferences'
`generation()` has not moved since it last ran, so an app may call it from
a frame without cost.

## 5. sqIDE and sqterm

- **sqIDE** drops its own Look section and `apply_look` (its check on
  every layout) and passes `StandardSettings::all`; its default look stays
  Motif light by setting the default before the first start
  (`Settings::set_default_look`).
- **sqterm** gets the Look section with nothing to change but its squared.

## 6. Sharing a look between squared apps (after the above)

An Export choice beside the whole cartridge: **Export look and text...**,
a small preferences cartridge with only the keys of the Look and Text
sections and the look cartridge in use, if it is an installed one. Import
recognises it (its own id, `preferences.squared.shared`) and lays those
keys over the app's, keeping everything else. This is what PR 136 aimed
at; it is an addition, and the full Export stays the default.

## Order

1. **Motif light and dark as look cartridges** (1.68.0, built): the bevel tokens
   Motif needs (`bevel`, `top_shadow`, `bottom_shadow`), raised controls
   and sunken fields, both cartridges, a test that keeps them equal to the
   compiled tokens.
2. **The Look section, choices from a list, apply that always applies**
   (1.69.0, built).
3. **sqIDE and sqterm** move to it (their repositories, after squared's
   release reaches them).
4. **Text size live** (built 2026-12-16): the Stage bakes its font again
   once a zoom or a new window size settles (not while a pinch or a touch
   is held), so text stays sharp at the new size.
5. **Looks from cartridges** (built 2026-12-16): `tree/looks/`, Import a
   look... (section 2).
6. **Reduce motion** (built 2026-12-16): a check box in the Look section;
   drawers open and close at once, and a code view's scroll stops where the
   finger leaves it rather than flinging on.
7. **Sharing a look between apps** (section 6).
