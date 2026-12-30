# sq_android — what your app tells Android

Everything here is **yours** (ownership class: seeded) — the generator wrote
it once and will not overwrite it.

```text
AndroidManifest.xml    package id, activity, launcher entry, the entry function
res/values/            label and icon colour
res/drawable/          the icon, as a vector path
res/mipmap-*/          adaptive icon and legacy fallback
```

How your app meets Android (its window, touches, the keyboard, the clipboard,
the background service, the debug build's Console) is squared's, the same for
every app: `android/app/`, described in squared's
`docs/developer/platform-android.md`. `build.lua` says what is your app's own.

A `.cpp` you put here is built into the app. One named `entry.cpp` replaces
squared's platform layer: the expert's way out. You should not need it.

## `AndroidManifest.xml`

Two deliberate absences:

**No `<uses-sdk>`.** `minSdkVersion` and `targetSdkVersion` are passed to
apkpack by the build (`app.min_sdk`, `app.target_sdk` in `build.lua`), so
retargeting edits no file here. Declaring them here too would create two
sources of truth. `min_sdk` (default 28) is also what the code is compiled
and linked for, so the manifest cannot claim a level the library was not
built for.

**No `android:debuggable`.** The build sets it for `sqmake --debug` builds
(`apkpack link --debuggable`), so `run-as` reaches their private files; plain
builds never carry it. `app.debuggable = true` in `build.lua` sets it on a
plain build too. Committing
it here would ship a debuggable release.

`android:hasCode="false"` and `android.app.NativeActivity` are what let this
project have no Java: the APK carries no `classes.dex`, and the build needs a
JDK only for signing.

## The icon

`res/drawable/ic_launcher_foreground.xml` is a vector path — text, reviewable
in a diff, editable without an image editor. `res/mipmap-hdpi/ic_launcher.png`
is the legacy fallback for API < 26 and draws the same shape.

Replace both when you have a real icon.
