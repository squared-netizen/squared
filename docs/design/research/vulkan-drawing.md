# Research: squared's widgets on Vulkan, and a texture view widget

Status: research, 2026-12-22. Feeds [../../plans/vulkan-drawing.md](../../plans/vulkan-drawing.md).
Follows [graphics-facade.md](graphics-facade.md) (the facade audit, F1 to F10)
and squared-pg's `docs/plans/kit-vulkan.md` (the kit and the backend's
first checkpoint).

## What Jesse asked for

Jesse, 2026-12-22, after kit.vulkan's phone check passed (gray screen,
pause and rotation fine) and he asked whether squared's widgets will draw
with it:

> yes plan it. as long as i can switch beween them with an import
> statement i am happy. If an app or tool wants a more granular control
> then it can code it.
>
> Also plan for a context target. Like a TextureView widget that i can
> send opengl or vulcan textures towards

His earlier words that bound this work (Dec 21): "If vulcan becomes
unmanagable we will drop it."; "Backends in squared"; shaders "Clang on
the phone"; "1.3 only"; the reasons for Vulkan: "one i want to audit
squareds platform facade, opengl and vulcan should be relatively
interchangable. two sqgame will need a highly optimized custom renderer."

## squared today (squared 2732701, 2026-12-22)

Paths are under `packages/package.squared-core/tree/squared/`.

**Every widget draws through two classes.** `gui::BatchPainter`
(`gui/batch_painter.cppm`) turns everything a widget paints into quads in
a `graphics::SpriteBatch`; fills come from the skin's white texel, so a
whole interface can be one draw call. Text comes from alpha textures
(glyph pages, `stage/src/stage.cpp:533`, and the icon font's atlas,
`icons/src/icon_font.cpp:98`). So the Vulkan backend has to fill in
exactly `SpriteBatch` and `Texture`, nothing in `sq.gui`.

**The GLES halves** are `graphics/src/gles/sprite_batch.cpp` (291 lines)
and `graphics/src/gles/texture.cpp` (193). The backend-independent halves
(`src/common/sprite_batch_common.cpp`, 273; `texture_common.cpp`, 435:
vertex building, flush decisions, recovery recipes, content generations)
are shared and stay as they are.

What the GLES sprite batch does, and what each part becomes on Vulkan:

| GLES (`gles/sprite_batch.cpp`) | Vulkan |
|---|---|
| GLSL ES 3.0 strings compiled at start (lines 27 to 60) | SPIR-V made at build time (HLSL by clang, Jesse's pick), loaded into one `VkPipeline` |
| `u_projection` uniform (line 165) | a 64-byte push constant |
| One `GL_STREAM_DRAW` vertex buffer of `maximum_sprites` quads, overwritten at every flush (lines 129 to 131, 193) | the GPU may still be reading earlier flushes of this frame and the last frame, so each flush appends to a per-frame buffer instead of overwriting |
| Static 16-bit index buffer (lines 136 to 150) | the same, made once |
| `active_texture_->bind(0)` per flush | a descriptor set bound per flush |
| Blending, depth and cull set per `begin()` (lines 171 to 178) | baked into the pipeline |
| `glScissor` (line 228) | `vkCmdSetScissor`, through the pre-rotation transform |
| Context loss: names forgotten, rebuilt on `restore()` | on Vulkan the device lives across pause (F3, F7); rebuilt only on device loss |

What the GLES texture does: RGBA8 and alpha textures, the alpha one as
`GL_R8` with a swizzle so it samples as (1, 1, 1, r)
(`gles/texture.cpp:112-116`), `glTexSubImage2D` updates, filters and
wraps per texture. Vulkan has the same swizzle in `VkImageViewCreateInfo`'s
component mapping, so `Alpha8` maps one to one onto `VK_FORMAT_R8_UNORM`.

**Uploads happen in the middle of a frame.** The icon font fills its atlas
on demand inside `IconFont::region()` and sends the changed rectangle with
`Texture::update()` (`icons/src/icon_font.cpp:94-110`), and it can make
the whole texture again (`create_alpha`) when the atlas restarts. That
runs while widgets paint. GL hides the ordering: the driver makes earlier
draws see the old texels. Vulkan does not: a copy into an image cannot be
recorded inside dynamic rendering at all, so the backend has to decide
where uploads go (see "What this means", point 3).

**The Vulkan backend's Context** (`graphics/src/vulkan/context.cpp`, 887
lines, squared #256): Vulkan 1.3, dynamic rendering and
synchronization2, two frames in flight (line 43), pre-rotation with
`to_image()` mapping screen rectangles into the image (lines 120 to 140).
`begin_frame()` (line 569) opens the screen's rendering at once, with
`LOAD_OP_DONT_CARE`, and `clear()` is `vkCmdClearAttachments`
(line 648). Its `sprite_batch.cpp` and `texture.cpp` are still the null
backend's (the reason Jesse's phone showed only gray).

