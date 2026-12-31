# Decision log: models on several threads, one dispatcher

For [model-threads.md](model-threads.md). Jesse, 2026-12-30, 11:26 AM:
"Develop research and design questions, bounded to the problem and answer
them one by one. Log the discussion in squared's docs. Then build it."

Three parts: what Jesse has settled, what the code or a measurement
answered, and what is his to answer, one question at a time. Nothing is built
before the questions a sprint waits on are answered. Priorities, in order:
RAM, speed, developer ergonomics, extensibility.

**Where it stands (2026-12-31):** six questions for Jesse, one answered.
On hold since then, while the GPG utility goes first. Question 2 is next.

## Part 1. Settled with Jesse, 2026-12-30

| | What was asked | His answer | What it means |
|---|---|---|---|
| S1 | A dispatcher for the app, or one for each open workspace? | "only one dispatcher" | sqIDE has one. An open workspace is a group of addresses in it |
| S2 | Is a thread's harness a different thing from a model's? | "No same thing. Each model gets one harness, and one thread, even when multiple models share a thread with composite. That way we can group like activities or not." | One harness, one thread, one model. A Composite counts as one model |
| S3 | Where does long work go? | "We should probably design a workbench model and give it its own harness by default. Make it a common a place to dump long running processes." | squared brings a workbench |
| S4 | Is the workbench an exception, if it runs more than one thread? | "Maybe the default is one thread per model, but the expert escape hatch allows one to do something else. Like what we are doing with workbench?" | A harness may run more threads. The workbench is the first to |
| S5 | Then who may touch a model's data? Claude suggested: only its main thread. Extra threads take a job and hand back a result | "I really like your addition. Good job." | That is the rule |

## Part 2. Answered by the code or a measurement

Each can be reopened. The numbers are from the build machine, in
[the research](../design/research/model-threads.md).

### E1. A pool of threads that squared shares out, or a thread for each model?

**A thread for each.** Work that blocks starves a pool, and most of our slow
work waits for another program. squared has three to eight models, not
thousands. A sleeping thread keeps 39 KB with small rings. Reopen if an app
needs more than 16.

### E2. Does an address have to be looked up at run time? Is that slow?

**Yes, and no.** 5 ns among 256 names, in 8 KB. It also gives moving an
address while running, tags and search, which a table fixed at compile time
cannot.

### E3. Where do the rings live, with the telegraph or with the harness?

**With the harness.** A telegraph is then 24 bytes, a Composite's parts share
one set, and a model moved in or out of a Composite keeps its addresses. The
same scene gave the same result on three threads, as one Composite, and with
no threads.

### E4. One queue sorted by priority, or two queues?

**Two.** A sorted queue loses the order of equals or pays to keep it. The
second one is looked at first: 0.2 µs behind 200 slow telegrams, 4,126 in
the same queue.

### E5. May two models take the same order?

**No, but any number may hear a fact.** Two takers would do a thing twice, or
each leave it to the other. The second is refused with both names.

### E6. What if a model's queue is full when another model sends?

**It is told `full` at once.** If a model waited for another, two could wait
for each other. The UI waits for no one today either.

### E7. Is a virtual `main_loop` too slow?

**No.** 2.02 ns against 1.97, once a turn. So speed does not decide question 2.

### E8. Would the express line help Neovim?

**No.** Its messages do not use the Telegraph. They wait for a frame that
happens to come. The cure is a model that sleeps on Neovim's pipe and wakes
the UI.

### E9. Does this cure sqIDE's seven faults?

**Five by the mechanism, two only by a rule:** a model asks for work, never a
screen. The rule is enforced by leaving `t.work` off the stage's telegraph.

### E10. Can a model outlive the app?

**It can outlive the window and `app stop`. It cannot outlive the process.**
When Android ends it, or it crashes, every thread in it ends.

## Part 3. For Jesse, one at a time

### 1. Does the dispatcher have a thread of its own?

He said: "the dispatcher needs a thread."

1. **No.** Each sender looks the address up in the dispatcher's table and
   puts the telegram in the taker's queue. An ask and its answer take 29 µs.
2. **Yes.** Every telegram goes to the dispatcher, which passes it on. 61 µs,
   and 35 KB or more for its stack and rings.

What the app's code looks like is the same in both.
**Pick: 1.** Half the wait and less RAM. What it gives up: with 2 there is one
place that sees every telegram in one order, which makes a log simpler. With
1 each telegram in a log carries its time instead.
**His answer** (2026-12-31, 8:50 AM): "No thread". So option 1. An app then has
two threads by default, UI and app, a third with the terminal, and the
workbench's only while it has work. Reopen if the phone's own measurement, the
first task of Sprint 1, does not show the same.

### 2. Who writes the loop?

He said: "The programmer simply needs to subclass the harness and implement
the main_loop method?"

1. **squared does, and a model may bring its own `main_loop`.** Models stay
   plain structs, as today.
2. **Every model writes `main_loop`.** It shows what happens, and each can
   get sleeping and ending wrong.

**Pick: 1.** **His answer:** not answered yet.

### 3. How many jobs does the workbench do at once?

1. **Four, and an app can set it.** Behind a 2 second clone and a queue, a
   `git status` answered after 0.7 s. 52 KB while busy, none when idle.
2. **One.** The plainest. The same `git status` waited 4.4 s. 20 KB.

**Pick: 1.** **His answer:** not asked yet.

### 4. Can a command go to a widget?

He said: "They can send things to specific screens, or widgets by address",
and "nor do they really need to know much about the gui". The two pull apart.

1. **To a screen or widget that takes a name,** as a model does.
2. **To any widget in a layout, by its path.** Nothing to declare, and a
   renamed widget breaks a model without a word.
3. **To screens only.**

**Pick: 1.** **His answer:** not asked yet.

### 5. Who may block or reroute while the app runs?

1. **The app's own code and the Console.** Never a plugin, and never the words
   that pause or end the app.
2. **Anyone.**

**Pick: 1.** **His answer:** not asked yet.

### 6. After `app stop`, do the models go on?

He said the Console can "even run while the app is down. The same should be
true of moat or all the models."

1. **Yes, until `models stop`.**
2. **Only those that say so.** Less kept in memory, and one more thing to
   know.

**Pick: 1.** **His answer:** not asked yet.
