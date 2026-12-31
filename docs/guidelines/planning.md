# How work is researched and planned

Status: rule (2026-12-17). Every piece of work on the squared system, the
SDK, the framework and the development and debugging tools (squared, sqIDE,
sqterm, sqgui, sqedit, sqmake, sqcart, sqdrive, sqgame, squared-pg), starts
with research and a written plan. Nothing is built from a plan that is
still marked draft.

Jesse, 2026-12-17:

> as a rule for now on we need to do detailed research and create a
> detailed plan for all future work.

Why: the Code editor shipped buggy and slow, the GUI editor was built before
anyone had pinned down what it should be, and sqgame was started without a
spec or an end goal. Each of those cost more to fix than the research would
have cost.

## The four steps

### 1. The vision

A plan opens with Jesse's vision for the tool, app or plugin, in his own
words where he has given them, with the date.

Where his words do not cover it, the vision is drafted from what he has
said and done and marked **Draft vision, for Jesse to confirm**. A plan
with a draft vision is itself a draft: research can go ahead, building
cannot.

### 2. Research

Look at the tools and applications that already do what we are trying to
do, even when they are not exactly like ours. For each one:

- **How it works**, read from its source where the source is open
  (file paths and commits), and from its documentation otherwise.
- **What users and developers say about it**: praise and complaints,
  from issue trackers, proposals, forums and reviews, with links.
- **What squared should take, and what to avoid.**

Then describe what squared and its apps do today, with `file:line`
references, and where they fall short of the tools studied.

Rules for research:

- Every claim about another tool carries its source (a URL, or a path and
  commit in its repository).
- Say what could not be read: a host that is blocked, a page that did not
  load. Jesse allows research sites when given the exact host name
  (for example `docs.godotengine.org`).
- Third-party code is read, never copied in and never run. squared takes no
  third-party repositories (see [developer.md](developer.md)).
- Keep findings and opinions apart: what a tool does, what people say about
  it, and what we conclude are separate sentences.

### 3. The end goal

What the finished tool must have, written as features:

- **Must**: without it the tool does not do its job.
- **Should**: expected by people who use tools like it.
- **Could**: worth doing later.
- **Extension options**: what a plugin, a recipe or a data file could add,
  through squared's standard extension facilities (the extension plan in
  [../plans/extensions.md](../plans/extensions.md)) rather than a hook made
  for one case.

Each feature is checked against the priorities, in order: RAM, speed,
developer ergonomics, extensibility.

### 4. The plan

Jesse's format: **sprints and tasks**. A sprint is a hard feature. A task
is self-explanatory.

Each sprint says:

- what it delivers, in a sentence a user would understand;
- which repositories it touches, squared first when an invariant moves
  into the framework;
- how we know it is done: the tests, and the measurements (time, memory,
  latency on the phone) with a target;
- what it waits on (a question for Jesse, another sprint).

The questions whose answers change the design come at the end of the plan.
Questions that do not change the design are not asked.

## Where the documents go

Research and plans live in the docs folder of the repository they concern.
squared and sqIDE may need several.

| Repository | Research | Plans |
|---|---|---|
| squared | `docs/design/research/` | `docs/plans/` |
| sqIDE (hand-written docs live in `sq_app/docs/`) | `sq_app/docs/research/` | `sq_app/docs/plans/` |
| every other repository | `docs/research/` | `docs/plans/` |

A plan names its research documents, and a research document names the
plan it feeds. When a sprint is done, its plan says so, with the pull
requests and what was measured.

## Index of research and plans (2026-12-17)

The squared system's own draft vision is in [../plans/README.md](../plans/README.md).

| Topic | Research | Plan |
|---|---|---|
| squared's GUI components today | [gui-components-today.md](../design/research/gui-components-today.md) | [gui-components.md](../plans/gui-components.md) |
| Extension facilities | [extensions.md](../design/research/extensions.md) | [extensions.md](../plans/extensions.md) |
| Native libraries in plugins, offline use, trust | [native-plugins.md](../design/research/native-plugins.md) | [extensions.md](../plans/extensions.md) |
| sqIDE's code editor | sqIDE `sq_app/docs/research/code-editor.md` | sqIDE `sq_app/docs/plans/code-editor.md` |
| The GUI editor | sqgui `docs/research/gui-editor.md` | sqgui `docs/plans/gui-editor.md` |
| sqgame | sqgame `docs/research/sqgame.md` | sqgame `docs/plans/sqgame.md` |
| squared's widgets on Vulkan, render targets, texture view | [vulkan-drawing.md](../design/research/vulkan-drawing.md) | [vulkan-drawing.md](../plans/vulkan-drawing.md) |
| ZII, arenas, plain data; zero warnings (Jesse's note: [zii-note.md](../design/research/zii-note.md)) | [zii.md](../design/research/zii.md), [warnings-audit.md](../design/research/warnings-audit.md) | [zii-and-warnings.md](../plans/zii-and-warnings.md) |
| Frame arenas, frame budgets, handles (Jesse, 2026-12-28: answer the questions, log them) | [frame-memory.md](../design/research/frame-memory.md) | [frame-memory.md](../plans/frame-memory.md), decisions in [frame-memory-decisions.md](../plans/frame-memory-decisions.md) |
| One search bar, one file widget, widgets that stay put | [search-and-files.md](../design/research/search-and-files.md) | [search-and-files.md](../plans/search-and-files.md) |
| Test gaps: asserts, sanitizers, the app on an emulator; pictures of screens and X11 | [test-gaps.md](../design/research/test-gaps.md) | [test-gaps.md](../plans/test-gaps.md) |
| Models on several threads, one dispatcher, a workbench; the apps' own threads | [model-threads.md](../design/research/model-threads.md), [background-work.md](../design/research/background-work.md) | [model-threads.md](../plans/model-threads.md), decisions in [model-threads-decisions.md](../plans/model-threads-decisions.md) |
| OpenPGP: what gpg, Sequoia and RNP do, what people say of them, what git asks | [openpgp.md](../design/research/openpgp.md) | [openpgp.md](../plans/openpgp.md) |
