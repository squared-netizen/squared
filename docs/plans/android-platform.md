# One Android platform layer

Plan, 2026-12-30. It is Sprint B of [api-audit.md](api-audit.md), whose
finding 1 and decision 5 are the research (sqterm, sqIDE and the player as
evidence, 2026-12-26).

## The ask

Jesse, 2026-12-29, of the backlog's order with this first: "sounds good.
carry on with that". And: "Are you not already working on this having made
choices?" So the choices are made here, each with its reason, and he can
overturn any of them.

## The problem

`sq_android/entry.cpp`, `background` and `android_text` were seeded into each
app: four copies (the template's, sqterm's, sqIDE's, the player's) of about
3,400 lines. Measured 2026-12-30: sqterm's and sqIDE's differ by one name;
the template's lacks 135 lines of sqterm's fixes (the keyboard seen as
Android has it, back up after the app was away, the terminal's keyboard on
request, a paste of any length without a 64 KB buffer held for the process,
the Console closed at start); the player's lacks the same and adds 130 for
test play and its Console commands. The bug the device test found (the
Console's port) would have been fixed three times.

## End goal

- One copy, in squared, that every app builds. A fix reaches an app at its
  next build.
- An app's `sq_android/` holds its manifest and icons, and code only for what
  is really its own.
- No RAM or speed lost: the same code, compiled the same way.
- The way out stays: an app may keep an `entry.cpp` of its own.

## Decisions

1. **Compiled into the app, not a library.** The layer is compiled with each
   app's flags, because the debug build's Console, its port and its secret
   are the app's (`SQUARED_CONSOLE`, `SQUARED_BRIDGE_PORT`). So squared's
   libraries stay the same for every app and are cached once.
2. **No hooks struct.** The audit planned an `AndroidHooks` for an app to
   fill. Looking at what the three apps differ in, a name and a switch cover
   sqterm and sqIDE, so those are `build.lua`'s (`name`, `tool_api`), and
   nothing is left to fill in C++. The player needs two things more, each an
   ordinary function: `squared_console`, which an app may define as it
   defines `squared_main`, and `sq::android::create_in`, which runs its
   activity with its files elsewhere.
3. **The fixes are everyone's.** The layer starts from sqterm's copy, so the
   template and the player get its keyboard and paste.
4. **The debug Console starts closed, in every app,** as sqterm's and sqIDE's
   do; the player's and the template's started open, over the app. Three
   fingers or ` open it, and the last run's crash opens it by itself.
5. **An `entry.cpp` in `sq_android/` still wins.** An older project keeps
   building unchanged, and an expert can take the layer over.
6. **sqterm and sqIDE take the template's current `sq/build/template.lua`,**
   since theirs had fallen behind it, and with it the version stamp.

## Sprints and tasks

- [x] The layer in `android/app/`; `sq.android`'s `create_in`; the Console's
      `squared_console` and `set_waiting`
- [x] `template.android.cpp` 0.17.0 seeds no platform code
- [x] sqIDE on it (sqIDE 280), the device test green on Android 15 and 16
      with it. Not 14: that image holds the programs sqIDE starts in its own
      translator, which no phone has
- [x] sqterm on it (sqterm 240). No emulator test of its own: sqIDE runs the
      same layer, shell and packages
- [x] The player on it (sqgame 291), run in sqIDE's play window by the device
      test
- [x] What the apps' copies had grown meanwhile, in the layer: turning
      upright to type (`app.turn_to_type`), the version lines and an app's
      own name on them (`app.title`)
- [ ] Run on Jesse's phone: the three apps, typing, a paste, the keyboard put
      away and brought back, the Console
