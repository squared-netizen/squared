# graphics &mdash; internals

The rendering context and everything drawn through it: `Context` and `Color`,
textures, atlases, regions, the sprite batch, the 2D camera, bitmap fonts and
glyph layout. Until Sprint 1 the second half was its own module,
`graphics2d`; it merged here because it had one user and the dependency ran
one way.

Programmer counterpart: [../programmer/graphics.md](../programmer/graphics.md)

- Public types: 30
- One backend linked, chosen at build time

## Layout

```
graphics/
  module.cppm    sq.graphics, re-exporting every partition
  *.cppm         the 11 workhorse partitions
  src/           19 supporting partitions, and the module's implementation units
    common/      backend-independent halves of Texture and SpriteBatch
    detail/      private: bitmap_font_detail.cppm, image_decode.cppm
    null/        the headless backend
    gles/        the EGL and GLES 3.0 backend
    vulkan/      the Vulkan 1.3 backend (kit.vulkan's; early: clears only)
  test/
  Makefile
```

Supporting headers are included as `<squared/graphics/src/...>`; `detail/` is
reached only by the module's own sources. See [file-layout.md](file-layout.md).

## Link-time substitution

`Context` is a concrete `final` class with a fixed layout &mdash; a window
pointer, a native context pointer, pixel dimensions, a generation counter and a
preserved flag. It declares its members and defines none of them. A backend
supplies every definition.

That was the existing design, and it is the right one here: no vtable, no
indirection, one name at the seam, and the class was already shaped for it.
The cost is that a missing backend is a link error naming a private member
function, which is a terrible message. The null backend is the answer to that.

Choosing one is a make variable:

```sh
make SQUARED_GRAPHICS_BACKEND=null   # default
make SQUARED_GRAPHICS_BACKEND=gles
```

A new backend is a new directory under `graphics/src/` holding three files:
`context.cpp`, `sprite_batch.cpp` and `texture.cpp`. The first is all of
`Context`; the other two are only the members that issue graphics calls, since
the policy halves of `SpriteBatch` and `Texture` live once in `src/common/`.
No header changes, no other module changes. `graphics/Makefile` treats a
directory under `src/` as a backend only if it holds `context.cpp`, and lists
the available ones when given a name that does not exist.

## The null backend

`graphics/src/null/context.cpp`. Every symbol resolves, nothing draws.

It is not a stub for its own sake. It buys three things:

- A project with no backend selected shows a black screen and runs, instead of
  failing to link. Debuggable rather than cryptic.
- Textures, the sprite batch and fonts, and the whole of `gui`, become linkable
  and testable on a machine with no GPU and no EGL. Before it, they could be
  compiled but never linked.
- It answers the same contract a real backend does, so a test written against
  it is a test of the contract: `create` succeeds, `valid()` turns true,
  `generation()` advances on every activation, `present()` returns true.

Nothing in it allocates.

## Two contract changes

**`present()` returns `[[nodiscard]] bool`.** It was `void`, which discarded
the only notice some devices give that the surface is gone. The failure mode is
an application frozen on its last frame after a phone call. `Context` already
carries `generation()` and `resources_preserved()`, so `present()` only has to
say *stop*; those two say *what changed*.

**`create()` takes a `ContextConfig`.** It was `create(title, width, height)`,
which cannot express an `ANativeWindow*` the platform hands you and did not
create. The config carries a `void*` native window alongside the title and
size, so no squared header includes a platform header, and each backend reads
the fields that mean something to it.

## The GLES backend

`graphics/src/gles/context.cpp`. EGL 1.4 and GLES 3.0, RGBA8 with a 16-bit
depth buffer and 8-bit stencil.

The display, config and surface are file-scope, and that is correct rather than
lazy: `EGL_DEFAULT_DISPLAY` is one display per process, and NativeActivity
gives a process one native window at a time. A second `Context` would be a
second window, which the platform does not offer. `Context`'s own members carry
what is per-instance: `window_` holds the `ANativeWindow*`, `native_context_`
holds the `EGLContext`.

