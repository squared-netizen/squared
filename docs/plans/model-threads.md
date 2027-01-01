# Plan: models on several threads, one dispatcher

Status: **settled 2026-12-31, building.** Every answer, with the discussion, is
in [model-threads-decisions.md](model-threads-decisions.md). Research and measurements:
[../design/research/model-threads.md](../design/research/model-threads.md) and
[../design/research/background-work.md](../design/research/background-work.md).
It also covers sqIDE's own threads, which wait for it.

## 1. The vision, in Jesse's words

2026-12-30, 8:56 AM:

> We need a better abstraction. What about composite, is there a way to
> change that abstraction to allow each model to have its own thread? A
> device has only so many threads and it would be nice to be able to
> explicitly take advantage of them. The entire point of squared sdk is to
> provide the tools to take advantage of oft ignored facilities and to hide
> unnecessary complication. The ability for a programmer to use squared and
> relatively easily launch models on multiple threads would be huge. Make it
> a research project. If we can do multiple models per thread as well that
> would be nice.

11:09 AM:

> I was thinking that we upgrade the telegraph to a telegraph_Dispatcher.
> and have each model get its own telegraph, registered with the dispatcher.
> With the stage getting its own telegraph by default and being pre
> registered. That way models dont need to know about eachother, nor do they
> really need to know much about the gui. They can send things to specific
> screens, or widgets by address, or to groups or classes of recipients. The
> dispatcher handles the final destination.
>
> The threading model should be straightforward to use. Maybe a driver
> object, like a model harness, that handles all the threading issues. The
> programmer simply needs to subclass the harness and implement the
> main_loop method? Just an idea the vtbl and lookup might be too slow for a
> main loop. Something along those lines. The harness is where the users code
> talks to the telegraph. The telegraph handles msg to the dispatcher and the
> dispatcher decides where things go from there. the dispatcher can also give
> telegraphs directory info. A map or table of addresses, each with tags, or
> some grouping or classification system. So a model can ask the dispatcher
> from the directory and search for appropriate recipients. This would allow
> programmers to dynamically change addresses based on program logic. Other
> meta msg can be sent to the dispatcher directly. Kind of how USSD codes
> work. And for things the need speed like neovims magisk protocol we can add
> an express line. Express line msgs or messages with these tags, hownever we
> do it, always get priority. And meta codes can be used to change the way
> the dispatcher functions. For example we could tell the dispatcher to not
> allow some msgs, or to change priority tags, or prioritize some tags over
> others going forward, dump data, logntraffic, etc.
>
> Regardless the user or programmer should only need to deal with a
> reasonably small interface to the threading harness, with no manual
> threading code required, but maybe possible through a expert escape hatch.
> The same with the dispatcher. Each workspace should set one up wired to a
> stage. the ui thread should be reserved by default, but a headless mode
> should be available. The application should have a thread, and the
> dispatcher needs a thread. At least three 3 threads by default. With most
> squared apps getting four 4 to account for sqterm being built in.
>
> Maybe we can tie this into the console setup. Where the console can run
> first before the app and even run while the app is down. The same should be
> true of moat or all the models.

### Settled since

