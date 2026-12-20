module sq.code;

import std;

namespace sq::code
{

namespace
{

[[nodiscard]] constexpr bool digit( char c ) noexcept
{
    return c >= '0' && c <= '9';
}

[[nodiscard]] constexpr bool name_start( char c ) noexcept
{
    return c == '_' || ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' );
}

[[nodiscard]] constexpr bool name_char( char c ) noexcept
{
    return name_start( c ) || digit( c );
}

/// Reads one snippet, its stops as it finds them (sorted by the caller).
class Reader
{
    public:
        explicit Reader( std::string_view source ) noexcept
            : source_( source )
        {}

        /// Text up to the end, or to a `}` that closes what is open (`nested`).
        void any( Snippet &out, bool nested )
        {
            while( at_ < source_.size() ) {
                const char c = source_[at_];
                if( c == '}' && nested ) {
                    return;
                }
                if( c == '\\' && at_ + 1 < source_.size() &&
                    ( source_[at_ + 1] == '$' || source_[at_ + 1] == '}' ||
                      source_[at_ + 1] == '\\' ) ) {
                    out.text += source_[at_ + 1];
                    at_ += 2;
                    continue;
                }
                if( c == '$' && dollar( out ) ) {
                    continue;
                }
                out.text += c;
                ++at_;
            }
        }

    private:
        /// `$...` at `at_`: true when it was one (read), false to keep `$` as text.
        bool dollar( Snippet &out )
        {
            const std::size_t start = at_;
            std::size_t i = at_ + 1;
            if( i < source_.size() && digit( source_[i] ) ) {
                const auto [number, next] = read_number( i );
                at_ = next;
                out.stops.push_back( { number, out.text.size(), out.text.size() } );
                return true;
            }
            if( i < source_.size() && name_start( source_[i] ) ) {
                while( i < source_.size() && name_char( source_[i] ) ) {
                    ++i;
                }
                at_ = i; // a variable with no value: nothing
                return true;
            }
            if( i >= source_.size() || source_[i] != '{' ) {
                return false;
            }
            ++i;
            if( i < source_.size() && digit( source_[i] ) ) {
                const auto [number, next] = read_number( i );
                i = next;
                if( i < source_.size() && source_[i] == '}' ) {
                    at_ = i + 1;
                    out.stops.push_back( { number, out.text.size(), out.text.size() } );
                    return true;
                }
                if( i < source_.size() && source_[i] == ':' ) {
                    at_ = i + 1;
                    const std::size_t begin = out.text.size();
                    const std::size_t index = out.stops.size();
                    out.stops.push_back( { number, begin, begin } );
                    any( out, true );
                    if( at_ >= source_.size() ) {
                        return rewind( out, start, begin, index );
                    }
                    ++at_; // the closing '}'
                    out.stops[index].end = out.text.size();
                    return true;
                }
                if( i < source_.size() && source_[i] == '|' ) {
                    return choice( out, start, number, i + 1 );
                }
                return false;
            }
            if( i < source_.size() && name_start( source_[i] ) ) {
                while( i < source_.size() && name_char( source_[i] ) ) {
                    ++i;
                }
                if( i < source_.size() && source_[i] == '}' ) {
                    at_ = i + 1;
                    return true;
                }
                if( i < source_.size() && source_[i] == ':' ) {
                    at_ = i + 1;
                    const std::size_t begin = out.text.size();
                    const std::size_t index = out.stops.size();
                    any( out, true ); // the default, as text
                    if( at_ >= source_.size() ) {
                        return rewind( out, start, begin, index );
                    }
                    ++at_;
                    return true;
                }
                if( i < source_.size() && source_[i] == '/' ) {
                    // A transform (regex, format, options): of no value, skipped.
                    int slashes = 0;
                    while( i < source_.size() && slashes < 3 ) {
                        if( source_[i] == '\\' ) {
                            i += 2;
                            continue;
                        }
                        slashes += source_[i] == '/' ? 1 : 0;
                        ++i;
                    }
                    while( i < source_.size() && source_[i] != '}' ) {
                        ++i;
                    }
                    if( i >= source_.size() ) {
                        return false;
                    }
                    at_ = i + 1;
                    return true;
                }
            }
            return false;
        }

        /// `${n|a,b|}` from just after its first `|`: the first choice's text.
        bool choice( Snippet &out, std::size_t start, std::uint32_t number, std::size_t i )
        {
            std::string first;
            bool in_first = true;
            while( i < source_.size() ) {
                const char c = source_[i];
                if( c == '\\' && i + 1 < source_.size() ) {
                    if( in_first ) {
                        first += source_[i + 1];
                    }
                    i += 2;
                    continue;
                }
                if( c == '|' ) {
                    if( i + 1 < source_.size() && source_[i + 1] == '}' ) {
                        const std::size_t begin = out.text.size();
                        out.text += first;
                        out.stops.push_back( { number, begin, out.text.size() } );
                        at_ = i + 2;
                        return true;
                    }
                    break;
                }
                if( c == ',' ) {
                    in_first = false;
                } else if( in_first ) {
                    first += c;
                }
                ++i;
            }
            at_ = start;
            return false;
        }

