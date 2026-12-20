# squared's plans

Plans for the squared system, written as [../guidelines/planning.md](../guidelines/planning.md)
says: Jesse's vision first, then research, an end goal, and sprints and
tasks. A plan marked draft is not built from.

## The squared system (draft vision, for Jesse to confirm)

Jesse, 2026-12-15: "We are working on the squared system, which includes
the sdk, the framework, and development and debugging tools." 2026-12-11:
sqterm is "a handrolled terminal app made from squared. It also acts as
the base on which i build all my other app." Priorities, 2026-12-11: RAM,
speed, developer ergonomics, extensibility.

> squared is a complete, self-written system for building and running
> apps on a phone: a C++23 framework, the SDK that builds with it, and the
> tools to write, edit, build and debug apps, all made from squared itself
> (sqterm, sqIDE, sqgui, sqedit, sqmake, sqcart, sqdrive). It takes no
> third-party repositories, runs in little memory, answers every touch at
> once, and is used the same way everywhere, so knowing one part means
> knowing how the next one works.

## Plans

| Plan | Where | Status |
|---|---|---|
| GUI components, one behaviour each | [gui-components.md](gui-components.md) | vision confirmed 2026-12-20 |
| Standard extension facilities | [extensions.md](extensions.md) | vision confirmed 2026-12-20; all questions answered |
| sqIDE's code editor | sqIDE `sq_app/docs/plans/code-editor.md` | vision confirmed 2026-12-17 |
| The GUI editor | sqgui `docs/plans/gui-editor.md` | vision confirmed 2026-12-20 |
| sqgame and its plugin | sqgame `docs/plans/sqgame.md` | revised vision of 2026-12-17 not yet confirmed; rewrite decided |
