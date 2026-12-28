# Research: versions in squared apps

Status: research for [../../plans/versions.md](../../plans/versions.md),
2026-12-28. Asked for by Jesse on 2026-12-27 after a rebuilt sqgame player
opened with the old console and nothing on screen said which build it was.

## 1. What squared and its apps do today

Read from the repositories on 2026-12-28 (squared, sqgame, sqterm, sqIDE,
square, sqmake, apkpack at their main branches).

### 1.1 The Android manifest

- Every app's `sq_android/AndroidManifest.xml` is a **seeded** file (square
  writes it once from the template, then it is the developer's). Each one
  says `android:versionCode="1"` and `android:versionName="0.1.0"`:
  `squared/templates/template.android.cpp/tree/sq_android/AndroidManifest.xml:30-31`,
  `sqgame/player/sq_android/AndroidManifest.xml`,
  `sqterm/sq_android/AndroidManifest.xml:30`, `sqIDE/sq_android/AndroidManifest.xml:30`.
  Nothing ever changes those two values.
- The build does not write the manifest. The template's build file
  (`sq/build/template.lua`, run by sqmake) copies it and edits the copy with
  sqedit only to add the background service (`template.lua:336-357`) and,
  in a debug build, the INTERNET permission (`template.lua:363-372`). Then
  sqmake's `apk{}` hands it to apkpack (`template.lua:385`).
- apkpack, squared's own aapt2 replacement, has no setting for the version:
  it encodes whatever the manifest says (`apkpack/src/android_table.inc:545`
  knows the `versionCode` attribute, and no flag sets it).
- So Android sees every squared app as version 0.1.0, code 1, forever. App
  info shows 0.1.0 for every build, and Android cannot tell a newer install
  from an older one.

### 1.2 The app's own version

- A workspace made by square has `SQ-INF/manifest.json` with `"version"`
  (`sqgame/player/SQ-INF/manifest.json:6`: `0.1.0`; the sqgame workspace
  too). square owns that file (`square/docs/spec.md`, table in section 2).
  Nothing reads it into a build.
- sqterm and sqIDE have no `SQ-INF/manifest.json` at all: they were made
  before square and are not square workspaces yet.
- There is no stage (prototype, alpha and so on) anywhere.

### 1.3 squared's version

- squared's version is the package cartridge's:
  `squared/packages/package.squared-core/SQ-INF/manifest.json:6` says
  `1.67.0`. It was last changed on 2026-12-12 (squared PR 137); well over a
  hundred squared PRs have merged since, so the number says little about
  what code an app holds.
- No squared code knows its own version: nothing in
  `package.squared-core/tree/squared` defines one.
- Which squared an app builds with differs by app:
  - sqterm and sqIDE vendor a copy in `squared/` and record its commit in
    `SQUARED_REV` (sqterm's README, "squared/ is the package's, copied at
    the commit in SQUARED_REV").
  - sqgame's player takes `$SQUARED`, else the squared clone beside sqgame,
    else the installed SDK (`sqgame/player/build.lua`, `local_squared`). A
    clone can be at any commit, with changes nobody committed.
  - The installed SDK lives at `$PREFIX/share/squared/<version>/squared`.
- squared is linked into each app's own library (the template exports only
  the entry: `build/squared.lua:280-323`), so an app and its squared cannot
  disagree at run time. The one place two builds meet at run time is a
  plugin or play library loaded into another app.

### 1.4 What is checked today

- `sq.plugin` already checks one number: the plugin interface version
  (`plugin/library.cppm:43`, `interface_version = 1`; `play_version = 1` at
  `:88`), and the loader refuses a library built for another
  (`plugin/src/loader.cpp:49`). It does not say which squared either side
  was built from.
- The tools know their own versions: `square/src/call.cppm:25` (0.9.0),
  `sqmake/src/call.cppm:41` (0.13.3). Neither is written into what they
  build.

### 1.5 What an app says at launch

