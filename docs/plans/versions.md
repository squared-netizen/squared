# Plan: versions every squared app knows and shows

Status: **built** (2026-12-28): all five questions answered, the vision
confirmed (Jesse, 2026-12-28: "Start building"), and every sprint and task of
section 6 built (squared PRs 317 and 319, square 0.10.0, sqmake 0.14.1,
sqgame PR 278, sqterm PR 226, sqIDE PR 253). Research:
[../design/research/versions.md](../design/research/versions.md). Questions
for Jesse in section 5, asked one at a time; nothing is built until the
vision is confirmed.

## 1. The vision

Jesse, 2026-12-27, after a rebuilt sqgame player opened with the old
console:

> we should add a version command that launches at start. Make it tied to
> the actual apps version and squared's and have a way of enforcing it.
> also, we need a way for maybe square to update the xml manifest with
> this version info. Android doesnt know what to make of the these apps.

> Enforce the updating of the version. So if you run a build its square
> and app version numbers get pulled in and are accurate. If the user
> forgets to update the numbers thats fine, but the tools should always get
> them and put them where they can be found. Especially in debug builds the
> console should always have that command, it should allways dump all
> relevant version numbers. So a stale build never sneaks upon us. Maybe
> add a command to square that updates the version number is all
> appropriate places. I also want qualitative scales. Prototype, pre-
> alpha , alpha, beta, release. These are for the dev and have no meaning
> beyond what the dev adds to them. i just want them to go to the same
> place.

Readings, to correct if wrong:

- "square and app version numbers": read as **squared's** (the framework)
  and the app's. The tools that built it (square, sqmake) are recorded too,
  since he asked for "all relevant version numbers".
- "Enforce": the build always pulls the real numbers in; it never refuses
  to build because a number was not bumped. A build that could not stamp
  says so instead of passing quietly.
- "the same place": the stage is kept beside the version number, in the
  workspace's manifest, and travels everywhere the version goes.

**Vision, confirmed by Jesse on 2026-12-28 ("Start building"):**

> Every squared app knows exactly what it is made of. Each build pulls the
> real numbers in by itself: the app's version and stage, squared's
> version, the commits each came from, the tools that built it, and a
> build id taken from the bytes. The app says them first thing at launch,
> the debug console's `version` command says them again, and Android's app
> info shows the version. The tools compare the build on the phone with the
> one just built, so a stale install is named the moment it runs. The
> version is changed in one place, by one square command, and forgetting to
> change it never makes a build lie.

## 2. Who does what

One source, one writer, as the SDK's rule says (square owns the workspace,
sqmake owns build.lua; square may call sqmake, never the reverse).