**Buffer geometry is set from `EGL_NATIVE_VISUAL_ID` before creating the
surface.** Skipping that is the classic Android EGL bug: the surface is created
against a buffer format the config did not ask for, and it shows up as a failed
`eglMakeCurrent` or as colours that are wrong on some devices only.

**`resume()` tries the surviving context first.** If `eglMakeCurrent` binds the
old `EGLContext` to the new surface, every GPU object it held is still there
and `resources_preserved()` reports true. Only when that fails is a new context
created and the application told to rebuild. This is what makes backgrounding
cheap in the common case.

**`present()` reads `eglGetError()` on failure.** `EGL_BAD_SURFACE` and
`EGL_CONTEXT_LOST` both destroy the surface and return false, so the platform
layer's next `resume()` starts from a clean state.

`set_native_window()` exists because Android does not hand back the same
window: it destroys it on backgrounding and supplies a different one. `suspend`
and `resume` alone cannot express that, so the platform layer calls this
between them.

One deliberate deviation: the backend declares
`ANativeWindow_setBuffersGeometry` itself rather than including
`<android/native_window.h>`, which would pull in `hardware_buffer.h`,
`data_space.h` and `rect.h` for declarations nothing here uses. The function
has been public and stable since API 1, and a future change would be a compile
error at that line rather than a silent mismatch.

## The Vulkan backend

`graphics/src/vulkan/`, chosen with `graphics = "vulkan"` (kit.vulkan's
build file says so). Vulkan 1.3 only, as Jesse chose: dynamic rendering and
synchronization2, no render passes. A phone without 1.3 gets no Context, and
the log says to use kit.opengl. Its plan is squared-pg's
`docs/plans/kit-vulkan.md`; the audit that made `sq.graphics` ready for it is
`docs/design/research/graphics-facade.md` at the repository's root.

Everything `sq.graphics` draws, it draws: clears, textures (`Rgba8` and
`Alpha8`, whole and in part), and sprite batches with their clip, so every
widget looks as it does on gles. CI reads its pixels back on Mesa's
software Vulkan (`graphics/test`, `vulkan_sprite_test`), and it passed on
Jesse's phone on 2026-12-23. What is not built is in "Not yet" below.

**Textures.** A texture is an image, its memory and view, and a descriptor
set with its sampler, in a table that `Texture`'s handle indexes. `Alpha8` is
an `R8` image seen as white with that alpha. Pixels go up through the
frame's staging memory; an image replaced or destroyed waits for the frames
that may still read it. Samplers are shared: one for each pair of filters
and wraps in use.

**Sprite batches.** One pipeline for the frame's format, shared by every
batch, made the first time it is drawn with: straight alpha, nothing culled,
the viewport and the clip dynamic. The camera's matrix is a push constant,
with Vulkan's y and the frame's pre-rotation folded in, so the vertices are
gles's own (20 bytes each). A flush copies its vertices into the frame's
staging memory and draws; the index buffer is one, static, for the largest
batch.

**Shaders** are HLSL in `graphics/src/vulkan/shaders/`, compiled to SPIR-V by
clang in the build (`build/squared.lua`) and taken in with `#embed`: no
shader binary is checked in, and the phone's own clang makes them.

**What lives how long.** The instance, the device, its queue and two frames
in flight (a command pool, a fence and an acquire semaphore each) live as
long as the Context: `suspend()` keeps them, so `resume()` reports
resources preserved. The surface, the swapchain, its image views and one
"rendered" semaphore per image go with the window.

**Vulkan 1.3's commands come from `vkGetDeviceProcAddr`.** The loader's stub
in sqterm's sysroot is API 28's, which exports 1.1's entry points; the device
has 1.3's (`vkCmdBeginRendering`, `vkCmdEndRendering`,
`vkCmdPipelineBarrier2`, `vkQueueSubmit2`).

**Pre-rotation.** The swapchain takes the surface's current transform as its
`preTransform`, and its images the display's natural orientation (Android
reports `currentExtent` as the window is now, so a quarter turn is swapped
back). The compositor then shows the images as they are, with no rotation
pass of its own. `pixel_width()` and `pixel_height()` are the screen's, and
`clear_area()` turns its rectangle into the image's with one table
(`to_image`): if a phone shows a partial clear in the wrong place, that table
is where to look.