| What | His words |
|---|---|
| One dispatcher for a running app. sqIDE is one app, and an open workspace is a group of addresses in it | "only one dispatcher" |
| One harness, one thread, one model. A Composite counts as one model | "Each model gets one harness, and one thread, even when multiple models share a thread with composite. That way we can group like activities or not." |
| A workbench comes with squared | "We should probably design a workbench model and give it its own harness by default. Make it a common a place to dump long running processes." |
| A harness may run more threads, as the escape hatch. The workbench is its first user | "Maybe the default is one thread per model, but the expert escape hatch allows one to do something else. Like what we are doing with workbench?" |
| Only a model's main thread touches its data and its telegraph. Extra threads take a job and hand back a result | "I really like your addition. Good job. After gpg utility is added to sqterms repo as a bundle get started on this." |
| The dispatcher has no thread of its own. Senders look the address up in its table | "No thread" (2026-12-31) |
| squared writes the loop, and a model may bring its own | "squared, optional loop" (2026-12-31) |
| The workbench does four jobs at once | "Four, app can change it" (2026-12-31) |
| A named screen or widget takes commands, as a model does | "I like one" (2026-12-31) |
| A service can be asked for by what it does | "Yes, add it" (2026-12-31) |
| Only the app's code and the Console may block or reroute | "App and Console only" (2026-12-31) |
| Models go on after the app is closed, with a notification that can end them. Ending with the app is the expert's choice | "We go with one, but provide 2 as an expert escape hatch" (2026-12-31) |
| The notification and its permission are squared's work, in every app | "I dont want to burden programmers with a framework thing" (2026-12-31) |
| sqgame: what belongs together shares a thread, the rest splits off, by the phone's cores | "the pc and its reality bubble should NEVER wait on a background system"; "i like the core count idea if its works." (2026-12-22) |

## 2. Each idea, answered

Judged by RAM first, then speed.

| # | His idea | Answer | Why |
|---|---|---|---|
| 1 | "upgrade the telegraph to a telegraph_Dispatcher" | **Keep** | It owns the directory, the rules and the harnesses. One for each app, about 10 KB |
| 2 | "each model get its own telegraph, registered with the dispatcher" | **Keep** | The telegraph is the model's end, 24 bytes. The rings belong to the harness, so a Composite's parts share one set |
| 3 | "the stage getting its own telegraph by default and being pre registered" | **Keep** | The stage is station 0 from the first line of `squared_main` |
| 4 | "models dont need to know about eachother" | **Keep** | They share keys and nothing else. A model says a fact, and whoever hears it hears it |
| 5 | "send things to specific screens, or widgets by address" | **Change a little** | A screen or a widget takes a name just as a model does, while it is shown. Commands go to it that way. Values still go the way they do today, stated once and bound by any widget, or models would have to know the GUI after all (see 3.6) |
| 6 | "or to groups or classes of recipients" | **Keep** | By typed tags. One send, handed to each |
| 7 | "ask the dispatcher from the directory and search for appropriate recipients" | **Keep** | A search is 0.1 to 1 µs. A tag is a typed constant, not loose text |
| 8 | "dynamically change addresses based on program logic" | **Keep** | `take` and `drop` while running. A name has one taker at a time, and a second is refused |
| 9 | "Other meta msg can be sent to the dispatcher directly. Kind of how USSD codes work" | **Keep** | Named calls in C++, the same words typed in the Console. Codes to remember would be a surprise |
| 10 | "an express line ... always get priority" | **Keep** | A second, small queue looked at first. 0.2 µs in place of 4 ms behind a busy one, for about 1 KB each way |
| 11 | "for things the need speed like neovims" protocol | **Change** | Neovim's messages do not go through the Telegraph today, so an express line would not touch them. After a key, Code draws every frame for half a second to catch the answer, then four a second for as long as it is open, so an answer that comes late can wait 0.25 s. Neovim's client becomes a model that sleeps on the pipe, publishes the grid whole and wakes the UI |
| 12 | "tell the dispatcher to not allow some msgs, or to change priority tags ... dump data, logntraffic" | **Keep** | Four bits beside the address, so a send pays nothing for them. The words that end or pause an app cannot be blocked |
| 13 | "a model harness, that handles all the threading issues" | **Keep** | It holds the thread, the rings, the sleep and the turns |
| 14 | "subclass the harness and implement the main_loop method?" | **Change** | A model stays a plain struct with a few functions, as today. `main_loop` is there for the model that needs one. His worry about the vtable does not hold up: 2.02 ns against 1.97, once a turn. The better reason is that a loop everyone writes is one everyone can get wrong: how to sleep, how to end |
| 15 | "no manual threading code required, but maybe possible through a expert escape hatch" | **Keep** | `helpers` in the model's settings |
| 16 | "the dispatcher needs a thread" | **Too costly for what it gains** | An ask and its answer take twice as long, 61 µs for 29, and it costs 35 KB or more. What it would give is one place that sees every telegram in one order. **Settled 2026-12-31:** "No thread" |
| 17 | "the ui thread should be reserved by default, but a headless mode should be available" | **Keep** | With no stage: tools and tests. Also a way with no threads at all, so a test gives the same result every time |
| 18 | "At least three 3 threads by default. With most squared apps getting four" | **Change** | Two by default (UI and app), three with the terminal, and up to four more only while the workbench has work. It follows from 16 |
| 19 | "Each workspace should set one up wired to a stage" | **Keep** | What squared-pg makes has it from the first build. `App` holds it, so there is nothing to write |
| 20 | "the console can run first before the app and even run while the app is down. The same should be true of moat or all the models" | **Keep, with a limit** | The Console does this today. Models can too, since they would belong to the process and not to the App. When Android ends the process, or it crashes, everything in it ends |

