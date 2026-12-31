# Research: models on several threads, one dispatcher

Status: findings, 2026-12-30. Feeds the plan
[../../plans/model-threads.md](../../plans/model-threads.md), which holds
Jesse's words in full. What the apps' own threads do today is in
[background-work.md](background-work.md) and is not repeated here. Nothing
here is built into squared.

## In short

- squared can grow from one model thread to several without changing how an
  app sends or receives. Most of the parts are there: names, keys, rings,
  the turn, the snapshot, the watched descriptor.
- A dispatcher does not need a thread. When senders look the address up in
  a table they share, an ask and its answer take about 29 millionths of a
  second here; through a dispatcher's own thread, about 61.
- One thread for each model costs about 40 to 90 KB each, by the size of
  its rings. That is affordable for a few and wasteful for dozens, so
  Composite stays and matters more.
- More threads alone cure few of sqIDE's seven faults. Five need work that is
  tied to who asked and answered once. Two need the rule that a model asks,
  never a screen.

## What squared does today

Read at squared 1.81.0 (23da0a08), under
`packages/package.squared-core/tree/squared`.

| Part | Where | What it does now |
|---|---|---|
| One app, one model | `stage/app.cppm:173` | `App::run<M>` makes one model on one line and one thread, or on the UI thread for tests |
| Several models on one thread | `messaging/composite.cppm:107` | `Composite<Parts...>` hands each telegram to the part whose `takes` has its name. A name taken twice does not compile. Parts cannot send to each other |
| The model's turn | `messaging/model_runner.cppm:100` | deliver, read what it watches, tick, what is due. Asleep between turns |
| The Telegraph | `messaging/telegraph.cppm`, `TelegraphLine` | a pair of rings with one writer and one reader each, a cache of the latest values for the UI, lists, snapshots, watches. 88,576 bytes. It has no thread and never had one |
| Big values | `messaging`, snapshots | the newest whole value, one writer and one reader. A telegram's text ends at a quarter of the data ring, 2 KB |
| Scratch memory | `memory/scratch.cppm:52` | at most 8 threads have one |
| The Console | `android/app/entry.cpp:1203` | can already start before the App (`sqmake --debug console-start`, then `app start`), and stays when the App is stopped (`stop_app`, line 1663) |
| Models with no window | `android/app/background.cpp` | the model goes on while `keep_running`'s notification shows. Android can still end the process |

Three things found on the way:

- **A model stalls when no one listens.** With a full ring it waits up to
  100 ms for each event (`telegraph.cpp:186`). Measured: 266 events with no
  UI to take them took 1,002 ms, 100 ms for each of the 10 over the ring's 256.
  A model that outlives its app would hit this at once.
