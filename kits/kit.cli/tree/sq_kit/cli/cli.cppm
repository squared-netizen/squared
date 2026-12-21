// kit.cli: a command-line program's toolkit, as one module
// (`import cli;`, namespace sq::cli).
//
// GENERATED: kit.cli owns this file and replaces it on
// update. Write your own code in sq_app/.
//
//   colour      ANSI colour, style and clear codes, and
//               whether to use them (a terminal, no
//               NO_COLOR)
//   console     read a line, ask, confirm, parse a number
//   words       a typed line split into words, with
//               quotes and escapes, by a pattern
//               (squared's sq.text)
//   commands    a table of commands: find one, check its
//               words, run it, and help made from it
//   options     a program's own arguments: --long, -s,
//               --name=value, --
//
// Errors are sq.errors' Error<Code>, with `at` the byte
// (words) or the argument (options) where it went wrong.
// Nothing here throws.
//
// This does not take over the terminal: no raw mode, no
// alternate screen. A program that draws the whole screen
// uses squared-tui (sq.tui).

module;

#include <stdlib.h> // getenv: the std module does not export it
#include <unistd.h> // isatty

export module cli;

import sq.errors;
import sq.text;
import std;

export namespace sq::cli
{

// -------------------------------------------------------
// Colour
// -------------------------------------------------------

/// The eight colours, and their bright forms.
enum class Colour : std::uint8_t
{
    black,
    red,
    green,
    yellow,
    blue,
    magenta,
    cyan,
    white,
    bright_black,
    bright_red,
    bright_green,
    bright_yellow,
    bright_blue,
    bright_magenta,
    bright_cyan,
    bright_white,
};

/// One escape sequence, held in place: no allocation.
/// `code.text()` is its bytes, for std::print.
struct Code
{
    std::array<char, 24> bytes{};
    std::uint8_t size = 0;

    [[nodiscard]] constexpr std::string_view
    text() const noexcept
    {
        return {bytes.data(), size};
    }
};

namespace ansi
{

inline constexpr std::string_view reset = "\x1b[0m";
inline constexpr std::string_view bold = "\x1b[1m";
inline constexpr std::string_view dim = "\x1b[2m";
inline constexpr std::string_view italic = "\x1b[3m";
inline constexpr std::string_view underline = "\x1b[4m";
inline constexpr std::string_view reverse = "\x1b[7m";

/// The whole screen cleared; the cursor stays.
inline constexpr std::string_view clear_screen = "\x1b[2J";
/// The cursor's line cleared; the cursor stays.
inline constexpr std::string_view clear_line = "\x1b[2K";
/// From the cursor to the end of its line.
inline constexpr std::string_view clear_to_end = "\x1b[0K";
/// The cursor to the top-left corner.
inline constexpr std::string_view home = "\x1b[H";
/// The screen cleared and the cursor at the top left:
/// a clean page.
inline constexpr std::string_view clear = "\x1b[H\x1b[2J";

} // namespace ansi

namespace detail
{

constexpr void
append(Code &code, std::string_view text) noexcept
{
    for (const char c : text)
    {
        if (code.size < code.bytes.size())
        {
            code.bytes[code.size++] = c;
        }
    }
}

constexpr void
append(Code &code, unsigned number) noexcept
{
    char digits[3]{};
    int count = 0;
    do
    {
        digits[count++]
            = static_cast<char>('0' + number % 10);
        number /= 10;
    } while (number != 0 && count < 3);
    while (count > 0)
    {
        append(code, std::string_view{&digits[--count], 1});
    }
}

/// "\x1b[" base + n "m": 30 for text, 40 for background;
/// the bright eight are 60 further on.
constexpr Code
eight(Colour colour, unsigned base) noexcept
{
    const auto n = static_cast<unsigned>(colour);
    Code code;
    append(code, "\x1b[");
    append(code, n < 8 ? base + n : base + 60 + n - 8);
    append(code, "m");
    return code;
}

constexpr Code
indexed(unsigned lead, std::uint8_t index) noexcept
{
    Code code;
    append(code, "\x1b[");
    append(code, lead);
    append(code, ";5;");
    append(code, index);
    append(code, "m");
    return code;
}

constexpr Code
rgb(unsigned lead,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue) noexcept
{
    Code code;
    append(code, "\x1b[");
    append(code, lead);
    append(code, ";2;");
    append(code, red);
    append(code, ";");
    append(code, green);
    append(code, ";");
    append(code, blue);
    append(code, "m");
    return code;
}

} // namespace detail

/// Text in one of the sixteen colours.
[[nodiscard]] constexpr Code
foreground(Colour colour) noexcept
{
    return detail::eight(colour, 30);
}

/// The background in one of the sixteen colours.
[[nodiscard]] constexpr Code
background(Colour colour) noexcept
{
    return detail::eight(colour, 40);
}

/// Text in one of 256 colours (16 to 231: a 6x6x6 cube,
/// 232 to 255: greys).
[[nodiscard]] constexpr Code
foreground_256(std::uint8_t index) noexcept
{
    return detail::indexed(38, index);
}

[[nodiscard]] constexpr Code
background_256(std::uint8_t index) noexcept
{
    return detail::indexed(48, index);
}

/// Text in a 24-bit colour.
[[nodiscard]] constexpr Code
foreground_rgb(
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue) noexcept
{
    return detail::rgb(38, red, green, blue);
}

[[nodiscard]] constexpr Code
background_rgb(
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue) noexcept
{
    return detail::rgb(48, red, green, blue);
}

/// Whether to write colour to `fd` (1, stdout, unless
/// said): it is a terminal, TERM is not "dumb", and
/// NO_COLOR is unset or empty (https://no-color.org/).
[[nodiscard]] inline bool
colour_enabled(int fd = 1) noexcept
{
    const char *no_colour = ::getenv("NO_COLOR");
    if (no_colour != nullptr && no_colour[0] != '\0')
    {
        return false;
    }
    const char *term = ::getenv("TERM");
    if (term != nullptr && std::string_view{term} == "dumb")
    {
        return false;
    }
    return ::isatty(fd) == 1;
}

// -------------------------------------------------------
// Console
// -------------------------------------------------------

/// One line from stdin, without its newline (or "\r\n").
/// Nothing at the end of input, which is not an empty
/// line: a loop that treats them alike spins forever
/// under `< /dev/null`.
[[nodiscard]] inline std::optional<std::string>
read_line()
{
    std::string line;
    if (!std::getline(std::cin, line))
    {
        return std::nullopt;
    }
    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }
    return line;
}

