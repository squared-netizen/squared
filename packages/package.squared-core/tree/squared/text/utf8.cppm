// sq.text's UTF-8: one code point at a time, and where a byte is as a line
// and column, for showing an error to a person.

export module sq.text:utf8;

import std;

export namespace sq::text
{

/** @brief A code point that is not one: what decode_utf8() gives for a byte that does not begin valid UTF-8. */
inline constexpr char32_t invalid_code_point = 0x110000;

/**
 * @brief The code point at byte `at` of `text` and its length in bytes. A
 * byte that does not begin valid UTF-8 (a stray continuation byte, an
 * overlong form, a surrogate, past U+10FFFF, cut short) is one character,
 * invalid_code_point. `at` must be inside `text`.
 */
[[nodiscard]] std::pair<char32_t, std::size_t> decode_utf8( std::string_view text,
                                                            std::size_t at ) noexcept;

/** @brief A line and column in a text, both from 1. */
struct TextPlace
{
        std::size_t line = 0;
        std::size_t column = 0;
};

/**
 * @brief Where byte `at` of `text` is, as a line and column: a line ends at
 * '\n', and a column counts characters (code points; an invalid byte is one),
 * not bytes. `at` past the end is the end. Work it out when it is shown;
 * nothing keeps it.
 */
[[nodiscard]] TextPlace text_place( std::string_view text, std::size_t at ) noexcept;

} // namespace sq::text
