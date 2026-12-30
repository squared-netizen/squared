# Priority audit

The project's priority order is RAM efficiency, then API ergonomics, then
speed, then extensibility. This page records where the tree as it stands
contradicts that order, or contradicts the language rules the project sets for
itself. **None of these were changed during the file split**: every one is a
behavioural or API change, and hiding those inside a mechanical refactor would
make both impossible to review.

Counts are measured against this tree, not estimated.

## 1. Exceptions were live (done 2026-12-30)

**Done** in 1.80.0 (`docs/plans/exceptions.md` in the
repository). What was found: 23 `throw`
statements, `styles.at("default")` in the style lookup, and 10 blocks of
`try` and `catch`. What a file can get wrong is a `Result`
(`FontResource::named` and `resolved_from`, `NinePatchDrawable::make`,
`Skin::add_nine_patch_drawable`), what only a programmer can is an `assert`,
and a style that is not there is a plain one.

Two are left, each with its reason in `tools/lint-baseline.txt`: the
replacement `operator new` of a dev build, and the `try` where an author's
plugin is made.

## 2. RTTI &mdash; resolved

**Closed.** All 17 `dynamic_cast` expressions are gone and the tree builds
clean with `-fno-rtti`:

```sh
make SQUARED_ABI=-fno-rtti
```

They were three distinct questions, answered three ways:

| Was | Sites | Now |
|---|---:|---|
| `Actor*` &rarr; `Widget*` | 11 | `gui::actor_cast<Widget>()` |
| `Actor*` &rarr; `Group*` | 3 | `gui::actor_cast<Group>()` |
| `Widget*` &rarr; `TextField*` | 3 | `Widget::wants_text_input()` |

`actor_cast` is a one-virtual-call downcast built on
`Actor::actor_interface(ActorInterfaceId)`: each derived interface publishes a
constant and answers for it, delegating to its base otherwise. It costs no
storage &mdash; `Actor` already had a vtable &mdash; and is cheaper than
`dynamic_cast` was. See [gui.md](gui.md#downcasting-without-rtti).

The third replacement is an improvement rather than a translation: only
`TextField` could raise the soft keyboard before, and a virtual lets any
custom text-entry widget opt in.

## 3. `-fno-exceptions` did not build (done 2026-12-30)

**Done.** Every library but `sq.lua` builds with `-fno-exceptions -fno-rtti`,
and CI builds them so on every change:

```sh
SQUARED_NO_EXCEPTIONS=1 sqmake
```

`sq.lua` stays out because a Lua error is a C++ throw that unwinds through
it. An app is not built this way yet: modules must all agree on the flag, so
one that uses `sq.lua` cannot be. `sq.gui`'s code is 10% smaller with it.

## 3b. `Context::present()` discarded surface loss &mdash; resolved

**Closed.** It returned `void`; it now returns `[[nodiscard]] bool`. The only
signal some devices give that the rendering surface has gone was being thrown
away, and the symptom is an application frozen on its last frame after a phone
call. Found by comparing the framework's declaration against `kit.opengl`,
which had it right.

## 4. `Skin` is the largest resident cost

`sizeof(Skin)` is 688 bytes, and that is before any content: ten
`std::unordered_map<std::string, T>` members, each of which heap-allocates a
control block on first insert and one node per entry, with a 32-byte
`std::string` key per node.

A skin with 40 drawables and 8 styles per widget kind pays roughly 100
allocations and several kilobytes of pointer-chased nodes, resident for the
life of the application. Priority 1 says this is the first thing to fix.

Shape of the fix: intern names to a 32-bit handle at load time and index a
dense `std::vector` per style kind. Lookup becomes an array index; the string
table exists once instead of once per map.

## 5. `std::function` on interaction paths (done 2026-12-30)

**Done.** squared has none: what a widget keeps is an `sq::Callback`, 16
bytes ([function.md](function.md)). What was found, as it was:

Seven `std::function` members across the public API: `Button::Callback`,
`ToggleButton::ChangeCallback`, `Slider::ChangeCallback`,
`Widget::TooltipFactory`, `gui::InputListener`, and both skin resolvers
(`Dialog::ResultCallback` went with `Dialog` in 7.7). 32 bytes each, plus a heap allocation for any capture
past the small-buffer size, plus an indirect call.

None of these are per-frame in the strict sense &mdash; they fire on input, not
on tick &mdash; but `Widget::TooltipFactory` sits in the 136-byte `Widget`
base, so **every widget in the tree pays 32 bytes for it** whether or not it
has a tooltip. That is the cheapest real win available: move it to a side
table keyed by widget, and `Widget` drops to 104 bytes.

## 6. Style names are `std::string` members

`std::string style_{"default"}` appears in `Label`, `Panel`, `Button`,
`TextField`, `Slider` and `ProgressBar` (`Window`'s went in 7.7: a pane frame
keeps a `std::string_view` to a literal). 32 bytes per widget to
store a name that is almost always the same short literal, and it is compared
by value on every lookup. An interned handle is 4 bytes and compares as an
integer.

## 7. Virtual dispatch on the layout and paint path

`minimum_size`, `preferred_size`, `maximum_size`, `layout`, `paint`, and
`pointer_event` are all virtual and all called per frame per widget through
`Ui::layout` and `Ui::paint`. This is the ergonomic model libGDX users expect,
and the priority order does put ergonomics above speed &mdash; but it also says
ergonomics must not cost memory, and the vtable pointer is already paid for by
`gui::Actor`. Recorded here as a known cost, not as a defect.

## 8. Other standard-library choices

`std::deque<Cell>` in `Table`, `std::shared_ptr` behind `DrawablePtr` and
`FontPtr` (16 bytes plus an atomic control block per resource),
`std::unordered_map<std::int64_t, Widget*>` for pointer captures in `Ui`. See
[standard-library-deviations.md](standard-library-deviations.md).

## What the file split changed

Nothing on this list. That refactor moved text between files and adjusted
include sets. Every declaration and every definition was byte-identical to its
input, verified by a round-trip check in the tooling.

## What the RTTI pass changed

Item 2 only. Nine files: a new `ActorInterfaceId` header, the interface query
on `Actor` and `Group`, the same on `Widget` plus `wants_text_input()`, the
`TextField` override, and the 17 call sites in `ui.cpp`, `widget.cpp` and
`stack.cpp`. `ui.cpp` also drops its `text_field.cppm` include, which is no
longer named there.

Behaviour is unchanged. `actor_cast` was tested against the cases
`dynamic_cast` used to answer: a plain `Group` is a `Group` and not a
`Widget`; a `Widget` answers both identifiers and returns the same `Group`
subobject `dynamic_cast` produced; an `Actor` that is neither answers neither;
null in, null out; and the `const` overload agrees with the mutable one.
