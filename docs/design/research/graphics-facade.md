# squared's graphics facade: what assumes OpenGL

Sprint 0 of squared-pg's [kit.vulkan plan](https://github.com/squared-netizen/squared-pg/blob/main/docs/plans/kit-vulkan.md),
read 2026-12-21 at squared 48cb56a.

Jesse's reasons, 2026-12-21:

> one i want to audit squareds platform facade, opengl and vulcan should be
> relatively interchangable. two sqgame will need a highly optimized custom
> renderer.

His picks: each API's bring-up is a backend of `sq.graphics` in squared
("Backends in squared"); Vulkan 1.3 only; shaders compiled by clang on the
phone; Vulkan headers from AOSP. And: "If vulcan becomes unmanagable we
will drop it."

## The short answer

OpenGL is already well contained. Outside the `src/gles/` folders, the
`sq.gles` module, `sq.console`'s renderer and kit.opengl, nothing in
squared, sqIDE, sqgui, sqterm, sqgame, sqedit or sqdrive includes a GL or
EGL header or calls GL (searched for `GLES2/`, `GLES3/`, `EGL/egl`,
`import sq.gles` and `gl*(` calls, outside `gles/` and third-party code).
The platform layer (template.android.cpp's `sq_android/entry.cpp`) talks
only to `sq.graphics`. So OpenGL and Vulkan can stand behind the same
facade with a handful of changes, listed below.

## How the backend is chosen today

`squared/build/squared.lua`: `graphics = "gles"` or `"null"` (Android
defaults to gles). The chosen backend's folder, `graphics/src/<backend>/`,
is added to `sq.graphics`; the others are left out. `sq.gles` is built
only with gles, and so is `sq.console`'s `src/gles/` renderer. A third
value, `"vulkan"`, fits this as it is.

## Findings

| # | Where | What assumes OpenGL | What it becomes |
|---|---|---|---|
| F1 | `sq.graphics` `Context::buffer_age()` | EGL's buffer-age extension | Kept: a Vulkan backend counts it itself, from the order swapchain images come back in. The facade's meaning (frames since this buffer was shown, 0 unknown) does not change. |
| F2 | `Context::set_damage()` | EGL's swap-with-damage | Kept: Vulkan has `VK_KHR_incremental_present`; without it the backend ignores the damage, as gles does without the extension. |
| F3 | `Context` comments: "make its rendering context current" | GL's current context | Words only: say "ready to draw". `suspend()` and `resume()` already fit Vulkan: suspend drops the surface and swapchain, resume makes them for the new window, the device lives on, so `resources_preserved()` is true. |
| F4 | `Context` has no way down | a custom renderer cannot reach the device | New: an opt-in accessor per backend, in its own module, for sqgame's renderer: `sq.gles` already is one for GL; `sq.vulkan` gives the instance, device, queue, the frame's swapchain image and command buffer. Not in `sq.graphics` itself, so the facade stays API-free. |
| F5 | `sq.console`'s `Renderer` | its own GLES 3.0 shader, texture and buffers, built only with gles | Moves onto `sq.graphics`' `SpriteBatch` (it draws 8x8 glyph quads from one texture, which is what a sprite batch is), so it works on every backend; or a Vulkan twin. The first is less code and one path. |
| F6 | `Texture` and `SpriteBatch` internals | GL names in comments ("by GL name") | Words only: each backend keeps its own handle behind the class. Their interfaces have no GL in them. |
| F7 | `Texture` context-loss recovery (`texture_recovery_*`) | GL loses objects with the context | Kept: on Vulkan the device survives a pause, so recovery runs only on device loss (rare). Same API. |
| F8 | kit.opengl's `sq::gl::Context` | a second EGL bring-up, beside `sq.graphics`' gles backend | kit.opengl becomes thin: it chooses `graphics = "gles"` and gives `sq.gles` as the way down. Its own EGL code goes (git keeps it). |
| F9 | `sq.gles` (raw GL wrappers) | public, gles-only | Kept, as F4's GL way down. Its docs say it is for a renderer of one's own. |
| F10 | Shaders | GLSL ES strings inside the gles backend and the console | Each backend keeps its own: GLSL ES for gles, HLSL compiled to SPIR-V by clang for Vulkan (question 3). No shared shader language in the facade. |

Copies of squared inside sqIDE and sqterm (their `squared/` folders) follow
squared; they are not changed by hand.

## What this means for the Vulkan backend

- One folder, `graphics/src/vulkan/`, with `context.cpp`,
  `sprite_batch.cpp` and `texture.cpp`, as `src/gles/` has; and one more
  value of `graphics`. Nothing in `sq.graphics`' interface exists only for
  Vulkan, so dropping it is removing that folder, that value and
  kit.vulkan.
- `sq.console` on `SpriteBatch` (F5) is the one change outside a backend
  folder, and it helps gles too: one renderer fewer.

## Order

1. Words: F3, F6 (no behaviour changes). Done in PR 250.
2. F5: the console on `SpriteBatch`, tested on gles. Done in PR 250: a
   128-sprite batch, the same 16 KB as before, tested on the null backend.
3. F8: kit.opengl thin, `sq.gles` as its way down (F9). Jesse chose it
   on December 22: the kit's build file says `graphics = "gles"`, the
   template reads kits before squared to take it, and `sq::gl` goes
   (kit.opengl 1.0.0).
4. Then the Vulkan sprints: headers and clang's SPIR-V target in sqterm
   (sqterm #194), the backend's first checkpoint (Context only: clear,
   present, pause, rotation; kit.vulkan 0.1.0),
   then its sprites and textures, and `sq.vulkan` (F4).