**A frame starts on its first clear or draw.** It waits for its
slot's fence, acquires an image, begins its command buffer and starts
rendering into the image with `loadOp` DONT_CARE (the image comes from
UNDEFINED: `buffer_age()` is 0, so every frame is drawn whole). `present()`
ends rendering, moves the image to PRESENT_SRC, submits and presents. A
`present()` with nothing drawn presents nothing. The fence is reset just
before the submit, so a frame begun and never presented (its window lost)
leaves no fence waiting for ever, and its acquire semaphore is made again.

**Rotation and resizing.** `refresh_viewport()`, which the platform layer
calls every frame, compares the surface's transform and size with the
swapchain's and makes the swapchain again when either changed. An
out-of-date or suboptimal acquire or present marks it to be made again
before the next frame. `VK_ERROR_SURFACE_LOST_KHR` returns false from
`present()`, as gles does for a lost surface; a lost device drops
everything, and the next `resume()` makes a new one with resources lost.

**Not yet.** No way down (`sq.vulkan`), no drawing into a texture, and no
texture view widget: Sprints 4 to 6 of `docs/plans/vulkan-drawing.md`, none
started. `buffer_age()` is 0 and `set_damage()` is ignored (audit F1,
F2: Vulkan can count the age itself, and `VK_KHR_incremental_present` takes
the damage). FIFO present mode only. The smallest number of images the
surface allows.

**Checked.** `SQUARED_GRAPHICS=vulkan sqmake` builds every library with this
backend for the host, against Khronos's headers (CI installs libvulkan-dev):
a compile check. Its tests draw into an image and read it back, with no
window, on any Vulkan 1.3 driver (CI: Mesa's lavapipe). A window needs a
phone with Vulkan 1.3 and kit.vulkan.

## Texture

Split the way `Context` is: `src/common/texture_common.cpp` holds
everything that is policy and bookkeeping, and `src/<backend>/texture.cpp`
holds the eight members that issue a graphics call. The recovery logic - the
part with the interesting failure modes - is written once and tested once.

**Alpha textures (12.3d).** For sqterm's glyph atlas: one byte a texel. GLES
3 has no sized `ALPHA` format, so an `Alpha8` texture is `GL_R8` with a
swizzle (`R`, `G`, `B` read 1, `A` reads red), and samples as `(1, 1, 1,
coverage)`: the sprite shader's `texture * colour` tints it, with the same
straight-alpha blending, so a glyph is one more quad in the batch, not a
second shader or a batch break of its own. Chosen over expanding coverage to
RGBA (4 MB on the GPU for a 1024 x 1024 atlas against 1 MB, and four times
the bytes per update: priority 1) and over a second shader (a program
switch, and every caller choosing). An RGBA upload sets the swizzle back to
identity, since a texture object's name may be reused. `format_` (one byte,
in padding: `sizeof(Texture)` stays 112 here) says which, and decides the
upload in `RetainPixels` recovery and the layout in `update`.

**`update` uploads a rectangle** with `glTexSubImage2D` and
`GL_UNPACK_ROW_LENGTH` set to the stride (GLES 3 has it; reset to 0 after),
so an atlas's dirty rectangle goes up straight from its image with no copy.
It does not move `content_generation()`: the pixels outside the rectangle are
the same, and every region into them stays good. `RetainPixels` copies the
rectangle into the retained copy as well, so a restore brings back what was
shown. The null backend checks and records nothing.

`sizeof(Texture)` is 112 bytes (libc++, the only library since C++23). The largest part is the 48-byte
`files::FileHandle`, which is what lets `restore()` refill the texture without
reaching back into the `AssetManager` that created it. The alternative was
routing recovery through `AssetManager::reload`, which creates a *new* texture
and leaves every existing handle pointing at the dead one - correct for
hot-reloading a changed file, exactly wrong for context loss.

**`content_generation()` is the stale-region signal.** It increments on every
upload, restore, release, invalidate and destroy. A `TextureRegion` records
the generation it was built against; when the two differ, its coordinates no
longer describe the pixels that are there, and after a `Discard` there are no
pixels at all. Without it, a region outliving its texture's content is a crash
after a phone call.

