# Plan: squared's widgets on Vulkan, and a texture view widget

Status: accepted 2026-12-23 ("Start Sprint 1"); all three questions
answered 2026-12-23. Sprints 1 and 2 done 2026-12-23; Sprint 3 done and
Checkpoint 2 passed on the phone 2026-12-26. Research:
[../design/research/vulkan-drawing.md](../design/research/vulkan-drawing.md).
Continues squared-pg `docs/plans/kit-vulkan.md` (its Sprint 2 open items
"Sprites and textures on Vulkan" and "The raw way down" are planned here).

## Vision

Jesse, 2026-12-22:

> yes plan it. as long as i can switch beween them with an import
> statement i am happy. If an app or tool wants a more granular control
> then it can code it.
>
> Also plan for a context target. Like a TextureView widget that i can
> send opengl or vulcan textures towards

Drafted from that and his earlier rules, **for Jesse to confirm**:

- Every squared widget draws on Vulkan exactly as it draws on OpenGL. An
  app switches between the two in one line and changes no other code;
  `sq.graphics` stays free of any API.
- An app or tool that wants more reaches the API itself, through the way
  down (`sq.gles`, `sq.vulkan`), on the same window, frame, pause and
  rotation handling.
- A texture view widget shows a texture that an app draws, with squared's
  sprite batch or through the way down, in a layout like any other widget:
  clipped, scrolled, sized by the layout.
- If Vulkan becomes unmanageable it is dropped (Dec 21); everything here
  that is not Vulkan (the render target, the texture view) stands on its
  own on OpenGL.

Two of his words need settling before building (questions 1 and 2): what
the "import statement" switch is, and what a "context target" receives.

## End goal

**Must**
- `Texture` on Vulkan: RGBA8 and alpha textures (`R8` with a swizzle),
  `update()` of a rectangle, filters and wraps, recovery after device
  loss; nothing in its public header changes.
- `SpriteBatch` on Vulkan: one pipeline from SPIR-V made at build time,
  the camera's projection with pre-rotation, clipping, the same flush
  rules and `skipped_draws()` as gles.
- The landing screen, sqIDE's screens and the console draw the same on
  both backends on the phone, through pause, resume and rotation.
- A shader step in squared's build: HLSL compiled by clang to SPIR-V, on
  the phone and on CI, so no shader binary is checked in.
- `RenderTarget` in `sq.graphics`, on gles and vulkan: a texture that can
  be drawn into, with `SpriteBatch` or through the way down.
- A `TextureView` widget in `sq.gui` showing a render target (or any
  texture), with a layout node, so layouts and the GUI editor can place
  it.

**Should**
- `sq.vulkan`, the way down for Vulkan: device, queue, the frame's command
  buffer, and a target's image and view, with the layouts they are in
  stated.
- A whole-screen `clear()` at the start of a frame becomes the rendering's
  load op (faster on a tiler than `vkCmdClearAttachments`).
- The texture view's target follows the widget's pixel size, or a fixed
  size; it is drawn again only when its producer says it changed.
