// kit.cli's test: not shipped. tools/test_templates.lua
// runs it in a template.terminal.cpp workspace, where
// kit.cli is.

import cli;
import std;

namespace
{

int failed = 0;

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
            "cli_test.cpp:{}: {}",
            where.line(),
            what);
        ++failed;
    }
}

std::vector<std::string>
words(std::string_view line)
{
    auto split = sq::cli::split_words(line);
    return split.has_value()
               ? *split
               : std::vector<std::string>{"<error>"};
}

using Strings = std::vector<std::string>;

int
count_words(
    std::span<const std::string> words,
    void *context)
{
    *static_cast<std::size_t *>(context) = words.size();
    return 7;
}

constexpr std::array<sq::cli::Command, 2> table{{
    {"count", "<words>", "count them", 0, 255, count_words},
    {"one", "<word>", "exactly one", 1, 1, count_words},
}};

constexpr std::array<sq::cli::Option, 3> options{{
    {"verbose", 'v', false, "say more"},
    {"out", 'o', true, "write here"},
    {"all", 'a', false, "every one"},
}};

std::string
read(std::initializer_list<std::string_view> args)
{
    const std::vector<std::string_view> list{args};
    auto read = sq::cli::read_options(options, list);
    if (!read.has_value())
    {
        return std::format(
            "error {} at {}",
            read.error().what(),
            read.error().at);
    }
    std::string text;
    for (const sq::cli::Argument &a : *read)
    {
        text += a.option == sq::cli::Argument::word
                    ? std::format("[{}]", a.value)
                    : std::format(
                          "{}={}",
                          options[a.option].name,
                          a.value);
        text += ' ';
    }
    return text;
}

} // namespace

int
main()
{
    // Words.
    check(words("") == Strings{}, "an empty line");
    check(words("   ") == Strings{}, "only spaces");
    check(
        words("a  b\tc") == Strings{"a", "b", "c"},
        "spaces and tabs part words");
    check(
        words(R"(say "a b" 'c d')")
            == Strings{"say", "a b", "c d"},
        "quotes hold spaces");
    check(
        words(R"(x"y z"w)") == Strings{"xy zw"},
        "a quote inside a word");
    check(
        words(R"(a\ b)") == Strings{"a b"},
        "a backslash makes a space plain");
    check(
        words(R"("a \"q\" \\ b")")
            == Strings{R"(a "q" \ b)"},
        "double quotes escape \" and \\");
    check(
        words(R"('a\b')") == Strings{R"(a\b)"},
        "single quotes keep a backslash");
    check(
        words(R"(é "ü ß")") == Strings{"é", "ü ß"},
        "UTF-8 words");
    {
        auto open = sq::cli::split_words(R"(say "open)");
        check(
            !open.has_value()
                && open.error().code
                       == sq::cli::LineErrorCode::
                           unclosed_quote
                && open.error().at == 4,
            "an unclosed quote, at its byte");
        auto back = sq::cli::split_words(R"(a \)");
        check(
            !back.has_value()
                && back.error().code
                       == sq::cli::LineErrorCode::
                           trailing_backslash
                && back.error().at == 2,
            "a backslash at the end");
    }

    // Commands.
    {
        std::size_t seen = 0;
        auto ran = sq::cli::run_command(
            table,
            "count a 'b c' d",
            &seen);
        check(
            ran.has_value() && *ran == 7 && seen == 3,
            "a command runs with its words");
        check(
            sq::cli::run_command(table, "one", &seen)
                    .error()
                    .code
                == sq::cli::LineErrorCode::too_few_words,
            "too few words");
        check(
            sq::cli::run_command(table, "one a b", &seen)
                    .error()
                    .code
                == sq::cli::LineErrorCode::too_many_words,
            "too many words");
        check(
            sq::cli::run_command(table, "two", &seen)
                    .error()
                    .code
                == sq::cli::LineErrorCode::no_such_command,
            "no such command");
        check(
            sq::cli::run_command(table, "  ", &seen)
                    .error()
                    .code
                == sq::cli::LineErrorCode::empty,
            "an empty line");
    }

    // Options.
    check(
        read({"-v", "x", "--out=f", "y"})
            == "verbose= [x] out=f [y] ",
        "a flag, a word, --name=value");
    check(read({"--out", "f"}) == "out=f ", "--name value");
    check(
        read({"-va", "-ofile"})
            == "verbose= all= out=file ",
        "letters together, -oVALUE");
    check(read({"-o", "f"}) == "out=f ", "-o VALUE");
    check(read({"--", "-v"}) == "[-v] ", "-- ends options");
    check(read({"-"}) == "[-] ", "- alone is a word");
    check(
        read({"x", "--nope"})
            == "error no such option at 1",
        "an unknown option, at its argument");
    check(
        read({"--verbose=1"})
            == "error the option takes no value at 0",
        "a flag given a value");
    check(
        read({"--out"})
            == "error the option needs a value at 0",
        "a value missing");

    // Colour codes.
    using sq::cli::Colour;
    check(
        sq::cli::foreground(Colour::red).text()
            == "\x1b[31m",
        "red text");
    check(
        sq::cli::background(Colour::bright_white).text()
            == "\x1b[107m",
        "bright white background");
    check(
        sq::cli::foreground_256(208).text()
            == "\x1b[38;5;208m",
        "256 colours");
    check(
        sq::cli::background_rgb(0, 128, 255).text()
            == "\x1b[48;2;0;128;255m",
        "24-bit colour");
    static_assert(
        sq::cli::foreground(Colour::green).size == 5,
        "codes are made at compile time");
    check(
        sq::cli::ansi::clear == "\x1b[H\x1b[2J",
        "a clean page");
    check(
        sq::cli::parse_number<int>("42") == 42
            && !sq::cli::parse_number<int>("42x"),
        "numbers, all or nothing");

    std::println(
        "cli_test: {}",
        failed == 0 ? "ok" : "failed");
    return failed == 0 ? 0 : 1;
}
