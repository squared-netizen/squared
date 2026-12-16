module sq.code;

import sq.gui;
import std;

namespace sq::code
{

namespace
{

constexpr std::size_t blank_line = std::numeric_limits<std::size_t>::max();

/// The columns of `line`'s leading blanks, tabs expanded; blank_line for a
/// line of blanks alone.
[[nodiscard]] std::size_t indent( std::string_view line, std::size_t tab ) noexcept
{
    std::size_t column = 0;
    for( const char c : line ) {
        if( c == ' ' ) {
            ++column;
        } else if( c == '\t' ) {
            column += tab - ( column % tab );
        } else if( c != '\r' ) {
            return column;
        }
    }
    return blank_line;
}

[[nodiscard]] std::uint16_t clamped( std::size_t depth ) noexcept
{
    return static_cast<std::uint16_t>(
        std::min<std::size_t>( depth, std::numeric_limits<std::uint16_t>::max() ) );
}

void by_braces( Language language, const gui::TextModel &text, std::vector<std::uint16_t> &out )
{
    const bool brackets = language == Language::json;
    LexState state;
    std::vector<TokenSpan> spans;
    std::size_t depth = 0;
    for( std::size_t i = 0; i < out.size(); ++i ) {
        out[i] = clamped( depth );
        const std::string_view line = text.line( i );
        spans.clear();
        lex_line( language, line, state, spans );
        std::size_t next = 0;
        for( std::size_t at = 0; at < line.size(); ++at ) {
            while( next < spans.size() && spans[next].end <= at ) {
                ++next;
            }
            if( next < spans.size() && spans[next].begin <= at &&
                ( spans[next].kind == TokenKind::string || spans[next].kind == TokenKind::comment ||
                  spans[next].kind == TokenKind::preprocessor ) ) {
                at = spans[next].end - 1; // a string, a comment, a preprocessor line
                continue;
            }
            const char c = line[at];
            if( c == '{' || ( brackets && c == '[' ) ) {
                ++depth;
            } else if( ( c == '}' || ( brackets && c == ']' ) ) && depth > 0 ) {
                --depth;
            }
        }
    }
}

void by_indent( const gui::TextModel &text, std::size_t tab, std::vector<std::uint16_t> &out )
{
    // The file's step: its smallest indent (a tab's width when it has none).
    std::size_t step = 0;
    for( std::size_t i = 0; i < out.size(); ++i ) {
        const std::size_t columns = indent( text.line( i ), tab );
        if( columns != blank_line && columns > 0 && ( step == 0 || columns < step ) ) {
            step = columns;
        }
    }
    step = step == 0 ? tab : std::min<std::size_t>( step, 8 );
    // From the end: a blank line takes the next one's depth.
    std::size_t after = 0;
    for( std::size_t i = out.size(); i-- > 0; ) {
        const std::size_t columns = indent( text.line( i ), tab );
        if( columns != blank_line ) {
            after = columns / step;
        }
        out[i] = clamped( after );
    }
}

} // namespace

void line_depths( Language language, const gui::TextModel &text, std::size_t tab,
                  std::vector<std::uint16_t> &out )
{
    out.assign( text.line_count(), 0 );
    tab = std::max<std::size_t>( 1, tab );
    if( language == Language::cpp || language == Language::json ) {
        by_braces( language, text, out );
    } else {
        by_indent( text, tab, out );
    }
}

} // namespace sq::code