### Where the words could be read two ways

- **"modules"** (8:56 AM) is read as models.
- **"neovims magisk protocol"** is read as MessagePack-RPC.
- **"explicitly take advantage of them"** and **"hide unnecessary
  complication"** pull apart. Read as: the programmer says which models get a
  thread, and squared hides everything after that.
- **"models dont need to know about eachother, nor ... the gui"** and **"send
  things to specific screens, or widgets"** pull apart too. Read as in 5.
- **"the app is down"** could be its window closed, the app stopped, or its
  process ended. The first two can work. The third cannot.
- **12 threads.** Early on 12 were counted, 3 plus 9 others. His phone has 8
  cores (the October refactor plan, 7b.1). More threads than cores is fine
  when most sleep, which ours do. It gains nothing when all compute.

## 3. How it is used

### 3.1 Launching

```cpp
void squared_main( sq::App &app )
{
    app.launch<Terminal>( places );                       // a thread
    app.launch<sq::messaging::Composite<Workspaces, Runner, Git>>(   // one more
        places, places, places );                         // for each part
}
```

That is all of it. Moving `Git` to a thread of its own is one line, and
nothing that talks to it changes:

```cpp
    app.launch<sq::messaging::Composite<Workspaces, Runner>>( places, places );
    app.launch<Git>( places );
```

`app.run<Model>( ... )` keeps working and means one `launch`.

### 3.2 A model

```cpp
struct Git
{
    // Orders, with one taker, then facts, for anyone.
    static constexpr auto takes = sq::messaging::names_of( git_refresh, git_commit );
    static constexpr auto hears = sq::messaging::names_of( workspace_opened );
    static constexpr auto tags = sq::tags( tag::tools );

    void receive( sq::Telegraph &t, const sq::Received &r );
};
```

- An order (`do`, `set`) has **one** taker. A second is refused: when
  compiling inside one Composite, at launch between two.
- A fact (`event`, `state`) goes to the stage and to every model that hears it.
- A send answers `sent`, `full`, `nobody` or `blocked`. A send to no one is
  counted and shows in the Console.
- A model never waits for another model. A full queue says `full` at once, so
  two models cannot hold each other up.

### 3.3 A loop of one's own

```cpp
struct Emulator
{
    void main_loop( sq::Telegraph &t )
    {
        while( const auto r = t.next() ) { // asleep until one; ends on quit
            step( *r );
        }
    }
};
```

A model with a `main_loop` cannot be a Composite's part, since a thread has
one loop.

### 3.4 Long work: the workbench

```cpp
struct Workspaces
{
    sq::messaging::Job looking;

    void look( sq::Telegraph &t )
    {
        looking = t.work(
            *this,
            []( std::stop_token stop ) { return find_workspaces( stop ); },
            []( Workspaces &me, sq::Telegraph &t, Found found ) {
                me.show( t, found );
            } );
    }
};
```

- The first function runs on the workbench, the second back on the model's
  thread. No lock, no flag, no frame drawn to look.
- `Job` is 24 bytes. Dropping it, or giving it a new one, asks the work to stop
  and returns at once. The answer is then never told.
