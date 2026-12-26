# Warnings audit (2026-12-26)

Status: research. Feeds [../../plans/zii-and-warnings.md](../../plans/zii-and-warnings.md).
Asked for in [Jesse's note](zii-note.md): "There are an increasing number of
warnings. i would like to eliminate all of them without sacrificing my
priorities."

## How it was counted

Every warning a build printed, from CI's logs, with the SDK's toolchain
(clang 23.1.8 and libc++ 23, from apt.llvm.org), the flags in
`packages/package.squared-core/tree/squared/build/squared.lua:49`
(`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion`):

| Build | Commit | CI run | Lines printed | Different warnings |
|---|---|---|---:|---:|
| squared: build and test, then the Vulkan build, templates, lint | 762da66 | Clang Quality Audit 51821748617 | 50 | 35 |
| sqterm's APK (squared's copy plus sqterm's code) | 6dd9b2f | apk 51729292609 | 9 | 1 new |
| sqIDE's APK (squared's copy plus sqIDE's code) | 5485dd8 | apk 51820173971 | 15 | 7 new |

The 50 lines are 35 warnings: the Vulkan step builds `tool`, `font` and
`settings` again (8 repeats), and each of three graphics tests includes
`stb_image_write.h` (6 repeats). The templates and lint steps print none;
lint's clang-tidy findings are at zero and CI fails on a new one.
Rebuilt here at squared e516971 (`sqmake test`, clang 23.1.8): the same 35,
and every test passes.

To see the same on the phone:

```sh
sqmake 2>&1 | sqedit match -F 'warning:'
```

## Why the count grows

Until clang 18, a C++ designated initializer that left a field out
printed nothing. Clang 18 started warning for it under
`-Wmissing-field-initializers`
([D157879](https://lists.llvm.org/pipermail/cfe-commits/Week-of-Mon-20230821/491733.html)),
and a later change gave it its own name,
`-Wmissing-designated-field-initializers`
([PR 81364](https://lists.llvm.org/pipermail/cfe-commits/Week-of-Mon-20240304/554489.html)).
Both are in `-Wextra`. Checked here: clang 18.1.3 warns `P{ .a = 1 }` under
the old name and does not know the new one; clang 23 warns under the new
one. Neither warns for a field that has a default member initializer
(`int c = 0;`, `std::string_view t{};`).

squared gives every scalar field a default (`= 0`, `{ true }`) but leaves
class-type fields bare (`std::string_view secret;`), because they construct
empty anyway. Each new aggregate written that way, and used with designated
initializers that leave such a field out, adds warnings. sqterm and sqIDE
inherit squared's eight and add their own.

## The warnings, by kind and cause

### A. A field left out of a designated initializer: 32

`-Wmissing-designated-field-initializers`. The field left out is always a
class type with a default constructor, so it is already empty. Nothing is
wrong at run time; the warning asks for the field's zero to be written in
the type.

| Where (struct) | Field | Warnings |
|---|---|---:|
| `term/pty_config.cppm:14` `PtyConfig`, from `term/test/pty_test.cpp` | `environment`, `directory`, `arguments` (`std::span`, `std::string_view`) | 14 |
| `console/bridge.cppm:11` `BridgeConfig`, from `console/test/bridge_test.cpp` | `push_directory` (`std::string_view`) | 5 |
| `settings/settings.cppm:176,247` `PluginName`, `SettingSection`, from `settings/src/settings.cpp:454,571,644,720,755` | `title`, `library` (`std::string`) | 5 |
| `tool/call.cppm:235,244` `ToolCommand`, `ToolDescription`, from `tool/src/call.cpp:354,364` | `commands`, `arguments` (`std::vector`) | 2 |
| `font/baked_font.cppm:34` `BakedFont`, from `font/src/baked_font.cpp:101` | `coverage` (`std::vector`) | 1 |
| sqterm `sq_app/src/main.cpp:67` | `actions_for` | 1 |
| sqIDE `sq_app/src/ide/native_code.cpp:786,901,939`, `plugins.cpp:287` | `reloading`, `title`, `library` | 4 |

**Cost of fixing by giving those fields `{}`:** none. A class-type member
with `{}` constructs exactly as it did bare; the struct stays an aggregate,
so every caller compiles unchanged. No RAM, no speed, no API change.
It is also ZII written into the type: the struct's zero is visible where it
is declared. This is the fix the plan proposes, behind its first question,
because it sets a rule for every struct ([plan](../../plans/zii-and-warnings.md#questions)).

**Other fixes, and what they cost:** naming every field at every use costs
ergonomics (each caller repeats `.directory = {}`), and goes against ZII.
Turning the warning off (`-Wno-missing-designated-field-initializers`)
costs nothing at run time, but then a new field with no default and no
initializer passes silently, which is the one case the warning exists for.

### B. A field left out of a positional initializer, in third-party code: 3

`-Wmissing-field-initializers`, `third_party/stb/stb_image_write.h:514,613,1609`
(`stbi__write_context` filled as `{ 0 }`), reached from three graphics
tests (`texture_test.cpp`, `image_decode_test.cpp`, `texture_atlas_test.cpp`).
Tests only; no app links it.

**Fix:** a `#pragma clang diagnostic` push, ignore, pop around that one
`#include` in the three tests. Third-party code is not edited. Cost: none.

### C. Designators out of declaration order: 2

`-Wreorder-init-list`, `package.squared-tui/tree/sq_pkg/squared_tui/src/input_decoder.cpp:22,335`:
`.shift, .alt, .control` where the struct declares `control` before `alt`.
ISO C++ requires declaration order; clang accepts it as an extension.

**Fix:** write the designators in the struct's order. Cost: none.

### D. Unused names: 6

| Warning | Where | Fix |
|---|---|---|
| `-Wunused-function` | `messaging/test/telegraph_test.cpp:124` `bytes_of` | delete the unused helper (test only) |
| `-Wunused-lambda-capture` | `stage/test/stage_test.cpp:2374` captures `app` it does not use | drop the capture |
| `-Wunused-but-set-variable` | `console/test/telegraph_tools_test.cpp:412` `before` is counted and never checked | check it (the test meant to compare it with the lines after the replay) or drop it |
| `-Wunused-lambda-capture` | sqIDE `sq_app/src/ide/native_code.cpp:3233,3264,3304` capture `this` they do not use | drop the capture |

Cost: none. Three are tests, three are sqIDE's.

## Totals

| Kind | squared | sqterm | sqIDE | Cost to fix |
|---|---:|---:|---:|---|
| A. designated field left out | 27 | 1 | 4 | none, with `{}` on the field (first question) |
| B. third-party positional | 3 | | | none |
| C. designator order | 2 | | | none |
| D. unused names | 3 | | 3 | none |
| **All** | **35** | **1** | **7** | |

sqterm's and sqIDE's builds also print squared's own A warnings from their
copies of squared (8 each); those go when the copies are updated.

None of the 43 costs RAM, speed, ergonomics or extensibility to fix. B, C
and D change nothing anyone calls and can go in now. A waits for the first
question, because it sets how every struct is written from here on.

## Keeping it at zero

The count grew because nothing fails when a warning is added. The plan
proposes making CI fail on a new warning, as it already does on a lint
finding (decided 2026-11-17, `.github/workflows/clang-quality.yml`).