`Discard` clears `width_` and `height_` on restore, so a caller cannot mistake
retained dimensions for live content.

**Create-from-memory refuses `ReloadFromAsset`.** The default options ask for
it, and a texture built from a caller's pixels has no asset behind it.
Accepting the combination would produce a texture that looks correct and
silently fails to come back. `create_rgba(w, h, pixels)` with no options picks
`RetainPixels` instead, which is the only policy that can honour memory the
caller supplied and did not name. `Regenerate` with a null callback is refused
for the same reason.

A recovery callback that returns true without uploading is treated as a
failure rather than leaving an empty texture that would draw as garbage.

`load()` releases the encoded bytes before uploading. On a large atlas the
encoded file, the decoded pixels and the GPU copy would otherwise all be
resident at the same moment.

## TextureRegion and the stale check

`TextureRegion` was already fully inline in its header; the work here was the
validity signal.

A region records `texture_->content_generation()` at construction.
`valid()` then requires the texture to still hold content *and* to be at the
same generation. A texture that was discarded, reloaded or regenerated has
moved on, and the region's coordinates describe pixels that are no longer
there - or are not there at all. Drawing it would sample whatever now occupies
that texture unit.

**It cost zero bytes.** `sizeof(TextureRegion)` is 40 before and after: the
`std::uint32_t` fits in padding the struct already had between its pointer and
its ints. A nine-patch holds nine regions and pays nothing for the check.

Three states, not two:

| | `valid()` | `stale()` |
|---|---|---|
| never had a texture | false | false |
| has current content | true | false |
| had content, lost or replaced it | false | true |

`stale()` exists because `valid()` alone cannot tell an empty slot from a
region whose atlas needs rebuilding, and those want different responses.

`refresh()` re-binds to the current generation. It is for the common case
after context loss, where a texture was restored with the same pixels in the
same layout - the caller asserting that the layout still matches. A region
into an atlas that was repacked is not made correct by it, because its
coordinates never described the new layout. It returns `valid()` so a caller
that guessed wrong finds out.

`AtlasRegion::rotated_clockwise()` delegates to its `TextureRegion` rather
than storing a second copy. The region already carries it because its UV
arithmetic depends on it, and a duplicate could disagree with the coordinates
it is meant to describe.

## TextureAtlas

One pass over the libGDX `.atlas` text. The whole grammar is indentation: an
unindented line names a page or a region, an indented one is a property of the
region above it, and a blank line means the next unindented line names a page.

`load()` takes a `files::FileHandle`, and pages are resolved with
`sibling()` - the handle carries its file system, so an atlas works against
the APK and a directory alike with no path juggling.

**The parse is staged.** A region's properties arrive after its name, and its
`TextureRegion` cannot exist until its page is loaded, so the parse collects
plain numbers into a local vector and builds the real regions once at the end.

`textures_` is `vector<unique_ptr<Texture>>` and the class is non-movable, both
load-bearing: every region holds a `const Texture*`, and a plain vector would
dangle all of them on reallocation.

**The filter comes from the file and nothing can override it.** `filter:
Nearest,Nearest` is what the packer intended; commodore64 is unreadable at
Linear. Every MipMap variant maps to Linear, because squared uploads no
mipmaps and a mipmapped minification filter without them samples black.
`repeat:` maps to wrap the same way.

`size:` is passed to `TextureRegion` unchanged even when `rotate: true`. The
region swaps its own storage extents; swapping here as well would undo it.

**Recovery.** The one-argument `load()` uses `ReloadFromAsset`: a page always
has an asset behind it and it costs nothing resident. `Regenerate` is refused,
because it needs a callback and the parameter is a bare policy - accepting it
would produce an atlas that silently fails to come back after a phone call.

`restore()` refreshes every region after restoring the pages. The pixels come
back from the same file in the same layout, so the coordinates still describe
them, and only the recorded generation is stale. This is the case
`TextureRegion::refresh()` exists for: the atlas asserting the layout matches
on its regions' behalf. A page that fails leaves its regions invalid, which is
correct.

