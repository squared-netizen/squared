# settings

`import sq.settings;` &mdash; an app's Settings screen: a search line over
cards, one card a purpose, as CleverKeys and Android's own settings do it.
A tap opens a card in place under it and closes the one open before. Each
card holds its settings, an Advanced fold when 3 or more are rarely used,
and its own Reset. Typing in the search line shows only the cards with a
match, each open with just the matching settings and their one-line
descriptions. The app's cards come first, then squared's own (Look, Zoom,
Plugins where the app runs them, Preferences).

The plan behind it is in the squared repository, `docs/plans/settings-cards.md`.

## Adding a setting, in three steps

No code is needed to add one. In sqIDE's GUI editor, open Settings:

1. **The Settings screen.** The editor lays the app's cards out as the app
   will (Preview shows the real screen). sqgui's `add settings` adds the
   screen to an app that has none.
2. **+ Card.** A title and an icon (an icon's name, from `sq.icons`). The
   card's id is made from the title (`Sound & music` is `sound_music`).
3. **+ Widget** under the open card: Toggle, Number, Choice or Text. Each
   asks only what its type needs, and suggests the key from the card and the
   label (`sound_music.play_sounds`) until you type a key of your own.

Each change is checked as the app will read it (a key twice, a plugin's
prefix) and written to the app's `sq_app/assets/settings.json` at once, or
not at all.

## What every app gets

```cpp
sq::start_settings( app.stage, "com.example.game" );                          // squared's cards, and settings.json's
sq::start_settings( app.stage, "dev.squared.sqterm", { .sections = terminal } ); // and some in code
```

Look, Zoom and Preferences are in every app, the same and in the same order,
after the app's own cards, and every app starts in the same look, Motif
light, until the person picks another. An app adds cards; it does not leave
squared's out, move them, or start in a look of its own. Two things differ by
what the app is, not by what it prefers:

- **Plugins** is there in an app that runs plugins: one that asked to be told
  when they change (`Settings::set_plugins_changed`).
- **A game** whose own screens are drawn in one look's colours may start in
  it: `{ .game_look = "look.bunker" }`. A look the person picks still wins.

## Reading a value

The declarations load when the app starts (`start_settings`), before anyone
opens Settings, so any value can be read at once, by its key alone:

```cpp
auto *kept = sq::preferences::current();
const double width = kept->get_number( "code.tab_width" );  // 4 unchanged, always 1 to 8
const bool sounds = kept->get_bool( "sound_music.play_sounds" );
```

`get_bool`, `get_number`, `get_choice` and `get_text` take the key and
nothing else: the default, range and choices come from the declaration. A
key nobody declared is a mistake: a debug build stops on it with the key
named, a release build gets the type's zero.

With `setting_keys = true` in build.lua's `app` (sqgui-gen 0.9.0 or later),
the build also writes `settings.hpp`, every key a constant, so a mistyped key
fails to compile. The same call takes the constant or the string:

```cpp
#include <settings.hpp>
const double width = sq::preferences::current()->get_number( settings::code_tab_width );
```

## settings.json

```json
{"cards": [
  {"id": "code", "title": "Code", "icon": "code",
   "entries": [
     {"key": "code.tab_width", "type": "number", "label": "Tab width",
      "least": 1, "most": 8, "step": 1, "default": 4,
      "describe": "Columns a tab takes", "keywords": ["indent", "spaces"]},
     {"key": "code.wrap", "type": "toggle", "label": "Wrap long lines",
      "default": false, "advanced": true},
     {"key": "code.wrap_column", "type": "number", "label": "Wrap at",
      "least": 40, "most": 200, "step": 10, "default": 80,
      "shown_when": "code.wrap"}
   ]}
]}
```

- A card: `title`, `entries`, and `id` (what `Settings::open` takes),
  `icon`, and `plugin` for a plugin's card (its keys under `plugin.<id>.`).
  The icon is one of the app's (`Stage::set_icons`: `md-console` from
  `sq.icons`); a card that names none gets a plain square, and an app with
  no icons draws none.
- At most 15 settings show outside a card's Advanced fold.
  `Settings::audit()` names each card past that, for the app's walk test.
- An entry: `key`, `type` (toggle, number, choice, text), `label`,
  `default`; a number's `least`, `most` and `step`; a choice's `choices`.
  Then, for every type: `describe` (one line, shown in a search and behind
  the row's ?), `keywords` (searched, never shown), `advanced` (under the
  card's Advanced fold) and `shown_when` (a toggle's key: shown while it is
  on; a search for it leads to that toggle).
- `sections`, the cards' name before, is read the same.

## In code

The same declarations, as constant data:

```cpp
constexpr std::array indent{ std::string_view( "indent" ) };
constexpr std::array code_entries{
    sq::SettingEntry::number( "code.tab_width", "Tab width", 1, 8, 1, 4 )
        .described( "Columns a tab takes" )
        .found_by( indent ),
    sq::SettingEntry::toggle( "code.wrap", "Wrap long lines" ).in_advanced(),
};
settings.add( { .title = "Code", .entries = code_entries, .plugin = {}, .id = "code", .icon = {} } );
```

`Settings::open( "code" )` opens Settings on that card, from a command or an
error ("Turn on Wrap long lines").

## Search

A setting shows when every typed word starts a word of its label, its
card's title, its keywords or its description: "tab" finds Tab width, and
"tab wid" too, but "idth" finds nothing. The matching is
`sq::text::words_match` ([text](text.md)), allocation-free, so a search
costs nothing a keystroke but the list of what it found.
