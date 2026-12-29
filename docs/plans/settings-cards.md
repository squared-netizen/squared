# squared Settings: searchable cards

Dec 24, 2026. The editable copy is the Claude Doc "squared Settings: searchable cards"; Jesse edits that one, and this file follows it.

Status: all seven questions answered (Dec 23); building since Dec 28 (Jesse: "go on the setting build"). All five sprints built (Dec 28), across squared, sqgui, sqIDE, sqterm and sqgame’s player.

## Your vision

Your words (Dec 24, 2026):

> I want settings group by purpose to be hidden behind cards like the ones in sqfiles. Settings seems clutered and disorganized. I like how cleverkeys doesn their settings screen. You have a search bar at the to, kind of like the commands pane and cards below. tap a card and it shows you the setting beneath. That is how i want prefernce to be extensible. A squared programmer simply adds a predefined cars fills in its details and pins widgets underneath. The gui editor should be setup to make this easy. These widgets and their data should be able to easily use the preferences api and apps should have yo get at saved preference values through the same api. This means a programmer wishing to add settings need only follow simple steps; given a settings screen, add card, add widgets, these widgets should already be registered with the preferences api so no programming is required. The programmer only need to know the values are there and ask the preferences api for it in their code.

What I read into it, as goals:

1. **One screen, two parts:** a search line at the top that works like the Commands pane, and a column of cards under it, one card per purpose.
2. **Cards look like Files’ cards:** an icon, a title and a quieter line under it, tapped as a whole.
3. **A tap shows the card’s settings beneath it.** Everything else stays folded away.
4. **Adding settings is three steps for a squared programmer:** take the Settings screen, add a card and fill in its details, add widgets under it.
5. **No glue code:** a widget added under a card is already tied to its preferences key, with its default, range and choices.
6. **One way to read a value:** app code asks the preferences API for a key and gets the saved value, or the declared default.
7. **The GUI editor makes the three steps easy**, with no code typed.

The point of all seven is extensibility: an app, a plugin or a later squared tool adds settings the same way squared’s own cards do.

## Ambiguous words and possible contradictions

None of these blocks the plan, but each changes what gets built. The design questions below settle them.

1. **“Shows you the setting beneath”** can mean the card opens in place, with its settings right under it (as CleverKeys’ sections and Files’ folders do), or that the card opens a page of its own. “Beneath” reads as in place. Question 1.
2. **“Pins widgets underneath”**: “pin” already means something else in squared. In sqIDE a person pins commands, and the rule is “the user is responsible for pinning” (Dec 14). Here it is the programmer placing widgets in a card. I’d call this “add” in the API and docs, so “pin” keeps one meaning.
3. **“Predefined card”** can mean a card type squared gives that the programmer fills in, or one of squared’s ready-made cards (Look, Zoom). I read it as the first, and squared’s own cards are made the same way.
4. **“Widgets” versus data.** You say widgets are “registered”, but an app reads a value at start, before anyone opens Settings and before any widget exists. So what registers can’t be the widget object. It has to be a declaration (key, default, range, label) loaded at start, which the widget is built from when the card opens. Question 2.
5. **“The preferences API”** is two modules today. `sq.preferences` reads a key but needs a fallback passed in. `sq.settings` knows each setting’s default but is the screen’s module. Reading “through the same API” means the declarations move down into `sq.preferences`. Not a contradiction, but a change to which module owns what. Question 3.
6. **Cards versus minimal clutter.** Your Motif rule is minimal clutter, as in neovim. Cards with an icon and a second line add weight per row, but fold away everything else. Not a contradiction, but the second line should earn its place. Question 5.
7. **“Like the Commands pane”**: the Commands pane opens every section that holds a match. If Settings does the same, “one card open at a time” can’t hold while a search is typed. Question 4.

## What squared does today

Most of the plumbing your vision needs already exists. What’s missing is the screen’s shape, search, and reading a value by its key alone. Read from squared main at 9b733e0 (Dec 24) and sqIDE main at 0e66c6e.

**The screen is one long table.** `Settings::make_view` builds every section at once: a Back button, then each section as a heading followed by its rows (a label beside a slider or box, or a check box across). sqIDE’s Settings is about 30 rows in one scroll: Look (3), Zoom (4), Preferences, Terminal (1), Code (15), GUI editor (3), Plugins. Every widget of every section is alive while the screen is open. There is no search.

**Sections are almost cards already.** A `SettingSection` is a title, a span of entries and, for a plugin, its id. The screen lays them out as headings, not cards. An app may add at most 8 (`max_sections`).

