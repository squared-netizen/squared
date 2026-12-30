# `sq.function`

`FunctionRef` (called during a call) and `Callback` (kept). What they are
for: [the programmer page](../programmer/function.md). Why `Callback` is as
it is, and what was passed over: `docs/plans/callbacks.md` in the repository.

## `Callback`: `callback.cppm`

Two words: `kind_`, a pointer to a constant table made for what is held (how
to call it, how to free it), and `place_`, a word that is either the captures
or a pointer to them.

- **In place** (`detail::HeldInPlace`): at most a pointer's size and
  alignment, and trivially copyable, so the word is copied as bytes and
  nothing is freed. A function pointer is such an object.
- **Shared**: `Shared<Held>`, the captures behind a count of the callbacks
  that hold them. The count is atomic: a callback may be given to another
  thread and let go there, and a tap does not notice the difference.
- `free == nullptr` tells the two apart, so an in-place callback's copy and
  destruction are a load and a test.

**A call holds what it calls.** `operator()` copies the callback first (two
words, and the count when shared). So a call that destroys the widget, or
sets another callback, does not free the lambda it is in. No caller needs to
copy it first.

**Not a template parameter, not a virtual.** The table is one constant for
each lambda, as `std::function`'s is; a `Callback` crosses a module boundary
with its pointer, so a plugin's lambda is called and freed by the plugin's
own code (while its library is loaded).

## Tests

`function/test/callback_test.cpp`: the size, what allocates and what does
not (counted), copies and the last of them, captures that only move, and a
callback that destroys or replaces itself in its own call (under
AddressSanitizer in CI). `function/test/function_ref_test.cpp`.