Under `Discard`, regions stay listed and report themselves invalid rather than
being dropped, so `region_count()` does not change under the caller.

`k_max_pages` and `k_max_regions` bound what a corrupt file can make this
allocate before anything notices.

## SpriteBatch

Split like `Texture`: `src/common/sprite_batch_common.cpp` holds the vertex
building, the flush decisions and the begin/draw/end state; the GPU half -
buffers, the shader, the draw call - is per backend. It does not build on
`sq::gles`, because the header stores raw handles and `graphics` depending
on `gles` would invert the layering.

**88 bytes** (the size the test prints; it was 80 before `skipped_draws_`
and `active_texture_` arrived), plus one vertex buffer allocated at
`initialize()` and never grown. A frame loop must not allocate, and a vector that reallocated mid-frame
would be exactly that: capacity is the budget and `flush()` enforces it.

**Two reasons to flush, and they are the same reason** - what is queued can no
longer go in one draw call. A different texture cannot share the call; a full
buffer has nowhere to put the next quad.

Texture identity is compared **by address**, not by GL name. That is what a
flush decision actually asks, the name is private to `Texture` anyway, and the
backend binds through the public `bind()`.

**A region that fails `valid()` is skipped**, not drawn. Its texture may have
been discarded or reloaded underneath it, and drawing would sample whatever
now occupies that unit. This is the payoff for the generation counter.

`invalidate()` and `release()` **abandon whatever was queued**. Leaving
`drawing_` set would make the next `begin()` look like a nested one - a
programmer error - when the real cause was the context going away. `begin()`
asserts on a genuine nested call, because that means two pieces of code
believe they own the batch.

Capacity is capped at 16384 sprites: six indices per sprite must stay
addressable by the 16-bit index buffer.

Indices are uploaded once as `GL_STATIC_DRAW` - quad N is always the same six
values - so a flush uploads vertices only, as `GL_STREAM_DRAW`.

### Orientation follows the camera

`draw()` builds corners at `(x, y)`, `(x, y + h)`, `(x + w, y + h)`,
`(x + w, y)`. Which of those is the quad's top depends on which way y points,
and only the camera knows that. `begin()` reads `camera.origin()` once into
`y_down_`; `append_quad()` then gives the corners at `y` the image's top edge
(`v1`) under a `TopLeft` camera and its bottom edge (`v2`) under `BottomLeft`.

This used to be fixed at y-up while the camera defaulted to `TopLeft` and the
GUI and glyph layout measure from the top, so every textured quad on a device
was drawn upside down in place. Text showed it immediately; a symmetric
nine-patch or a flat fill cannot, and the null backend draws nothing, so no
test noticed. The test now draws a region whose top and bottom rows differ
under both cameras and checks the texture coordinates of each corner.

Cost: `y_down_` is one `bool` in the padding after `drawing_` and
`invalidated_`, so `sizeof(SpriteBatch)` is unchanged; per quad it is two
selects. No allocation.

Known limitation: `draw(const Sprite&)` names its corners `bottom`/`top` in
y-up terms. The texture follows the camera correctly, but positive rotation is
counter-clockwise only under `BottomLeft`; under `TopLeft` it appears
clockwise. Documented in the programmer page rather than changed, since
nothing rotates sprites yet.

### The null backend counts draw calls

Batching is invisible from outside: the same pixels appear whether they took
one draw call or a thousand, and only the frame time tells you which. The
headless backend counts them, so `sqmake test` asserts the
decisions directly - one call for ten sprites sharing a texture, two when the
texture switches once, six when two textures interleave six times, and a flush
exactly at the capacity boundary.

That last number is the argument for sorting by texture, made in a test rather
than in a comment.

It also records the texture coordinates of the first quad in each flush
(`detail::g_null_first_quad_uv`), which is what lets the orientation test
above run without a driver.

## Four changes that came out of one bug

An application drew nothing, and finding out why took several rounds. The
cause was one stale `TextureRegion`, but four separate decisions had conspired
to make it both easy to cause and hard to see. Each is worth naming.