- `t.work( ..., sq::messaging::finish )` lets it end by itself, for work that
  must not stop half way, like applying a refactor. There is no `Job` then:
  nothing stops it, and its answer is always told.
- `t.work( ..., sq::messaging::in_order( "git" ) )` keeps jobs with that name one after
  another.
- The answer is handed over whole. No 2 KB limit, no JSON.
- The workbench has no thread while it has no work.

**The rule that goes with it:** a model asks for work, never a screen. A
screen comes and goes with Android's window, and the model stays.

### 3.5 The escape hatch

```cpp
struct Saver
{
    static constexpr sq::HarnessSettings harness{ .helpers = 1, .ring = 64 };
};
```

`helpers` gives a model threads of its own for its `t.work`. They get a job
and hand back a result, and never see the model or its telegraph. The
workbench is squared's own model with `helpers = 4`. The same settings hold
the ring sizes, so a small model costs 39 KB and not 87.

### 3.6 Screens, widgets, groups

```cpp
// In a widget, while it is shown. The same words a model uses.
flash_ = stage.take( code_flash, [this]( std::string_view text ) { flash( text ); } );

// In any model.
t.do_( code_flash, "saved" );         // nobody, when it is not shown
t.to_all( tag::caches, trim_memory ); // everyone with the tag
t.find( tag::tools );                 // the directory
t.take( git_refresh );                // while running
t.drop( git_refresh );
```

A model that wants to **show** something states it, and any widget may be
bound to it, as today. Such a value is kept, so a screen opened later has it.
A command to a widget that is not there is lost, and says so. So values are
stated, and commands are for what only matters now.

### 3.7 Asking for a service

For when a model knows what it wants done and not who does it:

```cpp
// Who can: a model, or a screen or widget while it is shown.
static constexpr auto provides = sq::messaging::services( file_open.kind( ".sq" ) );

// Who asks.
t.request( file_open, ".sq", folder );   // nobody, when no one provides it
```

One provider answers: the exact kind before the general one. A second for the
same kind is refused. squared provides the common ones, its file dialog
first. The answer is an event, as for any `do`. When a person's tap began it
and no one provides it, the stage shows a pane that says so.

### 3.8 Talking to the dispatcher

```cpp
app.dispatcher().express( code_input );
app.dispatcher().block( debug_noise );
app.dispatcher().log( tag::tools );
```

The Console takes the same words: `dispatcher express code.input`,
`dispatcher find tools`, `dispatcher dump`. An express telegram passes normal
ones sent before it, so it is for keys and stops, not for a stream. After 16
in a row a normal one gets its turn.

### 3.9 While the app is down

| What happened | The Console | The models |
|---|---|---|
| Before the app starts | runs | those launched so far run |
| The window is closed or remade | runs again with the window | run on, while the notification shows |
| Exit in the notification | gone | save, then end |
| `app stop` | runs | run on. What they state is kept for the next stage, and events go to no one at once |
| Android ends the process, or it crashes | gone | gone |

squared shows the notification by itself, asks for the permission at the first
open, and says so when it cannot: then models end with the app. A model that
should end with the app in any case says it once:

```cpp
static constexpr sq::HarnessSettings harness{ .ends_with_app = true };
```

`launch` for a model that is already running hands back the running one, so
`squared_main` reads the same at every start.

## 4. The end goal

**Must**

- One dispatcher and its directory. A telegraph for each model and the stage.
- `launch` for one model or a Composite, a thread each.
- Orders with one taker, facts with any number of hearers, models to models.
- The workbench, `Job`, and the rule that a model asks.
- One mechanism for sqIDE's ten places. `std::thread` in an app fails a check.
- With no threads at all, for tests.
- Every app that uses `run` today builds unchanged.

**Should**

- Tags, `find`, `to_all`, `take` and `drop` while running.
- The express line. `block`, `log` and `dump`, in C++ and in the Console.
- Requests for a service, by what it does and its kind.
- The notification and its permission handled by squared, in every app.
- Names taken by screens and widgets while shown.
- Models that go on while the app is stopped. Headless apps.
- Ring sizes for each harness. A saved state file for each model.
- A debug check that a `state` has one model that says it.
- Lower priority for harnesses in the background.