/// `prompt`, then one line.
[[nodiscard]] inline std::optional<std::string>
read_line(std::string_view prompt)
{
    std::print(std::cout, "{}", prompt);
    std::cout.flush();
    return read_line();
}

/// A question with an answer to fall back on: `fallback`
/// at the end of input or for an empty line.
[[nodiscard]] inline std::string
ask(std::string_view question, std::string fallback = {})
{
    if (fallback.empty())
    {
        std::print(std::cout, "{} ", question);
    }
    else
    {
        std::print(
            std::cout,
            "{} [{}] ",
            question,
            fallback);
    }
    std::cout.flush();
    std::optional<std::string> line = read_line();
    if (!line || line->empty())
    {
        return fallback;
    }
    return std::move(*line);
}

/// A yes or no question. The end of input is `fallback`,
/// so a piped program never waits for an answer.
[[nodiscard]] inline bool
confirm(std::string_view question, bool fallback = false)
{
    std::print(
        std::cout,
        "{} {} ",
        question,
        fallback ? "[Y/n]" : "[y/N]");
    std::cout.flush();
    const std::optional<std::string> line = read_line();
    if (!line || line->empty())
    {
        return fallback;
    }
    return line->front() == 'y' || line->front() == 'Y';
}

/// All of stdin, for a program in a pipe.
[[nodiscard]] inline std::string
read_all()
{
    std::string all;
    std::string line;
    while (std::getline(std::cin, line))
    {
        all += line;
        all += '\n';
    }
    return all;
}

/// `text` as a number, all of it, or nothing: no throw,
/// and no trailing text ignored (std::from_chars).
template <class T>
[[nodiscard]] std::optional<T>
parse_number(std::string_view text) noexcept
{
    T value{};
    const char *last = text.data() + text.size();
    const auto [end, error]
        = std::from_chars(text.data(), last, value);
    if (error != std::errc{} || end != last)
    {
        return std::nullopt;
    }
    return value;
}

// -------------------------------------------------------
// Words
// -------------------------------------------------------

/// Why a line is not words, or a command did not run.
enum class LineErrorCode : std::uint8_t
{
    none,
    unclosed_quote,
    trailing_backslash,
    empty,
    no_such_command,
    too_few_words,
    too_many_words,
    pattern,
};