**Entries are declared once, as data.** `SettingEntry` holds a key, a label, a type (toggle, number, choice, text, action), the default, range, step and choices. The screen picks the widget from the type: a check box, a slider, a `gui::Choice`, a text field or a button. An entry is a constant in code, or a line in the app’s `sq_app/assets/settings.json` read by `SettingsFile`. This is the “widgets already registered” half of your vision, in code and JSON.

**Reading a value has two ways.** With the constant in hand: `code_tab_width.get_number(kept)` gives the kept value held to its range, or the declared default. With only the key: `Preferences::get<T>(key, fallback)`, where the app passes its own fallback, which the Dec 15 “one declaration per setting” rule says never to do. `Settings::find(key)` bridges the two, but lives in the screen’s module.

**The GUI editor edits settings.json already.** sqIDE’s `SettingsEditView` lists an app’s sections, a card per entry. A tap edits one in a sheet (type, key, label, default, range or choices), + Entry and + Section add, each change is checked as the app reads it, and Preview shows the real screen over a scratch store.

**Cards exist.** `gui::Card` is a title over quieter wrapped lines, tapped as a whole. sqIDE’s Files cards add a type icon, an i at the top right and a long-press menu.

**Plugins have their own sections.** A plugin’s section has keys under `plugin.<id>.` and a Reset of its own. The Plugins section lists imported plugins with Remove. Plugin Sprint 6 (removal, Health, safe start) is being built in another thread right now. This plan changes how those sections are shown, not what they do.

**Also pending:** the preferences cartridge moves from an unpacked folder to one packed `.sq` through sqdrive (decided Dec 23, still in `docs/todo.md`). That work touches the same module as Sprint 2 below.

**What’s wrong, in short:**

- Too many rows on one screen. Android’s guidelines put the limit at 10 to 15 before a subscreen.
- Labels carry their own grouping, a sign of a missing level: seven of Code’s 15 end in “(native editor)”.
- RAM: every widget is built whether or not it is seen.
- No way to find a setting but scrolling.
- App code can’t read a value by key without restating its default.

## Research: how others do it

The screens people like search everything a setting says and keep the tree shallow. The ones people complain about search only category names, or group by the maker’s org chart. squared already declares every setting as data, so it can search all of them with no index to keep in step.

