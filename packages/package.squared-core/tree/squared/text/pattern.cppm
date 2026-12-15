// sq.text's patterns: parsing expression grammars, as LPeg's `re` module
// writes them, compiled to a short list of instructions and run by a small
// backtracking machine (Medeiros and Ierusalimschy, "A Parsing Machine for
// PEGs", 2008). sqedit's engine, moved here so that every squared tool (sqedit,
// Code's Find, refactor recipes) reads a pattern the same way.
//
//   "text" 'text'   exactly that text (no escapes: a literal is a literal)
//   .               one character: a UTF-8 code point (an invalid byte is one)
//   [a-z_] [^"]     one character in, or not in, a set; %classes inside too
//   p q             p, then q
//   p / q           p; if p fails, q (ordered: the first that matches wins)
//   p* p+ p?        repetition, greedy and possessive (never given back)
//   &p !p           p must, or must not, follow; nothing is consumed
//   (p)             grouping
//   {p}             capture what p matched
//   {:name: p :}    a named capture (`{:name: p}` too)
//   =name           the text the last closed {:name: :} capture matched, again
//                   (LPeg re's back reference: a raw string's own delimiter)
//   {~ p ~}         a substitution capture: the match, with every capture
//                   inside replaced by its value
//   p -> 'text'     a capture whose value is `text` (%0 in it: p's match)
//   name <- p       a rule; rules make a grammar, the first is where it starts
//   name, <name>    a call of a rule (the pattern's own, or a grammar's)
//   %nl %s %d %w %a %l %u %x %p %c %g   newline, space, digit, alphanumeric,
//                   letter, lower, upper, hex digit, punctuation, control,
//                   graphic (ASCII, as LPeg's); %S %D ... their complements
//   -- comment      to the end of the line
//
// Matching allocates nothing past its two stacks, which grow only when a
// match needs them; a search keeps them between the places it tries, and
// skips every byte no match can start with. A pattern that backtracks without end hits a step limit
// and fails, as does recursion past a depth limit (a left-recursive rule),
// rather than hanging the program that asked.

export module sq.text:pattern;

export import sq.errors;
export import :utf8;
export import :src.pattern_program;
import std;

export namespace sq::text
{

/** @brief Why a pattern or grammar does not compile, or a match stopped. */
enum class PatternErrorCode : std::uint8_t {
    None,
    UnexpectedText,
    NoRules,
    ExpectedRule,
    ExpectedName,
    ExpectedClassName,
    ExpectedArrow,
    ExpectedCloseParen,
    ExpectedColon,
    ExpectedCloseBrace,
    ExpectedCloseSubstitution,
    ExpectedCloseAngle,
    RuleDefinedTwice,
    RuleInAnotherGrammar,
    ExpectedReplacement,
    UnclosedQuote,
    ExpectedPattern,
    NoSuchClass,
    EmptyCapture,
    UnclosedSet,
    BackwardRange,
    NotUtf8InSet,
    NoSuchRule,
    EmptyRepetition,
    TooManySteps,
    TooDeep,
    /// A replacement's '{' with no '}' after it (write {{ for one).
    UnclosedReplacementBrace,
    /// A replacement's '}' that closes nothing (write }} for one).
    StrayReplacementBrace,
    /// A replacement's {n} past the match's captures.
    NoSuchCaptureNumber,
    /// A replacement's {name} that the match did not capture.
    NoSuchCaptureName,
    /// A back reference (=name) to a named capture the pattern does not have.
    NoSuchBackReference,
};

/** @brief Fixed text for `code` (what `PatternError::what()` gives). */
[[nodiscard]] constexpr const char *describe( PatternErrorCode code ) noexcept
{
    switch( code ) {
        case PatternErrorCode::None:
            return "no error";
        case PatternErrorCode::UnexpectedText:
            return "unexpected text";
        case PatternErrorCode::NoRules:
            return "no rules";
        case PatternErrorCode::ExpectedRule:
            return "expected a rule: name <- pattern";
        case PatternErrorCode::ExpectedName:
            return "expected a name";
        case PatternErrorCode::ExpectedClassName:
            return "expected a class name after %";
        case PatternErrorCode::ExpectedArrow:
            return "expected '<-'";
        case PatternErrorCode::ExpectedCloseParen:
            return "expected ')'";
        case PatternErrorCode::ExpectedColon:
            return "expected ':'";
        case PatternErrorCode::ExpectedCloseBrace:
            return "expected '}'";
        case PatternErrorCode::ExpectedCloseSubstitution:
            return "expected '~}'";
        case PatternErrorCode::ExpectedCloseAngle:
            return "expected '>'";
        case PatternErrorCode::RuleDefinedTwice:
            return "this rule is defined twice";
        case PatternErrorCode::RuleInAnotherGrammar:
            return "another grammar defines this rule too";
        case PatternErrorCode::ExpectedReplacement:
            return "expected a quoted replacement after '->'";
        case PatternErrorCode::UnclosedQuote:
            return "expected a closing quote";
        case PatternErrorCode::ExpectedPattern:
            return "expected a pattern";
        case PatternErrorCode::NoSuchClass:
            return "no such class";
        case PatternErrorCode::EmptyCapture:
            return "an empty capture {}: put a pattern in it";
        case PatternErrorCode::UnclosedSet:
            return "expected ']' to close the set";
        case PatternErrorCode::BackwardRange:
            return "a range whose end comes before its start";
        case PatternErrorCode::NotUtf8InSet:
            return "a byte in the set that is not UTF-8";
        case PatternErrorCode::NoSuchRule:
            return "no rule by this name (a grammar may define it)";
        case PatternErrorCode::EmptyRepetition:
            return "this repetition repeats a pattern that can match nothing: it would never end";
        case PatternErrorCode::TooManySteps:
            return "the match took too many steps: the pattern backtracks too much on this text";
        case PatternErrorCode::TooDeep:
            return "the match went too deep: a rule that calls itself before it matches anything?";
        case PatternErrorCode::UnclosedReplacementBrace:
            return "a '{' in the replacement that is not closed (write {{ for one)";
        case PatternErrorCode::StrayReplacementBrace:
            return "a '}' in the replacement that closes nothing (write }} for one)";
        case PatternErrorCode::NoSuchCaptureNumber:
            return "the replacement asks for a capture by a number the pattern does not have";
        case PatternErrorCode::NoSuchCaptureName:
            return "the replacement asks for a capture by a name the pattern does not have";
        case PatternErrorCode::NoSuchBackReference:
            return "=name refers to a named capture ({:name: ... :}) the pattern does not have";
    }
    return "unknown pattern error";
}

/**
 * @brief What went wrong with a pattern: sq.errors' shape (12 bytes, owns
 * nothing). A compile error's `at` is a byte of the texts taken in order (the
 * pattern, then each grammar, with one byte between each), which
 * pattern_place() turns into which text, line and column; a match error's
 * `at` is the byte of the subject where that match began.
 */
using PatternError = errors::Error<PatternErrorCode>;

/** @brief A `T`, or the PatternError that kept it from being made. */
template<class T>
using PatternResult = errors::Result<T, PatternErrorCode>;

/** @brief Named rules, from a .peg file, that a pattern may call by name. */
struct PatternGrammar
{
        std::string name;
        std::string text;
};

/** @brief Where a compile error is: the text (0 the pattern, n the nth grammar), line and column from 1. */
struct PatternPlace
{
        std::size_t text = 0;
        std::size_t line = 0;
        std::size_t column = 0;
};

/**
 * @brief Where compile `error` is among `pattern` and `grammars`, the same
 * texts compile() was given. load_pattern_grammar()'s errors are in its text
 * alone: pass it as `pattern`.
 */
[[nodiscard]] PatternPlace pattern_place( const PatternError &error, std::string_view pattern,
                                          std::span<const PatternGrammar> grammars = {} ) noexcept;

/** @brief What a capture holds: its text, a name with it, or a value made from it. */
enum class CaptureKind : std::uint8_t { Simple, Named, Substitution, Replacement };

/** @brief One capture of a match: where it matched, and its value (the text, the substituted text, or the replacement). */
struct PatternCapture
{
        CaptureKind kind = CaptureKind::Simple;
        std::string name;
        std::size_t begin = 0;
        std::size_t end = 0;
        std::string value;
};

/** @brief A match: [begin, end) of the subject, and its captures in the order they open (a capture inside a substitution or replacement is its, not here). */
struct PatternMatch
{
        std::size_t begin = 0;
        std::size_t end = 0;
        std::vector<PatternCapture> captures;