**Could**

- squared's own reader threads (`JsonStream`, `NvimClient`, `MappedText`)
  as models that sleep on their pipes.
- A telegraph over a socket, so a model in another process has an address
  here. sqIDE's play window already talks this way by hand.

**Extension options**

- A plugin's model gets an address and tags like any other, through
  squared's extension facilities ([extensions.md](extensions.md)).

**Not planned:** a pool that decides where models run, and a name looked up
as loose text.

## 5. What it is for, checked

### sqIDE's ten places and seven faults

Places as numbered in
[background-work.md](../design/research/background-work.md).

| Place | Becomes |
|---|---|
| 1 clangd's start, 2 a plugin's command, 3 plugin health, 4 recipes, 8 what a plugin does | a job asked by the model's part for it |
| 5 a refactor's plan | a job that can be stopped. Its answer is told once |
| 6 applying it | a job with `sq::finish` |
| 7 Git | jobs `in_order`, by repository |
| 9 ending the game | a job. The UI hears when it has ended |
| 10 `square`, `sqpg`, `git clone` | jobs, so the terminal and the build go on |

| Fault | What cures it |
|---|---|
| Everything waits while `square` looks | the job |
| A refactor's sheet opens on every frame | an answer told once |
| Leaving Code freezes for 4 s | a dropped `Job` waits for nothing |
| "git: ..." stays for ever | every ask is queued and answered |
| A plugin's answer is lost with the window | **the rule**: the model asked, so the answer has a home |
| The Play window never opens | **the rule**, the same |
| Stop freezes for 4 s | the job |

The last two would still be there with this built and the rule not followed.
So the rule gets a check of its own: `t.work` exists on a model's telegraph,
not on the stage's.

### sqgame's four groups

`docs/design/06-turns-and-scheduler.md` has the bubble, and three groups
behind it. The bubble is one model and never waits. The others are a
Composite of three on a phone with few cores, or three launches on one with
more, chosen at start. Their results come in as telegrams, between turns, so
"Lands next turn" holds by itself. `Background` and its mutex go away: saving
is a job `in_order`.

### What is lost

Today a name taken twice does not compile. Between two launches that is found
at launch, by an assert that names both. In a Composite it still does not
compile, and every key keeps its type. A test launches the app's models with
no threads, so the mistake cannot get past a build's tests.

### What it costs

| | RAM | Speed |
|---|---|---|
| The dispatcher and its directory | 6 KB, once, and the UI's cache moves into it; built, an app with one model holds 22 KB less than before (1.83.0) | 5 ns more for each send |
| Each more model on a thread | 39 to 87 KB, and 16 KB of the kernel's | the thread sleeps until it is needed |
| A model moved into a Composite | nothing | waits for the parts beside it |
| The workbench, idle, then busy with four | nothing, then 52 KB | a thread starts in 27 µs |

Measured on the build machine.

## 6. Sprints

Each ends with its tests, its docs in `docs/programmer/` and
`docs/developer/`, and a release.

### Sprint 1: the dispatcher and several models

An app can launch more than one model, and they talk by name.
Repos: squared, then squared-pg's templates.

