# Plan: squared without exceptions

Status: **built 2026-12-30** (squared 1.80.0). Asked for by Jesse,
2026-12-29, as the third of four pieces that bring squared's apps under
squared's own rules: "dont stop until they are all fixed."

## The problem

squared's rule since its start: "a `Result` for what can fail, an assert for a
programmer's mistake, no exceptions." Its GUI did not keep it. The audit of
2026 (`priority-audit.md` items 1 and 3) counted 23 `throw`s and a dozen
blocks that caught them. For an author that meant:

- A skin whose nine-patch was wrong by a pixel, or a font with a missing page,
  threw out of a constructor. Nothing in the signature said so.
- A null widget threw `std::invalid_argument`, which no app catches: the app
  ended with no line number, where an assert gives one.
- Nothing could be built with `-fno-exceptions`, so a new `throw` was only
  ever caught by the lint rule's count.

## The vision

> A squared author never writes `try`. What can go wrong is in the return
> type, and what is a mistake in the code stops the debug build at its line.

## What was there, and what each became

| Kind | Was | Now |
|---|---:|---|
| A mistake in the code: a null widget, an actor added twice, reversed limits | 16 throws | `assert` |
| What a file can get wrong: a font's path, pages and scale, nine-patch splits | 4 throws | a `Result`: `FontResource::named`, `FontResource::resolved_from`, `NinePatchDrawable::make`, `Skin::add_nine_patch_drawable` |
| Undoing half a step when memory runs out | 5 blocks | gone: an app that is out of memory ends |
| `bad_alloc` made an error code (JSON, fonts, text layout) | 4 blocks | gone; the size limits before them stay |
| A whole skin's load, caught in one place | 1 block | gone: each step gives its own reason |
| A style not in the skin, nor its `default` | `map::at` | a plain style |

## Decisions

Made by Claude at Jesse's ask (2026-12-28: "instead of questions this time
answer them yourself and put a log of it in the docs").

1. **Which is which is asked of where the value comes from.** From a file: a
   `Result`. From the author's own code: an assert. So a nine-patch has both:
   the constructor, for splits the code itself computed, and `make()`, for
   splits an atlas gave.
2. **Factories, not constructors that half succeed.** A `FontResource` that
   exists is a good one. `named` and `resolved_from` say which kind it is.
3. **One bad picture no longer refuses a whole skin's load with one line.** A
   nine-patch that does not fit resolves to nothing, as a missing name does,
   and the loader's report names the style that wanted it, with the rest of
   what is wrong.
4. **Running out of memory ends the app.** Android ends an app before
   `malloc` fails, so the blocks that undid half a step never ran, and no
   test could make them.
5. **Error codes nobody can get any more are removed** (four of the bitmap
   font's: out of memory, and "could not be parsed" with no reason).
6. **CI builds squared with `-fno-exceptions -fno-rtti`** on every change
   (`SQUARED_NO_EXCEPTIONS=1 sqmake`), so none comes back.
7. **Two stay.** The dev build's `operator new` throws `bad_alloc`, as the
   standard has it. An author's plugin is made inside a `try`, since what an
   author's library does is not ours to say, and its message is shown.
8. **`sq.lua` is not built that way.** Lua's errors are C++ throws there (its
   library is compiled as C++, so destructors run), and pass through it.
9. **The apps are not built that way yet.** Every module of a program must
   agree on the flag, and sqIDE uses `sq.lua`. It would be worth having:
   `sq.gui`'s code is 10% smaller (1,157 KB to 1,043 KB in a host build),
   `sq.code`'s 9%.

## Sprints

- [x] The throws and the catches out of `gui`, `graphics` and `data`
- [x] A test of each refusal (`gui/test/resource_test.cpp`)
- [x] The build without exceptions, in CI
- [x] The docs that said what throws
