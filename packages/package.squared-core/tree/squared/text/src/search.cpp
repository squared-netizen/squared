// sq.text's words_match (search.cppm says what it does).

module sq.text;

import std;

namespace sq::text
{

namespace
{

[[nodiscard]] constexpr bool word_char( char c ) noexcept
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' );
}

[[nodiscard]] constexpr char lower( char c ) noexcept
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c;
}

/// Whether `word` starts a word of `text`, case ignored.
[[nodiscard]] bool starts_a_word( std::string_view word, std::string_view text ) noexcept
{
    for( std::size_t at = 0; at + word.size() <= text.size(); ++at ) {
        // Inside a word, not at its start; a capital after a small letter
        // starts one (SqBuild is Sq and Build, as a programmer reads it).
        const bool camel = at > 0 && text[at - 1] >= 'a' && text[at - 1] <= 'z' &&
                           text[at] >= 'A' && text[at] <= 'Z';
        if( at > 0 && word_char( text[at - 1] ) && !camel ) {
            continue;
        }
        bool same = true;
        for( std::size_t i = 0; i < word.size(); ++i ) {
            if( lower( text[at + i] ) != lower( word[i] ) ) {
                same = false;
                break;
            }
        }
        if( same ) {
            return true;
        }
    }
    return false;
}

} // namespace

bool words_match( std::string_view query, std::span<const std::string_view> texts ) noexcept
{
    std::size_t at = 0;
    while( at < query.size() ) {
        while( at < query.size() && !word_char( query[at] ) ) {
            ++at;
        }
        std::size_t end = at;
        while( end < query.size() && word_char( query[end] ) ) {
            ++end;
        }
        if( end > at ) {
            const std::string_view word = query.substr( at, end - at );
            if( std::ranges::none_of( texts, [word]( std::string_view text ) {
                    return starts_a_word( word, text );
                } ) ) {
                return false;
            }
        }
        at = end;
    }
    return true;
}

} // namespace sq::text
