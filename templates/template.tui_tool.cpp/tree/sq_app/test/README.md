# sq_app/test

Drop a `.cpp` here with its own `main` and `sqmake test` builds and runs it,
linked with your modules, sq.tui and sqedit.peg (never your main).
`command_test.cpp` drives the core alone; `prompt_test.cpp` draws the
frontend into `sq::tui::Test`, with no terminal, and reads it back.
