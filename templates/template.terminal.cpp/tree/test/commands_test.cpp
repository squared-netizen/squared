// The commands, run with no terminal: each returns its
// exit status, and a line that is not a command says why.
// `sqmake test` runs it.

import app;
import cli;
import std;

int
main()
{
    int failed = 0;
    const auto check = [&](bool ok, std::string_view what)
    {
        if (!ok)
        {
            std::println(
                std::cerr,
                "commands_test: {}",
                what);
            ++failed;
        }
    };
    const auto run = [](std::string_view line)
    {
        bool done = false;
        return sq::cli::run_command(
            app::commands,
            line,
            &done);
    };
    check(run("echo hello").value_or(-1) == 0, "echo runs");
    check(
        run("words a \"b c\"").value_or(-1) == 0,
        "words takes a quoted word");
    check(
        run("nope").error().code
            == sq::cli::LineErrorCode::no_such_command,
        "an unknown command says so");
    check(
        run("read").error().code
            == sq::cli::LineErrorCode::too_few_words,
        "read needs a path");
    std::println(
        "commands_test: {}",
        failed == 0 ? "ok" : "failed");
    return failed == 0 ? 0 : 1;
}
