# Jesse's note: ZII for squared

Filed 2026-12-26, in his words, so it is not lost. The research it started
is [zii.md](zii.md), the warnings audit [warnings-audit.md](warnings-audit.md),
and the plan [../../plans/zii-and-warnings.md](../../plans/zii-and-warnings.md).

Jesse, 2026-12-25:

> Squared has priorities of RAM efficiency, speed, developer ergonomics,
> and extensibility. ZII could support those priorities, particularly if
> you combine it with:
> Arena-based allocation.
> Plain data-oriented structures.
> Explicit subsystem lifetimes.
> Minimal per-object initialization.
> Bulk cleanup.
> Explicit resource handles.
>
> This is something i want to investigate for squared. Add it along with
> an audit. There are an increasing number of warnings. i would like to
> eliminate all of them without sacrificing my priorities.

With it he sent sqterm's Console log from about 15 minutes of taking notes
with YouTube in the background. The audit traces the two allocations that
log shows on every frame ([zii.md](zii.md#sqterm-allocates-on-every-frame)).

## Wording that can be read two ways

Pointed out as his rule for design talks asks:

1. **"ZII"** names two different things in the sources:
   - a rule for **types**: every type's all-zero state is a valid, useful
     default, so memory that is already zero needs no constructor;
   - a rule for **allocation**: memory handed out is zero-filled (an
     arena's "push zero", fresh pages from the system).
   The note lists both under one word. The plan treats the type rule as
   ZII and the allocation side as the arena's job.
2. **"Minimal per-object initialization"** could mean no constructors at
   all (plain aggregates only) or constructors that do little. C++ objects
   that own something (a `std::string`, a file descriptor) need a
   constructor and a destructor. The plan reads it as: plain data has no
   constructor of its own; owners stay few and live at subsystem edges.
3. **"Bulk cleanup"** with C++ objects in an arena: freeing an arena runs
   no destructors. A `std::string` or `std::vector` inside an arena object
   would leak its heap block. So bulk cleanup and "plain data-oriented
   structures" depend on each other: only plain data can live in an arena
   that is freed in bulk.
4. **"Eliminate all of them"**: read as every compiler warning that a
   build of squared prints, and the ones that sqterm's and sqIDE's builds
   print from their own code. clang-tidy's lint findings are already at
   zero, and CI fails on a new one.
5. One tension rather than a contradiction: 27 of squared's 35 warnings,
   and 32 of the 43 across squared, sqterm and sqIDE, come from clang
   warning that a field was left out of a designated initializer. Leaving fields out, so they take their zero, is ZII. The
   warning and ZII meet in [the plan's first question](../../plans/zii-and-warnings.md#questions).
