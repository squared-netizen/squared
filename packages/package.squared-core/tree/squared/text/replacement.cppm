// sq.text's replacements: the text a match is replaced with, its captures
// filled in. sqedit's `sub`, Code's Replace and refactor recipes write it the
// same way:
//
//   {0}        the whole match
//   {1} {2}    the captures in order
//   {name}     a named capture
//   {{ }}      a brace
//   \n \t \\   a newline, a tab, a backslash
//
// Anything else is itself. Compiled once, expanded for each match.

export module sq.text:replacement;

export import :pattern;
import std;

export namespace sq::text
{

/** @brief A replacement text, read once: what to put in place of each match. */
class Replacement
{
    public:
        /**
         * @brief Reads `text`. A '{' that is not closed, or a '}' that closes
         * nothing, is an error whose `at` is its byte in `text`.
         */
        [[nodiscard]] static PatternResult<Replacement> compile( std::string_view text );

        /**
         * @brief Appends the replacement for `match` (a match in `subject`) to
         * `out`. A capture asked for by a number or a name the match does not
         * have is an error whose `at` is the byte of its '{' in the
         * replacement; `out` then holds what came before it.
         */
        [[nodiscard]] PatternResult<void>
        expand( std::string_view subject, const PatternMatch &match, std::string &out ) const;

        /** @brief Whether it names no capture: the same text for every match. */
        [[nodiscard]] bool fixed() const noexcept;

    private:
        enum class Kind : std::uint8_t { Text, Number, Name };
        struct Piece
        {
                Kind kind = Kind::Text;
                /// Its '{' in the replacement (for an error).
                std::uint32_t at = 0;
                /// Text and Name: where in `text_`; Number: the capture's number.
                std::uint32_t begin = 0;
                std::uint32_t size = 0;
        };

        Replacement() = default;

        /// The literal pieces and names, one after another.
        std::string text_;
        std::vector<Piece> pieces_;
};

} // namespace sq::text
