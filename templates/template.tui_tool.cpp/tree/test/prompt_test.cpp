// The frontend drawn and stepped with no terminal:
// sq::tui::Test renders the screen into squared's own
// terminal emulator (sqterm's), and the test reads back
// what a person would see. `sqmake test` runs it.

import command;
import prompt;
import sq.tui;
import std;

namespace
{

int failures = 0;

void
check(
    bool ok,
    std::string_view what,
    std::source_location where
    = std::source_location::current())
{
    if (!ok)
    {
        std::println(
            std::cerr,
            "prompt_test.cpp:{}: {}",
            where.line(),
            what);
        ++failures;
    }
}

/// `keys` typed, as a terminal sends them, into the prompt.
void
type(
    sq::tui::Test &test,
    prompt::State &state,
    const command::Parser &parser,
    std::string_view keys)
{
    for (const sq::tui::Event &event : test.type(keys))
    {
        prompt::step(
            state,
            std::get<sq::tui::Key>(event),
            parser);
    }
    prompt::draw(test.screen(), state);
    test.show();
}

} // namespace

int
main()
{
    const auto parser = command::Parser::make();
    if (!parser.has_value())
    {
        std::println(
            std::cerr,
            "prompt_test: {}",
            parser.error().what());
        return 1;
    }
    sq::tui::Test test(48, 8);
    prompt::State state;

    prompt::draw(test.screen(), state);
    test.show();
    check(
        test.text(2, 0).starts_with(" {{project_name}} "),
        "the title");

    // Part of a command waits for the rest; the whole one
    // is said.
    type(test, state, *parser, "3d");
    check(
        test.text(2, 2).starts_with("keys: 3d"),
        "3d waits");
    type(test, state, *parser, "w");
    check(
        test.text(2, 3).starts_with("erase 3 x w"),
        "3dw is said");
    check(state.keys.empty(), "and the keys start again");

    // Not a command: said, and dropped.
    type(test, state, *parser, "x");
    check(
        test.text(2, 3).starts_with("not a command: x"),
        "x is not one");

    // q on its own quits.
    type(test, state, *parser, "q");
    check(state.quit, "q quits");

    if (failures != 0)
    {
        std::println(
            std::cerr,
            "prompt_test: {} failed",
            failures);
        return 1;
    }
    std::println("prompt_test: ok");
    return 0;
}