- Pointer events on a texture view reach the producer in the target's
  pixels (sqgame's tile editor needs them).
- A smaller vertex: colour as four bytes instead of four floats, 20 bytes
  a vertex instead of 32, on both backends (RAM, priority 1).

**Could**
- `buffer_age()` and `set_damage()` on Vulkan (F1, F2 of the facade
  audit), so a frame that changed one field redraws one field.
- Textures shared between OpenGL and Vulkan, or between programs, later,
  only for a named use, through Android's `AHardwareBuffer` (question 2).
- Render targets in other formats (RGBA16F) and with multisampling.

**Extension options**
- A plugin or sqgame's renderer draws into a `RenderTarget` through
  `sq.gles` or `sq.vulkan` and shows it in a `TextureView`; no hook made
  for one case.
- Bindless textures (one descriptor array, an index per sprite) as an
  option of sqgame's own renderer, not of the sprite batch.

Priorities: RAM, one vertex buffer per frame in flight sized from use, not
from the worst case, and descriptor sets made once per texture; speed,
uploads ahead of the frame with no pass split, the clear as a load op;
ergonomics, no app code changes to switch, a texture view placed like an
image; extensibility, the way down and render targets serve plugins and
sqgame alike.

## How it works

### The backend's parts (Sprints 2 and 3)

- **Shaders.** `graphics/src/vulkan/shaders/sprite.hlsl` (vertex and pixel
  entry points). squared's build compiles them with
  `clang --driver-mode=dxc -spirv -T vs_6_6` / `ps_6_6` and embeds the
  words in `sq.graphics` (clang's `#embed`, or a generated module of
  `std::uint32_t` arrays if `#embed` is refused in a module unit).
- **Textures.** A `VkImage` with its own memory and view; `Alpha8` as
  `VK_FORMAT_R8_UNORM` viewed as (1, 1, 1, r); a small cache of samplers,
  one per filter and wrap pair in use; one descriptor set per texture,
  written when the texture is made and again when its sampling changes.
  `Texture::handle_` (an `unsigned int`) becomes an index into the
  backend's table of images, so the public header does not change.
- **Uploads.** A staging buffer per frame in flight. Copies made while a
  frame is being recorded go into that frame's upload command buffer,
  submitted just before the frame's own, ending with one barrier to the
  fragment stage. So every draw in the frame sees the new texels: right
  for squared, whose atlases only add, and whose re-made textures are new
  images. An image or buffer that is replaced is destroyed only once the
  frame that used it has finished (its fence).
- **The batch.** One pipeline (dynamic rendering, the swapchain's format,
  straight alpha, no depth, viewport and scissor dynamic); the projection
  as a push constant, with the surface's rotation and Vulkan's y flip
  folded in; a host-visible vertex buffer per frame in flight, each flush
  appending at the next offset, grown (doubled) for the next frame when a
  frame runs out; a static index buffer. A flush binds the texture's set
  and draws.
- **The Context and the batch talk inside `sq.graphics`**, through a
  module partition private to the vulkan folder (the open frame's command
  buffer, the rotation), not through the public header.

### Render targets and the texture view (Sprints 5 to 7)

- `graphics::RenderTarget`: a colour texture of a given size and its
  drawable (GL: a framebuffer object; Vulkan: an image and view in
  `COLOR_ATTACHMENT_OPTIMAL` while drawn, `SHADER_READ_ONLY_OPTIMAL` while
  shown). `SpriteBatch::begin(target, camera)` draws into it; its
  `region()` gives the `TextureRegion` any widget draws.
- **Frame order.** Targets are drawn first, then the screen. The Vulkan
  Context opens the screen's rendering at the first screen draw, not at
  the first call of the frame; each target's rendering ends with a barrier
  to the fragment stage. On GL, binding the framebuffer is the whole
  change.
- `gui::TextureView`: a widget that holds a `RenderTarget` (or shows any
  `TextureRegion`), with a scale mode (stretch, fit, fill, as `Image`), a
  size from the widget's pixels or a fixed one, and a producer: an object
  the app gives it, asked to draw when the view is shown and marked
  changed. The stage asks producers to draw before it paints widgets.
  Opaque by default (no blending), as Qt does.

## The way out

- The backend stays one folder (`graphics/src/vulkan/`), one value of
  `graphics`, one kit. `RenderTarget` and `TextureView` are not Vulkan
  work: they are planned for both backends and stay if Vulkan goes.
- Checkpoint 1 (end of Sprint 1): if sqterm's clang cannot compile the
  sprite shaders to SPIR-V, we stop and come back with the choices
  (SPIR-V made on CI and checked in, or writing the few hundred SPIR-V
  words from C++), before writing any Vulkan drawing code.
- Checkpoint 2 (end of Sprint 3): the landing screen on Vulkan beside
  gles on the same phone, with frame time, memory and app size in the
  pull request. If Vulkan is slower or larger with nothing to show for
  it, Jesse decides whether to go on.

## Sprints

### Sprint 1: shaders in squared's build

Delivers: squared's build turns HLSL into SPIR-V with clang, on the phone
and on CI. Touches squared (build), sqterm (only if the phone's clang
needs a fix). Done when: the sprite vertex and pixel shaders compile on
sqterm's clang and CI's, and `sq.graphics` built with `vulkan` carries
them. Waits on: Jesse accepting the plan (question 1 answered: the kit is
the switch).

- [x] Checkpoint 1 on the phone, 2026-12-23: sqterm's clang 23 compiles
  both stages once it ships the HLSL headers (sqterm 200 adds the
  `hlsl-resource-headers` component to its llvm package).
- [x] `graphics/src/vulkan/shaders/sprite.hlsl`, and the build step in
  `build/squared.lua`: each `.hlsl` there becomes one `.spv` a stage
  before `sq.graphics` compiles, and `src/vulkan/shaders.cpp` takes them
  in with `#embed`.
- [x] The 8-bit integer: clang 23 keeps each texture's and sampler's name
  as an unused array of 8-bit integers, which makes the pixel shader
  declare the Int8 capability (LLVM 24 no longer does). Jesse's pick,
  2026-12-23: "Strip it in the build". `src/detail/spirv_clean.cppm`
  takes them out at compile time and stops the build if an 8-bit integer
  is really used; `graphics/test/spirv_clean_test.cpp` checks it on
  clang 23's own output. Once sqterm's clang is 24, the cleaner has
  nothing to do and can go.
- [x] CI: apt.llvm.org's clang has no HLSL headers, so the vulkan step
  fetches them from llvm-project at clang's own tag
  (`SQUARED_HLSL_RESOURCE_DIR`).

What the compile needs, found on the way: `--no-default-config` (sqterm's
`clang.cfg` adds `--sysroot`, which the HLSL mode refuses),
`-fspv-target-env=vulkan1.3`, `-fspv-extension=SPV_KHR_non_semantic_info`
(otherwise clang may use extensions a phone lacks), and one stage a
compile (clang 23 crashes compiling both entry points of one file).

### Sprint 2: textures on Vulkan

Delivers: textures load, update and survive pause on Vulkan. Touches
squared (`graphics/src/vulkan/texture.cpp`, a private partition).
Done when: `texture_test` passes on the vulkan build where CI has a
device (lavapipe, Mesa's CPU Vulkan, if CI can install it) and the null
build still passes; memory per texture measured.

- [x] Images, views, samplers, a descriptor set per texture
  (`src/vulkan/texture.cpp`). The Context and the textures share the
  device through `src/vulkan/device.cppm`, an internal partition that
  `build/squared.lua` compiles only for the vulkan backend.
- [x] Staging and the upload command buffer; deferred destruction
  (`src/vulkan/resources.cpp`).
- [x] Recovery on device loss through the existing recipes: a texture
  made under a lost device lets go of nothing, and restores onto the
  new one.

How it is tested: with no window the Context makes a device alone
(headless), and `graphics/test/vulkan_texture_test.cpp` reads each
texture's texels back from the GPU. CI runs it on lavapipe with Khronos's
validation layer (synchronization checks on); a validation error fails
the run. `texture_test` itself stays the null backend's: it checks the
recovery bookkeeping, which is the same code on every backend.

Memory per texture: the image itself (width x height x 4 bytes, or x 1
for an alpha texture, rounded up by the driver), one descriptor set, and
a 64-byte entry in the table. No copy of the pixels is kept unless the
texture's recovery policy keeps one. Samplers are shared (36 at most),
and each frame keeps one 256 KB staging block (more only for a frame
that needs it, given back the next time round).

### Sprint 3: the sprite batch on Vulkan

Delivers: every squared widget draws on Vulkan. Touches squared
(`graphics/src/vulkan/sprite_batch.cpp`, `context.cpp`). Done when:
Checkpoint 2 passes on the phone.

- [x] Pipeline, push-constant projection with rotation, vertex buffers per
      frame, clipping through `to_image()`. The vertices go through each
      frame's staging memory, which keeps one block as big as a busy frame
      used (up to 1 MB).
- [x] The whole-screen clear as the load op.
- [x] Tested headless on lavapipe instead of `sprite_batch_test` and
      `renderer_test`, which read the null backend's counters:
      `graphics/test/vulkan_sprite_test.cpp` draws into the Context's own
      image and reads the pixels back (the clear, an image the right way
      up under both camera origins, an alpha texture tinted and blended,
      a clip, more sprites than a batch holds, a lost device), and checks
      sprites and cleared areas land in the same place under all four
      turns of the surface.
- [x] Checkpoint 2 on the phone, 2026-12-26.

Checkpoint 2 passed on Jesse's phone (Mali-G57 MC2, Android API 36,
1080×2340). On Dec 23 the Vulkan landing screen looked the same as
OpenGL's, through rotation and Home and back. The numbers below are one
run of each check app's debug build on its landing screen, read with the
Console's `mem` and `smaps` (Vulkan Dec 24, OpenGL Dec 26).

| Measure | Vulkan (vkcheck) | OpenGL (glcheck) |
| --- | --- | --- |
| Release APK | 2.3 MB | 2.3 MB |
| PSS | 46.1 MB | 51.6 MB |
| Private dirty | 28.9 MB | 39.9 MB |
| Resident (peak) | 162.2 MB (168.9) | 167.4 MB (168.4) |
| Native heap PSS | 16.2 MB | 20.4 MB |
| Java runtime PSS | 15.8 MB | 20.1 MB |
| GPU driver PSS (RSS) | 2.6 MB (17.0) | 0.4 MB (5.5) |

Vulkan is no larger and used 5.5 MB less PSS. Part of that gap is the
Java runtime, which is likely not the backend's doing, so one run per
build overstates it; the GPU driver's 2.2 MB more on Vulkan is the
backend's own. Frame time was not measured, since the app has no readout
for it yet. The APK sizes are rounded, and glcheck's was built Dec 23.

On the way, the template's debug build could not open its Console
bridge: its manifest had no INTERNET permission. squared 293
(template.android.cpp 0.12.1) gives the debug APK that permission;
squared 269 gives non-gles builds a Console `gl` command, so the Vulkan
debug build links.

Sprints 4 to 7 are not started (2026-12-29): no app needs them yet.

### Sprint 4: the way down for Vulkan

Delivers: `import sq.vulkan;` for a renderer of one's own (kit-vulkan.md's
open item). Touches squared, kit.vulkan's docs. Done when: a test draws a
triangle with its own pipeline between two sprite batches on one frame.

