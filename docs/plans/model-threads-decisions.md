# Decision log: models on several threads, one dispatcher

For [model-threads.md](model-threads.md). Jesse, 2026-12-30, 11:26 AM:
"Develop research and design questions, bounded to the problem and answer
them one by one. Log the discussion in squared's docs. Then build it."

Three parts: what Jesse has settled, what the code or a measurement
answered, and what is his to answer, one question at a time. Nothing is built
before the questions a sprint waits on are answered. Priorities, in order:
RAM, speed, developer ergonomics, extensibility.

**Where it stands (2026-12-31):** all six are answered, and two things came
with the answers: requests for a service (part 4) and the notification that
every app gets from squared (part 5). Sprints 1, 2, 4 and 5 are built and ran on
his phone. Sprint 3, sqIDE's move, is built (part 6) and waits for his phone.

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

**Pick: 1.** **His answer** (2:00 PM): "squared, optional loop". So option 1.

### 3. How many jobs does the workbench do at once?

1. **Four, and an app can set it.** Behind a 2 second clone and a queue, a
   `git status` answered after 0.7 s. 52 KB while busy, none when idle.
2. **One.** The plainest. The same `git status` waited 4.4 s. 20 KB.

**Pick: 1.** **His answer** (2:01 PM): "Four, app can change it". So option 1.

### 4. Can a command go to a widget?

He said: "They can send things to specific screens, or widgets by address",
and "nor do they really need to know much about the gui". The two pull apart.

1. **To a screen or widget that takes a name,** as a model does.
2. **To any widget in a layout, by its path.** Nothing to declare, and a
   renamed widget breaks a model without a word.
3. **To screens only.**

**Pick: 1.** **His answer** (2:11 PM): "I like one. To be clear my idea is to
have the dispatcher know about named widgets. The stage gets a telegraph and
can talk to the dispatcher and any number of models can each have their own
telegraph and talk to the dispatcher." So option 1. The same message brought
the idea in part 4.

### 5. Who may block or reroute while the app runs?

1. **The app's own code and the Console.** Never a plugin, and never the words
   that pause or end the app.
2. **Anyone.**

**Pick: 1.** **His answer** (2:15 PM): "App and Console only". So option 1.

### 6. After `app stop`, do the models go on?

He said the Console can "even run while the app is down. The same should be
true of moat or all the models."

1. **Yes, until `models stop`.**
2. **Only those that say so.** Less kept in memory, and one more thing to
   know.

**Pick: 1.** **His answer** (2:19 PM): "We go with one, but provide 2 as an
expert escape hatch. With the provision that a persist notification, like the
one for sqterm and sqide exists as long as the default is active. When the
expert escape hatch is used the notification can be as well. That way a user
that has closed the window can still kill the models without having to open
the app."

So models go on by default, with a notification that can end them. An app may
choose that a model ends with the app instead, and then the notification is
its choice too. What happens when there can be no notification is part 5.

## Part 4. New: asking for a service, not an address

Jesse, 2026-12-31, 2:11 PM: "I was thinking that not only addresses can be
used, but we use android intent model as well. A widget, screen, pane,
dialog, wizard, or other model can registered an available service or
resource. Then say for example a model asks for a filesystem open resource.
Anything that provides that resource answers. With most specific service to
request answering. All the way to a default sevice which is an squared error
dialog. [...] Dont just agree with me."

What Claude answered, and he took ("Yes, add it", 2:14 PM):

- **A request** says what to do and with what kind: `file_open`, `.sq`.
- **One provider answers.** An exact kind beats a general one. Two that match
  equally are not allowed, and the second is refused as it registers.
  "Anything that provides that resource answers" and "most specific" pull
  apart, since two answers would be two file dialogs. So: the most specific.
- **squared provides the common ones.** Its file dialog is the first.
- **No provider:** the sender is told `nobody`. When a person's own tap began
  the request, the stage also shows a plain pane: the exact error in red, a
  hint, gone at any press. An error dialog is not a provider, because it
  cannot hand back a file, and a model would wait for ever.
