# squared's plans

Plans for the squared system, written as [../guidelines/planning.md](../guidelines/planning.md)
says: Jesse's vision first, then research, an end goal, and sprints and
tasks. A plan marked draft is not built from.

## The squared system (vision confirmed 2026-12-21)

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

Confirmed 2026-12-21: "yes love the vision. We will have to start axeing
third-party repos. Plus the platform layer doesnt count i guess." So the
platform layer (Android's system libraries and headers, the NDK's
native_app_glue, GLES and the like) is not third-party code for this rule.

Third-party code that stays, in Jesse's words: "no replacing clang and
neovim, or lua for now. i draw the line at those. maybe yyjson later? Not
now we have enough to do".

- **Kept:** clang and the LLVM toolchain, neovim, and Lua.
- **Later candidate:** yyjson. Not now.
- The rest of the third-party code is to be removed over time. No audit or
  replacement work starts until Jesse asks for it.

## Plans

| Plan | Where | Status |
|---|---|---|
| GUI components, one behaviour each | [gui-components.md](gui-components.md) | vision confirmed 2026-12-20 |
| Standard extension facilities | [extensions.md](extensions.md) | vision confirmed 2026-12-20; all questions answered |
| Plugin removal, health and safe start | [plugin-removal-health.md](plugin-removal-health.md) | answered 2026-12-23, built 2026-12-24 |
| Text selection, one way in every app | [text-selection.md](text-selection.md) | all questions answered 2026-12-22; built in sq.gui:text_selection |
| Widgets on Vulkan, render targets, texture view | [vulkan-drawing.md](vulkan-drawing.md) | accepted 2026-12-23; Sprints 1 to 3 done, Sprint 3 waits for the phone check |
| Settings as searchable cards | [settings-cards.md](settings-cards.md) (research: [../design/research/settings-screens.md](../design/research/settings-screens.md)) | all 7 questions answered 2026-12-23 (PT); built 2026-12-28, all five sprints; plugins’ cards to come |
| Audit: the API between squared and its apps (lifetimes, screen walks) | [api-audit.md](api-audit.md) | findings and decisions 2026-12-26 (his go); Sprint A building |
| ZII, arenas and zero warnings | [zii-and-warnings.md](zii-and-warnings.md) (research: [zii.md](../design/research/zii.md), [warnings-audit.md](../design/research/warnings-audit.md); Jesse's note: [zii-note.md](../design/research/zii-note.md)) | decided 2026-12-27: field defaults, no allocation a frame, `sq::FunctionRef`; arenas stay research |
| FileDialog: create mode, then Files' cards | [file-dialog-create.md](file-dialog-create.md) | answered 2026-12-23 (sqIDE `files-tab.md`); Sprint B is search-and-files.md's Sprint 2 |
| sqIDE's code editor | sqIDE `sq_app/docs/plans/code-editor.md` | vision confirmed 2026-12-17 |
| The GUI editor | sqgui `docs/plans/gui-editor.md` | vision confirmed 2026-12-20 |
| sqgame and its plugin | sqgame `docs/plans/sqgame.md` | vision confirmed 2026-12-21; rewrite decided |
| One search bar, one file widget, widgets that stay put | [search-and-files.md](search-and-files.md) (research: [../design/research/search-and-files.md](../design/research/search-and-files.md)) | decided 2026-12-28; built 2026-12-28 (squared 329, sqIDE 263) but player's HUD |
| Frame arenas and frame budgets: `sq::Arena`, `sq::scratch()` | [frame-memory.md](frame-memory.md) (research: [../design/research/frame-memory.md](../design/research/frame-memory.md); decisions: [frame-memory-decisions.md](frame-memory-decisions.md)) | decided 2026-12-28 by Claude at Jesse's ask, logged; building |
| Versions every app knows and shows | [versions.md](versions.md) (research: [versions.md](../design/research/versions.md)) | built 2026-12-28 |
| Close the test gaps, then settle the backlog | [test-gaps.md](test-gaps.md) (research: [../design/research/test-gaps.md](../design/research/test-gaps.md)) | approved 2026-12-29; building |
| Models on several threads, one dispatcher, and work off the UI | [model-threads.md](model-threads.md) (research: [model-threads.md](../design/research/model-threads.md), [background-work.md](../design/research/background-work.md); decisions: [model-threads-decisions.md](model-threads-decisions.md)) | settled 2026-12-31, all six questions answered; Sprint 1 building; sqIDE's own threads move with it |
| One kind of callback: `sq::Callback` | [callbacks.md](callbacks.md) | decided 2026-12-30 by Claude at Jesse's ask, logged; built |
| No exceptions: a `Result` for what a file gets wrong, an assert for what we do | [exceptions.md](exceptions.md) | decided 2026-12-30 by Claude at Jesse's ask, logged; built |
| A scroll and a letter typed allocate nothing | [scroll-and-typing.md](scroll-and-typing.md) | decided 2026-12-30 by Claude at Jesse's ask, logged; built |
| Every app the same Settings, and a zoom with no stop | [shared-settings.md](shared-settings.md) | agreed 2027-01-01; built (1.90.0), not yet run on the phone |
| OpenPGP and `sqgpg`: keys, signatures and encrypted files, with everyone else's | [openpgp.md](openpgp.md) (research: [openpgp.md](../design/research/openpgp.md)) | decided 2026-12-30 by Claude, logged; built 2026-12-31, not yet run on the phone |
| A small change rebuilds only the files that use it | [rebuild-size.md](rebuild-size.md) (research: [../design/research/rebuild-size.md](../design/research/rebuild-size.md)) | draft 2027-01-01; question 1 answered (in sqmake), question 2 is with Jesse |
