// sq.text's query: what every squared search bar reads (docs/plans/
// search-and-files.md, Sprint 1), so the same line finds the same things in
// every app: Settings, sqIDE's Commands, the file widget.
//
//   tab wid                      words: each starts a word of the text, any case
//   match '"tab" %s+ %d'         sqedit's command: a PEG, found anywhere
//   match -v -x -F PATTERN       -v what does not match, -x the whole text,
//                                -F the pattern is literal text
//   sqedit match '"tab"'         the same, as typed in a terminal
//
// The line is split as a shell splits it ('...' and "..." and \), so a line
// copied from zsh works unchanged. sqedit's output options (-o -c -q -n) are
// taken and mean nothing here: a search shows what it finds.
//
// "match" begins a pattern only when what follows is one: `match brackets`
// (no rule named brackets) is the two words, read as words, with why said.
// After `sqedit`, the line is a command and nothing else: an error is an
// error.

export module sq.text:query;

export import :pattern;
import std;

export namespace sq::text
{

/** @brief A search bar's line, read once: words, or sqedit's `match`. */
class Query
{
    public:
        /** @brief How the line is read. */
        enum class Kind : std::uint8_t {
            everything, ///< empty, or only spaces: everything matches
            words,      ///< each word starts a word of a text (`words_match`)
            pattern,    ///< `match`: a PEG found in a text
            broken,     ///< `sqedit ...` that is not a search: nothing matches; `problem` says why
        };

        /** @brief How long a pattern may look at one text before it is no match. */
        static constexpr std::uint64_t steps_per_text = 200'000;

        Query() = default;

        /** @brief `line` read: never fails; what is wrong with it is `problem()`. */
        [[nodiscard]] static Query parse( std::string_view line );

        /**
         * @brief Whether one thing, described by `texts` (a name, a path, a
         * line under it), is found: words, each starting a word of any of
         * them; a pattern, found in one of them (`-x`: the whole of one;
         * `-v`: in none). Allocates nothing (a pattern with captures
         * allocates its captures' list for a match).
         */
        [[nodiscard]] bool matches( std::span<const std::string_view> texts ) const;
        /** @brief One text. */
        [[nodiscard]] bool matches( std::string_view text ) const
        {
            return matches( std::span<const std::string_view>( &text, 1 ) );
        }

        [[nodiscard]] Kind kind() const noexcept { return kind_; }
        /** @brief Nothing to search for: everything matches. */
        [[nodiscard]] bool empty() const noexcept { return kind_ == Kind::everything; }
        /** @brief The line as it was typed. */
        [[nodiscard]] const std::string &line() const noexcept { return line_; }
        /**
         * @brief Why the line is not read as it looks (a pattern's error, with
         * its column in the line, as sqedit says it: `pattern:1:14: ...`), or
         * what was done instead (`read as words: ...`); empty when nothing
         * is wrong.
         */
        [[nodiscard]] const std::string &problem() const noexcept { return problem_; }

    private:
        std::string line_;
        Kind kind_ = Kind::everything;
        std::string problem_;
        /// The pattern (`Kind::pattern`); `Kind::words` reads `line_` itself.
        std::optional<Pattern> pattern_;
        bool invert_ = false;
        bool whole_ = false;
};

/**
 * @brief `line` split as a shell splits it: at spaces outside quotes; '...'
 * as it is; "..." with \" \\ \$ \` as the one character; \ outside quotes
 * the next character as it is. Nothing (and `unclosed` true) when a quote is
 * left open.
 */
[[nodiscard]] std::vector<std::string> shell_words( std::string_view line,
                                                    bool *unclosed = nullptr );

} // namespace sq::text
