// The core alone: keys parsed into commands, with no
// terminal and no frontend. `sqmake test` runs it.

import command;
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
            "command_test.cpp:{}: {}",
            where.line(),
            what);
        ++failures;
    }
}

} // namespace

int
main()
{
    const auto parser = command::Parser::make();
    check(parser.has_value(), "the grammar compiles");
    if (!parser.has_value())
    {
        return 1;
    }

    // A motion alone moves; a count repeats it.
    const auto down = parser->parse("j");
    check(
        down && down->operation == command::Operator::none
            && down->motion == 'j' && down->count == 1,
        "j");
    const auto words = parser->parse("12w");
    check(
        words && words->count == 12 && words->motion == 'w',
        "12w");

    // An operator and a motion; counts before and after
    // multiply.
    const auto erase = parser->parse("3dw");
    check(
        erase
            && erase->operation == command::Operator::erase
            && erase->count == 3,
        "3dw");
    const auto both = parser->parse("2d3w");
    check(both && both->count == 6, "2d3w: 2 x 3");

    // An operator twice is its line; two different ones are
    // not a command.
    const auto line = parser->parse("yy");
    check(
        line && line->operation == command::Operator::yank
            && line->motion == 'y',
        "yy");
    check(
        parser->parse("dc").error()
            == command::Problem::invalid,
        "dc");

    // Not yet: more keys may finish it. Never: nothing can.
    for (const std::string_view keys :
         {"", "3", "d", "2d", "2d3"})
    {
        const auto partial = parser->parse(keys);
        check(
            !partial
                && partial.error()
                       == command::Problem::incomplete,
            std::format("'{}' is incomplete", keys));
    }
    for (const std::string_view keys :
         {"x", "0", "dx", "3q", "jj", "99999999999w"})
    {
        const auto wrong = parser->parse(keys);
        check(
            !wrong
                && wrong.error()
                       == command::Problem::invalid,
            std::format("'{}' is invalid", keys));
    }

    if (failures != 0)
    {
        std::println(
            std::cerr,
            "command_test: {} failed",
            failures);
        return 1;
    }
    std::println("command_test: ok");
    return 0;
}
