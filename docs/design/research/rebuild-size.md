# Research: why a small change rebuilds so much

Jan 1, 2027, for [../../plans/rebuild-size.md](../../plans/rebuild-size.md).

Jesse, Jan 1, 2027: "I am concerned that when we add features or repair
bugs; as now, that a lot ot source is getting rebuild. That signals to ms
that the changes are effecting too much of the code base. Let me know if i
am wrong or if its truely unavoidable."

He is right, and most of it can be avoided.

## What was measured

sqIDE's debug build for the phone (`sqmake --debug`: 705 compiles), with
clang 23.1.8 and sqmake 0.14.1, on a four-core build machine. Times are CPU
seconds on that machine; the phone is slower, and was not timed. Everything
compiled is 205 s.

### One line

A comment added to squared's `term/piped_process.cppm`:

- 109 files compiled, 68 of them sqIDE's own, 81 s.
- **All 109 objects came out the same, byte for byte.**
- The 39 interfaces among them took 5 s. The 70 `.cpp` files took the rest.

### This week's real changes

Each built on the one before it, as a phone that pulls each of them does.
"Needed" counts the objects that came out different.

| Change | Files compiled | Needed | CPU s |
|---|---|---|---|
| squared 1.89.0, plugins' programs start as every other | 109 | 5 | 81 |
| squared 1.88.0, programs start with vfork | 110 | 14 | 80 |
| Home keeps what the Play window said | 47 | 4 | 56 |
| squared 1.90.0, the shared settings | 357 | 28 | 143 |
| squared 1.87.0, sqIDE's threads moved | 702 | 74 | 202 |
| A game taken up again is a Run (two `.cpp`) | 2 | 2 | 3 |

The 702 had a second cause: one define, `SQUARED_TELEGRAPH_SNAPSHOTS`, went
onto every command in the app, and only `messaging/src/telegraph_config.cppm`
reads it.

### What the interface changes were

Every edit of a `.cppm` since Dec 25, sorted by what it changed:

| Repository | The interface itself | Comments only | Function bodies only |
|---|---|---|---|
| squared | 162 | 22 | 4 |
| sqIDE (its own) | 76 | 7 | 0 |
| sqterm (its own) | 8 | 0 | 0 |
| sqgame | 15 | 1 | 7 |

So the usual advice, to move function bodies out of interfaces, is already
followed. What changes is real: a function added, a private field. What is
wrong is how many files pay for it.

## Why

1. **An import is a whole module.** A file that imports `sq.gui` for a label
   sees 115 parts. A change in any of them compiles it again.
2. **A `.cpp` sees all of its own module.** `module sqide;` imports the
   primary interface, which exports every part. squared and sqIDE have 278
   such files.
3. **`sqterm.cppm` passes squared, files, font, graphics, term, preferences
   and settings on**, and 53 of sqIDE's files import it.
4. **sqmake goes by file times, and by "was built".** It never asks whether
   what was built came out different, or whether the file used what changed.

## What others do

- **clang** writes a smaller module file since 22 and stops some changes from
  travelling: a build may compare the new module file with the old and leave
  importers alone when they match
  ([Standard C++ Modules](https://clang.llvm.org/docs/StandardCPlusPlusModules.html)).
  Tried here: a comment that keeps every position leaves the file the same.
  A line added, or a function body changed, does not: clang stores positions
  and a hash of each body. After the one-line change above, 7 of 39 module
  files came out the same.
- **CMake and Ninja** mean to do the same with `restat`
  ([CMake's forum](https://discourse.cmake.org/t/c-20-modules-update/7330/41)).
- **A clang modules maintainer's advice** is to write a module's `.cpp` files
  as partitions that import only the parts they need, not as `module X;`
  ([C++20 Modules Best Practices](https://chuanqixu9.github.io/c++/2025/12/30/C++20-Modules-Best-Practices.en.html),
  [the same on SG15's list](https://lists.isocpp.org/sg15/2026/01/3004.php)).
- **Rust** has this very complaint and a project for it, "relink, don't
  rebuild": what a crate shows the others should not change with comments and
  positions ([project goal](https://goals.rust-lang.org/2025h2/relink-dont-rebuild.html)).
- **Swift** records which names each file looked up and which it provides, and
  compiles again only the files that used a changed name. Its rule is "to be
  conservative" ([Dependency Analysis](https://apple-swift.readthedocs.io/en/latest/Dependency%20Analysis.html),
  an old version of the page).
- **The idea is from 1986** (Tichy's smart recompilation). Measured later:
  comparing outputs saved 26% of the work, going by the
  names used saved 51%
  ([Adams, Tichy, Weinert](https://www.cs.tufts.edu/~nr/cs257/archive/walter-tichy/p3-adams.pdf)).

An objection worth keeping: an incremental build should give what a clean one
gives, line numbers in the debugger included
([the RFC for clang's module hash](https://discourse.llvm.org/t/rfc-c-20-modules-introduce-thin-bmi-and-decls-hash/74755)).

Not read: Swift's current page (its host asked for a human check).

## The remedies, tried

On the real import graph, checked against the real build (it says 109 files
for the one line; so did sqmake):

| Remedy | One line in `piped_process.cppm` | One edit in each interface, average |
|---|---|---|
| Now | 109 files, 81 s | 171 files, 102 s |
| `sqterm.cppm` and `squared` pass nothing on | 108 files, 81 s | 171 files, 102 s |
| `.cpp` files import only the parts they name | 92 files, 76 s | 154 files, 94 s |
| Both | 91 files, 76 s | 154 files, 94 s |

Rearranging the source alone is a great deal of editing for 7%.

### Going by what a file used

clang 23 can write down which declarations a compile read, with their lines:
`-Xclang -dump-minimization-hints=FILE`
([the change that added it](https://llvm.googlesource.com/llvm-project/+/9eeafc63d2f06f7aa216ddcf2370b20fbb1d9015)).
It was made for cutting down bug reports. The object comes out the same with
it. The larger files timed took 4 to 12% longer, and the smallest up to twice
their few hundredths of a second.

The rule tried: interfaces are always compiled again when something they
import changes, since a module file must match what it imports. A `.cpp` is
left alone unless one of these holds:

- a line that changed (words, not comments) is in a declaration it read;
- a name now declared at namespace scope, or newly exported, is in its text
  or in what it read (a better overload, a specialization, an operator, by
  the types it takes);
- the file itself, its command or a header it includes changed.

Tried on 26 real steps, Dec 29 to Jan 1, 3,300 compiles:

- **Nothing was missed**: every object that came out different was one the
  rule compiles.
- 15 edits made to break it (a better overload, a default argument, a
  constant, a field deep inside another type, a specialization, a concept):
  nothing missed either.

| | Now | By the rule |
|---|---|---|
| squared 1.89.0's repair | 109 files, 81 s | 52 files, 27 s |
| squared 1.88.0 | 110 files, 80 s | 55 files, 28 s |
| Home keeps what the Play window said | 47 files, 56 s | 29 files, 36 s |
| One line added inside a class, average of all 792 | 148 files, 98 s | 65 files, 28 s |
| The same, the middle one | 116 files, 84 s | 56 files, 15 s |
| The 14 steps of these that touched few interfaces, together | 970 files, 875 s | 682 files, 601 s |
| squared 1.90.0, the shared settings | 357 files, 143 s | 334 files, 140 s |

It does little for a large change, and for a type that really is used
everywhere: a field added to sqIDE's `PlayNow` still compiles
`native_code.cpp` (10 s alone).
