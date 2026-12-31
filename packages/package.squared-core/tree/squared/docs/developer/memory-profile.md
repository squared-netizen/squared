# Memory profile

Measured on the host with `g++ -O2 -std=c++20`, 64-bit. An Android 32-bit ABI
will differ: pointers halve, so the pointer-heavy types shrink and the
float-only value types do not.

Regenerate with ``sqmake sizes``.

| Type | sizeof | alignof |
|---|---:|---:|
| `gui::Size` | 8 | 4 |
| `gui::Rectangle` | 16 | 4 |
| `gui::Insets` | 16 | 4 |
| `gui::SizeHints` | 24 | 4 |
| `graphics::Color` | 16 | 4 |
| `gui::PointerEvent` | 32 | 8 |
| `gui::TooltipConfig` | 40 | 8 |
| `gui::FontResource` | 264 | 8 |
| `gui::ColorDrawable` | 48 | 8 |
| `gui::RegionDrawable` | 32 | 8 |
| `gui::NinePatchDrawable` | 400 | 8 |
| `gui::DrawablePtr` | 16 | 8 |
| `gui::FontPtr` | 16 | 8 |
| `gui::ButtonStyle` | 128 | 8 |
| `gui::LabelStyle` | 56 | 8 |
| `gui::WindowStyle` | 176 | 8 |
| `gui::Skin` | 936 | 8 |
| `gui::Actor` | 72 | 8 |
| `gui::Group` | 96 | 8 |
| `gui::Widget` | 136 | 8 |
| `gui::Label` | 256 | 8 |
| `gui::Button` | 328 | 8 |
| `gui::ToggleButton` | 360 | 8 |
| `gui::CheckBox` | 384 | 8 |
| `gui::TextField` | 456 | 8 |
| `gui::Slider` | 216 | 8 |
| `gui::ProgressBar` | 176 | 8 |
| `gui::Panel` | 160 | 8 |
| `gui::Cell` | 88 | 8 |
| `gui::Table` | 216 | 8 |
| `gui::LinearLayout` | 176 | 8 |
| `gui::ScrollPane` | 208 | 8 |
| `gui::List` | 456 | 8 |
| `gui::PaneFrame` (internal) | 240 | 8 |
| `gui::Ui` | 1424 | 8 |
| `gui::ButtonGroup` | 40 | 8 |
| `gui::InputEvent` | 88 | 8 |
| `gui::SkinLoadIssue` | 56 | 8 |
| `gui::LayoutNode` | 32 | 8 |
| `gui::Layout` | 72 | 8 |
| `gui::LayoutWriter` | 192 | 8 |
| `gui::LayoutHooks` | 32 | 8 |
| `graphics::TextureRegion` | 40 | 8 |
| `graphics::BitmapGlyph` | 48 | 8 |
| `graphics::GlyphPlacement` | 56 | 8 |
| `graphics::BitmapFontError` | 12 | 4 |
| `app::Event` | 80 | 8 |
| `files::FileHandle` | 40 | 8 |
| `files::PosixFileSystem` | 104 | 8 |
| `files::FileError` | 12 | 4 |
| `files::MappedFile` | 40 | 8 |
| `term::KeyBytes` | 16 | 1 |
| `data::JsonValue` | 32 | 8 |
| `data::JsonError` | 12 | 4 |
| `assets::AssetError` | 12 | 4 |
| `messaging::Name` | 8 | 8 |
| `messaging::Address` | 16 | 8 |
| `messaging::NameTable` | 24 | 8 |
| `messaging::Telegram` | 32 | 8 |
| `messaging::TelegramRing` | 192 | 64 |
| `messaging::ValueCache` | 88 | 8 |
| `messaging::ModelList` | 96 | 8 |
| `messaging::ListWindow` | 24 | 4 |
| `messaging::Dispatcher` | 29016 | 8 |
| `messaging::detail::Lane` | 1216 | 64 |
| `messaging::Wake` | 4 | 4 |
| `messaging::WaitStats` | 8 | 4 |
| `time::Timepiece` | 24 | 8 |
| `time::DeadlineQueue<int, 32>` | 784 | 8 |
| `console::Scrollback` | 56 | 8 |
| `console::InputLine` | 2648 | 8 |
| `console::Commands` | 2056 | 8 |
| `console::Groups` | 2192 | 8 |
| `console::Console` | 74600 | 8 |
| `console::TelegraphTools` | 15568 | 8 |
| `console::Bridge` | 17376 | 8 |
| `console::Quad` | 20 | 4 |
| `console::Frame` | 24 | 4 |
| `console::Renderer` | 208 | 8 |
| `std::string` | 24 | 8 |
| `Callback<void()>` (`sq.function`) | 16 | 8 |

## Reading this

**Value types are right-sized.** `Size` at 8 bytes, `Rectangle` and `Insets`
at 16, `Color` at 16, `PointerEvent` at 32. These are packed sensibly and
there is nothing to reclaim.

