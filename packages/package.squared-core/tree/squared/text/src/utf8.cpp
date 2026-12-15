// sq.text's UTF-8 (utf8.cppm says what each call gives).

module sq.text;

import std;

namespace sq::text
{

std::pair<char32_t, std::size_t> decode_utf8( std::string_view s, std::size_t at ) noexcept
{
    const auto b0 = static_cast<unsigned char>( s[at] );
    if( b0 < 0x80 ) {
        return { b0, 1 };
    }
    std::size_t n = 0;
    char32_t cp = 0;
    if( ( b0 & 0xE0U ) == 0xC0U ) {
        n = 2;
        cp = b0 & 0x1FU;
    } else if( ( b0 & 0xF0U ) == 0xE0U ) {
        n = 3;
        cp = b0 & 0x0FU;
    } else if( ( b0 & 0xF8U ) == 0xF0U ) {
        n = 4;
        cp = b0 & 0x07U;
    } else {
        return { invalid_code_point, 1 };
    }
    if( at + n > s.size() ) {
        return { invalid_code_point, 1 };
    }
    for( std::size_t i = 1; i < n; ++i ) {
        const auto b = static_cast<unsigned char>( s[at + i] );
        if( ( b & 0xC0U ) != 0x80U ) {
            return { invalid_code_point, 1 };
        }
        cp = ( cp << 6U ) | ( b & 0x3FU );
    }
    constexpr std::array<char32_t, 5> least{ 0, 0, 0x80, 0x800, 0x10000 };
    if( cp < least.at( n ) || cp > 0x10FFFF || ( cp >= 0xD800 && cp <= 0xDFFF ) ) {
        return { invalid_code_point, 1 };
    }
    return { cp, n };
}

TextPlace text_place( std::string_view text, std::size_t at ) noexcept
{
    const std::size_t end = std::min( at, text.size() );
    TextPlace place{ .line = 1, .column = 1 };
    for( std::size_t i = 0; i < end; ) {
        if( text[i] == '\n' ) {
            ++place.line;
            place.column = 1;
            ++i;
            continue;
        }
        i += decode_utf8( text, i ).second;
        ++place.column;
    }
    return place;
}

} // namespace sq::text
