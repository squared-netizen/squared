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
  questions answered; nothing built until Jesse says go.
- **Added 2026-12-24: searchable cards.** Jesse wants Settings as a
  search line over cards grouped by purpose (as CleverKeys does), a card
  added with its widgets and no glue code, and every value read by key
  through the preferences API. Planned in
  [plans/settings-cards.md](plans/settings-cards.md); all seven
  questions answered; nothing built until Jesse says go.
