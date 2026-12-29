# Preferences and the Settings screen

Status: decided (2026-11-25). What every app's Settings has, and the
order for the rest: [default-settings.md](default-settings.md) (2026-12-12).

Every squared app has settings, and most of them are the same few: the
skin, the font (one of the skin's bitmap fonts, or a TTF/OTF file), its
size, the colours, whether the keyboard comes up at the start. squared
gives them once: **a preferences cartridge** that holds everything an app
keeps, and **a Settings screen** that shows the invariants and whatever the
app adds, with import and export built in. sqterm and sqIDE are the first
two users; sqIDE's Settings (docs/design.md there) is this screen.

## 1. The preferences cartridge

An app's preferences are one squared cartridge (sqcart 3.0), **used
packaged**: one `.sq` file, mounted read-write through sqdrive (Jesse,
2026-12-22: "sqcart 3.0 cartridge are designed to be used packaged. If
sqcarts where meant to only be used as archives then a simple zip would be
better."). Reads come straight from the packed file. A change goes to
sqdrive's journal, a file in the app's own storage that survives a crash,
and sqdrive packs it into the `.sq` at an opportunity (a commit), as
saves do in sqgame ("Saves get wrote to a temp file and packed at
opportunity"). Packing is slow, which is the cost of the fast reads. This
design said the cartridge was "exploded while in use, packed only to
travel"; Jesse called that an oversight (2026-12-23), and it applies to
sqIDE and sqgame's player alike. The code built on 2026-11-25 still
explodes the cartridge, so it changes to match (see
[../todo.md](../todo.md)).

```
<app Local storage>/preferences.sq
  SQ-INF/manifest.json     kind "preferences", id "preferences.<app id>"
  tree/
    settings.json          the typed settings (below)
    ...                    anything else the app keeps: any file type
```

- **kind** `preferences`; **id** `preferences.` and the app's id
  (`preferences.dev.squared.sqide`); **version** the schema's (below), so
  an import from an older app can be migrated.
- **settings.json**: one JSON object (sq.data), keys dotted by section:
  `ui.skin`, `ui.font.file`, `ui.font.size`, `ui.theme.0` ... `ui.theme.19`,
  `ui.zoom`, `ui.zoom.pinch`, `ui.zoom.least`, `ui.zoom.most`,
  `input.keyboard_on_start`, and the app's own (`terminal.scrollback`). Only
  what differs from the default is written.
- **Any other file**: a TTF the person added (`fonts/`), a skin of their own
  (`skins/NAME.json` with its atlas), a key, a history, an app's own
  `theme.json`. The cartridge does not know what they are; the app does.

### `sq.preferences`

A module of squared's, on the UI thread (the model reads a copy it is
sent, as a part's argument or a telegram; it never opens the files).

| | |
|---|---|
| `Preferences::open(files, app_id)` | the cartridge, made with the defaults when it is not there |
| `get<T>(key, fallback)`, `set(key, value)`, `reset(key)` | a typed setting; `set` writes settings.json at once through the mounted Drive and syncs its journal, so a crash keeps it; the pack waits for a commit |
| `path(name)`, `read(name)`, `write(name, bytes)`, `remove(name)` | a file of the app's, under `tree/`, through the Drive; a file in a packed cartridge has no path on disk, so what `path` gives (a font for FreeType, a skin's atlas) is settled when the code changes |
| `generation()` | counts changes, as `term.theme_generation` does: what draws from a setting reads it again when it moves |
| `keep_cartridge(file, kind, folder)`, `kept(folder)`, `forget_cartridge(folder, id)` | a cartridge of a kind the app keeps (a look; a plugin's, later) taken in whole: checked, and moved to `tree/<folder>/<id>/` with its manifest as `manifest.json`; the ids kept; one gone |
| `export_to(file)` | a commit, then a copy of the packed `.sq` |
| `import_from(file, Replace or Merge)` | a `.sq` of kind preferences: checked, then put in place of the app's (Replace), or its files and keys written over the app's through the Drive (Merge) |

Each call that can fail returns sq.errors' `Result` (`PreferencesResult`,
or the `Preferences` from `open`): ask `has_value()`, and `error().what()`
says what failed. `PreferencesErrorCode` names the step (`SettingsWriteFailed`,
`PackFailed`, `AnotherApp`, ...); `system` keeps the errno, sqcart's code or
the JSON code that step gave, and `at` sqcart's or the JSON byte.

Import refuses a cartridge of another kind; one of another app's id is
offered with a warning (a theme moves between sqterm and sqIDE).

**Versions** (built 2026-12-16). An app numbers its settings (1 and up) and
gives its step from an older version: `SettingsStart::version` and
`migrate` (or `Settings::set_version`). The preferences keep the version
they were last kept by in `settings.version`. At each start, before the
first apply, and after an import, `Settings::migrate()` runs the app's step
when they were kept by an older version (`from` is it, 0 when none was),
then sets the key; a newer app's preferences are left as they are, for an
older app reads only what it knows. With nothing kept only the version is
set, and Reset all sets it again. A step that fails leaves the version, so
it runs again at the next start.

**Plugins** (built 2026-12-16). Keys under `plugin.<id>.` belong to that
plugin. Its card names it (`SettingSection::plugin`, or `"plugin"` in a
settings.json card); `Settings::add` refuses a plugin's card with a
key outside its prefix, and any other card with a key under `plugin.`
(`SettingSection::owns` is the one rule; a settings.json says
`NotItsKey`). The screen gives a plugin's card a Reset of its own
(`Settings::reset_plugin(id)`, through `Preferences::reset_prefix`), which
leaves the app's and the other plugins' settings as they are.

**Plugin cartridges** (built 2026-12-16). An app that runs plugins keeps
`StandardSettings::plugins` (not in `all`), and its screen gets a Plugins
card: each imported plugin with a Remove, then Import a plugin....
`Settings::import_plugin(path)` keeps a cartridge of kind `plugin` through
`Preferences::keep_cartridge(path, "plugin", "plugins")`; its manifest's
`consumers.squared.plugin` names the `program` the app calls as an SDK tool
(sq.tool's `describe` and `call`), and may list the `apps` (app ids) it is
for, the program `versions` it was made for (a range, as sq.tool's
`version_in` reads it; `PluginName::versions`) and the package of a
`library` it loads into the app (sq.plugin; `PluginName::library`):

```json
{"kind": "plugin", "id": "plugin.sqgame", "title": "sqgame",
 "consumers": {"squared": {"plugin": {"program": "sqgame", "apps": ["dev.squared.sqide"], "versions": ">=0.2 <0.3", "library": "sqtile"}}}}
```

The program is a name on PATH, as Packages installs it, never a path into
the cartridge: a cartridge from elsewhere puts no program on the disk, so
the cartridge carries what the program reads (a game's tilesets) and the
package carries the program. One that names no program, or is for other
apps only, is refused and nothing is kept; its id names its settings too
(`plugin.<id>.`). `Settings::plugins()` lists the kept ones for this app,
`forget_plugin(id)` removes one with its settings, and
`set_plugins_changed` tells the app after either, so it asks the plugins
what they offer again.

**Remove leaves nothing** (plugin Sprint 6, 2026-12-23,
`docs/plans/plugin-removal-health.md`). Each plugin has one folder of its
own, `plugin-data/<id>/` in the tree (`Settings::plugin_data(id)`, a Local
path the app names in each call's context); `forget_plugin` deletes it with
the cartridge and the settings. It then tells the app what to drop
(`set_plugin_removed`, with a `RemovedPlugin`: what the plugin declared, so
the app drops pins to its commands, and its library package unless another
kept plugin names it), before `set_plugins_changed`. The file kinds a plugin
declares (`"file": [{"id": "map", "extension": "sqmap", "title": "Map"}]`)
are kept by extension in `plugins-removed.json` when it is removed, so
`Settings::removed_kind(extension)` can say which plugin made a file, until
that plugin, or another that declares the kind, is kept again.

squared gets the cartridge I/O by vendoring **sqdrive** (`third_party/
sqdrive`, as square does): sqcart is the format, sqdrive the I/O, and
squared adds only what a preferences cartridge is. The module is not part
of `import squared;` for an app that wants none of it.

## 2. The Settings screen

`sq::SettingsScreen`, in squared (sq.stage, drawn with sq.gui): one screen,
made from **cards** (`sq::SettingSection`, their name before cards), each a
list of **entries**, each bound to one key of the preferences. A change is written at once and published; there is no
Save button.

### Cards (2026-12-28)

Settings cards Sprint 2 ([../plans/settings-cards.md](../plans/settings-cards.md)).
The screen is a column of cards, one by purpose: the app's cards first (in the
order it added them), then squared's Look, Zoom and Input, then Plugins and
Preferences. A card is a `gui::Card`: its title, a dot after it while one
of its settings differs from its default, and a line naming its first four
settings ("Tab width, Wrap, Wrap at, Rare A, …"). A tap opens it in place,
under itself, and closes the one open before; only the open card's rows
exist, and closing it frees them. Back closes the open card before it
leaves the screen (`Stage::take_back`), and the open card stays open when
the screen is built again.

- Under the open card: its rows; its Advanced fold (`advanced` entries,
  only when there are three or more, else they show with the rest); and
  `Reset <title>`, which puts its settings back to their defaults and
  leaves the others (a plugin's card resets under `plugin.<id>.`).
- An entry with `shown_when` shows only while that toggle is on; changing
  the toggle makes the card's rows again at the next frame, never inside
  the press.
- `Settings::card_ids()` lists the cards (an app card's `id`, or its title
  lowered with dashes), and `open(id)` opens one, so a command can open
  Settings on a card. An app adds as many cards as it wants (64 is only a
  guard).
- Icons on the cards wait for `gui::Card` to draw one: a card's `icon` is
  kept, not shown yet.

### Search (2026-12-28)

Settings cards Sprint 3. The screen's top row is Back, the search line and
its clear (✕), as the Commands pane has it. What is typed is matched by
`sq::text::words_match`: every typed word starts a word in an entry's label,
its card's title, its `describe` line or its `keywords` (case ignored), so
"tab wid" finds Tab width and "summar" finds Summarize, but "idth" finds
nothing. While it holds a search, the cards give way to what it found: each
card with a match, open, with only its matching rows, and each row's line
under it; Advanced's rows are found too; a match that its toggle hides
(`shown_when`) shows the toggle instead. squared's own small cards (Look,
Zoom, Input, Plugins, Preferences) show whole when their title or the name
of one of their rows matches. A found card tapped clears the search and
opens that card whole. Back clears the search first, then closes the open
card. Out of a search, a setting's line is behind a ? at the end of its row.
The line is read at each frame with a compare and nothing allocated, until
it changes.

### What every app gets

| Card | Entries |
|---|---|
| Look (1.69.0) | Look: one of the built-in looks (Dark, Motif light, Motif dark), kept in `ui.look` by its cartridge id and applied at once; `Settings::set_default_look` sets an app's own default. Import a look... keeps a look cartridge (`tree/looks/<id>/`) and offers it after the built-in ones (2026-12-16; design/default-settings.md, section 2). Reduce motion (`ui.motion.reduce`, 2026-12-16): drawers open at once, scrolls do not fling |
| Zoom | Zoom: the UI's size, a slider from the least to the most, in the Stage's steps (5%), applied live · Pinch to zoom: on or off · Least and Most: the range a pinch and the slider keep to, within squared's 50% to 300% |
| Text | Font: the skin's bitmap fonts, or a TTF/OTF file (the bundled ones and `tree/fonts/`, or Add font..., which copies one in) · Size |
| Colours | the theme's palette, when the app declares one (16 + 4 for a terminal) |
| Input | Keyboard on start |
| Preferences | Export..., Import..., Reset all |

An app turns any of these off, and adds its own.

### An app's own cards

Declared as data, in code or as JSON: the app's `sq_app/assets/settings.json`,
which the GUI editor edits, read by `sq::SettingsFile` (1.51.0):

```json
{"cards": [
  {"id": "terminal", "title": "Terminal", "icon": "md-console", "entries": [
    {"key": "terminal.scrollback", "type": "number", "label": "Scrollback", "least": 100, "most": 100000, "step": 100, "default": 5000},
    {"key": "terminal.bell", "type": "choice", "label": "Bell", "choices": ["off", "flash", "vibrate"], "default": "flash"},
    {"key": "terminal.wrap", "type": "toggle", "label": "Wrap lines", "default": true},
    {"key": "terminal.title", "type": "text", "label": "Title", "default": ""}
  ]}
]}
```

```cpp
static const auto file = sq::SettingsFile::parse( text ); // the asset's text
if( file.has_value() ) { file->add_to( settings ); }      // else settings_place( file.error() ) says where
```

The file has `toggle`, `number`, `choice` and `text`; an `action` calls
the app's code, so it stays in a card the app adds in code. The list was
`sections` before cards, which still reads.

### One declaration per setting (2026-12-15)

An entry is the one place its default, range and choices are said: the
screen reads and keeps values through it, and so does the app, so the two
never disagree. Declare it once, as a constant, and read it where the value
is used, never with a fallback of the app's own:

```cpp
constexpr auto tab_width = sq::SettingEntry::number( "code.tab_width", "Tab width", 1, 8, 1, 4 );
view.set_tab_width( tab_width.get_number( kept ) );  // 4 when nothing is kept, never 0 or 9
```

- `get_bool`, `get_number` (held to `least` to `most`), `get_choice` (one of
  the choices, a view with nothing copied; the default when what is kept is
  none of them) and `get_text`. A null preferences (they did not open) reads
  the default.
- `set_bool`, `set_number` (held to the range; whole when `step` is 1 or
  more), `set_choice` (by index) and `set_text`. A value equal to the default
  is not kept: the key is reset, so settings.json holds only what the person
  changed, and a later default reaches everyone who never changed it.
- `Settings::find( key )`: an entry the app added, in code or from its
  settings.json, so a setting the file declares is read with the file's own
  default.
- `SettingsFile` refuses a key declared twice (`DuplicateKey`).
- `Preferences::set` with the value already kept writes nothing and leaves
  `generation()` where it is, so a slider held still costs no file write.

`sq::start_settings( app.stage, "com.example.game" )` does it all in
`squared_main` (what sqgui's `add settings` writes): the app's preferences
opened, squared's cards, the file's from the app's assets
(`settings.json`) when there is one, applied, the screen added (1.52.0).

### Read by key alone (2026-12-28)

Settings cards Sprint 1 ([../plans/settings-cards.md](../plans/settings-cards.md)).
The declarations live in `sq.preferences` now (`preferences/declaration.cppm`):
`sq::preferences::Setting` (sq.settings' `SettingEntry`) and
`sq::preferences::SettingCard` (its `SettingSection`, with an `id` and an
`icon` added after `plugin`). `Settings::add` declares each card in the
preferences, and squared's own Look, Zoom and Input settings are declared the
same way, so app code reads any declared value by its key, with nothing
restated:

```cpp
sq::preferences::Preferences *kept = sq::preferences::current(); // start_settings' preferences
const double width = kept->get_number( "code.tab_width" );        // 4 when unchanged, always 1 to 8
```

- `get_bool`, `get_number`, `get_choice` and `get_text` take only the key.
  A key nobody declared, or one declared as another type, stops a debug
  build with the key named; a release build reads false, 0 or empty.
- `declare(card)` refuses a card whole when a key is not its to keep, is in
  it twice, or is declared already by another setting. The same settings
  declared again change nothing. `start_settings` says `DuplicateKey` for a
  card left out that way.
- A Settings that goes undeclares what it declared (`undeclare`), since the
  cards it was given may go with it.
- An entry may say what search finds it by and where it sits: `describe` (one
  line, shown in a search and behind its ?), `keywords`, `advanced` (its
  card's Advanced fold) and `shown_when` (the toggle that shows it). In code:
  `.described(...)`, `.found_by(...)`, `.in_advanced()`, `.shown_when_on(...)`.
  A settings.json says the same, and may name its list `cards` in place of
  `sections`, each with an `id` and an `icon`. The screen uses them from
  Sprint 2.
- A plugin's declared settings (`Settings::declared_settings`) are not yet
  declared in the preferences: plugins' cards come in Sprint 5.

### One start for every app (2026-12-16)

Every app starts its Settings through `start_settings`, the same way, so
sqterm and sqIDE keep no start of their own. A `SettingsStart` says the rest:

```cpp
static constexpr std::array terminal{ sq::SettingSection{ .title = "Terminal", .entries = entries } };
sq::start_settings( app.stage, "dev.squared.sqterm",
                    { .standard = sq::StandardSettings::zoom | sq::StandardSettings::preferences,
                      .default_look = "look.motif-light",  // and StandardSettings::look
                      .sections = terminal } );
sq::preferences::Preferences &kept = sq::Settings::current()->preferences();
```

- `standard`: squared's cards the app keeps; `default_look`: the look
  before the person chooses one; `sections`: the app's own cards, in code, before
  its settings.json's. An app built on another adds its cards after
  (`Settings::add`: sqIDE's Code after sqterm's Terminal).
- `Settings::apply` does nothing when the preferences' generation and the
  default look are as they were at the last apply, so an app may call it at
  every frame to follow a change made elsewhere (an import, another view).

A GUI editor previews another app's file with `Settings( Settings::preview,
stage, scratch )`: its cards alone, over a scratch preferences store,
neither `current()` nor the screen's, so the editor's own Settings stays
its own (1.53.0).

Entry types: `bool`, `number` (a range: a slider, or a field), `text`,
`choice`, `colour`, `file` (one of a folder's, or added), `action` (a
button that calls the app). A `file` entry for a font, a skin or a sound
copies what is added into the cartridge, so an export carries it.

### Export and import

- **Export...** opens squared's file dialog (`sq.dialogs`, decided
  2026-11-25: the person chooses where), in shared storage
  (FileType::External: the folder sqterm already uses for packages), with
  `<app id>-preferences-<date>.sq` to save as, and writes it there.
- **Import...** opens the same dialog on `.sq` files, then Replace or Merge.
  After an import, every setting is applied again (the generation moves).
- Until phase 1b writes and reads the cartridge, the app gives the two
  (`Settings::set_transfer`); the buttons show when it has.

### The file dialog

`sq::FileDialog` (`sq.dialogs`, a module of its own, outside `import
squared;`): any app, any screen, a modal pane in the middle
(`FileDialogPane`). Open a file, save one (a name typed, given the ending
asked for, and said when it would replace a file), or choose a folder. The
app's places as buttons (its files, shared storage, the files it was
given, the top), up, the folder's folders then its files by name in any
case (hidden names left out unless asked; files by ending), and the choice
given to the app through a callback, or an empty path for Cancel.

### The UI's zoom

The Stage has it now: `zoom()`, `set_zoom(percent)` (50 to 300, steps of
5), `pinch_zoom(on)`, and it keeps the zoom in `squared/zoom`. For the
screen:

- **Least and Most** become the Stage's to set, at run time
  (`set_zoom_range(least, most)`, within `least_zoom` and `most_zoom`,
  which stay the hard limits): a pinch and the slider keep to them.
- **Pinch to zoom** is `pinch_zoom`, made live (today it is set in
  `squared_main` only).
- The zoom itself stays the Stage's (`squared/zoom`), which a pinch and the
  slider both keep: a `ui.zoom` the screen wrote would be left behind by the
  next pinch, and applied at a start it would undo it (changed 2026-11-25,
  from "the zoom moves into the preferences"). An export does not carry the
  zoom until the Stage reads it from the preferences itself.
- An app that never zooms (a game's canvas) turns the card off.

Done (2026-11-25): `set_zoom_range`, `zoom_least()`, `zoom_most()`, and
`pinch_zoom` at any time (off mid-pinch, the pinch ends with the zoom it
reached and its fingers reach nothing until lifted).

## 3. sqterm and sqIDE

- What they keep today moves into the cartridge on first start:
  `~/.config/sqterm/theme.json` -> `tree/theme.json` (and its colours to
  `ui.theme.*`), `files/terminal.font` -> `ui.font.*`. The old files stay
  read for one release, then go.
- sqterm gets the screen as its first screen besides the terminal (its
  drawer: Settings); sqIDE's left drawer: Settings, on every screen.
- Their own cards: Terminal (scrollback, bell, the shell), and sqIDE's
  Workspaces (where they are kept; the default template).

## 4. Phases

1. `sq.preferences`: the cartridge, typed settings, files, export and
   import (sqdrive vendored); tests on the host, round trip through a `.sq`.
2. The Stage: `set_zoom_range`, a live `pinch_zoom`. Then
   `sq::SettingsScreen`: sections and entries, the invariants, data-declared
   sections; the keyboard as the wizard's fields have it.
   **First cut (2026-11-25)**: `sq.settings` (its own module, outside
   `import squared;`): `Settings` and `SettingsScreen` (`push settings`), the
   app's sections declared in code (`SettingEntry::toggle`, `number`,
   `choice`, `text`, `action`) and squared's Zoom, Input and Preferences
   (Reset all). Since 1.69.0 a Look section (`ui.look`), and a choice entry
   is a box that opens its list (`gui::Choice`) where it stepped through
   the choices on each tap. Still to come: Appearance, Text and Colours (the Stage
   switching skins and fonts live first), Export and Import (phase 1b),
   the colour and file entries. Sections declared as JSON:
   `sq::SettingsFile` (1.51.0).
3. sqterm and sqIDE: their settings moved in, the screen in their drawers.
4. sqgui: cards shown and edited in the GUI editor.

## Decided (2026-11-25)

- The zoom, and every other setting, applies live: no restart.
- A skin of the person's own brings the bitmap fonts it names (its JSON,
  atlas and fonts are copied into `tree/skins/NAME/`).
- An export is dated (`<app id>-preferences-YYYY-MM-DD.sq`, with `-2` and
  on for a second the same day); none is overwritten.
- The UI's zoom is in Settings: the zoom, pinch on or off, its least and
  most.

