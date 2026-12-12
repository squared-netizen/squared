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
- **Still to do** (planned in
  [design/default-settings.md](design/default-settings.md), 2026-12-12)
  - Appearance and Text: load fonts (TTF, and bitmap `.fnt`) and skins,
    and choose among those loaded. The Stage switching skins and fonts
    live comes first.
  - Colours, and the colour and file entry types.
  - A tooltip on each setting that describes it.
  - sqterm's fonts, colours and keyboard pane on the screen.
