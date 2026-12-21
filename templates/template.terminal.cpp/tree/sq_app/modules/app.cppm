// {{project_name}}: the program, a module of its own so a
// test can run its commands (test/commands_test.cpp) and
// main.cpp only starts it.
//
// This file is YOURS (ownership class: seeded). Start
// here. The commands are a table: add a row and a
// function, and help lists it.
//
// From kit.cli (`import cli;`, namespace sq::cli): words
// with quotes split for you, a table of commands, colour,
// and reading at the prompt. With kit.lua, `import lua;`
// gives Lua 5.4's C API, to run the scripts in
// sq_app/lua/.

export module app;

import cli;
import std;

namespace app
{

// The commands' functions: the module's own, not
// exported.

int
help(std::span<const std::string> words, void *context);

int
echo(std::span<const std::string> words, void *)
{
    std::string line;
    for (const std::string &word : words)
    {
        if (!line.empty())
        {
            line += ' ';
        }
        line += word;
    }
    std::println("{}", line);
    return 0;
}

int
upper(std::span<const std::string> words, void *)
{
    for (const std::string &word : words)
    {
        std::string loud = word;
        for (char &c : loud)
        {
            if (c >= 'a' && c <= 'z')
            {
                c = static_cast<char>(c - 'a' + 'A');
            }
        }
        std::print("{} ", loud);
    }
    std::println("");
    return 0;
}

int
number(std::span<const std::string> words, void *)
{
    int index = 1;
    for (const std::string &word : words)
    {
        std::println("  {}: {}", index++, word);
    }
    return 0;
}

int
read(std::span<const std::string> words, void *)
{
    std::ifstream file{words[0]};
    if (!file)
    {
        std::println(std::cerr, "cannot read {}", words[0]);
        return 1;
    }
    std::string line;
    while (std::getline(file, line))
    {
        std::println("{}", line);
    }
    return 0;
}

int
write(std::span<const std::string> words, void *)
{
    const std::optional<std::string> line
        = sq::cli::read_line("line to write: ");
    if (!line)
    {
        return 1;
    }
    std::ofstream file{words[0]};
    file << *line << '\n';
    if (!file)
    {
        std::println(
            std::cerr,
            "cannot write {}",
            words[0]);
        return 1;
    }
    return 0;
}

int
quit(std::span<const std::string>, void *context)
{
    *static_cast<bool *>(context) = true;
    return 0;
}

/// Every command the program takes: its name, its words,
/// one line of help, how many words, and what it runs.
export constexpr std::array<sq::cli::Command, 7> commands{{
    {"help", "", "this list", 0, 0, help},
    {"echo", "<words>", "print the words", 0, 255, echo},
    {"upper",
     "<words>",
     "print them in upper case",
     0,
     255,
     upper},
    {"words",
     "<text>",
     "number the words; \"a b\" is one",
     0,
     255,
     number},
    {"read", "<path>", "print a file", 1, 1, read},
    {"write",
     "<path>",
     "read a line, write it to the file",
     1,
     1,
     write},
    {"quit", "", "leave", 0, 0, quit},
}};

int
help(std::span<const std::string>, void *)
{
    std::println("commands:");
    sq::cli::print_help(commands);
    return 0;
}

/// A line run, or why it did not run, in red where colour
/// is wanted.
int
run_line(std::string_view line, bool &done)
{
    auto status
        = sq::cli::run_command(commands, line, &done);
    if (status.has_value())
    {
        return *status;
    }
    if (status.error().code
        == sq::cli::LineErrorCode::empty)
    {
        return 0;
    }
    const bool colour = sq::cli::colour_enabled(2);
    std::println(
        std::cerr,
        "{}{}{}",
        colour ? sq::cli::foreground(sq::cli::Colour::red)
                     .text()
               : std::string_view{},
        status.error().what(),
        colour ? sq::cli::ansi::reset : std::string_view{});
    return 1;
}

/// The program: each argument as a command (so it works
/// in a pipe), or else a prompt until `quit` or the end of
/// input. Its exit status.
export int
run(int argc, char **argv)
{
    bool done = false;
    if (argc > 1)
    {
        for (int i = 1; i < argc; ++i)
        {
            const int status = run_line(argv[i], done);
            if (status != 0)
            {
                return status;
            }
        }
        return 0;
    }
    std::println(
        "{} — type help for commands, quit to leave",
        "{{project_name}}");
    while (!done)
    {
        const std::optional<std::string> line
            = sq::cli::read_line("> ");
        // No line is the end of input, not an empty line.
        if (!line)
        {
            std::println("");
            return 0;
        }
        run_line(*line, done);
    }
    return 0;
}

} // namespace app
