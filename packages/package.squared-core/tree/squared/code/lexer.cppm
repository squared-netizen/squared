export module sq.code:lexer;

import std;

export namespace sq::code
{

/** @brief What a piece of code is, for its colour. */
enum class TokenKind : std::uint8_t {
    text,
    keyword,
    type,
    string,
    number,
    comment,
    preprocessor,
    function,
};

/**
 * @brief The languages the lexer knows; plain is every other file. A diff
 * (unified, as git's) is coloured whole lines: headers as types, hunk
 * places as keywords, added lines as strings, removed ones as preprocessor
 * lines, so every look already has its colours. A grammar (.peg, as sq.text
 * and LPeg's re write them) is coloured a line at a time too.
 */
enum class Language : std::uint8_t { plain, cpp, lua, json, python, shell, diff, peg };

/** @brief A file's language, by its name's extension (and a few whole names). */
[[nodiscard]] Language language_for( std::string_view path ) noexcept;

/** @brief Bytes [`begin`, `end`) of a line are `kind`. */
struct TokenSpan
{
        std::uint32_t begin = 0;
        std::uint32_t end = 0;
        TokenKind kind = TokenKind::text;
};

/**
 * @brief What a line starts inside, carried from the line before: code, or
 * a comment or string that a line does not close. 8 bytes, kept a line at a
 * time by a view.
 */
struct LexState
{
        enum class Inside : std::uint8_t { code, comment, string };
        Inside inside = Inside::code;
        /// Lua's long bracket's level (the `=` in `[==[`); Python's and a
        /// shell's quote character.
        std::uint8_t level = 0;
        /// A C++ raw string's delimiter (`R"end(...)end"`): its length and hash.
        std::uint8_t length = 0;
        std::uint32_t delimiter = 0;

        [[nodiscard]] bool carried() const noexcept { return inside != Inside::code; }
        friend bool operator==( const LexState &, const LexState & ) = default;
};

/**
 * @brief One line's pieces, for colours before a language server has said
 * (and for a file it does not know): keywords, types, strings, numbers,
 * comments, preprocessor lines, names called. A line at a time, so a view
 * lexes only the lines it shows; `state` carries what a line leaves open to
 * the next: a block comment (C's slash-star, Lua's --[[ ]] at any level), a
 * C++ raw string, a Lua long string, Python's triple-quoted strings and a
 * shell's quoted ones. It is what the line starts inside, and on return what
 * the next one does. Only the spans that are not text are given, in order.
 */
void lex_line( Language language, std::string_view line, LexState &state,
               std::vector<TokenSpan> &out );

} // namespace sq::code
