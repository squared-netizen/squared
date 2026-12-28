# sq.plugin: plugin libraries

A plugin library is compiled C++ that an app loads into its own process:
sqgame's engine and sqtile, the tile map editor, are the first. sq.plugin is
the boundary between the app and such a library, and the only thing that
crosses it (docs/plans/extensions.md, Sprint 3; the research is
docs/design/research/native-plugins.md).

## What crosses

Each side carries its own libc++ and its own squared, so a new squared never
breaks a library built against an older one. So only these cross:

- `sq::plugin::Library`: an abstract class of pure virtual `noexcept`
  functions and no data. Under one compiler and one ABI (clang, Itanium) its
  layout is fixed, and a function is only ever added at the end.
- Plain structs, and views (`std::string_view`, `std::span`) valid for the
  call.
- No `std::string`, container, squared model or exception. A library
  catches its own; the entry turns one that escapes `make()` into a load
  error with its text.

The interface has a version, `sq::plugin::interface_version`, kept in an
inline namespace (`sq::plugin::inline v1`) as libc++ keeps `std::__1`. A
change that would break a library moves to `v2`, and an app refuses a
library of another version by name instead of crashing. `Entry`, which says
which version a library is, never changes layout.

## Writing one

The author writes plain C++ in a module of their own, with no `extern "C"`
and no macro:

```cpp
export module sqtile;

import sq.plugin;
import std;

export namespace sqtile
{

class Tiles final : public sq::plugin::Library
{
    public:
        std::string_view id() const noexcept override { return "sqtile"; }
        void *query( std::string_view, std::uint32_t ) noexcept override { return nullptr; }
};

sq::plugin::Library &make()
{
    static Tiles tiles;
    return tiles;
}

}
```

and names `make` in build.lua (Jesse's pick, 2026-12-21: "Named in
build.lua"):

```lua
local squared = include("squared/build/squared.lua")
squared.plugin_library{name = "sqtile", srcs = glob("src/*.cppm"),
                       plugin = "sqtile::make", deps = {squared.gui}}
```

squared writes the library's one exported C function, `sq_plugin_entry`,
into the build folder. It imports the module named before the last `::`
(`sqtile`; `sq::tile::make` imports `sq.tile`) and calls `make` through
`sq::plugin::entry_for`. The library is linked with a version script that
exports the entry alone, and with every static library's symbols kept
inside, so nothing of the library's squared or libc++ binds to the app's.

`make()` is called once; its object lives until the app exits.

## Naming one in a plugin cartridge

A plugin cartridge names the package of its library beside its program.
Packages installs a library package's library as
`lib/sqplugin/lib<package>.so` in the prefix, the one place an app looks,
so the name is all the app needs; a missing file means the package is not
installed (`pkg install <package>`):

```json
"consumers": {"squared": {"plugin": {"program": "sqgame", "library": "sqtile"}}}
```

`Settings::plugins()` gives it as `PluginName::library`.

## A game's library: the play window

A game's library (sqgame's engine) is not loaded into the app: it runs in
the app's play window, an activity of the app's own in a process of its own
(sqIDE's test play), so a crash in the game never takes the app down. Its
cartridge names it as `play` beside `program`, a package installed as a
library is (`lib/sqplugin/lib<package>.so`); `Settings::plugins()` gives it
as `PluginName::play`:

```json
"consumers": {"squared": {"plugin": {"program": "sqgame", "play": "sqgame-play"}}}
```

The play window's host loads it with `load` as any library, and asks it
for one interface, `squared.play` version 1 (`play_interface`,
`play_version`): a `Play`, a plain struct of C function pointers, whose
`on_create` takes the activity Android made. From there the library's own
squared runs the activity as an app's own library would:

```cpp
const auto *play = static_cast<const sq::plugin::Play *>(
    library.query( sq::plugin::play_interface, sq::plugin::play_version ) );
if( play == nullptr ) {
    // not a game's library: say so
}
play->on_create( activity, saved, size );
```

A tool asks the app to start the play window with a `play` answer
(sq.tool, `AnswerKind::play`).

## Loading one

```cpp
std::string why;
auto loaded = sq::plugin::load( path, &why );
if( !loaded.has_value() ) {
    show( std::format( "{}: {}", loaded.error().what(), why ) );
}
```

`load` opens the library with `RTLD_NOW | RTLD_LOCAL` (every symbol
resolved at once, none shared), reads its entry and checks it:

| Error | When | Says more |
|---|---|---|
| `NotFound` | no file at the path | |
| `NotALibrary` | the system's loader refused it | `why`: the loader's reason |
| `NoEntry` | no `sq_plugin_entry`, or not a squared plugin's | |
| `OtherInterface` | built for another interface version | `error().at`: the library's version |
| `MakeFailed` | its `make()` threw | `why`: what it threw |

A third argument asks which squared the library was built from:

```cpp
std::string why;
std::string warning;
auto loaded = sq::plugin::load( path, &why, &warning );
if( loaded.has_value() && !warning.empty() ) {
    show( warning ); // built from another squared: both commits and build ids
}
```

`plugin_library` writes the library's version stamp (sq.version) and two
more exports, `sq_plugin_squared_commit` and `sq_plugin_build_id`. When
the library's squared commit is not the app's, the library still loads
and `warning` says so, naming both sides (docs/plans/versions.md: "Load
with a warning"); a library from before squared 1.68.0 is named as one.
Another interface version is still refused.

A loaded library is never unloaded: pointers into its code would outlive
it. Removing a library plugin takes effect at the app's next start, and
Settings says so under the plugin's Remove (sq.settings: a plugin whose
cartridge names a `library`). Remove tells the app the library's package
(`Settings::set_plugin_removed`, `RemovedPlugin::library`) so it can be
removed too, unless another kept plugin names the same package.

## Safe start

A library runs in the app's process, so its crash is the app's. Before a
load the app writes a marker naming the library, and clears it once it has
started cleanly:

```cpp
sq::plugin::SafeStart marker( folder / "plugin-loading" );
if( std::string crashed = marker.crashed(); !crashed.empty() ) {
    // the last start crashed with this library: leave it off and say so
}
marker.loading( "sqtile" );
// ... load, then once the first frame is drawn:
marker.started();
```

sqIDE leaves a library that crashed it off and says so in the status line;
`:SqPluginOn` turns it back on (Jesse, 2026-12-21: "Status line, left off").

Which plugins are off is kept with `PluginSwitches` (a file of the app's
own: an id a line, or `*` for every plugin), so every app reads it the
same way. Every plugin off starts the app with no plugin commands and no
library (plugin Sprint 6c; Jesse, 2026-12-23: "A command": sqIDE's
`:SqPluginsOff` and `:SqPluginsOn`). `StartStreak` counts the starts in a
row that did not start cleanly; at two or more the app offers to start
with every plugin off:

```cpp
sq::plugin::PluginSwitches switches( folder / "plugins-off" );
const sq::plugin::StartStreak streak( folder / "starts" );
if( streak.failed() >= 2 && !switches.all_off() ) {
    // say: the last two starts stopped; plugins off may help
}
// ... once the first frame is drawn:
streak.started();
```

## Sharing the app's squared

A library links its own squared by default. Jesse's answer (2026-12-21):
"its own copy, but provide an opt out where a pluhin author can chose to
share." That opt-out (`squared = "shared"` beside `plugin`, loaded only by
an app of the very same squared revision) is planned in Sprint 3 and not
built yet: the app has to keep squared's symbols visible to libraries, and
what that costs in size and start time is measured first.
