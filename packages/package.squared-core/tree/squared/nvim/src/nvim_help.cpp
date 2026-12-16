module sq.nvim;

import std;

namespace sq::nvim
{

namespace
{

[[nodiscard]] bool blank( char c ) noexcept
{
    return c == ' ' || c == '\t';
}

/// The next line of `text` from `at` (moved past it), without its newline.
[[nodiscard]] std::string_view next_line( std::string_view text, std::size_t &at ) noexcept
{
    const std::size_t end = std::min( text.find( '\n', at ), text.size() );
    std::string_view line = text.substr( at, end - at );
    at = end + 1;
    if( !line.empty() && line.back() == '\r' ) {
        line.remove_suffix( 1 );
    }
    return line;
}

/// Where `line` defines a tag (`*x*`, with blanks or an end on both sides)
/// at or after `from`: the opening star; npos when it defines none. `tag`
/// given: that tag only.
[[nodiscard]] std::size_t tag_at( std::string_view line, std::size_t from,
                                  std::string_view tag = {} ) noexcept
{
    for( std::size_t star = line.find( '*', from ); star != std::string_view::npos;
         star = line.find( '*', star + 1 ) ) {
        if( star > 0 && !blank( line[star - 1] ) ) {
            continue;
        }
        const std::size_t close = line.find( '*', star + 1 );
        if( close == std::string_view::npos ) {
            return std::string_view::npos;
        }
        const std::string_view inside = line.substr( star + 1, close - star - 1 );
        const bool ends = close + 1 == line.size() || blank( line[close + 1] );
        if( !inside.empty() && ends &&
            std::ranges::none_of( inside, []( char c ) { return blank( c ); } ) &&
            ( tag.empty() || inside == tag ) ) {
            return star;
        }
    }
    return std::string_view::npos;
}

/// A rule between sections: ten or more of '=' or '-', and nothing else.
[[nodiscard]] bool rule( std::string_view line ) noexcept
{
    return line.size() >= 10 && ( line.front() == '=' || line.front() == '-' ) &&
           line.find_first_not_of( line.front() ) == std::string_view::npos;
}

/// `line` for a card: its markup out, its tabs expanded, no blanks at its end.
[[nodiscard]] std::string clean( std::string_view line )
{
    std::string out;
    out.reserve( line.size() );
    std::size_t i = 0;
    if( !line.empty() && line.front() == '<' ) {
        i = 1; // an example's end
    }
    while( i < line.size() ) {
        const char c = line[i];
        if( c == '*' && tag_at( line, i ) == i ) {
            i = line.find( '*', i + 1 ) + 1; // a tag defined: not for reading
            continue;
        }
        if( c == '|' ) {
            const std::size_t close = line.find( '|', i + 1 );
            const std::string_view inside = close == std::string_view::npos
                                                ? std::string_view{}
                                                : line.substr( i + 1, close - i - 1 );
            if( !inside.empty() &&
                std::ranges::none_of( inside, []( char d ) { return blank( d ); } ) ) {
                out += inside; // a link: its words
                i = close + 1;
                continue;
            }
        }
        if( c == '\t' ) {
            out.append( 8 - ( out.size() % 8 ), ' ' );
        } else {
            out += c;
        }
        ++i;
    }
    while( !out.empty() && blank( out.back() ) ) {
        out.pop_back();
    }
    // A heading's '~', an example's '>' (alone, or after a blank).
    if( !out.empty() && ( out.back() == '~' || out.back() == '>' ) &&
        ( out.size() == 1 || blank( out[out.size() - 2] ) ) ) {
        out.pop_back();
        while( !out.empty() && blank( out.back() ) ) {
            out.pop_back();
        }
    }
    return out;
}

} // namespace

std::string_view help_file_of( std::string_view tags, std::string_view tag ) noexcept
{
    std::size_t at = 0;
    while( at < tags.size() ) {
        const std::string_view line = next_line( tags, at );
        if( line.size() <= tag.size() || !line.starts_with( tag ) || line[tag.size()] != '\t' ) {
            continue;
        }
        const std::string_view rest = line.substr( tag.size() + 1 );
        return rest.substr( 0, std::min( rest.find( '\t' ), rest.size() ) );
    }
    return {};
}

std::string help_entry( std::string_view help, std::string_view tag, std::size_t most_lines )
{
    if( tag.empty() ) {
        return {};
    }
    std::size_t at = 0;
    bool found = false;
    while( at < help.size() && !found ) {
        const std::size_t start = at;
        found = tag_at( next_line( help, at ), 0, tag ) != std::string_view::npos;
        if( found ) {
            at = start;
        }
    }
    if( !found ) {
        return {};
    }
    std::vector<std::string> lines;
    bool said = false; // a line of words, not only tags, so far
    bool after_blank = false;
    // The limit counts lines of the entry, from its first with words.
    for( bool first = true; at < help.size() && lines.size() < most_lines; first = false ) {
        const std::string_view line = next_line( help, at );
        if( rule( line ) ) {
            break;
        }
        const bool defines = tag_at( line, 0 ) != std::string_view::npos;
        if( !first && said && after_blank && defines ) {
            break; // the next entry
        }
        std::string text = clean( line );
        after_blank = text.empty();
        said = said || !text.empty();
        if( said && !( text.empty() && lines.back().empty() ) ) {
            lines.push_back( std::move( text ) ); // blank lines kept one at a time
        }
    }
    while( !lines.empty() && lines.back().empty() ) {
        lines.pop_back();
    }
    std::string out;
    for( const std::string &line : lines ) {
        if( !out.empty() || &line != lines.data() ) {
            out += '\n';
        }
        out += line;
    }
    return out;
}

} // namespace sq::nvim
