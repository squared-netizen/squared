# errors

`sq.errors` (`errors/`): the error shape every module moves to, and the map
guard. It imports `std` alone; sq.files and sq.dev import it.

## Why one shape

Before it, each module had its own: owning ones (`FileError`, `AssetError`:
a code, a `std::string` message, a `std::string` path, 72 bytes, built on
every error path), and non-owning ones (`FaceError`, `PtyError`,
`BitmapFontError`: a code, a number, fixed text). Results were
`XReadResult` structs, `std::expected<T, std::string>` or
`std::optional<std::string>`. `Error<Code>` is the non-owning kind for all
of them, in the order of squared's priorities:

1. **RAM:** 12 bytes, nothing on the heap.
2. **Speed:** no string built on an error path; returned in registers.
3. **Ergonomics:** one way to read every failure (`std::expected`), no
   surprises from module to module.
4. **Extensibility:** a module adds a `Code` enum and a `describe`.

Exceptions stay off (CI builds squared with `-fno-exceptions`): `std::expected`
is the standard's way without them, and nothing here imitates unwinding.

## Why `Result` is not plain `std::expected`

`Result<T, Code>` derives from `std::expected<T, Error<Code>>`, takes its
constructors, adds one from a plain `std::expected` (what `transform` and
`and_then` give back), and deletes `explicit operator bool`. That is all.

The old errors read as true on failure (`if( face.open_file( p ) )` meant
"it failed"); a `std::expected` reads as true on success. With the
conversion left in, an old caller in an app built on squared (sqterm,
sqIDE) would keep building and silently mean the opposite. With it deleted
the old line is a compile error at each place it stands, and the fix is
always the same spelling, `has_value()`, so every module's failures read
alike. The price is a longer `if`; there is none at run time: no field, no
virtual, same size and layout (`errors_test.cpp` checks the size and that
`bool` is refused).

## The map guard

`MapGuard` keeps a fixed table of 64 watched ranges (`errors/src/map_guard.cpp`,
1.5 KB, no allocation). Its SIGBUS handler is installed with the first guard
and stays. For a fault (`BUS_ADRERR`) in a watched range it maps an anonymous
zero page over the faulting page (`MAP_FIXED`), marks the range cut short,
and returns: the read runs again and gets zeros. Anything else goes to the
handler that was there before it, as that handler would have had it.

The handler touches only lock-free atomics and system calls, and keeps
errno. The page size is read once, when it is installed. A slot's `size` is
written last and read first, so a slot being set up reads as free.

Crash handlers call `recover_fault` before anything else (sq.dev's,
sq.console's), so it does not matter which was installed last; when they put
the old handlers back, they do so only where theirs is still the one there,
so a guard installed after them stays.

clang-tidy's `bugprone-signal-handler` judges only handlers given to
`signal()`, not to `sigaction`, so it does not check this one: keep it to
system calls and atomics by hand.

Test: `errors/test/errors_test.cpp` (the shape, a file cut to one of three
pages read through, handlers before and after the guard, a full table);
`files/test/posix_file_system_test.cpp` (the same through `map`, and the
copy when every guard is taken).