        /// What was read of an unclosed `${`: undone, its `$` kept as text.
        bool rewind( Snippet &out, std::size_t start, std::size_t begin, std::size_t index )
        {
            out.text.resize( begin );
            out.stops.resize( index );
            at_ = start;
            return false;
        }

        [[nodiscard]] std::pair<std::uint32_t, std::size_t> read_number( std::size_t i ) const
        {
            std::uint32_t number = 0;
            while( i < source_.size() && digit( source_[i] ) ) {
                number = std::min<std::uint32_t>(
                    ( number * 10 ) + static_cast<std::uint32_t>( source_[i] - '0' ), 1U << 20 );
                ++i;
            }
            return { number, i };
        }

        std::string_view source_;
        std::size_t at_{ 0 };
};

/// The end of the `${...}` that starts at `at`: just past its `}`, or npos.
[[nodiscard]] std::size_t construct_end( std::string_view source, std::size_t at ) noexcept
{
    int depth = 0;
    for( std::size_t i = at; i < source.size(); ++i ) {
        if( source[i] == '\\' ) {
            ++i;
            continue;
        }
        if( source[i] == '$' && i + 1 < source.size() && source[i + 1] == '{' ) {
            ++depth;
            ++i;
            continue;
        }
        if( source[i] == '}' && --depth == 0 ) {
            return i + 1;
        }
    }
    return std::string_view::npos;
}

[[nodiscard]] bool blank_since( std::string_view text, std::size_t from ) noexcept
{
    return text.substr( from ).find_first_not_of( " \t" ) == std::string_view::npos;
}

} // namespace

Snippet parse_snippet( std::string_view source )
{
    Snippet out;
    out.text.reserve( source.size() );
    Reader reader( source );
    reader.any( out, false );
    // Visited by number, 0 last; places of one number in the text's order.
    std::ranges::stable_sort( out.stops, []( const SnippetStop &a, const SnippetStop &b ) {
        const auto key = []( std::uint32_t n ) {
            return n == 0 ? std::numeric_limits<std::uint64_t>::max() : std::uint64_t{ n };
        };
        return key( a.number ) < key( b.number );
    } );
    if( std::ranges::none_of( out.stops, []( const SnippetStop &s ) { return s.number == 0; } ) ) {
        out.stops.push_back( { 0, out.text.size(), out.text.size() } );
    }
    return out;
}

std::string shape_snippet( std::string_view source, const SnippetShape &shape )
{
    std::string out;
    out.reserve( source.size() + 16 );
    std::size_t depth = 0;
    std::size_t line_start = 0; // where `out`'s current line starts
    const auto indent_line = [&]( std::size_t levels ) {
        // The current line's indent, if nothing but indent is on it yet.
        out.resize( line_start );
        for( std::size_t k = 0; k < levels; ++k ) {
            out += shape.indent;
        }
    };
    for( std::size_t i = 0; i < source.size(); ++i ) {
        const char c = source[i];
        if( c == '\\' && i + 1 < source.size() ) {
            out += c;
            out += source[++i];
            continue;
        }
        if( c == '$' && i + 1 < source.size() && source[i + 1] == '{' ) {
            const std::size_t end = construct_end( source, i );
            if( end != std::string_view::npos ) {
                out += source.substr( i, end - i );
                i = end - 1;
                continue;
            }
        }
        if( c == '{' ) {
            if( shape.braces == BraceStyle::allman && !blank_since( out, line_start ) ) {
                while( !out.empty() && ( out.back() == ' ' || out.back() == '\t' ) ) {
                    out.pop_back();
                }
                out += '\n';
                line_start = out.size();
                indent_line( depth );
            }
            out += c;
            ++depth;
            continue;
        }
        if( c == '}' ) {
            depth -= depth > 0 ? 1 : 0;
            if( blank_since( out, line_start ) ) {
                indent_line( depth );
            }
            out += c;
            continue;
        }
        if( c == '\n' ) {
            out += c;
            line_start = out.size();
            indent_line( depth );
            while( i + 1 < source.size() && ( source[i + 1] == ' ' || source[i + 1] == '\t' ) ) {
                ++i; // the source's own indent, replaced by the shape's
            }
            continue;
        }
        out += c;
    }
    return out;
}

} // namespace sq::code