- [x] The measuring program as `sqmake dispatch-bench` (1.83.0), run on
      Jesse's phone 2026-12-31: 76 µs through the dispatcher, 81 with two bare
      rings, so question 1 stays "No thread" (the research's Measured).
- [x] `Dispatcher`: the directory, stations, one shared cache for the UI.
- [x] `Harness`: the thread, its rings, its sleep, sizes for each.
- [x] `App::launch`; `run` on top of it; `takes`, `hears`, model to model.
- [x] `main_loop` and `next`.
- [x] No threads, for tests.
- [x] A saved state file for each launched model, and for each part of a
      Composite, so a part that moves keeps its values.
- [x] `sq::scratch()` for 16 threads, 8 today.

Done when: every app builds and passes unchanged. The same scene gives the
same result as threads, as a Composite and with none. The thread sanitizer is
clean, and reports the lock taken out on purpose. On the phone, an ask and
its answer are within 10% of today's, and an app with one model holds at most
10 KB more.
Waits on: nothing.

### Sprint 2: the workbench

Long work with no thread in sight. Repos: squared.

- [x] `Job`, `t.work`, `finish`, `in_order`, and `helpers`.
- [x] `run_to_end` and `describe_tool` take a `std::stop_token`.
- [x] A check that fails when an app starts a thread itself.

Done when: a dropped job returns in under 1 ms while its program still runs.
A 100 KB answer arrives whole. No thread is left one second after the last
job. Waits on: Sprint 1.

### Sprint 3: sqIDE and the player move over

No app has a thread of its own. Repos: sqIDE, sqgame, sqterm if needed.

- [x] sqIDE's ten places, by the table in section 5.
- [ ] sqgame's `Background`: no app starts one yet, so it moves when the
  player saves ([decisions](model-threads-decisions.md), part 6, 10).
- [x] sqIDE's terminal on a thread of its own, apart from the rest.
- [x] Parcels (squared 1.87.0): a whole object between a model and a screen,
  found missing on the way.

Done when: all of sqIDE's `test/work_test.cpp` passes, where 9 checks failed
(it does, and waits nowhere for more than 100 ms). `grep` finds no
`std::thread` in an app (it finds none). **Left:** on his phone, the terminal goes
on during a `git clone`. Waits on: Sprint 2.

### Sprint 4: the directory and the meta words

Repos: squared.

- [x] Tags, `find`, `to_all`, `take`, `drop`.
- [x] The express line.
- [x] `block`, `allow`, `log`, `quiet`, `dump`, and the Console's words (the
      Android entry has them now: no app had `telegraph` either).
- [x] Names taken by screens and widgets (`Stage::take`).
- [x] Services: `provides`, `request`, the file dialog as the first provider, the
      pane when no one answers, and the Console's list of providers.

Done when: an express telegram behind 200 slow ones is taken next. A send
costs no more with the flags than without. A widget that goes away gives its
name back. Two dialogs never open for one request. A plugin cannot take over a
service that has a provider. Waits on: Sprint 1.

### Sprint 5: models without the app

Repos: squared, its template included. sqterm and sqIDE get it with their
next copy of the template; until then they build and run as they did.

- [x] The dispatcher belongs to the process, and the stage comes and goes.
- [x] `app stop` leaves the models; `models stop` ends them.
- [x] An event with no one to take it never waits. 266 took 1,002 ms; 3,000
      take 0.
- [x] Every app packs the service. `background = true` stays and does nothing.
- [x] squared's own start: the line that says why, Android's question, the
      warning with a button to its settings.
- [ ] A permission of the app's own is one line in `build.lua`. No app has
      one that Android asks for; it waits for the first.
- [x] Models run on while the notification can be seen, and end with the app
      when it cannot. Exit has them save first, with or without a window.
- [x] `ends_with_app`, for a model that should.
- [x] Headless: `Dispatcher::launch`, models with no `App` and no stage.

Done when: on the phone, a shell started before `app stop` is there after
`app start`, with what it printed in between. With the permission refused, the
warning shows and nothing runs after the window closes. Exit with no window
leaves each model's save as it was at that moment. sqterm and sqIDE build
unchanged. The tests do the first three with a stand-in for Android's part;
on a phone they are still to do. Waits on: Sprint 1.

### Sprint 6: squared's own threads

Repos: squared, sqIDE.

- [ ] `JsonStream`, `NvimClient` and `MappedText` sleep on what they read.
- [ ] Code draws no frame to look for an answer.

Done when: Code open and untouched draws 0 frames a second, 4 today, and a key
reaches the screen no later than now on the phone. Waits on: Sprint 3.

## 7. Questions

All six are answered. They are with his answers, and with what came of them,
in [model-threads-decisions.md](model-threads-decisions.md).