**`resources_preserved()` now answers the caller's question.** It meant "did a
resume preserve anything", so a first `create()` reported `false` - nothing had
been lost, because nothing had existed. Every application dutifully reloaded
its assets before drawing its first frame, which moved every texture's
generation and invalidated every region copied out of an atlas. It now means
"are the GPU objects an application owns still valid", which is what a caller
is actually asking, and a first context reports `true`.

**`restore()` takes the Context.** `restore(bool context_preserved = false)`
read as cheap and behaved destructively, and a bare `restore(false)` at a call
site says nothing about which way round the flag goes. The primary overload
now takes the `Context` and reads the answer from the object that knows it:

```cpp
atlas.restore(graphics);          // cannot be got backwards
```

The bool overload remains for tests and has no default: a caller who wants to
state it must state it.

**`SpriteBatch::skipped_draws()`.** A draw whose region is stale is skipped
silently - correct, since drawing it would sample whatever now occupies that
texture unit, and invisible, since an interface that draws nothing looks
exactly like one that was never asked to. The count makes the difference one
assertion in a test instead of an afternoon of bisecting.

**`BatchPainter` keeps a pointer to its fill region.** A copy goes stale the
moment the atlas reloads a page, and the caller would have to know to set it
again after every restore. `Skin`'s drawables never had this problem because
they hold pointers into the atlas. The rule is worth stating plainly: **a
`TextureRegion` copied out of an atlas does not survive a restore.**

Three of the four are about the same failure of API design - a call that reads
as harmless and is not. The fourth is about making a silent correct behaviour
audible.

## Solid fills sample one texel

A skin's white patch is a few pixels square with linear filtering. Stretching
all of it across a widget lets the edge texels blend with whatever the packer
placed beside them, so a solid fill comes out blurred at its borders.
`fill_rectangle` samples the centre texel alone, which cannot reach a
neighbour. For a 1x1 fallback it is the same texel either way.

It is computed per call rather than stored, so it stays a view of the current
region rather than a copy that would go stale.

## GlyphLayout

`set_text()` lays text out into the layout's own storage, in two passes:

1. **Read.** Decode the UTF-8 once without touching the layout: reject invalid
   bytes when asked to, count lines, and bound the glyph count (one per
   scalar, `tab_spaces` per tab, one per replaced byte). Then `reserve()` both
   vectors to those bounds.
2. **Write.** Clear and fill in place. Within the reserved capacity nothing
   allocates or throws, so a call that reaches this pass completes.