**Widget instances are dominated by strings.** `Widget` is 136 bytes: 96
from `gui::Group`, a 16-byte `Callback` for its tooltip, and flags. `Button`
at 328 bytes is `Widget` plus three 24-byte strings (its label, its style's
name, its glyph), a 16-byte `Callback`, two 16-byte `shared_ptr`s, and a
shrunk text's glyphs. `CheckBox` is 384.

Until 2026-12-30 each callback was a `std::function` of 32 bytes: a widget
was 16 bytes larger, a button and a slider 32, a check box 48.

A screen with 200 widgets is therefore roughly 40&ndash;60&nbsp;KB of widget
objects before any content. That is not alarming, but a large fraction of
it is short strings.

**`Skin` is 936 bytes of object plus heap.** Ten hash maps, each allocating a
bucket array on first insert and one node per entry, each node carrying a
24-byte `std::string` key. This is the first thing priority 1 points at.

**`Ui` is 1,416 bytes**, one instance per application. Not a concern.

**`NinePatchDrawable` is 400 bytes**, nine precomputed `TextureRegion`s that
are derivable from 56 bytes of source data.

## Enum underlying types

The 41 enums clang-tidy found wider than their values need are
`: std::uint8_t` since Sprint 2, task 2.3, and `performance-enum-size` keeps
new ones that way. Measured at the change: `gui::Cell` went from 80 to 72
bytes and `app::Event` from 96 to 88. Every other measured type kept its
size: the bytes the enums gave up became padding next to wider members.
Getting them back means ordering members by size, type by type, with the
table above as the check. `gui::PointerEvent` (32) is the first candidate,
because it holds several (`gui::Window`, the other, went in 7.7). `gui::InputEvent` went from 88
to 80 bytes when its four-byte modifiers became the one-byte `app::KeyModifiers`
(Sprint 3.1b).

## What allocates, when

