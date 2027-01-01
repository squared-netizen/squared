# A small change rebuilds only the files that use it

Jan 1, 2027. **Status: agreed, being built.** Research and measurements:
[../design/research/rebuild-size.md](../design/research/rebuild-size.md).

## The problem

Jesse, Jan 1, 2027: "I am concerned that when we add features or repair
bugs; as now, that a lot ot source is getting rebuild. That signals to ms
that the changes are effecting too much of the code base."

A repair in squared this week compiled 109 files of sqIDE's build. 104 came
out exactly as they were. sqmake compiles every file that can see a change.
Few of them use it.

## The end goal

**Must**

- A `.cpp` that does not use what changed is not compiled again.
- An incremental build never gives a program that differs from a clean one.
  When sqmake cannot tell, it compiles.
- Nothing to learn and nothing to write: no new flag in a `build.lua`, in any
  squared app.
- `sqmake --explain` says why a file is compiled, and which were left alone.

**Should**

- A define reaches only the module that reads it.
- CI says when a change makes an interface reach many more files.

**Could**

- The shared cache goes by what a file used, too.

**Not wanted**: another compiler, another build tool, a list of dependencies
kept by hand.

## Questions

One at a time.

### Q1. Where is it fixed: in sqmake, or in the source?

**Answered by Jesse, Jan 1, 2027: "Yes, in sqmake".** The source is not
rearranged for it.

1. **sqmake goes by what each file used (chosen).** clang writes down which
   declarations each file read, and sqmake leaves alone the files that read
   none of the changed ones. The average one-line change goes from 98 s to
   28 s of compiling. No source changes, and every squared app gets it. It
   leans on a clang option made for debugging clang; without that option
   sqmake builds as it does now.
2. **Rearrange the source.** Smaller imports in some 300 files of squared,
   sqterm and sqIDE. 102 s to 94 s on average, and it has to be kept up by
   hand.
3. **Both, sqmake first.** Then the source only where the numbers show a type
   that reaches too far.

### Q2. May the debugger's line numbers be out of date in a file left alone?

**Answered by Jesse, Jan 1, 2027: "Yes, rebuild it".** A file whose line
numbers would go stale is compiled.

Lines added above an inline function move it. A file that has
that function in it, and was left alone, would give the debugger the old line.

1. **No: compile it (chosen).** An incremental build is then the same as a
   clean one. Of 26 real changes, 22 cost at most three files more, and the
   worst 22 more.
2. **Yes.** Fewer files still, and lldb can point at the wrong line until the
   next full build.

### Q3. Does CI refuse a change that makes an interface reach too far?

**Answered by Jesse, Jan 1, 2027: "Warn".** The check says it on the pull
request, and the merge still goes through.

## Decided while planning, Jesse's to change

- **Release builds stay as they are.** What he gives to others is compiled
  from everything that changed.
- **Interfaces are always compiled again** when something they import
  changes. They are 5 s of the 81.
- **sqmake checks itself.** `sqmake --check-kept` compiles what was left alone
  and compares. sqmake's CI runs it over a list of edits made to break the
  rule, and squared's over real ones.

## Sprints

**Sprint 1. sqmake goes by contents.** (sqmake) Done, 0.15.0.
A file whose contents are the same is not a change: a pull that only touches
it, or a module file that came out as it was. The state file keeps a hash a
line of each interface, which Sprint 2 needs.

**Sprint 2. sqmake goes by what each file used.** (sqmake) Done, 0.15.0.
clang's list, kept small in the state file (about 84,000 line ranges for all
of sqIDE). The rule from the research, with everything it cannot judge
compiled. `--explain` and `--check-kept`. Where clang has no such option,
Sprint 1's rule alone.

**Sprint 3. On the phone.** (sqterm, squared, sqIDE, sqgame)
The new sqmake in sqterm's packages; the week's changes built again on the
phone and timed, before and after.

### What was built, where it differs from the plan

- The state file keeps no hash a line. Beside it is the text of each
  interface as it was last compiled against (3 MB for sqIDE), and the lines are
  compared as they stand: the same line at the same number, or a change. That
  is Jesse's answer to question 2, and it needs no account of moved lines.
- What each file used is a small file beside its object (1.4 MB for all of
  sqIDE), not in the state file, which is written many times a build.
- Sizes: an up to date sqIDE is checked in 0.3 s here.

### The week's changes again, with the real sqmake

Each built on the one before it, and everything left alone compiled again and
compared: none differed.

| Change | Compiled before | Now | Seconds before | Now |
| --- | --- | --- | --- | --- |
| 1.89.0, a repair in `piped_process` | 109 | 53 | 81 | 27 |
| 1.88.0, programs start with vfork | 110 | 58 | 80 | 36 |
| sqIDE's Home | 47 | 30 | 56 | 37 |
| 1.90.0, settings in every app | 357 | 283 | 143 | 140 |

Seconds of compiling, added over the cores, on this machine. The phone's are
Sprint 3.

Not a sprint, since Q1's answer: the types that are used nearly everywhere
(today `PlayNow` and `Stage`) and `native_code.cpp`, which alone is 10 s of the
64 sqIDE's own files take. Sprint 3's times are written down, and Jesse decides
then whether any of them is worth splitting.

## Tasks

- [x] `SQUARED_TELEGRAPH_SNAPSHOTS` reaches `sq.messaging` alone, not every
      command. It compiled all 702 files on Jan 1; changing it now compiles
      269. Any `SQUARED_TELEGRAPH_...` or `SQUARED_CONSOLE_...` size goes the
      same way (`build/squared.lua`, 1.90.1); no app's `build.lua` changes.
- [x] The shared cache's limit: the phone pruned 1,252 entries after one
      build (his log, Dec 24). See whether 512 MB holds squared, sqterm,
      sqIDE and sqgame's debug builds, and say so when it does not. One debug
      build of sqIDE is 149 MB, so 512 holds three of that size, and a new
      squared makes each of them again. sqmake 0.15.0 says so when it removes
      what was used that day, with a limit that would hold.
- [x] One line of build progress in place of a line a file, in the same sqmake
      release. Jesse, Jan 1, 2027: "Yes, add it", and "i still want the
      verbose output it has now", "but as an option". In a terminal: one line
      that updates in place and never wraps, warnings and errors in full.
      `--verbose`: today's output. To a file or another program (sqIDE reads
      the `[3/109]` lines): today's output, always.
- [x] Guidelines: what an interface change costs, and how to see it
      (`sqmake --explain`).
- [x] sqmake's spec: 2.2, when a target is out of date.