### Sprint 5: render targets

Delivers: drawing into a texture, on gles and vulkan. Touches squared
(`sq.graphics`, the Vulkan Context's frame order). Done when: a test
draws sprites into a target and the target onto the screen, on both
backends, and survives pause.

### Sprint 6: the texture view widget

Delivers: `TextureView` in layouts, with a producer, sizing, redraw on
change, pointer events in the target's pixels. Touches squared (`sq.gui`,
`sq.stage`, the layout format), sqgui (the GUI editor's palette). Done
when: a layout with a texture view shows a producer's drawing on both
backends, redraws only when marked, and its node round-trips through the
layout writer.

### Sprint 7: docs and the starter

- [x] Programmer and developer pages for what draws on Vulkan today and
      what does not (`graphics.md`, both); kit.vulkan's description no
      longer says "sprites come next" (0.1.1).

The rest of this sprint described things Sprints 4 to 6 build, so it goes
with them (2026-12-29). Each of those is done when its pages are written
too: `sq.vulkan` in Sprint 4, render targets in Sprint 5, and in Sprint 6
the texture view's page and a template.android.cpp starter that shows one.
They are new features, on hold with the others until sqIDE has been steady
on Jesse's phone, and until an app needs one.

### Tasks

- [x] The smaller vertex (colour in four bytes), both backends (1.74.0: 20
      bytes, from 32; `vulkan_sprite_test`, and the new `gles_sprite_test`,
      read its pixels back).
- [x] squared-pg's kit-vulkan.md points here for its two open items.
- [x] sqterm's and sqIDE's copies of squared follow each release (they
      follow each merge that matters to them, and CI warns when one is
      behind: api-audit.md).

## Questions for Jesse

1. **What "switch with an import statement" means.** Today the switch is
   the kit: kit.opengl or kit.vulkan in the project, and the app's code
   says `import sq.graphics;` either way. Three readings:
   - **The kit stays the switch** (one line in the project), and
     `import sq.gles;` or `import sq.vulkan;` is only for drawing of your
     own; the build refuses one that does not match the kit. I suggest
     this: no app code changes at all, and it is what works now.
   - **The import is the switch**: the build reads which of `sq.gles` or
     `sq.vulkan` the app imports and picks the backend from it; kits stop
     choosing. Then an app that imports neither still needs a default.
   - **Both backends in one app, chosen when it starts**: a bigger app,
     and every draw goes through a table of functions.
   **Jesse, 2026-12-23: "Kit stays the switch".** So kit.opengl or
   kit.vulkan chooses the backend, app code imports `sq.graphics` either
   way, and the build refuses `import sq.gles;` or `import sq.vulkan;` when
   it does not match the kit.
2. **What a "context target" receives.** Three readings:
   - **A texture drawn with the app's own backend**: a render target the
     app draws into with the sprite batch or the way down, shown by the
     texture view. Works on either backend. I suggest this now.
   - **Also a texture from the other API in the same app** (a GL texture
     in a Vulkan app): needs both APIs brought up in one app, shared
     memory and fences between them; Android only.
   - **Also a texture from another program** (sqgame's engine drawing
     into a view inside sqIDE): the same shared memory, passed between
     processes.
   **Jesse, 2026-12-23: "Own backend".** So the texture view shows render
   targets drawn with the app's own backend; textures from the other API or
   another program stay under Could.
3. **Phones without Vulkan 1.3.** squared-pg's kit-vulkan.md says such a
   phone "gets the gles backend", but kit.vulkan builds only the Vulkan
   backend, so today such a phone gets no screen. Keep one backend per
   build (a kit.opengl build for older phones), which I suggest; or build
   both and choose at start (the third reading of question 1).
   **Jesse, 2026-12-23: "One backend per build".** So a kit.vulkan app on
   a phone without Vulkan 1.3 shows no screen and says why in the log;
   older phones get a kit.opengl build. squared-pg's kit-vulkan.md is
   corrected to match.
