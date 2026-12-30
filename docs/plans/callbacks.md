# Plan: one kind of callback

Status: **built 2026-12-30** (squared 1.79.0, then the apps). Asked for by
Jesse, 2026-12-29, as the second of four pieces that bring squared's apps
under squared's own rules: "dont stop until they are all fixed."

## The problem

squared kept what to call later in two ways:

- `Button`, `ToggleButton`, `Slider`, `Card`, every widget's tooltip, the
  input listeners, the asset loaders: a `std::function`, 32 bytes, which
  allocates when a lambda captures more than three words.
- Every widget since: a function pointer and a `void *`, 16 bytes. The
  guideline asked for this one.

The apps followed the first: sqIDE's menus, commands, file tree and tabs,
sqterm's drawers and the player's buttons all kept `std::function`s, because
what they call needs more than one pointer (a path, an index, a name).

The second way is small, but it has costs of its own. Each callee casts a
`void *` back, so nothing checks that the two agree. Two of `Settings`'
needed a `const_cast` to pass a pointer at all. And what a callback needs
beyond one pointer has to live somewhere the author keeps alive by hand.

## The vision

Jesse, 2026-12-14: "A complicated piece of code is less complicated if it
always used in a similar manner; no surprises."

> Whatever keeps something to call later keeps it the same way, in every
> widget and every app: one type, a lambda or a function given to it,
> 16 bytes, and no allocation for what nearly every callback is.

## What others have

| | Size (64-bit) | A pointer captured | More captured | Copied |
|---|---:|---|---|---|
| `std::function` (libc++) | 32 | in place | in place to 3 words, else allocated | copies the captures |
| `std::move_only_function`, `std::copyable_function` (C++23, C++26) | 32 or more | in place | as above | no, or copies |
| `std::function_ref` (C++26), `sq::FunctionRef` | 16 | refers | refers | refers: never kept |
| a function pointer and a `void *` | 16 | the pointer | the caller's to keep | copies both |
| **`sq::Callback`** | **16** | **in place** | **allocated once** | **shares it** |

libc++ 23 has neither `move_only_function` nor `copyable_function`.

## Decisions

Made by Claude at Jesse's ask (2026-12-28: "instead of questions this time
answer them yourself and put a log of it in the docs").

1. **`sq::Callback`, not the function pointer and `void *` everywhere.** The
   same 16 bytes. The types are checked, and the state a callback needs goes
   with it. The guideline is corrected.
2. **What fits a pointer is held in place; more is one allocation.** Two
   words in place would make every widget's callback 24 bytes to save an
   allocation when a screen is built. RAM is first, and a screen being built
   allocates its widgets anyway.
3. **Copies share the captures** (a count beside them). So calling, copying
   and moving never allocate, and a frame may do all three. It follows that
   what is held is called as const: a `mutable` lambda is refused when it is
   compiled.
4. **What is held lives until the call returns.** A tap often rebuilds the
   screen its button is on. With `std::function` a lambda that did so and
   then read its captures read freed memory; each caller had to copy it
   first, and one that forgot was a crash. The callback does it now, for all.
5. **Every widget's callback moved**, the ones with a pointer and a `void *`
   too, and `Stage`'s, `Settings`' and the dialogs': otherwise there would be
   two ways still. `sq::bind_front<&Screen::chosen>( this )`, C++26's shape,
   names a member where a lambda would only repeat its arguments.
6. **What stays a function pointer and a context:** tables of hooks that
   share one context (`LayoutHooks`), hooks found again by which function
   they are (`App::at_end`, `Stage::on_files_moved`), constants made at
   compile time (`SettingEntry::action`, the Console's commands), and what is
   called from a signal handler or below `sq.function` (dev, messaging). None
   is kept by a widget.
7. **What is only called during the call became `sq::FunctionRef`**: a
   skin's two resolvers.
8. **No `std::function` in squared**: the lint rule's baseline is empty.
9. **Input listeners are told without a copy of their list.** It was copied
   into a new vector for every pointer event.

## Sprints

- [x] `sq::Callback` and `sq::bind_front`, with their test
- [x] squared's widgets, dialogs, settings and stage
- [ ] sqterm, sqIDE and sqgame's player

## What it saves

Every widget 16 bytes, a button and a slider 32, a check box 48
([memory-profile.md](../../packages/package.squared-core/tree/squared/docs/developer/memory-profile.md)),
and an allocation for each pointer event over a widget with listeners.
