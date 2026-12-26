// {{project_name}}: the core. A command typed as keys
// ("3dw", "j", "dd"), parsed by a grammar (sq.text),
// never by a regular expression and never by hand. Nothing
// here knows about the terminal: the frontend (prompt.cppm)
// hands it keys and shows what comes back, and a test calls
// it with none.

export module command;

// Exported: make() hands back sq.text's error, which the
// caller reads with what().
export import sq.text;
import std;

export namespace command
{

/// What a command does to the text its motion covers.
enum class Operator : std::uint8_t
{
    none, ///< no operator: the motion only moves the cursor
    erase,  ///< d
    change, ///< c
    yank,   ///< y
};

/// A whole command: how many times, what to do, and over
/// what.
struct Command
{
    unsigned count = 1; ///< the counts before and after the
                        ///< operator, multiplied
    Operator operation = Operator::none;
    char motion = '\0'; ///< w b e h j k l; for dd, cc or yy
                        ///< the operator again: the line
};

/// Why keys are not a command.
enum class Problem : std::uint8_t
{
    incomplete, ///< not yet: more keys may make one ("3",
                ///< "d", "2d3")
    invalid,    ///< never: no key added can make these a
                ///< command ("x", "dc")
};

/// The grammar, compiled once. Immutable after `make`: a
/// Parser may be used from any thread.
class Parser
{
public:
    /// The grammar compiled, or why it does not compile (a
    /// mistake in it): an error code, whose what() says it.
    [[nodiscard]] static sq::text::PatternResult<Parser>
    make();

    /// `keys` as a command, or why they are not one.
    [[nodiscard]] std::expected<Command, Problem>
    parse(std::string_view keys) const;

private:
    Parser(
        sq::text::Pattern whole,
        sq::text::Pattern start) noexcept;

    sq::text::Pattern
        whole_; ///< a whole command, to the last key
    sq::text::Pattern start_; ///< what may begin one:
                              ///< counts and an operator
};

} // namespace command

namespace command
{

namespace
{

/// A count, an optional operator (with a count of its own)
/// and a motion; an operator twice is the line it is on.
constexpr std::string_view whole_grammar = R"(
    command  <- {:count: count :}? (operated / {:motion: motion :})
    operated <- {:operator: operator :} {:again: count :}? {:motion: motion / operator :}
    count    <- [1-9] %d*
    operator <- [dcy]
    motion   <- [wbehjkl]
)";

/// What may still become a command: counts and an operator,
/// so far.
constexpr std::string_view start_grammar = R"(
    start    <- count? (operator count?)?
    count    <- [1-9] %d*
    operator <- [dcy]
)";

[[nodiscard]] Operator
operator_of(char key) noexcept
{
    switch (key)
    {
        case 'd':
            return Operator::erase;
        case 'c':
            return Operator::change;
        case 'y':
            return Operator::yank;
        default:
            return Operator::none;
    }
}

/// A captured count, or 1 when there is none; nothing when
/// it is too large.
[[nodiscard]] std::optional<unsigned>
count_of(
    const sq::text::PatternMatch &match,
    std::string_view name)
{
    const sq::text::PatternCapture *capture
        = match.named(name);
    if (capture == nullptr)
    {
        return 1U;
    }
    unsigned value = 0;
    const std::string_view text = capture->value;
    const auto [end, error] = std::from_chars(
        text.data(),
        text.data() + text.size(),
        value);
    if (error != std::errc{}
        || end != text.data() + text.size())
    {
        return std::nullopt;
    }
    return value;
}

} // namespace

Parser::Parser(
    sq::text::Pattern whole,
    sq::text::Pattern start) noexcept
    : whole_(std::move(whole))
    , start_(std::move(start))
{
}

sq::text::PatternResult<Parser>
Parser::make()
{
    constexpr sq::text::PatternOptions to_end{
        .to_end = true};
    auto whole = sq::text::Pattern::compile(
        whole_grammar,
        {},
        to_end);
    if (!whole.has_value())
    {
        return std::unexpected(whole.error());
    }
    auto start = sq::text::Pattern::compile(
        start_grammar,
        {},
        to_end);
    if (!start.has_value())
    {
        return std::unexpected(start.error());
    }
    return Parser(std::move(*whole), std::move(*start));
}

std::expected<Command, Problem>
Parser::parse(std::string_view keys) const
{
    // A match is a result (the pattern can fail to run:
    // too many steps) holding an optional (it can fail to
    // match).
    const auto whole = whole_.match(keys);
    if (!whole.has_value() || !whole->has_value())
    {
        const auto start = start_.match(keys);
        const bool begun
            = start.has_value() && start->has_value();
        return std::unexpected(
            begun ? Problem::incomplete : Problem::invalid);
    }
    const sq::text::PatternMatch &match = **whole;
    const std::optional<unsigned> before
        = count_of(match, "count");
    const std::optional<unsigned> after
        = count_of(match, "again");
    if (!before || !after
        || *before > std::numeric_limits<unsigned>::max()
                         / *after)
    {
        return std::unexpected(
            Problem::invalid); // a count too large to mean
                               // anything
    }

    Command command;
    command.count = *before * *after;
    command.motion = match.named("motion")->value.front();
    if (const sq::text::PatternCapture *key
        = match.named("operator"))
    {
        command.operation = operator_of(key->value.front());
        // An operator twice is its line; two different ones
        // are nothing.
        if (operator_of(command.motion) != Operator::none
            && command.motion != key->value.front())
        {
            return std::unexpected(Problem::invalid);
        }
    }
    return command;
}

} // namespace command
