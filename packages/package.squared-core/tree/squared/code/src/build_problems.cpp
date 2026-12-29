module sq.code;

import std;

namespace sq::code
{

namespace
{

/** `line` without its colours (ESC [ ... final byte), so the words are where clang put them. */
[[nodiscard]] std::string plain( std::string_view line )
{
    std::string out;
    out.reserve( line.size() );
    for( std::size_t i = 0; i < line.size(); ++i ) {
        if( line[i] == '\x1b' && i + 1 < line.size() && line[i + 1] == '[' ) {
            i += 2;
            while( i < line.size() && ( line[i] < '@' || line[i] > '~' ) ) {
                ++i;
            }
            continue;
        }
        out += line[i];
    }
    return out;
}

/** A whole number of digits only, 1 or more; nullopt otherwise. */
[[nodiscard]] std::optional<std::uint32_t> number( std::string_view digits ) noexcept
{
    std::uint32_t value = 0;
    const auto [end, failed] =
        std::from_chars( digits.data(), digits.data() + digits.size(), value );
    if( failed != std::errc() || end != digits.data() + digits.size() || value == 0 ) {
        return std::nullopt;
    }
    return value;
}

struct Kind
{
        std::string_view text;
        std::uint8_t severity;
};

// "fatal error" before "error": the longer one is found first where both fit.
constexpr std::array kinds{ Kind{ ": fatal error: ", 1 }, Kind{ ": error: ", 1 },
                            Kind{ ": warning: ", 2 }, Kind{ ": note: ", 3 } };

} // namespace

std::optional<BuildProblem> build_problem( std::string_view line )
{
    // A line with no escape is read as it is: no copy, so a build's output
    // read line by line allocates only for its problems.
    const bool coloured = line.find( '\x1b' ) != std::string_view::npos;
    const std::string text = coloured ? plain( line ) : std::string{};
    const std::string_view l = coloured ? std::string_view( text ) : line;
    std::size_t at = std::string_view::npos;
    const Kind *kind = nullptr;
    for( const Kind &k : kinds ) {
        if( const std::size_t found = l.find( k.text ); found < at ) {
            at = found;
            kind = &k;
        }
    }
    if( kind == nullptr || at == 0 ) {
        return std::nullopt;
    }
    BuildProblem problem;
    problem.severity = kind->severity;
    problem.message = std::string( l.substr( at + kind->text.size() ) );
    std::string_view where = l.substr( 0, at ); // FILE[:LINE[:COL]], or a tool's name
    // From the end, as a path may hold a ':' of its own: COL, then LINE.
    std::array<std::uint32_t, 2> numbers{};
    std::size_t taken = 0;
    while( taken < numbers.size() ) {
        const std::size_t colon = where.rfind( ':' );
        if( colon == std::string_view::npos ) {
            break;
        }
        const std::optional<std::uint32_t> n = number( where.substr( colon + 1 ) );
        if( !n ) {
            break;
        }
        numbers[taken++] = *n;
        where = where.substr( 0, colon );
    }
    if( where.empty() || where.front() == ' ' || where.front() == '\t' ) {
        return std::nullopt; // the code clang shows under a problem, or words, not a place
    }
    if( taken == 0 ) {
        if( where.find( ' ' ) != std::string_view::npos ) {
            return std::nullopt; // words that happen to hold ": error: ", not a tool's name
        }
        return problem; // a tool's own (ld.lld, clang++): no file to open
    }
    problem.path = std::string( where );
    problem.line = taken == 2 ? numbers[1] : numbers[0];
    problem.column = taken == 2 ? numbers[0] : 0;
    return problem;
}

std::vector<BuildProblem> build_problems( std::string_view output )
{
    std::vector<BuildProblem> out;
    std::size_t start = 0;
    while( start < output.size() ) {
        std::size_t end = output.find( '\n', start );
        if( end == std::string_view::npos ) {
            end = output.size();
        }
        std::string_view l = output.substr( start, end - start );
        if( l.ends_with( '\r' ) ) {
            l.remove_suffix( 1 );
        }
        if( std::optional<BuildProblem> problem = build_problem( l ) ) {
            out.push_back( std::move( *problem ) );
        }
        start = end + 1;
    }
    return out;
}

} // namespace sq::code
