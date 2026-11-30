# template.sq_tui.cpp

A character-cell program on squared-tui: a frame, a title and an @ that the
arrows (or h j k l) move, drawn by `sq::tui::Terminal` and tested with
`sq::tui::Test`. squared-core (sq.term, sq.keys) is the installed SDK's, or
a `squared/` folder of the workspace's own.

It is written against `package.squared-tui` (its `requires.packages`), which
sqpg adds with it, and says so (D-082); the workspace's README lists it.

```sh
sqpg new NAME --template template.sq_tui.cpp
```

Everything under `tree/` is copied into the workspace; `{{name}}` is
substituted. This file is beside `tree/`, not in it.