- **Neovim does not go through the Telegraph.** Its protocol is
  MessagePack-RPC, read by `NvimClient` on two threads of its own
  (`nvim/src/nvim_client.cpp:185`) that wake no one. So Code draws every frame
  for half a second after a key, and four a second otherwise, to notice
  answers (`PipeFrames` in sqIDE's `ide/ui.cppm:47`). An express line cannot
  speed up what does not use the line. A model that sleeps on the pipe and
  wakes the UI can.
- **`app stop` ends the models too.** The App owns the line and the model, and
  is destroyed as a whole.

## How others do it

### A dispatcher in the middle, or only a directory

- **D-Bus and kdbus.** D-Bus passes every message through a daemon. The
  kdbus authors' case for moving it: routing in the kernel uses fewer
  context switches, because a message goes straight from its source to its
  target; the daemon was seen to be CPU bound, and its buffering made it a
  large user of memory ([LWN](https://lwn.net/Articles/619295/)). They give
  no figures there.
- **Elixir's Registry** is a shared table, not a process that passes
  messages on. Its proposal splits the table because one part starts to
  scale poorly between 8 and 20 cores
  ([proposal](https://groups.google.com/g/elixir-lang-core/c/NZMBjxD0UjY/m/0-yFlUD4BAAJ)).
  Of Erlang's `global`, the name service across machines, one of its
  best-known users says it "is very slow" beside a shared table
  ([Ulf Wiger](https://erlang.org/pipermail/erlang-questions/2009-July/045097.html)).
- **Pekko's receptionist** is the directory Jesse describes: actors register
  under a typed key, others find them or subscribe to who is there, and an
  entry goes when its actor does. Messages do not pass through it, and its
  own docs say it does not scale to any number of services or to a high
  turnaround
  ([discovery](https://pekko.apache.org/docs/pekko/1.3/typed/actor-discovery.html)).
  In Pekko the word "dispatcher" means the threads that run actors
  ([dispatchers](https://pekko.apache.org/docs/pekko/1.3/typed/dispatchers.html)),
  so the word means something else there.

*Conclusion:* keep the dispatcher as the owner of the directory and of the
rules. Keep it out of the path of each telegram.

### A thread for each, or a pool

- **Against a thread each.** Chromium "strongly" prefers sequences to
  physical threads, and says a component should pretty much never make its
  own ([threading and tasks](https://chromium.googlesource.com/chromium/src/+/main/docs/threading_and_tasks.md)).
- **What a pool costs.** Work that blocks starves everyone else in it, so
  Akka says "Blocking in actors needs to be carefully managed" and gives such
  work a pool of its own
  ([Akka](https://doc.akka.io/docs/akka/current/typed/dispatchers.html)); CAF
  has `detached` for the same reason
  ([CAF](https://actor-framework.readthedocs.io/en/latest/core/Scheduler.html)).
- **Measured on ARM.** ROS 2 with a thread for each node used 110% of a core
  and 79 MB; a shared pool used 140% and 76 MB
  ([ROS 2 composition](https://ar5iv.arxiv.org/html/2305.09933)).
- **Android's cost.** A thread reserves about 1 MB of address space, and real
  memory only as its stack is touched
  ([memory guide](https://developer.android.com/topic/performance/memory/guide/threads)).

*Conclusion:* Chromium's rule fits thousands of small owners. squared has
three to eight models, most of its slow work waits on another program, and a
named thread is easy to reason about. A thread each it is, with Composite
for sharing one and the workbench for work that blocks.

### Who owns the loop

- **Qt** told people for years to subclass its thread and write `run()`, then
  said that was wrong, then took part of it back: "If you do not really need
  an event loop in the thread, you should subclass."
  ([you're doing it wrong](https://qt.io/blog/2010/06/17/youre-doing-it-wrong),
  [not so wrong](https://woboq.com/blog/qthread-you-were-not-doing-so-wrong.html)).
- **Erlang** gives most processes a loop it owns (`gen_server`), and lets an
  expert write one. That one must answer the system's own messages and end
  itself ([special processes](https://www.erlang.org/docs/23/design_principles/spec_proc.html)).

*Conclusion:* the same two. The usual model has hooks, squared owns the loop.
The expert one writes `main_loop` and must keep asking for the next telegram.

### Priorities

- **Akka** has a mailbox for this that is two queues, control messages first,
  beside one sorted by priority, where equals lose their order unless a
  stable one is chosen
  ([mailboxes](https://doc.akka.io/docs/akka/2.9.6/typed/mailboxes.html)).
- **Android 17** took the lock out of its message queue. A thread of low
  priority that held it could hold up the UI thread; they show 18 ms. Missed
  frames in apps fell by 4%
  ([Under the hood](https://android-developers.googleblog.com/2026/02/under-hood-android-17s-lock-free.html)).

*Conclusion:* two queues, not a sorted one, and never a lock that the UI
shares.

### Groups, tags and names as text

- **Godot's groups** let any code call every node with a tag. One long
  complaint: the names are magic strings, nothing checks them, they show
  nowhere, and a wrong one fails without a word
  ([groups](https://theduriel.github.io/Godot/Do-not-use---Groups)). The same
  author on one bus for all signals: "All the spaghetti, now goes through a
  single knot"
  ([signal hub](https://theduriel.github.io/Godot/Do-not-use---Signal-Hub)).

*Conclusion:* this is the danger in our own idea. Names and tags stay typed
constants, a send to no one says so, and the Console can show who takes and
hears what.

### Work handed over and stopped

- **Flutter's isolates** copy what they send, but `Isolate.exit` hands the
  result over whole ([isolates](https://docs.flutter.dev/perf/isolates.md)).
- Zed's `Task`, Android's `viewModelScope` and Qt's `QFutureWatcher` tie
  work to an owner; see [background-work.md](background-work.md).

*Conclusion:* a job's answer is handed over by its address, so it has no
2 KB limit and is not copied.

### While the app is away

- A cached app is frozen about 10 seconds after it goes, from Android 14 on.
  A foreground service keeps it from being cached
  ([freezer](https://source.android.com/docs/core/perf/cached-apps-freezer)).
- When the process ends, every thread in it ends, and a crash ends them all
  ([process lifecycle](https://developer.android.com/guide/components/activities/process-lifecycle)).

*Conclusion:* models can outlive the window and the App object. They cannot
outlive the process. Only a second process can, as sqIDE's play window is.

### What could not be read

`doc.qt.io` refuses automatic readers, so Qt is quoted from its blog and
from one of its former developers.

## Measured

On the build machine: 4 cores, x86-64, clang 20, `-O2`, squared 1.81.0's own
`TelegramRing` and `Wake`. **Not the phone.** The ratios should hold there
and the times will not, so Sprint 1 of the plan starts by running this on it.

| What | Measured |
|---|---|
| An ask and its answer, everyone asleep in between, straight to the model | 27 to 30 µs, 99 in 100 within 77, 2 sleeps |
| The same through a dispatcher on its own thread | 60 to 63 µs, 99 in 100 within 124, 4 sleeps |
| Finding an address: 32, 256, 2,000 names | 5.4, 5.3, 7.6 ns |
| Finding everyone with a tag: 32, 256, 2,000 names | 34, 136, 1,193 ns |
| The directory for 256 names | 8 KB |
| A telegram pushed and popped | 9 ns; 31 ns under the lock that models share |
| An urgent telegram behind 200 that take 20 µs each | 4,126 µs in the same ring, 0.2 µs on a line of its own |
| A turn called directly, and through a virtual call | 1.97 and 2.02 ns |
| A thread started | 27 µs, 99 in 100 within 736 |
| Finding who provides a service: an exact kind, only a general one, no one | 6, 8, 11 ns |

On Jesse's phone, 2026-12-31 (8 cores, 1.83.0, `sqmake dispatch-bench`,
release), beside the build machine's:

| What | Phone | Nine in ten under | Build machine |
|---|---|---|---|
| Two rings, no dispatcher | 81.3 µs | 292.7 µs | 24.7 µs |
| The UI asks a model, through the dispatcher | 76.1 µs | 82.8 µs | 25.4 µs |
| A model asks a model | 28.3 µs | 59.3 µs | 19.7 µs |
| A burst from model to model | 202 ns each | | 370 ns |

The dispatcher adds nothing that shows beside a wake, as here. On a thread of
its own it would add two more wakes to each ask, so question 1's answer
stands: "No thread".

Memory of an app with one model, on the build machine, the same way for both
(what a program's first thread costs, about 16 KB, left out):

| | Bytes it holds | Real memory |
|---|---|---|
| 1.82.0: one `TelegraphLine` | 88,576 | 88 to 100 KB |
| 1.83.0: `Dispatcher`, a lane, its rings, the names | 28,488 + 1,216 + 32,768 + 4,096 = 66,568 | 76 to 88 KB |
| Each more model, its thread's stack included | 33,984 | 36 to 48 KB |

26 KB of the dispatcher's 28 is the UI's cache of latest values, which each
line had inside it before: it is once for the app now. It got smaller because
the room for held-back states (17 KB) is made when a model first needs it.
The bench said 152 KB for the first model on the phone because it counted what
any program pays for its first thread and allocations too; since 1.84.0 it
says that apart.

What a sleeping thread keeps in memory, plus 16 KB of the kernel's for each:

| | Kept |
|---|---|
| The thread alone | 19 KB |
| With rings for 64 telegrams and 2 KB of text | 39 KB |
| With rings for 256 and 8 KB, as today | 87 KB |
| With a whole `TelegraphLine`, cache and all | 109 KB |

A workbench given nine jobs like sqIDE's, all programs waited for, with a
2 second clone asked for first:

| At once | A quick `git status` answers after | All done after | Memory while busy |
|---|---|---|---|
| 1 | 4,417 ms | 4,469 ms | 20 KB |
| 2 | 2,113 ms | 2,304 ms | 32 KB |
| 3 | 1,208 ms | 2,002 ms | 44 KB |
| 4 | 707 ms | 2,003 ms | 52 KB |
| 9 | 36 ms | 2,022 ms | 100 KB |

## The design, tried

A working model of the plan's design was written outside squared, 570 lines
over its messaging module, with 160 lines of tests. It passes them, and passes
them again under the thread and the address sanitizers. When the lock among
models was taken out of an earlier version on purpose, the thread sanitizer
reported it, so the test can see such a fault.

What the tests showed:

- The same three models and the same scene give the same result as three
  threads, as one Composite, and with no threads at all. No address changed.
- 40,000 telegrams from three models and the stage arrive with none lost.
- A model that sleeps holds up only itself.
- A second taker of a command is refused. A send to no one says so.
- An address given up by one model can be taken by another while both run.
- A dropped job returns at once and its answer is never told. An answer of
  100,000 bytes arrives whole.
- A model with one helper of its own gets its jobs' answers in the order it
  asked.

Sizes: a telegraph is 24 bytes, because the rings belong to the harness. A
harness is 55 KB with today's ring sizes. The dispatcher is 9.5 KB.

Not tried: Android itself, lists and snapshots between several threads,
models that go on while the App is stopped, jobs kept in order by a name, and
a widget that takes a name.

## What squared should take, and avoid

| Take | Avoid |
|---|---|
| A shared directory that senders read (Elixir, Pekko) | Every telegram through one thread (D-Bus) |
| A second queue for urgent telegrams (Akka) | One queue sorted by priority |
| A thread that is named and stated (ROS 2) | A pool that decides, and starves when work blocks |
| The loop owned by squared, with a way to own it (Erlang) | A subclass and a virtual loop as the only way (early Qt) |
| Typed names and tags that the Console can show | Names as loose text that fail in silence (Godot) |
| Work tied to who asked, its answer handed over whole | Threads that a screen starts and joins |
