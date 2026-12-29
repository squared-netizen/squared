# squared: to do

Small items decided but not yet designed or built. Each grows a design
document in `docs/design/` when its turn comes.

## A settings screen, prebuilt (added 2026-11-22)

Designed in [design/preferences.md](design/preferences.md) (2026-11-25)
and mostly built. The design lays the screen out as sections of entries
rather than a tree of branches.

- **Built**
  - `sq.preferences`: an app's preferences as one sq cartridge, with
    Export... and Import... (`.sq`) through `sq.dialogs` (2026-11-25).
  - `sq.settings`: the Settings screen, with squared's Zoom, Input and
    Preferences (Reset all) sections, and an app's own sections of toggle,
    number, choice, text and action entries (2026-11-25).
  - An app's sections read from JSON, `sq::SettingsFile` (1.51.0); the
    whole screen in one call, `sq::start_settings` (1.52.0); a preview for
    the GUI editor (1.53.0).
  - sqterm uses the screen, with its own Terminal section (the font's
    size).
- **Changed 2026-12-23: used packaged.** The preferences cartridge is
  one `.sq` mounted read-write through sqdrive, not a folder exploded
  while in use (Jesse: the old line was "an oversight";
  [design/preferences.md](design/preferences.md), section 1). The built
  `sq.preferences` still explodes it and changes to match: open and keep
  through `sq::drive::Drive`, settings written and synced through it,
  commits at an opportunity and on close, export and import without a
  staging folder, and a way for fonts and skins to load from the Drive in
  place of `path(name)`. Applies to sqIDE and sqgame's player.
- **Still to do** (planned in
  [design/default-settings.md](design/default-settings.md), 2026-12-12)
  - Appearance and Text: load fonts (TTF, and bitmap `.fnt`) and skins,
    and choose among those loaded. The Stage switching skins and fonts
    live comes first.
  - Colours, and the colour and file entry types.
  - A tooltip on each setting that describes it.
  - sqterm's fonts, colours and keyboard pane on the screen.
- **Added 2026-12-24: searchable cards.** Jesse wants Settings as a
  search line over cards grouped by purpose (as CleverKeys does), a card
  added with its widgets and no glue code, and every value read by key
  through the preferences API. Planned in
  [plans/settings-cards.md](plans/settings-cards.md); all seven
  questions answered; building since 2026-12-28 (Sprint 1: settings read
  by key alone; Sprint 2: the cards screen; Sprint 3:
  search; Sprint 4: the GUI editor's + Card and + Widget, and the keys
  as constants; Sprint 5: sqterm, sqIDE and the player on cards, sqIDE's
  Native editor card). Still open: card icons (gui::Card draws none),
  Reset on a long press, the typed words marked in a search, plugins'
  cards.

## A debug build's stage_test fails at shutdown (found 2026-12-28)

`sqmake --debug test` stops in `stage/stage_test`: `ValueCache::unbind`
asserts `found` when `App::shut_down` empties the Stage (`Stage::clear`,
`show_top`, `unbind_all`). The release build CI runs has no asserts, so it
passes there. Seen on main at 7074455 and after; not caused by the frame
arena. A binding is unbound twice, or one the cache never bound is
unbound: find which before making asserts part of CI.
