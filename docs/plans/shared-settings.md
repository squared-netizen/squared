# Every app the same Settings, and a zoom with no stop

Jan 1, 2027. Status: built (squared 1.90.0), not yet run on the phone.

## The problem

Jesse, Jan 1, 2027, with sqterm's log:

> also sqterm still is not on the new settings. the entire point of them are
> consistency. [...] It seems sqterm is lagging behind sqide, but the settings
> screens should come from squared.

sqterm had the same screen, file for file. What differed was what each app
asked squared for, because squared let it:

| | sqterm | sqIDE | sqgame's player |
|---|---|---|---|
| Look card | no | yes | yes |
| Starts in | Dark | Motif light | Bunker |
| Plugins card | no | yes | no |
| Input card | no | no | yes, and nothing read its setting |
| Cards' icons | none | yes | none |
| Made by | `start_settings` | `start_settings` | its own `Settings` and preferences |

His log had a second fault: one frame of 1,524 ms and 16,205 allocations,
in `Stage::bake_font_again`, after a zoom.

## What was decided

Jesse agreed to this on Jan 1 ("Yes, that order"): squared gives every app
the same standard cards and the same starting look, and an app only adds its
own cards. The rest was picked while building, and is his to change:

1. **No app chooses squared's cards.** `StandardSettings`, the flags an app
   picked from, is gone. Every app has Look, Zoom and Preferences, after its
   own cards, in one order (`set_app_first` is gone too: "The app's first",
   Dec 23).
2. **Plugins shows where plugins run.** It is what the app can do, not what
   it likes: the card is there once the app asks to be told when they change
   (`set_plugins_changed`), which is what runs them. In sqterm it would
   import plugins that nothing loads.
3. **The Input card is gone.** Its one setting, Keyboard on start, was read
   by no app. It comes back when squared itself applies it, in every app.
4. **One starting look: Motif light**, sqIDE's. `gui::default_look()` is the
   one place that says so: the Stage draws in it before any look is set, so
   an app with no Settings starts the same.
5. **A look someone picked stays picked.** `ui.look` is read first, as ever.
6. **A game may have its own** (`SettingsStart::game_look`). Jesse picked
   Bunker for sqgame on Dec 23 ("I meant the game colors you chose. i like
   them. Very CDDA"), and its HUD is drawn in those colours. It is named for
   games so that a tool does not take it for a choice.

What an app still says: its own cards, its settings' version, a game's look.

## The font

A new zoom draws the interface's font again at the new size: 993 glyphs, from
the skin's font and the system's. The time, on the build machine, at the
phone's size (26 px), a debug build:

| | Before | After |
|---|---|---|
| All of it | 80 ms | 6.6 ms |
| Allocations | 17,346 | 34 |
| The longest part of it in one frame | 80 ms | 4 ms |
| All of it, release build | 7.7 ms | 6.5 ms |

Where it went:

- **The debug build's own counting, 48 ms of it.** It walks the stack at
  each allocation to name where it came from. Fewer allocations, less walking.
- **A descriptor written as text and read back.** `font::bake` wrote BMFont's
  text, a line a glyph, and `BitmapFont::load` read it into a hash map a line,
  then looked for each glyph among all those before it. Now a `BakedFont` is
  numbers, and `BitmapFont::set` takes them.
- **A vector a glyph** for its pixels. Now one for all.
- **Two maps in every `BitmapFont`**, a node a glyph. Gone: the glyphs are in
  order already, and ASCII is found by its place.
- **FreeType and sq.font at `-O0`.** Optimised in a debug build too now, as
  the cryptography is.

And it is no longer one frame's. `font::FontBaker` renders for 4 ms a frame
(`font_bake_a_frame`), and the old glyphs are drawn scaled until the new are
ready. The first font of a window is still made at once, since nothing can be
drawn before it: a debug build starts that much sooner too.

Weighed, and not done:

- **On the workbench** (`Telegraph::work`). Screens have no `work`, by design,
  and 4 ms a frame needs no thread.
- **Each glyph when it is first drawn**, as the terminal's atlas does. It
  would save most of a 512 KB page, but a text's measuring would then render,
  and the faces would stay open (about 100 KB each). Worth a look if the
  page's RAM matters more one day.

## The icons

sqterm's cards had none because it did not open the symbols font its APK
carries. They are cheap enough now for it to: `sq::icons::IconFont` reads the
mapped file in place (it copied all 2.5 MB), keeps no second copy of its
glyphs' pixels for a lost context (1 MB, the atlas is the copy), and takes the
side of its atlas (256 is room for a settings screen's). About 3.5 MB less in
sqIDE, and 64 KB and the texture in sqterm.

## Left

- The player's cards have no icons: they come from the symbols font, 2.5 MB,
  which sqterm and sqIDE carry already and the player does not.