**How the backend is chosen today.** By the kit: kit.opengl's build file
returns `graphics = "gles"`, kit.vulkan's returns `graphics = "vulkan"`
(`kits/kit.*/tree/sq/build/kit_*.lua`), and `build/squared.lua:38,167`
compiles that backend's folder into `sq.graphics`. The app's code imports
`sq.graphics` either way and names no API. `import sq.gles;` is the way
down for GL (built only with gles, line 168); Vulkan's way down
(`sq.vulkan`, F4) does not exist yet. Only one backend is compiled into
an app, so a kit.vulkan app on a phone without Vulkan 1.3 gets no surface
(kit_vulkan.lua's comment says so); it does not fall back to GL.

**No widget shows a texture it does not own.** `gui::Image`
(`gui/image.cppm`) shows a skin drawable. There is no render target: no
way to draw into a texture and show it as a widget, on either backend.

**Shaders on the phone.** sqterm #194 built clang with the SPIR-V target
and its recipe tries a compute, a vertex and a pixel HLSL shader
(`packages/llvm/recipe.sh:97-137`), but only the compute stage is made to
pass; whether a vertex and a pixel shader that sample a texture compile
was not recorded in a log we could read. Checked here: CI's packages runs
on main restore llvm from cache, so the proof did not run there. This is
the first thing to check (plan, Sprint 1).

## Drawing 2D on Vulkan: what people who do it say

- **Descriptor sets per draw are the cost, not the draws.** Arm's guide:
  "the time it takes to update descriptors can be longer than the time of
  the draws themselves"; caching sets cut a test frame from 44 ms to
  27 ms; and buffers the GPU may still read need "several copies of each
  buffer, one for each frame in flight", or one buffer per frame with
  offsets
  ([Arm, Vulkan descriptor and buffer management](https://community.arm.com/developer/tools-software/graphics/b/blog/posts/vulkan-descriptor-and-buffer-management)).
  Take: one descriptor set per texture, made when the texture is made,
  never per draw; one vertex buffer per frame in flight, filled at rising
  offsets.
- **Bindless sprite batches** keep every texture in one array and pass an
  index per sprite, so one draw covers many textures; it needs
  descriptor indexing and `nonuniformEXT`, and the author saw corrupt
  pixels on one GPU
  ([Gabriel Sassone, modern sprite batch](https://jorenjoestar.github.io/post/modern_sprite_batch)).
  Take: not now. squared already draws a screen from one atlas page plus
  glyph pages, so texture switches are few; bindless is an extension
  option for sqgame's renderer.
- **Dear ImGui's Vulkan backend** gives each texture a `VkDescriptorSet`
  (`ImGui_ImplVulkan_AddTexture`) and passes it as the texture's id; the
  app keeps the image alive while it is drawn
  ([Image Loading and Displaying Examples](https://github.com/ocornut/imgui/wiki/Image-Loading-and-Displaying-Examples)).
  Take: the same shape, a set per texture, kept inside `Texture`.
- **Tilers want clears as load ops.** "This is significantly faster than
  using explicit clear commands like `vkCmdClearAttachments`"; offscreen
  images that are sampled later must be stored, not `DONT_CARE`
  ([Vulkan guide, tile-based rendering best practices](https://docs.vulkan.org/guide/latest/tile_based_rendering_best_practices.html)).
  Take: a whole-screen `clear()` at the start of a frame becomes the
  rendering's `LOAD_OP_CLEAR`; render targets store.
- **Rotation.** Already done by the Context with Google's pre-rotation
  guide (kit-vulkan.md); the sprite projection has to apply the same
  transform, and Vulkan's clip space has y pointing down where GL's
  points up, so the batch's projection differs from GL's by a flip.

## Texture views in other toolkits

- **Android TextureView.** "A view object that combines a view with a
  SurfaceTexture": any producer (a GL context, a video decoder, the
  camera) queues buffers, and the view draws the newest one as part of the
  view tree. The cost: "every visible pixel is composited twice", and it
  gets no hardware overlay, which is why Android recommends SurfaceView
  for video from API 24; its gain is "better alpha and rotation handling"
  and a transform matrix for scaling
  ([AOSP, TextureView](https://source.android.com/docs/core/graphics/arch-tv)).
  Take: the shape (a widget that shows the newest frame a producer made,
  where the widget is, clipped and blended like any widget). Avoid: a
  buffer queue between threads when the producer is in the same frame on
  the same device; that is the copy and latency TextureView pays for.
- **Qt Quick's QQuickRhiItem** (Qt 6.7+): "a portable alternative to
  QQuickFramebufferObject that is not tied to OpenGL". The app subclasses
  a renderer with `initialize()`, `synchronize()` (copies state from the
  item while the GUI thread waits) and `render()`; the item owns the
  colour buffer, which "follows the item size" unless
  `fixedColorBufferWidth/Height` are set; `alphaBlending` is off by
  default for speed; `mirrorVertically` flips at draw time; it runs on
  Vulkan, Metal, D3D and GL with the same code
  ([QQuickRhiItem](https://doc.qt.io/qt-6/qquickrhiitem.html)). The older
  QQuickFramebufferObject is "inherently tied to OpenGL / OpenGL ES".
  Take: nearly all of it. The widget owns the target and sizes it from its
  own pixels; the producer renders before the screen is drawn; opaque by
  default; one API whichever backend. Avoid: Qt's separate render thread
  (squared draws on one thread; the sync step is not needed).
- **Godot's SubViewport and ViewportTexture**: a SubViewport renders a
  scene into a texture that a TextureRect or SubViewportContainer shows,
  with an update mode (once, always, when visible). The official page did
  not load in a form we could read (docs.godotengine.org returned only its
  navigation); this is from Godot's class reference as we know it and
  should be checked before it is relied on. Take: update only when
  something changed or the view is visible.
- **Flutter's Texture widget** shows a texture that native code registers
  with the engine's texture registry by id and marks "frame available".
  Its problems are in the hand-over between the native side and the
  engine: a Linux report has `copy_pixels` never called and the widget
  stays transparent, open since September 2025
  ([flutter#175887](https://github.com/flutter/flutter/issues/175887)).
  Take: avoid a registry of ids between two worlds; in squared the widget
  holds the target itself.
- **Dear ImGui** draws any texture the app passes (`ImGui::Image`), the id
  meaning a GL name on GL and a descriptor set on Vulkan (link above).
  Take: a texture view is, at bottom, an image widget over a texture the
  app draws.

## Sharing a texture between OpenGL and Vulkan (or between programs)

Showing a GL texture in a Vulkan app, or the other way round, needs both
APIs to see the same memory. On Android that is an `AHardwareBuffer`
(API 26+): "AHardwareBuffers can be bound to EGL/OpenGL and Vulkan
primitives", through `eglGetNativeClientBufferANDROID` and
`eglCreateImageKHR` on GL and as external memory on Vulkan, and passing
one to another process "creates a shared view of the same region of
memory"
([NDK, Native Hardware Buffer](https://developer.android.com/ndk/reference/group/a-hardware-buffer)).
Vulkan's side is `VK_ANDROID_external_memory_android_hardware_buffer`,
which also needs `VK_EXT_queue_family_foreign`
([registry](https://docs.vulkan.org/refpages/latest/refpages/source/VK_ANDROID_external_memory_android_hardware_buffer.html)).
Both sides also need fences across the APIs, so neither reads while the
other writes. It is real and zero-copy, but it means both APIs in one app
(two bring-ups, the thing Sprint 0 removed) or a second program, and
Android-only code paths.

## What this means for squared

1. **The widgets need no change.** Fill in the Vulkan `Texture` and
   `SpriteBatch` and every widget draws on Vulkan, the switch being the
   kit as today.
2. **One descriptor set per texture, one vertex buffer per frame in
   flight**, a static index buffer, one pipeline. Measure against gles on
   the phone: frame time, memory, app size.
3. **Uploads go ahead of the frame.** Copies recorded during a frame go
   into an upload command buffer that is submitted before the frame's own,
   so every draw in the frame sees the new texels. That matches what
   squared does with them: glyph atlases only add, so earlier draws never
   sample the new texels, and a texture made again is a new image whose
   old one waits for its frame's fence. No render pass split.
4. **A render target is a texture you can draw into**, on either backend:
   GL with a framebuffer object, Vulkan with its own dynamic rendering
   before the screen's. A texture view widget then shows it like an image,
   sized from the widget's pixels, drawn again only when its producer says
   it changed.
5. **The Vulkan Context has to open the screen's rendering later**: today
   it opens it at the first call of the frame, so nothing can be drawn
   into a target first.
6. **Cross-API and cross-program textures are a separate, larger piece**
   (AHardwareBuffer, fences), worth doing only for a named use.

## What we could not check

- docs.godotengine.org's viewport pages came back as navigation only.
- sqterm's clang compiling a vertex and a pixel shader that samples a
  texture: no log shows it (above).
- Numbers on the phone: none yet for anything past the clear.