`reserve( glyphs, lines )` (7.8) reserves both vectors ahead, for a layout
kept to be reused: `BatchPainter` makes its scratch layout with room for 64
glyphs (gui's page).

That keeps the documented guarantee (a failed call leaves the previous layout
unchanged) without the old way of providing it: building a complete second
layout and moving it over the first. That cost two allocations per call,
because the fresh layout's vectors started empty, and freed the old storage
every time. In the gui, where every label is laid out every frame, it was every
allocation the demo made per frame (Sprint 3, task 3.0; found with the
frame-allocation counter's call sites).

`clear()` keeps the storage for the same reason. The storage a layout keeps is
bounded by the longest text it has held: 56 bytes per glyph and 32 per line.

The glyph bound is capped at 2^24. A text that would expand past that, which
only tabs can do, fails with `limit_exceeded` before anything is allocated,
rather than asking `reserve()` for gigabytes.

The rewrite was checked differentially against the old implementation: 4,000
random texts (newlines, CR/LF, tabs, multi-byte, invalid bytes, kerning
pairs) under random options produced identical glyphs, lines, sizes and errors.
`graphics/test/glyph_layout_test.cpp` counts allocations with the dev module's
counter: none for a repeated, shorter or cleared layout, and the failed call
leaves the previous layout in place.

Priority 1 governed this one: storage kept for the longest text, against two
heap round trips per text per frame.

## BitmapFontError

`BitmapFont::load()` and `GlyphLayout::set_text()` return their failure as a
value (since 3.1c, 2026-10-16). Until then both took a `BitmapFontError&`
out-parameter, and the error owned its message as a `std::string`.

| | Before | After |
|---|---|---|
| Shape | out-parameter, `bool` returned | returned; true on failure |
| `sizeof` (64-bit) | 48 (libstdc++), 40 (libc++) | 32 (20 on 32-bit) |
| Owns | a `std::string` message | nothing; trivially copyable |
| Allocates | on four messages, which glued a value onto the text | never |
| A caller of `set_text` includes | `glyph_layout.cppm` and `src/bitmap_font_error.cppm` | `glyph_layout.cppm` |

**Why.** Both callers in `gui` (`BatchPainter`'s text path, run for every
label every frame, and `Painter::measure_text`) built an error, ignored it and
threw it away; `glyph_layout.cppm` only forward-declared it, so each also
included a `src/` header to do so. And because `reject_invalid_utf8` is on by
default, a label holding one bad byte failed on every frame and built
`"invalid UTF-8 at byte N"` into the string each time, past libc++'s inline
capacity: a heap allocation per label per frame, on a path the frame
counter otherwise shows clean.

**What replaced the owned text.** Of the 38 failure sites, 34 passed fixed
text. The four that built text carried a value: a field name (twice, both
string literals at every call site), a record tag, and a byte offset. The field
name became `field`, a pointer to the same literal; the byte offset became
`byte`; the tag was dropped, because `line` already points at the record.
`detail::fail()` takes `const char *` and documents that it keeps the pointer,
so passing a temporary would be a bug at the call site, not a silent copy.

**Choices.**

- `line` and `byte` are separate fields, not one `position` whose meaning
  depends on the code. Packing them would make the struct 24 bytes; neither
  size is ever resident (the error lives on the stack for one call), so
  priority 2, a field with one meaning, governed over the 8 bytes.
- `message` and `field` default to `""`, not null, so printing an empty error
  is safe.
- `explicit operator bool` is true on failure, as for the module's other error
  types. The return value flipping meaning from `bool` success could not pass
  unnoticed: every old call passed the error argument, so every one stopped
  compiling.
- `set_text`'s two overloads became one with a defaulted `options`.

`graphics/test/bitmap_font_error_test.cpp` checks each kind of failure's code,
line, field and byte; that a failure leaves the font or layout unchanged; and
that a failed layout of warm storage makes no allocation, counted by the dev
module's frame counter.

### Since sq.errors (2026-12-14)

Both now return `BitmapFontResult` (`std::expected<void, BitmapFontError>`), and
`BitmapFontError` is `sq::errors::Error<BitmapFontErrorCode>`: 12 bytes, the
shape every moved module has, so a caller reads it as it reads a file or face
error.

- **Text:** the 40 fixed messages became 40 codes, each with its own
  `describe()` text, so `what()` says what `message` said. The 8 old codes
  became `BitmapFontErrorKind`, read with `kind( code )`.
- **Field:** a field name became a number in `system`, one past its index in
  `bitmap_font_fields` (the 22 fields the parser asks for by name).
  `detail::fail()` looks it up on the failure path only.
- **Line and byte:** these became `at`, the line for `load` and the byte for
  `set_text`. The choice above (two fields with one meaning each) gave way to
  the one shape: each function has only one of the two, so the meaning depends
  on the call, not on the code.
- **The flip:** the result is true on success, the old error was true on
  failure, and `std::expected` converts to `bool`, so an old call kept
  compiling and read the other way. Every caller was found by name and turned
  round (gui's three painters, the stage's three loads, the tests). Since
  then `errors::Result` refuses `bool` altogether, so a missed caller no
  longer builds ([errors](errors.md)).

`BitmapFontError` now has sq.errors' shape, as `FileError` and `AssetError` do
([errors](errors.md)). `JsonError` still owns its message and a copy of the
path; it is returned only when a load fails, never on a frame path. `GlesError` keeps its owned
text: it is the driver's compile log, which squared cannot know in advance.

## Notes

`graphics/src/detail/bitmap_font_detail.cppm` holds the
BMFont parsing helpers shared by `bitmap_font.cpp` and `glyph_layout.cpp`.

`BitmapFont` and `GlyphLayout` both name their options struct only by
reference but use it in a defaulted argument, so those two headers include the
options definition rather than forward declaring it. Both return
`BitmapFontResult` by value, so both include its definition too.
