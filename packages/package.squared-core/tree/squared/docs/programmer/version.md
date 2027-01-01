# version

Which build this is: the app's version and stage, squared's version, the
commits each came from and the sqmake that built it, as the build stamped
them, and the library's build id, a hash of its own bytes. Plan:
[docs/plans/versions.md](../../../../../../docs/plans/versions.md) in
squared's repository.

| Function | Purpose |
|---|---|
| `sq::version::stamped()` | whether the build stamped this library |
| `sq::version::stamp()` | the stamp's fields (`Stamp`); `"?"` where the build could not tell |
| `sq::version::build_id()` | the build id as hex, read from the library's ELF note once; empty when linked without one |
| `sq::version::line(i, out)` | the version lines, written into a buffer of yours; nothing allocated |

## Where the numbers come from

Every build pulls them in by itself (`build/version.lua`), so a number
nobody bumped never makes a build lie: the commits and the build id still
differ.

- **The app:** `SQ-INF/manifest.json`'s `"version"` and `"stage"`
  (prototype, pre-alpha, alpha, beta, release: they mean what the developer
  says; the line leaves out one that is not there), and the commit of the repository holding the workspace.
- **squared:** squared-core's package version and the commit it was built
  from: a clone's package manifest and `.git`, or, beside a vendored copy
  (sqterm's and sqIDE's `squared/`), the `SQUARED_VERSION` and
  `SQUARED_REV` files their vendor script writes.
- **The build id:** the linker's `-Wl,--build-id=sha1`. The same bytes give
  the same id; any change gives a new one.

No git command runs and no clock time is written, so a phone without git
builds, and nothing is rebuilt when no number changed.

## Where they show

The Android template logs the lines first at launch, in every build, and
the debug Console's `version` command prints them again:

```
version: sqgame 0.1.0 alpha, debug, commit 3f2a1c9, build 9be41c07e1a2
version: squared 1.68.0, commit d6cb5e6; sqmake 0.14.0
```

A library built without the stamp says so:

```
version: not stamped (built without squared's build/version.lua), build 9be41c07e1a2
```

## Android

The template writes the build's copy of the Android manifest with
`android:versionCode` (MAJOR * 1000000 + MINOR * 1000 + PATCH: 1.4.2 is
1004002) and `android:versionName` (`0.1.0 alpha (3f2a1c9)`, the commit in
every build). The manifest in `sq_android/` is never written; one that
still has the two attributes is fine, the copy replaces them.

## A stale install

`sqmake console` passes the app's library to sqconsole (`--expect`). On
connecting it asks the app's `version`, and when the phone's build id is
not the library's it says so in red, with both ids. It warns and goes on.

## Plugins and play libraries

`sq::plugin::load( path, &why, &warning )` loads a library built from
another squared, and `warning` names both sides' commits and build ids.

## Stamping a build of your own

A template does this; a build file of your own can too:

```lua
local version = include(sq .. "/build/version.lua")
srcs[#srcs + 1] = version.stamp{app = "myapp", squared = sq}
-- and link with version.link (-Wl,--build-id=sha1)
```