- **A plugin may provide what no one else does,** and never replace one that is
  there. Android refuses this kind of request for services, because an app
  cannot know who will answer
  ([intents](https://developer.android.com/guide/components/intents-filters)).

An address is for when you know who. A request is for when you know what.

**Measured** (build machine, in a table of 256 with 120 names and 32
providers): 16 bytes of the table for each provider, in a table that is there
anyway. Finding one takes 6 ns for an exact kind, 8 when only the general one
fits and 11 when there is none. An address takes 2.

## Part 5. The notification is squared's work, not the app's

Claude's suggestion after question 6: no notification, no models running on.
Jesse, 2:25 PM: "yes, but i dont want it to silently fail on an end user. When
the app first opens it should check for any permissions it requires and prompt
the end user to grant it, and warn end users if the notification is required
for operation. The notification is a dexgen issue, which should be more or
less solved for all sw android apps. [...] Its a platform issue and ahould be
handled at the platform level. [...] I dont want to burden programmers with a
framework thing."

The version he took ("Yes, build that", 2:27 PM):

1. **Every app has the service.** Nothing to declare. `background = true` in
   `build.lua` stays allowed and changes nothing.
2. **At the first open** squared looks at what the app needs. If its models go
   on in the background it says why in one line, then Android asks.
3. **On a no,** it warns that work stops when the app is closed, with a button
   to Android's settings for the app. Turned off later: the warning, once.
4. **The programmer writes nothing for this.** A permission of the app's own is
   one line each.
5. **Only what is required is asked at the first open.** A camera is asked for
   when it is first used.
6. **A no never locks anyone out.** The app runs, and its models end with it.

What Android says about it, looked up 2026-12-31:

- **How often it may ask depends on the SDK the app targets.** For 33 and
  later, a second Deny ends it ("don't ask again",
  [requesting](https://developer.android.com/training/permissions/requesting)).
  For 32 and earlier, one "Don't allow" does, until the app is installed again
  ([notifications](https://developer.android.com/develop/ui/compose/notifications/notification-permission)).
  squared's apps target 28, so **they get one question, not two.**
- **At 28 the app cannot ask by itself.** Android asks when the app makes its
  first notification channel. So squared shows its line first, and makes the
  channel when that line is answered.
- **Without the permission the service still runs.** Its notification is hidden,
  and Android 13's own list of running apps shows it, with a Stop
  ([task manager](https://source.android.com/docs/core/display/task-manager)).
  The rule here is stricter: hidden counts as none.
- **The service's type** has to be in the manifest only for apps that target 34
  or later. The build writes `specialUse` already, which has no time limit
  ([types](https://developer.android.com/about/versions/14/changes/fgs-types-required)).
- **Exit works with the window closed today.** With no activity left it stops the
  service and ends the process (`android/app/background.cpp`, `exit`). The
  models save when the app leaves the screen, not at that moment, so Sprint 5
  has them save first.

## Part 6. sqIDE moves over (Sprint 3), chosen while building it

Jesse, 2026-12-31, 8:41 PM: "ok start." His standing brief is that design
choices are made and logged here, not asked.

1. **Which models.** Two: sqIDE's own work, one `Composite` of eight parts
   (Workspaces, Runner, Editor, Git, Refactors, PluginCalls, Play, Servers), and
   the terminal on a thread of its own. A model for each part would have been
   nine threads that sleep: what takes long is a job now, and a job takes a
   helper's thread and not the model's.
2. **The terminal apart.** It is what has to go on whatever else happens, and
   what makes most telegrams. Measured on a PC: one thread more, 0.2 to 0.4 MB
   of private memory, 55 KB of heap.
3. **Parcels** (squared 1.87.0). A plan of edits, a started clangd, a git
   answer of any size had no way from a model to a screen: a telegram's text
   stops at 2 KB and a snapshot keeps the newest only. Three ways were looked
   at: bigger rings (RAM for every model, always), a text handle to fetch the
   rest by (two trips, and text only), or a whole object moved. The third is one
   allocation for an answer, and nothing for who sends none.
4. **A parcel waits for its taker**, 32 of a name. Android makes the window
   again at a turn of the phone; an answer that comes just then was lost
   before. The sender does not have to know.
5. **What must not stop half way** uses `finish`: a git commit, a refactor
   being written, a workspace exploded, created, exported or removed. A clone,
   a search and a plan may be stopped, and are when asked for again or left.
6. **Order** is by what is written: `in_order( the workspace's path )` for git
   and for a workspace's files, so two workspaces never wait on each other.
7. **The Play window is a model.** It opened only if Home or Code was looking
  . Now a part asks for it and watches the link; screens show what it
   says, by version, and ask nothing each frame.
8. **No exception crosses a job.** The six `catch( ... )` went with the
   threads; what failed is a field of the answer.
9. **The build stops at a thread.** `squared.no_threads` runs over sqIDE's
   sources in its build and in its tests.
10. **sqgame's `Background` stays for now.** It is the engine's, which knows
    nothing of squared and runs without it, and no app starts one: only the
    engine's tests do. When the player saves through it, that is a job
    `in_order`, and the thread goes from the engine then.
11. **Programs start with `vfork`** (squared 1.88.0). Once several threads start
    programs, a forked child can be born holding another thread's lock, for
    good. sqIDE's device test showed it: the emulator's arm64 translator is such
    a lock. The child now uses the app's memory while only the calling thread
    waits, and nothing of the app is copied. sqIDE's Runner, the last app code
    with a `fork` of its own, runs on squared's `PipedProcess`.
12. **What a screen says last stays said.** An answer that came after it (the
    workspace's details, slow on a busy machine) wiped off why the Play window
    did not open. Home keeps the line until a button is pressed or another
    workspace is opened.
