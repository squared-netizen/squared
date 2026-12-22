# AGENTS.md — {{project_name}}

Conventions for this workspace. Seeded by squared-pg; yours to change.

## Ground rules

- **Write code in `sq_app/`.** That is the user working directory.
- **Keep Android out of `sq_app/`.** No `<android/...>`, no EGL, no GLES. The
  platform layer in `sq_android/` calls into your `App`. That separation is
  what lets the same class compile under other templates, and it is easy to
  lose one include at a time.
- **`sq_android/` is yours too**, but it is the platform layer, not where
  application code goes. Change it when you need to change how this project
  meets Android — a new lifecycle hook, a manifest permission, a different
  entry point.
- **Never edit `sq/build/` or anything under `sq_kit/`.** Generator-owned and
  rewritten on update. Build settings go in `build.lua`, which is yours
  (`app = {...}`; `sq/build/template.lua` lists every setting).
- **The build globs.** Every `.cpp` under `sq_app/src/` and `sq_android/` is
  compiled.

## Language

C++23, as squared is (`import squared;` brings `std` too). `-Wall -Wextra
-Wpedantic`; keep the build warning-free.

Nothing on the main thread may block. Android kills an unresponsive process
without warning.

Layout: squared's, in `.clang-format`: Allman braces, the return type on
the line above the name, 60 columns, 4-space indent.


## Rendering

Your code draws through the framework (`sq::App`'s Stage), never through GL or
EGL directly, so a rendering backend can be added or swapped without editing
code you have already written.

`sq::graphics::Context::present()` returns false when the surface is lost —
normal every time the app is backgrounded. Do not ignore it; stop drawing and
wait for a new window.

## Before committing

```sh
sqmake          # builds warning-free, packages and verifies cleanly
square verify   # nothing generated changed by hand
```

Never commit a keystore. `.gitignore` covers `*.keystore` and `*.jks`.
