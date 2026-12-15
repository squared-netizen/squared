export module sq.gui:text_cut;

import std;

export namespace sq::gui
{

/**
 * @brief `text` cut to at most `most` bytes, never inside a UTF-8 character:
 * a character that would be split is left out whole.
 */
[[nodiscard]] constexpr std::string_view cut_text( std::string_view text,
                                                   std::size_t most ) noexcept
{
    if( text.size() <= most ) {
        return text;
    }
    std::size_t end = most;
    while( end > 0 && ( static_cast<unsigned char>( text[end] ) & 0xC0U ) == 0x80U ) {
        --end; // a continuation byte: the character it belongs to goes
    }
    return text.substr( 0, end );
}

/**
 * @brief `text` as a list shows it: whole when it has `most` bytes or fewer,
 * else cut at a character (`cut_text`) with `more` after it.
 */
[[nodiscard]] inline std::string shortened( std::string_view text, std::size_t most,
                                            std::string_view more = "..." )
{
    if( text.size() <= most ) {
        return std::string( text );
    }
    std::string out( cut_text( text, most ) );
    out += more;
    return out;
}

} // namespace sq::gui
