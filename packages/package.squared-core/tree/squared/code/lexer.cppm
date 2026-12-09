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

/** @brief The languages the lexer knows; plain is every other file. */
enum class Language : std::uint8_t { plain, cpp, lua, json, python, shell };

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
 * @brief One line's pieces, for colours before a language server has said
 * (and for a file it does not know): keywords, types, strings, numbers,
 * comments, preprocessor lines, names called. A line at a time, so a view
 * lexes only the lines it shows; `in_comment` carries a block comment (C's
 * slash-star, Lua's --[[ ]]) from one line to the next: true at the start
 * when the line begins inside one, true at the end when it ends inside one.
 * Only the spans that are not text are given, in order.
 */
void lex_line( Language language, std::string_view line, bool &in_comment,
               std::vector<TokenSpan> &out );

} // namespace sq::code