| Source | What it does | Lesson for squared |
| --- | --- | --- |
| [CleverKeys’ settings spec](https://cleverkeys.app/specs/settings/settings-system-architecture-spec/) | A search box over a column of collapsible sections (Appearance, Input Behavior, Swipe Typing, Gestures, Layout, Clipboard, Advanced). Search matches a control’s title or keywords. Tapping a result expands its section and scrolls to the control. A setting hidden behind an off switch leads to that switch instead. The index is generated from the screen’s code, and a test fails if a control is missing from it. Every default lives in one `Defaults` object “to prevent mismatches between UI display and actual behavior”. | Your model, almost exactly. squared’s entries are already data, so the index is the declarations themselves and can’t drift. Take “lead to the switch that hides it”. |
| [Android Settings design guidelines](https://source.android.com/docs/core/settings/settings-guidelines?hl=en) | 10 to 15 items a screen at most. A line under the title shows the current state, not a restated title. Results show title, line and where it lives. “Advanced” folds away rarely used settings, only when there are 3 or more, and its line lists their names. | A card’s line can list what’s inside. A card over 15 entries splits. An Advanced fold inside a card. |
| [Android universal search](https://source.android.com/docs/core/settings/universal-search) | Each screen opts in, giving its titles plus hidden keywords (“mute” finds Volume), and can hide results that don’t apply on this device. | Hidden keywords per entry. Entries that don’t apply aren’t shown or found. |
| [Material settings pattern](https://developer.android.com/design/ui/mobile/guides/patterns/settings) | A subscreen once a group reaches 15. The subscreen’s title matches the item that opened it. Search for deep or complex settings. | Agrees with the 15 limit. |
| [VS Code settings](https://code.visualstudio.com/docs/configure/settings) | An extension declares its settings in its manifest, and they appear in the Settings editor with no UI code. Search with filters: `@modified` for what differs from the default, `@ext:` for one extension’s, `@tag:advanced`. | Plugins’ cards appear the same way. A “changed” filter is nearly free, since only changed keys are kept. |
| [KDE: Indexed System Settings proposal](https://invent.kde.org/plasma/systemsettings/-/issues/28), [bug 432776](https://bugs.kde.org/show_bug.cgi?id=432776) | Search matches only each module’s keyword list, so a setting inside a module isn’t found unless someone added a keyword. | The failure to avoid: search what each entry says, not only the card. |
| [Six Colors on iOS Settings search](https://sixcolors.com/post/2025/03/searching-for-settings-in-all-the-wrong-places/) | “Summaries” finds nothing though “Summarize Notifications” exists. Groups follow Apple’s teams, and General is a junk drawer. | Match word starts, not whole words. Group by what a person is doing, and keep no catch-all card. |
| [SearchPreference](https://www.github.com/ByteHamster/SearchPreference) (Android library) | Indexes preference XML and highlights the found preference after the jump. | Mark the found row for a moment after a result is tapped. |
| sqIDE’s Commands pane (ours) | A line that searches as it is typed: a command shows when every word is in its name or its section’s, and each section with a match opens. At most 100 rows until the search narrows. | Same matching rule, so search behaves the same in both places: one component, one behaviour (GUI guideline 7). |
| sqIDE’s Files cards (ours) | A type icon, the name, an `ls -l` line under it, an i at the top right, a long-press menu. A folder’s card opens in place. | The card’s look. Long press is a faster way to Reset, never the only way (GUI guideline 2). |

What I couldn’t check: CleverKeys’ source on GitHub is outside the repositories I can read from here, so the CleverKeys row is from its published spec, not its code or a phone. That spec calls its groups collapsible sections. I’m reading those as the cards you mean.

## End goal: features

The end goal is a Settings screen of searchable cards, where a programmer adds a card and its entries as data, and app code reads any value by its key alone. Your answers to the seven questions all matched my picks, so this section stands as written.

### The screen

```
┌─────────────────────────────────┐
│ ‹ Settings  [ search…        ✕] │
├─────────────────────────────────┤
│ ▣ Look                          │
│   Look, Import a look, Motion   │
│ ▣ Code                       ●  │  ● = something changed
│   Font size, Key row, Vim keys… │
│ ┌─ Code (open) ───────────────┐ │
│ │ Font size (%)   ───●──  100 │ │
│ │ [x] Vim keys (neovim)       │ │
│ │ ▸ Advanced (4)              │ │
│ │ Reset Code                  │ │
│ └─────────────────────────────┘ │
│ ▣ Terminal                      │
│ ▣ Preferences                   │
└─────────────────────────────────┘
```

1. **Search line on top**, with Back on its left and a clear button. It matches the way the Commands pane does: an entry shows when every typed word starts a word in its label, its card’s title, its keywords or its one-line description. “tab” finds Tab width and Indent with tabs.
2. **Cards under it**, one per purpose: icon, title, and a line listing what’s inside (my pick, question 5). A dot marks a card holding a changed setting.
3. **A tap opens the card in place**, closing the one open before (my pick, question 1). Only the open card’s widgets exist. Closing it frees them.
4. **While searching**, only cards with a match show, each open with only its matching rows, the typed words marked. Clearing the search puts the screen back as it was.
5. **A result tapped** from a search scrolls to the row and marks it for a moment. A setting hidden by an off switch leads to that switch (CleverKeys’ rule).
6. **Inside a card:** its rows, an Advanced fold for rarely used rows (only when there are 3 or more, as Android says), and Reset for the card at the bottom. A long press on the card also offers Reset, as a faster way, never the only one.
7. **Back** clears the search first, then closes the open card, then leaves Settings. Keys: `/` goes to the search, arrows and Tab move between cards, Enter opens, Escape closes.

### Declaring a card

The same in JSON (the app’s `settings.json`, which the GUI editor writes) and in code:

```json
{"cards": [
  {"id": "code", "title": "Code", "icon": "code",
   "entries": [
     {"key": "code.tab_width", "type": "number", "label": "Tab width",
      "least": 1, "most": 8, "step": 1, "default": 4,
      "keywords": ["indent", "spaces"], "describe": "Columns a tab takes"},
     {"key": "code.wrap", "type": "toggle", "label": "Wrap long lines",
      "default": false, "advanced": true}
   ]}
]}
```

- A card: `id`, `title`, `icon`, an optional `line` (otherwise the entries’ labels), and `plugin` for a plugin’s card.
- An entry, as today, plus `keywords` (hidden, for search), `describe` (one line, shown under the row and searched), `advanced`, and `shown_when` (another toggle’s key).
- Entry types: today’s toggle, number, choice, text and action, then colour and file (already on the to-do), then `custom`: a widget the app registers by name, for the rare row no type fits (the Plugins list).
- Today’s `sections` in settings.json are read as cards, so nothing written so far breaks.
- No limit of 8. Cards are a list.

### Reading a value

The declarations load when the app starts, before anyone opens Settings, so a value can be read at once:

```cpp
auto *kept = sq::preferences::current();
const double width = kept->get_number( "code.tab_width" );  // 4 when unchanged, always 1 to 8
```

- `Preferences` knows every declared entry, so `get_bool`, `get_number`, `get_choice` and `get_text` take a key and nothing else (built Dec 28, named as a setting's own reads are). The default, range and choices come from the declaration.
- A key nobody declared is a mistake: a debug build stops on it with the key named, and a release build gets the type’s zero and an error.
- Optional (question 3): the GUI editor also writes constants from settings.json, as it writes `names.hpp` from names.json, so a mistyped key fails to compile.

### The GUI editor

sqIDE’s settings.json editor already lists entries as cards and edits each in a sheet. It grows into the three steps:

1. **The Settings screen** is the editor’s canvas, drawn by the real screen (Preview is today’s).
2. **+ Card** asks for a title and an icon, and makes its id from the title.
3. **+ Widget** under a card offers a palette of the entry types. Each asks only what its type needs and suggests the key from the card and the label (`code.tab_width`).
4. Each change is checked as the app will read it (duplicate keys, a plugin’s prefix) and written at once, as today.

### Costs

- **RAM:** the card list is one `Card` per card. An open card builds its rows, and closing it frees them. sqIDE’s \~30 live rows become about 8 cards plus at most one open card’s rows. Search allocates nothing a keystroke but its list of hits. The declarations are constant data or one parsed settings.json.
- **Speed:** searching about 100 entries a keystroke is a linear scan of short strings, far under a frame.
- **New code in squared:** declarations move into `sq.preferences`, and the screen and search are rewritten in `sq.settings`. sqIDE’s settings.json editor gains cards and the palette.

## Extension options

These fit the same shape later, with no change to how a card is declared. None is in the sprints until you pick it.

- **Plugins’ cards.** A plugin’s settings already live under `plugin.<id>.`. Its cartridge could declare cards in its manifest, as VS Code extensions do, and they’d appear in the host app’s Settings with no code. This overlaps plugin Sprint 6, being built now in another thread: that sprint keeps each plugin’s section, Reset and the Plugins list. This plan only changes how they’re drawn (one card per plugin, and Plugins as a card with a custom row). I’ll leave plugin code alone until that sprint merges.
- **A changed filter.** Only changed keys are kept, so “show what I changed” costs nothing. It could be a chip under the search, or a word typed in it.
- **Open a card from a command.** `:SqSettings code` in sqIDE, or `sq::Settings::open("code")` in any app, opens Settings on that card. Useful from a pin, a help page or an error (“Turn on Wrap long lines”).
- **Settings that apply in more than one app.** Default-settings section 6 (share a look and font between squared apps) becomes “export these cards”.
- **An app’s cards in other languages.** Labels and descriptions as keys into a string table, the setting’s key unchanged. Search then matches the shown language.
- **More entry types:** a key binding, a list of strings (pinned items), a range with two ends, a time.
- **Per-workspace values** in sqIDE, like VS Code’s User and Workspace tabs: the same card, a second store laid over the app’s.
- **Watching one key.** `prefs.watch("code.font", callback)` in place of comparing `generation()` every frame, if a profile shows the check costs anything.

## Design questions

Asked one at a time, each with options and my pick. Your answer is written in under each question as it comes.

1. **What a tap on a card does.**
   - (a) Opens it in place, right under the card, and closes any other open card. **My pick:** it matches “beneath” and Files’ folders, keeps one card’s widgets alive at a time, and keeps the screen short.
   - (b) Opens it in place, and others stay open until tapped again (CleverKeys).
   - (c) Opens a page of its own, and Back returns to the cards. - **Answer (Dec 24):** “One at a time”: (a), open in place, one card open at a time.
2. **What a programmer adds under a card.**
   - (a) Entries as data (toggle, number, choice, text, colour, file, action), each drawn as squared’s widget for its type, plus a `custom` entry for the rare row no type fits. **My pick:** every setting looks and behaves the same in every app, search sees everything, and it’s what settings.json already is.
   - (b) Any widget placed freely in the GUI editor and bound to a key, each card a layout file like a screen.
   - (c) (a) by default, and a card may be a layout instead. Answer (Dec 23, 6:48 PM): “Entries as data”: (a).
3. **How app code names a key.**
   - (a) A string key through the preferences, checked in a debug build.
   - (b) Constants the GUI editor writes from settings.json, as it writes `names.hpp`, so a typo fails to compile.
   - (c) Both, with one call: `kept.number(key)` takes the string or the constant, since a constant is a named string. Plugins’ keys stay strings. Answer (Dec 23, 6:50 PM): “Both, one call”: (c). **My pick.**
4. **What a search shows.**
   - (a) Only cards with a match, each open with only its matching rows. **My pick:** what the Commands pane does, so search behaves the same in both.
   - (b) A flat list of matching settings, each with its card’s name under it, and a tap jumps into the card (Android’s way). Answer (Dec 23, 6:50 PM): “Matching cards, opened”: (a). Several cards may be open while a search is typed; clearing it goes back to one.
5. **The second line on a closed card.**
   - (a) The names of the settings inside, cut short to fit. **My pick:** tells you what’s behind the card without opening it, which Android recommends for folded groups.
   - (b) The current values of two or three of them.
   - (c) A line the programmer writes.
   - (d) None, only the title, for the least clutter. Answer (Dec 23, 6:52 PM): “Names of its settings”: (a).
6. **The order of the cards.**
   - (a) The app’s cards first, then squared’s (Look, Zoom, Input, Preferences, Plugins). **My pick:** an app’s own settings are what people open Settings for most.
   - (b) squared’s first, as today.
   - (c) The programmer orders all of them. Answer (Dec 23, 6:55 PM): “The app’s first”: (a).
7. **A setting’s one-line description.**
   - (a) Shown under its row only while searching, and otherwise behind a small ? on the row. **My pick:** keeps the open card short.
   - (b) Always shown under its row. Answer (Dec 23, 6:57 PM): “In search and behind ?”: (a).

## Sprints and tasks

Five sprints, in order, each its own squared release with host tests. The sprints after 1 may shift with your answers. Nothing starts until you say go.

### Sprints

1. **Declarations in the preferences.** The entry and card declarations move from `sq.settings` down into `sq.preferences`. `Preferences` loads them at start (code constants and settings.json) and reads any value by key alone, with the declared default and range. A key nobody declared stops a debug build. `SettingEntry::get_*` stays as a thin call through the same code, so sqIDE and sqterm keep building. The packed `.sq` change (decided Dec 23) rewrites the same module’s file handling: I’d do that first, or check with you before running both at once.
2. **The cards screen.** `Settings::make_view` becomes a column of cards: icon, title, second line, changed dot. A tap opens one in place, and only its rows are built. Advanced fold, Reset per card (and on long press), `shown_when`, Back in its three steps, keys. Cards replace sections in the API, settings.json’s `sections` read as cards, and the limit of 8 goes.
3. **Search.** The line on top, matching as the Commands pane does over labels, card titles, keywords and descriptions. Matching cards open with only their matching rows and the words marked. A tapped result scrolls and marks the row, and a hidden one leads to its switch. The matching code is shared with sqIDE’s Commands pane, so the two can’t drift.
4. **The GUI editor’s three steps.** sqIDE’s settings.json editor shows the real screen, + Card (title, icon), + Widget (a palette of the entry types, key suggested). sqgui’s `add settings` writes cards. If you pick 3(c), the editor also writes the constants file. *Built Dec 28:* the editor lays the cards out as the real screen does (Preview still draws the real one); the constants are sqgui-gen’s `settings.hpp`, written by the build when `app.setting_keys = true`.
5. **Apps move over.** sqterm, sqIDE and sqgame’s player use cards. sqIDE’s Code card has 15 entries, so I’ll propose a split (the 7 “native editor” ones into their own card or its Advanced fold) as a question then. Plugins’ cards follow once plugin Sprint 6 has merged. *Built Dec 28:* Jesse took my pick, a Native editor card (6 settings; Code keeps 9, its grid view shown while Vim keys is on). Every card has an id and its settings descriptions. A tapped card now stays where it was when the card above it closes (Jesse: “the cards move after I press one”). Plugins’ cards are still to come.

### Tasks

- [x] Copy this plan and the research into squared’s `docs/plans/settings-cards.md` and `docs/design/research/settings-screens.md`, and link them from `docs/todo.md`.
- [x] `describe` and `keywords` on entries, read from settings.json and in code.
- [x] Card icons from squared’s icon set, with a plain square when none is named (1.74.0: the app’s icons, `Stage::set_icons`; an app with none draws none).
- [x] `audit` warns when a card has more than 15 rows outside its Advanced fold (1.74.0: `Settings::audit()`, which each app’s walk test finds empty).
- [x] A programmer’s page for cards in `docs/programmer/`, with the three steps (`settings.md`).
- [x] Update `docs/design/preferences.md` and `default-settings.md` where they say sections.