| Site | When | From |
|---|---|---|
| `Group::add_actor` | every widget added | global `new`, via `unique_ptr` |
| `Skin::add_*` | skin load | global `new`, per map node |
| `Table::add` | every cell added | global `new`, `std::deque` chunk |
| `Ui::show_pane` | per pane shown: its entry in the `Ui`'s list (16 bytes) | global `new`, the vector's growth |
| compiled layouts (`sqgen`) | never: read-only data, 32 bytes a node plus text and numbers ([layouts.md](layouts.md#memory)) | none |
| `sq::App` | never: static storage in the platform layer, the dispatcher inside it (29,440 bytes at the default knobs, and about 5 KB of the Stage and the rest, `static_assert`ed as at most 6 KB) ([stage.md](stage.md#memory-profile)) | none |
| `App::create`, first start | the platform's path of the model's save | global `new`, one `std::string` |
| `App::launch` | once a model, as it starts: its harness, the model inside; its line (1,216 bytes) and its rings (32 KB at the default knobs); the dispatcher's 4 KB of names with the first; for a model with `save`, its last save, freed at its `start` | global `new`, `unique_ptr`s, one `std::vector` |
| A model's line later (`messaging`) | when first needed: 17 KB for states held back, the first time the UI falls behind; 624 bytes and a window for each list; 10 KB of queue the first time another model sends to it | global `new`, `unique_ptr` |
| `App::background` | a model's save, from 8 KB on its thread's stack; the write's paths | the stack; global `new` for the paths |
| `App::save_state` (Android's save instance state) | the stack, written into the platform's 8 KB on the glue thread's stack; the template copies what was written with `malloc` for the glue, which hands it to Android and frees it | the stack; `malloc` in the template |
| `Stage::attach` | each window: the skin's textures and tables, and one `Drawing` (23,976 bytes with libc++, 24,160 with libstdc++; the pinch's fingers, 104, among them since 12.6b; the C++ screens' 17,480-byte scratch, the 4,096-byte table of 128 bound values and 4 list slots of 160 among them); while it loads, each skin file copied once out of the compiled-in bytes (46 KB in all, freed when loaded) | global `new` |
| the default skin (`stage/src/default_skin.cpp`) | never: 46,305 bytes of read-only data in the program, mapped from its file ([stage.md](stage.md#the-default-skin-74)) | none |
| `EmbeddedFileSystem::read`, `list` | a copy of the file's bytes; the names listed | global `new`, the result's vector and strings |
| `Stage::open` | each pane opened: its `gui::PaneFrame` (168 bytes) through `Ui::show_pane`, and its widgets through `instantiate`; freed when it closes or its screen is left | global `new` |
| `gui::instantiate` | a layout built (a screen pushed, a pane opened): each widget, its words, each tap's line | global `new`; `LayoutWriter` and `check` allocate nothing ([layouts.md](layouts.md)) |
| `gui::List` | when made: a copy of its row (nodes, the layout's words and numbers); as it is first laid out, or made taller: a row table and its widgets for each row on screen and one more; never as it scrolls | global `new` |
| `Table::measure`, `layout` | the first layout at each depth of nesting, and one with more rows or columns than before at that depth; after that, never (until low memory frees them: `Table::release_kept`) | global `new`, a kept `Lines` per depth ([gui.md](gui.md#a-tables-layout-allocates-nothing-75b)) |
| the Stage's lists | each list shown: 4 bytes a row it asks for, sized when the screen or pane is built (7.8; was at its first frame with a height) | global `new`, one `std::vector` |
| `BatchPainter` | made with each window's `Drawing`: its scratch text layout, room for 64 glyphs on 4 lines (3,744 bytes, 7.8); grows only for a longer text | global `new`, two `std::vector`s |
| `Widget::set_tooltip` | per tooltip shown | global `new`, a fresh subtree each time |
| `term::Terminal` | constructor and `resize` only: two grids (rows x columns x 12 bytes, and 3 bytes a row), the scrollback's ring (1 MB unless configured), tab stops; `feed` never allocates (the test counts) ([term.md](term.md#memory)). The `Terminal` itself is 968 bytes (`static_assert`ed at most 1,024), `Cell` 12 (`static_assert`ed); `copy_text` and `paste_text` (12.4) write into the caller's span and allocate nothing | global `new`, `unique_ptr<T[]>` |
| `font::Face` | `open_*`: FreeType's library and face, from `malloc` (about 100 KB a face); `render`: the glyph buffer, grown only for a larger glyph. The `Face` itself is 32 bytes (`static_assert`ed) ([font.md](font.md#face)) | `malloc`, FreeType's |
| `files::MappedFile` (12.3d) | never on the heap: `mmap` of the file, or an asset's buffer, which Android maps from the APK for an asset stored uncompressed and inflates into memory of its own for a compressed one (`in_place()` false). Clean, file-backed pages: only what is read is resident ([files.md](files.md#map-and-mappedfile-123d-2026-11-03)) | `mmap`, `AAsset_getBuffer` |
| `graphics::Texture` alpha (12.3d) | `create_alpha`: the GPU's `w x h` bytes (a quarter of RGBA's); a retained copy only with `RetainPixels`; `update` none | the driver's |
| Watched descriptors (`messaging`, 12.3d) | never: 20 bytes in the line, in its padding | none |
| Snapshots (`messaging`, 12.3c) | on the model's thread, when a snapshot is larger than its buffer's largest: three buffers a key, each as large as the largest snapshot written into it (a terminal's screen at 50 x 40: 24 KB, so 72 KB); the UI never allocates. The line holds `TELEGRAPH_SNAPSHOTS` (4) channels of 120 bytes. `term::ScreenPublisher`: 4 bytes a row of versions, when the screen grows ([messaging.md](messaging.md#snapshots-123c-2026-11-03)) | global `new`, `unique_ptr<std::byte[]>` |
| `font::GlyphAtlas` | construction only: the image (width x height bytes, 1 MB by default) and its table (24 bytes a slot, two slots a glyph: 96 KB for 2,048); `glyph` never allocates. `FontSet` holds its faces by value (no allocation of its own) ([font.md](font.md#glyphatlas)) | global `new`, two `unique_ptr<T[]>` |
| `term::Pty::spawn` | each program started: its arguments and environment as C strings and their pointer tables, freed before `spawn` returns; the `Pty` is 16 bytes (`static_assert`ed) and nothing else of it allocates | global `new`, a `std::string` and two `std::vector`s |
| `sq::Callback` made | one per callback that captures more than a pointer; its copies share it, and calling, copying and moving allocate nothing | global `new` |
| `std::string` assignment | per name past SSO (15 bytes) | global `new` |

**Most things allocate from the global allocator.** Since 2026-12-28 there
is one frame allocator: `sq.memory`'s scratch, which every frame (and every
model turn) gets and squared takes back as the next starts
([../programmer/memory.md](../programmer/memory.md)). `Table`'s working sizes,
`LinearLayout`'s hints and sizes, `SwipeKey`'s cut label and text wrapping's
lines are made there; none of them keeps a buffer of its own any more
(`LinearLayout` is 48 bytes smaller, `SwipeKey` 24). The scratch reserves
64 MiB of address space, holds one 64 KiB step of memory once used, grows a
step at a time, and gives its pages back on low memory and in the
background. Subsystems that own an arena sized at init, as the old project
rules asked, are still research ([zii.md](../../../../../../docs/design/research/zii.md)).

Nothing allocates inside `Ui::paint` once text storage has grown. Until Sprint
3 it did: every text a widget measured or drew made a fresh `GlyphLayout`, two
allocations each, 8 to 10 per frame in the demo. The frame-allocation counter
found it; `gui.md` (BatchPainter) and `graphics.md` (GlyphLayout) have the fix.
`Ui::layout` and `Ui::update` can still allocate:
`Ui::focusable_widgets` returns a fresh `std::vector<Widget*>` on every focus
move, and tooltip materialisation builds a whole widget subtree. Both are
input-driven rather than per-frame, but both are on a path a user can trigger
every frame by holding a key.

## `static_assert` coverage

There are no size assertions anywhere in the tree. The project rules call for
`static_assert` on the size of every core struct so a regression fails the
build; the table above gives the current values to assert against. No ceiling
has been set for the Android budget, so the assertions would pin current
values rather than enforce a target.