| Part | Owner | What it does |
|---|---|---|
| `SQ-INF/manifest.json`: `version` and a new `stage` | square | the one place a developer sets them |
| `square version` | square | shows every number; `set 1.2.0`, `bump major/minor/patch`, `stage alpha` write the manifest |
| The stamp | the template's build file (squared's `sq/build/`), run by sqmake | reads the manifest, squared's version and commit, the tools' versions, and writes a small generated C++ file, only when it changes |
| The Android manifest | the same build file | sets `versionCode` and `versionName` in the build's copy, as it already adds INTERNET; the seeded file is never touched |
| The build id | the link (`-Wl,--build-id=sha1`) | a hash of the library's bytes, in an ELF note |
| `sq.version` | squared | reads the stamp and the build id; one line at launch in every build; the console's `version` command in debug builds |
| Stale check | sqmake console and install (the template's verbs) | compare the phone's build id with `build/<mode>/lib<app>.so` and say when they differ |
| Plugins and play libraries | `sq.plugin` | the loader's message names both sides' squared versions and build ids |

## 3. The numbers

- **Version:** `MAJOR.MINOR.PATCH`, whole numbers (his rule: integers).
- **Stage:** one of `prototype`, `pre-alpha`, `alpha`, `beta`, `release`.
  Order only; no meaning beyond the developer's. New workspaces start at
  `prototype`.
- **versionCode:** worked out from the version: `MAJOR*1000000 + MINOR*1000 +
  PATCH`, so 1.4.2 is 1004002 (each part 0 to 999, major at most 2099,
  under Google Play's 2100000000). Decided by Jesse, 2026-12-28: "From the
  version number". A forgotten bump leaves it equal, which Android installs
  over; only an older number is refused.
- **versionName:** the version, the stage and the short commit, for
  example `0.1.0 alpha (3f2a1c9)`, so Android's app info tells two builds
  apart even when nobody bumped the number. The commit is in every build,
  debug and release: Jesse, 2026-12-28, "In every build".
- **Commit:** read from `.git` by the build file (HEAD, the branch's ref,
  `packed-refs`): no git command runs, so a phone without git still
  builds. No repository: "no commit".
- **squared:** the package version (1.67.0 today) and its commit: the
  clone's `.git`, or `SQUARED_REV` for a vendored copy, or the SDK's
  version folder.
- **Uncommitted changes:** a build file cannot run git while it is read,
  so phase 1 leaves this out and lets the build id carry it (any change
  gives a new id). A `git_state()` built into sqmake is a later task.
- **No clock time** in the stamp: it would relink every build (priority 2,
  speed). The build id names a build exactly instead.

The launch line, for example:

```
version: sqgame player 0.1.0 alpha, debug, commit 3f2a1c9, build 9be41c07
version: squared 1.67.0, commit d6cb5e6; sqmake 0.13.3; square 0.9.0
```

## 4. End goal

### Features

1. `SQ-INF/manifest.json` holds `version` and `stage`; square writes them.
2. `square version` shows and changes them, and `square info` shows the
   stage.
3. Every build stamps the numbers in section 3, written only when they
   change.
4. Every APK carries a real versionCode and versionName.
5. Every app logs the version lines at launch, release builds too
   (logcat).
6. Debug builds: the console's `version` command prints them, and the
   console runs it on open.
7. A build that was not stamped (built some other way) says `version: not
   stamped` rather than nothing.
8. `sqmake console` and `sqmake install` compare build ids with the phone
   and warn loudly when the phone runs another build: sqmake prints both
   ids and the console opens with a red line saying so. It never refuses
   (Jesse, 2026-12-28, "Warn loudly").
9. A plugin or play library built from another squared commit loads, with
   a warning line naming both sides' squared versions and build ids
   (Jesse, 2026-12-28, "Load with a warning"). A library built for another
   plugin interface is still refused, as today.
10. sqterm and sqIDE get a workspace manifest (`SQ-INF/manifest.json`)
    now, so they keep their version and stage in the same place as every
    other app and `square version` works on them (Jesse, 2026-12-28, "A
    workspace manifest now").

### Extension options

- `git_state()` in sqmake: uncommitted changes in the stamp.
- `square version` across a workspace that holds others (sqgame and its
  player).
- An About card in Settings showing the same lines.
- Release tags made from the version (`v0.2.0`), by square.

## 5. Questions for Jesse (one at a time)

1. ~~How versionCode is made~~: **answered 2026-12-28, "From the version
   number"** (section 3).
2. ~~Whether a release build's versionName keeps the commit~~: **answered
   2026-12-28, "In every build"** (section 3).
3. ~~A stale install~~: **answered 2026-12-28, "Warn loudly"** (feature 8).
4. ~~A plugin or play library built from another squared~~: **answered
   2026-12-28, "Load with a warning"** (feature 9).
5. ~~sqterm and sqIDE~~: **answered 2026-12-28, "A workspace manifest
   now"** (feature 10).

## 6. Sprints and tasks

Sprints are hard features; tasks are self-explanatory.

- **Sprint A, the stamp:** squared's `sq.version` module, the generated
  stamp file in the template's build file, the build id, the launch lines
  and the console command, with tests (a stamped and an unstamped build).
  **Built 2026-12-28** (squared-core 1.68.0, template.android.cpp 0.14.0):
  `version/`, `build/version.lua`, the console's `version` command,
  `docs/programmer/version.md`. Left for later sprints and tasks:
  - sqmake does not yet tell a build file its own version, so the stamp
    says `sqmake ?` until a sqmake release adds `mode.sqmake`.
  - A vendored squared (sqterm's and sqIDE's `squared/`) carries no package
    manifest, so its version reads `?`; its commit comes from `SQUARED_REV`.
    The vendor script copying squared-core's version in is part of the
    sqterm and sqIDE task.
  - The terminal templates are not stamped yet: they have no launch log.
    **Built 2026-12-28:** every terminal template stamps its program when
    squared is there; template.sq_tui.cpp's and template.tui_tool.cpp's
    programs print the lines with `NAME --version`.
  - Apps take it with their template files: sqgame's player has its own
    copies of `sq/build/template.lua` and `sq_android/entry.cpp`.
- **Sprint B, Android and square:** versionCode and versionName in the
  build's manifest copy; `stage` in the manifest; `square version`.
  **Built 2026-12-28:** `build/version.lua`'s `numbers()`, `manifest()`,
  `version_code()` and `version_name()`; the template's seeded manifest
  without the two attributes; square 0.10.0's `square version` (square PR
  22). New workspaces getting `"stage": "prototype"` from squared-pg is a
  task of its own.
- **Sprint C, the stale check:** the build id over the console bridge;
  sqmake console and install compare it. **Built 2026-12-28:** `sqconsole
  --expect LIBRARY`, which `sqmake console` passes; tested in bridge_test.
  `sqmake install` itself does not check, since nothing runs yet.
- **Task:** the plugin loader names both sides. **Built 2026-12-28:**
  `sq::plugin::load( path, &why, &warning )`; `plugin_library` stamps the
  library and exports its squared commit and build id. sqIDE showing the
  warning is part of the sqIDE task.
- **Task:** sqgame's player takes the new template parts (its
  `sq/build/template.lua` and seeded files are its own copy). **Built
  2026-12-28** (sqgame PR 278).
- **Task:** sqterm and sqIDE get workspace manifests (feature 10).
  **Built 2026-12-28:** `SQ-INF/manifest.json` in each, so `square version`
  works on them; `build/version.lua` reads `SQUARED_VERSION` beside a
  vendored copy, which their vendor scripts now write. Their builds are
  stamped once they vendor this squared and take the template's parts.

The API audit (sqIDE usability task) is changing squared now, so Sprint A
waits for it or goes through it where files overlap (`console/`,
`app/`).