[[nodiscard]] constexpr const char *
describe(LineErrorCode code) noexcept
{
    switch (code)
    {
        case LineErrorCode::none:
            return "no error";
        case LineErrorCode::unclosed_quote:
            return "a quote is not closed";
        case LineErrorCode::trailing_backslash:
            return "a backslash ends the line";
        case LineErrorCode::empty:
            return "nothing was typed";
        case LineErrorCode::no_such_command:
            return "no such command (help lists them)";
        case LineErrorCode::too_few_words:
            return "too few words for the command";
        case LineErrorCode::too_many_words:
            return "too many words for the command";
        case LineErrorCode::pattern:
            return "the word pattern did not compile";
    }
    return "unknown error";
}

using LineError = sq::errors::Error<LineErrorCode>;

template <class T>
using LineResult = sq::errors::Result<T, LineErrorCode>;

/// The rules a word is made of, as sq.text reads them.
/// `word` is one word, its quotes and escapes taken out:
/// "a b" and 'a b' are one word; \ makes the next
/// character plain, outside single quotes; inside double
/// quotes it escapes only " and \. A pattern of your own
/// can call `word` through word_grammar().
inline constexpr std::string_view word_rules = R"peg(
word    <- {~ (double / single / escaped / plain)+ ~}
double  <- ('"' -> '') (('\' -> '') ["\] / [^"])* ('"' -> '')
single  <- ("'" -> '') [^']* ("'" -> '')
escaped <- ('\' -> '') .
plain   <- [^ %s"'\]+
)peg";

/// word_rules as a grammar, made once.
[[nodiscard]] inline const sq::text::PatternGrammar *
word_grammar()
{
    static const std::optional<sq::text::PatternGrammar>
        grammar
        = []() -> std::optional<sq::text::PatternGrammar>
    {
        auto made = sq::text::load_pattern_grammar(
            "cli-words.peg",
            std::string{word_rules});
        if (!made.has_value())
        {
            return std::nullopt;
        }
        return std::move(*made);
    }();
    return grammar ? &*grammar : nullptr;
}

namespace detail
{

/// Every word of a line, as far as it goes: the line's
/// end shows where words stopped.
[[nodiscard]] inline const sq::text::Pattern *
words_pattern()
{
    static const std::optional<sq::text::Pattern> pattern
        = []() -> std::optional<sq::text::Pattern>
    {
        const sq::text::PatternGrammar *grammar
            = word_grammar();
        if (grammar == nullptr)
        {
            return std::nullopt;
        }
        auto made = sq::text::Pattern::compile(
            "%s* (word %s*)*",
            std::span{grammar, 1});
        if (!made.has_value())
        {
            return std::nullopt;
        }
        return std::move(*made);
    }();
    return pattern ? &*pattern : nullptr;
}

} // namespace detail

/// `line` as words, quotes and escapes taken out, or where
/// it stops being words (`at`: the byte).
[[nodiscard]] inline LineResult<std::vector<std::string>>
split_words(std::string_view line)
{
    const sq::text::Pattern *pattern
        = detail::words_pattern();
    if (pattern == nullptr)
    {
        return std::unexpected(
            LineError{LineErrorCode::pattern});
    }
    auto matched = pattern->match(line);
    if (!matched.has_value() || !matched->has_value())
    {
        return std::unexpected(
            LineError{LineErrorCode::pattern});
    }
    const sq::text::PatternMatch &match = **matched;
    if (match.end < line.size())
    {
        // A word stopped at a quote with no close, or a
        // backslash with nothing after it.
        const char stop = line[match.end];
        const auto code
            = stop == '\\'
                  ? LineErrorCode::trailing_backslash
                  : LineErrorCode::unclosed_quote;
        return std::unexpected(LineError{
            code,
            0,
            static_cast<std::uint32_t>(match.end)});
    }
    std::vector<std::string> words;
    words.reserve(match.captures.size());
    for (const sq::text::PatternCapture &capture :
         match.captures)
    {
        words.push_back(capture.value);
    }
    return words;
}

// -------------------------------------------------------
// Commands
// -------------------------------------------------------

/// One command a program takes. A table of them is plain
/// data: `constexpr std::array<sq::cli::Command, 3>`.
struct Command
{
    std::string_view name;
    std::string_view
        usage; ///< its words, for help: "<a> <b>"
    std::string_view summary; ///< one line, for help
    std::uint8_t least = 0; ///< fewest words after the name
    std::uint8_t most = 255; ///< most; 255: any number
    /// What it does: its words (not the name) and the
    /// context given to run_command. Its exit status.
    int (*run)(
        std::span<const std::string> words,
        void *context)
        = nullptr;
};

/// The command named `name`, or null.
[[nodiscard]] constexpr const Command *
find_command(
    std::span<const Command> table,
    std::string_view name) noexcept
{
    for (const Command &command : table)
    {
        if (command.name == name)
        {
            return &command;
        }
    }
    return nullptr;
}

/// `line` split into words, its command found in `table`,
/// its words counted, and the command run with `context`:
/// its exit status, or why it did not run.
[[nodiscard]] inline LineResult<int>
run_command(
    std::span<const Command> table,
    std::string_view line,
    void *context = nullptr)
{
    auto words = split_words(line);
    if (!words.has_value())
    {
        return std::unexpected(words.error());
    }
    if (words->empty())
    {
        return std::unexpected(
            LineError{LineErrorCode::empty});
    }
    const Command *command
        = find_command(table, words->front());
    if (command == nullptr || command->run == nullptr)
    {
        return std::unexpected(
            LineError{LineErrorCode::no_such_command});
    }
    const std::size_t count = words->size() - 1;
    if (count < command->least)
    {
        return std::unexpected(
            LineError{LineErrorCode::too_few_words});
    }
    if (command->most != 255 && count > command->most)
    {
        return std::unexpected(
            LineError{LineErrorCode::too_many_words});
    }
    return command->run(
        std::span<const std::string>{*words}.subspan(1),
        context);
}

/// Help made from the table: each command, its words and
/// its summary, in columns, written to `out`.
inline void
print_help(
    std::span<const Command> table,
    std::ostream &out = std::cout)
{
    std::size_t width = 0;
    for (const Command &command : table)
    {
        const std::size_t used
            = command.name.size()
              + (command.usage.empty()
                     ? 0
                     : command.usage.size() + 1);
        width = std::max(width, used);
    }
    for (const Command &command : table)
    {
        std::string left{command.name};
        if (!command.usage.empty())
        {
            left += ' ';
            left += command.usage;
        }
        std::println(
            out,
            "  {:<{}}  {}",
            left,
            width,
            command.summary);
    }
}

// -------------------------------------------------------
// Options
// -------------------------------------------------------

/// One option a program takes: --long, -s, or both.
struct Option
{
    std::string_view name; ///< "verbose": --verbose
    char letter = '\0';    ///< 'v': -v; '\0' for none
    bool takes_value
        = false; ///< --out=FILE, --out FILE, -oFILE
    std::string_view summary; ///< one line, for help
};

/// One argument read: an option (its index in the table)
/// with its value, or a word that is not an option
/// (`option` npos).
struct Argument
{
    static constexpr std::size_t word
        = static_cast<std::size_t>(-1);

    std::size_t option = word;
    std::string_view value;
};

enum class OptionErrorCode : std::uint8_t
{
    none,
    no_such_option,
    missing_value,
    unexpected_value,
    pattern,
};

[[nodiscard]] constexpr const char *
describe(OptionErrorCode code) noexcept
{
    switch (code)
    {
        case OptionErrorCode::none:
            return "no error";
        case OptionErrorCode::no_such_option:
            return "no such option";
        case OptionErrorCode::missing_value:
            return "the option needs a value";
        case OptionErrorCode::unexpected_value:
            return "the option takes no value";
        case OptionErrorCode::pattern:
            return "the option pattern did not compile";
    }
    return "unknown error";
}

using OptionError = sq::errors::Error<OptionErrorCode>;

namespace detail
{

/// --name or --name=value: the name and the value as
/// named captures.
[[nodiscard]] inline const sq::text::Pattern *
long_option_pattern()
{
    static const std::optional<sq::text::Pattern> pattern
        = []() -> std::optional<sq::text::Pattern>
    {
        auto made = sq::text::Pattern::compile(
            R"("--" {:name: [^=]+ :} ("=" {:value: .* :})?)",
            {},
            sq::text::PatternOptions{.to_end = true});
        if (!made.has_value())
        {
            return std::nullopt;
        }
        return std::move(*made);
    }();
    return pattern ? &*pattern : nullptr;
}

[[nodiscard]] inline std::size_t
find_long(
    std::span<const Option> table,
    std::string_view name) noexcept
{
    for (std::size_t i = 0; i < table.size(); ++i)
    {
        if (table[i].name == name)
        {
            return i;
        }
    }
    return Argument::word;
}

[[nodiscard]] inline std::size_t
find_letter(
    std::span<const Option> table,
    char letter) noexcept
{
    for (std::size_t i = 0; i < table.size(); ++i)
    {
        if (table[i].letter == letter)
        {
            return i;
        }
    }
    return Argument::word;
}

} // namespace detail

/// A program's arguments (not its name: argv + 1) read
/// against `table`. "--" makes every argument after it a
/// word. `at` in an error is the argument's index.
[[nodiscard]] inline sq::errors::
    Result<std::vector<Argument>, OptionErrorCode>
    read_options(
        std::span<const Option> table,
        std::span<const std::string_view> args)
{
    using Fail = std::unexpected<OptionError>;
    const sq::text::Pattern *long_option
        = detail::long_option_pattern();
    if (long_option == nullptr)
    {
        return Fail(OptionError{OptionErrorCode::pattern});
    }
    std::vector<Argument> read;
    bool words_only = false;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string_view arg = args[i];
        const auto at = static_cast<std::uint32_t>(i);
        if (words_only || arg == "-"
            || !arg.starts_with('-'))
        {
            read.push_back({Argument::word, arg});
            continue;
        }
        if (arg == "--")
        {
            words_only = true;
            continue;
        }
        if (arg.starts_with("--"))
        {
            auto matched = long_option->match(arg);
            if (!matched.has_value()
                || !matched->has_value())
            {
                return Fail(OptionError{
                    OptionErrorCode::no_such_option,
                    0,
                    at});
            }
            const sq::text::PatternMatch &match = **matched;
            const sq::text::PatternCapture *name
                = match.named("name");
            const sq::text::PatternCapture *value
                = match.named("value");
            const std::size_t index = detail::find_long(
                table,
                arg.substr(
                    name->begin,
                    name->end - name->begin));
            if (index == Argument::word)
            {
                return Fail(OptionError{
                    OptionErrorCode::no_such_option,
                    0,
                    at});
            }
            if (!table[index].takes_value)
            {
                if (value != nullptr)
                {
                    return Fail(OptionError{
                        OptionErrorCode::unexpected_value,
                        0,
                        at});
                }
                read.push_back({index, {}});
                continue;
            }
            if (value != nullptr)
            {
                read.push_back(
                    {index,
                     arg.substr(
                         value->begin,
                         value->end - value->begin)});
                continue;
            }
            if (i + 1 == args.size())
            {
                return Fail(OptionError{
                    OptionErrorCode::missing_value,
                    0,
                    at});
            }
            read.push_back({index, args[++i]});
            continue;
        }
        // -abc: letters, each a flag, until one that takes
        // a value, which takes the rest (-ofile) or the
        // next argument (-o file).
        for (std::size_t j = 1; j < arg.size(); ++j)
        {
            const std::size_t index
                = detail::find_letter(table, arg[j]);
            if (index == Argument::word)
            {
                return Fail(OptionError{
                    OptionErrorCode::no_such_option,
                    0,
                    at});
            }
            if (!table[index].takes_value)
            {
                read.push_back({index, {}});
                continue;
            }
            if (j + 1 < arg.size())
            {
                read.push_back({index, arg.substr(j + 1)});
            }
            else if (i + 1 < args.size())
            {
                read.push_back({index, args[++i]});
            }
            else
            {
                return Fail(OptionError{
                    OptionErrorCode::missing_value,
                    0,
                    at});
            }
            break;
        }
    }
    return read;
}

/// The same, from main's argc and argv.
[[nodiscard]] inline sq::errors::
    Result<std::vector<Argument>, OptionErrorCode>
    read_options(
        std::span<const Option> table,
        int argc,
        char **argv)
{
    std::vector<std::string_view> args;
    for (int i = 1; i < argc; ++i)
    {
        args.emplace_back(argv[i]);
    }
    return read_options(table, args);
}

/// Help for options: "-v, --verbose  summary", in columns.
inline void
print_options(
    std::span<const Option> table,
    std::ostream &out = std::cout)
{
    std::size_t width = 0;
    for (const Option &option : table)
    {
        width = std::max(
            width,
            option.name.size()
                + (option.takes_value ? 8 : 0));
    }
    for (const Option &option : table)
    {
        std::string flags
            = option.letter != '\0'
                  ? std::format("-{}, ", option.letter)
                  : std::string(4, ' ');
        std::string name = std::format("--{}", option.name);
        if (option.takes_value)
        {
            name += "=VALUE";
        }
        std::println(
            out,
            "  {}{:<{}}  {}",
            flags,
            name,
            width + 2,
            option.summary);
    }
}

} // namespace sq::cli