        /** @brief The first capture named `name`, or null. */
        [[nodiscard]] const PatternCapture *named( std::string_view name ) const noexcept;
};

/** @brief How much one match or search may do before it fails. */
struct PatternLimits
{
        std::uint64_t steps = 50'000'000; ///< instructions, for one match or search
        std::size_t depth = 100'000;      ///< backtrack entries and calls at once
};

/** @brief How a pattern compiles. */
struct PatternOptions
{
        /// The match must reach the end of the subject (grep -x): the pattern
        /// followed by !. (a choice inside it that already matched is not
        /// tried again: write the longer alternative first, as in any PEG).
        bool to_end = false;
};

/** @brief The rules of a .peg file, checked: every rule parses. Calls between them are resolved when a pattern that uses them compiles. */
[[nodiscard]] PatternResult<PatternGrammar> load_pattern_grammar( std::string name,
                                                                  std::string text );

/** @brief A compiled pattern. Immutable: one may be used from many threads. */
class Pattern
{
    public:
        /** @brief `source`, which may call the rules of `grammars`. */
        [[nodiscard]] static PatternResult<Pattern>
        compile( std::string_view source, std::span<const PatternGrammar> grammars = {},
                 PatternOptions options = {} );

        /** @brief A pattern that is `text` and nothing else (no pattern syntax in it). */
        [[nodiscard]] static Pattern literal( std::string_view text, PatternOptions options = {} );

        /** @brief Whether the pattern has a capture of its own. */
        [[nodiscard]] bool has_captures() const noexcept { return program_.captures; }

        /** @brief A match starting at `at` exactly (PEGs are anchored where they start); nothing when the pattern fails there. */
        [[nodiscard]] PatternResult<std::optional<PatternMatch>>
        match( std::string_view subject, std::size_t at = 0, PatternLimits limits = {} ) const;

        /** @brief The first match at or after `from`, trying each character a match can start with in turn. */
        [[nodiscard]] PatternResult<std::optional<PatternMatch>>
        find( std::string_view subject, std::size_t from = 0, PatternLimits limits = {} ) const;

    private:
        explicit Pattern( pattern_detail::Program program )
            : program_( std::move( program ) )
        {}

        PatternResult<std::optional<PatternMatch>> run( std::string_view subject, std::size_t at,
                                                        std::uint64_t &steps,
                                                        std::size_t depth ) const;

        pattern_detail::Program program_;
};

} // namespace sq::text