- The template's `sq_android/entry.cpp:2305` logs `device: API ..., process
  ...` and the saved state; the console's `device` command
  (`console/src/system_commands.cpp:190`, listed at `:500`) gives the phone.
  No line names the app's build, its version or squared's.
- Jesse's log of 2026-12-27 shows exactly this: device, graphics, driver,
  density, and nothing that tells one build from another.

## 2. How other tools do it

### 2.1 Android itself

Android's guide, [Version your app](https://developer.android.com/studio/publish/versioning):

- `versionCode` is "a positive integer used as an internal version number";
  Android uses it "to protect against downgrades by preventing users from
  installing an APK with a lower versionCode than the version currently
  installed". Google Play's largest is 2100000000. It is not meant to be
  shown to users.
- `versionName` "is the only value displayed to users", any string.
- Gradle builds set both from the build file and override the manifest's;
  the guide suggests removing them from the manifest "to avoid potential
  overwriting". That is the same rule squared's template already follows
  for `<uses-sdk>` (the build passes min and target SDK, the manifest leaves
  them out).
- An equal versionCode installs over the old one (`adb install -r`); only a
  lower one is refused.

Take: the build writes both, from one source. Avoid: hand-kept numbers in
the manifest.

### 2.2 Go: the build stamps the repository

The go command stamps the commit and whether the tree had uncommitted
changes into every binary by default (`-buildvcs`), read back with
`go version -m` or `debug.ReadBuildInfo()`
([the change that added it](https://go.googlesource.com/go/+/a37bebc042672d20837ea348d45e39740568cb77%5E%21/),
[runtime/debug/mod.go](https://go.googlesource.com/go/+/HEAD/src/runtime/debug/mod.go?autodive=0),
keys `vcs.revision`, `vcs.time`, `vcs.modified` today). It skips stamping
when there is no repository, and fails with advice to pass
`-buildvcs=false` when the VCS command fails.

Take: the build, not the developer, records the commit, and a binary can
always say where it came from. Avoid: failing a build because git is
missing; say "not stamped" instead.

### 2.3 SDL: compiled against, and linked with

SDL gives two answers: `SDL_VERSION` fills in the version of the headers an
app was compiled against, and `SDL_GetVersion()` the library loaded at run
time; its example logs both side by side so a mismatch is plain
([SDL_VERSION](https://wiki.libsdl.org/SDL2/SDL_VERSION)).

Take: where two builds meet (squared's plugins and play libraries), say
both sides' versions. squared is linked into each app, so inside one app
the two always match.

### 2.4 zlib: refusing a mismatch

zlib's `deflateInit` is a macro that passes the header's `ZLIB_VERSION`;
the library returns `Z_VERSION_ERROR` when the first character differs
from its own (zlib.h, [a copy in Android's tree](https://android.googlesource.com/platform/external/zlib/+/refs/heads/android10-release/src/zlib.h)).

Take: a hard refusal only where the interface truly changed (squared
already does this with `interface_version`). Elsewhere, name the mismatch.

### 2.5 Reproducible builds and timestamps

The reproducible-builds project warns that a build time embedded in a
binary makes every build different, and defines `SOURCE_DATE_EPOCH` for
tools that must embed one ([timestamps](https://reproducible-builds.org/docs/timestamps/),
[SOURCE_DATE_EPOCH](https://reproducible-builds.org/specs/source-date-epoch)).

For squared this matters for speed (priority 2): a stamp that changes on
every build forces a relink every build, even when nothing changed. A
**build id** taken from the bytes does not: the linker's `--build-id=sha1`
writes a hash of the linked file into an ELF note, the same bytes give the
same id, and any change gives a new one. (From memory, not read for this
note: Android's crash reports, tombstones, print each library's build id,
and symbol tools match by it. To check when Sprint C is built.)

Take: the build id names a build exactly, costs nothing when nothing
changed, and lets a tool compare the library on the phone with the one on
disk. Avoid: a clock time as the way to tell builds apart.

## 3. Where squared falls short

| Need | Today |
|---|---|
| Android knows the version | versionCode 1, versionName 0.1.0 in every app, hand-kept |
| The app says which build it is | nothing at launch, no console command |
| squared's version is real | 1.67.0 since Dec 12; commit known only for sqterm and sqIDE (SQUARED_REV) |
| A stale install is caught | nothing compares the phone's build with the one just built |
| A stage (prototype ... release) | none |
| One place to change the version | none; sqterm and sqIDE have no workspace manifest |
| Two builds that meet name each other | the plugin loader checks the interface number only |
