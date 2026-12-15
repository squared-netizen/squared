// sq.text's replacements (replacement.cppm says what one may hold).

module sq.text;

import std;

namespace sq::text
{

namespace
{

[[nodiscard]] std::uint32_t narrow( std::size_t n ) noexcept
{
    return static_cast<std::uint32_t>(
        std::min<std::size_t>( n, std::numeric_limits<std::uint32_t>::max() ) );
}

[[nodiscard]] bool all_digits( std::string_view s ) noexcept
{
    return !s.empty() && std::ranges::all_of( s, []( char d ) { return d >= '0' && d <= '9'; } );
}

} // namespace

PatternResult<Replacement> Replacement::compile( std::string_view text )
{
    Replacement r;
    const auto literal = [&r]( std::string_view piece ) {
        if( !r.pieces_.empty() && r.pieces_.back().kind == Kind::Text &&
            r.pieces_.back().begin + r.pieces_.back().size == r.text_.size() ) {
            r.pieces_.back().size += narrow( piece.size() );
        } else {
            r.pieces_.push_back( Piece{ .kind = Kind::Text,
                                        .at = 0,
                                        .begin = narrow( r.text_.size() ),
                                        .size = narrow( piece.size() ) } );
        }
        r.text_ += piece;
    };
    for( std::size_t i = 0; i < text.size(); ++i ) {
        const char c = text[i];
        const char next = i + 1 < text.size() ? text[i + 1] : '\0';
        if( ( c == '{' || c == '}' ) && next == c ) {
            literal( text.substr( i, 1 ) );
            ++i;
            continue;
        }
        if( c == '\\' && ( next == 'n' || next == 't' || next == '\\' ) ) {
            literal( next == 'n' ? "\n" : next == 't' ? "\t" : "\\" );
            ++i;
            continue;
        }
        if( c == '}' ) {
            return std::unexpected(
                PatternError{ PatternErrorCode::StrayReplacementBrace, 0, narrow( i ) } );
        }
        if( c != '{' ) {
            literal( text.substr( i, 1 ) );
            continue;
        }
        const std::size_t close = text.find( '}', i );
        if( close == std::string_view::npos ) {
            return std::unexpected(
                PatternError{ PatternErrorCode::UnclosedReplacementBrace, 0, narrow( i ) } );
        }
        const std::string_view name = text.substr( i + 1, close - i - 1 );
        if( all_digits( name ) ) {
            std::uint32_t n = 0;
            const auto [end, ec] = std::from_chars( name.data(), name.data() + name.size(), n );
            if( ec != std::errc() ) {
                n = std::numeric_limits<std::uint32_t>::max(); // past any match's captures
            }
            r.pieces_.push_back(
                Piece{ .kind = Kind::Number, .at = narrow( i ), .begin = n, .size = 0 } );
        } else {
            r.pieces_.push_back( Piece{ .kind = Kind::Name,
                                        .at = narrow( i ),
                                        .begin = narrow( r.text_.size() ),
                                        .size = narrow( name.size() ) } );
            r.text_ += name;
        }
        i = close;
    }
    return r;
}

PatternResult<void> Replacement::expand( std::string_view subject, const PatternMatch &match,
                                         std::string &out ) const
{
    const std::string_view all = text_;
    for( const Piece &p : pieces_ ) {
        // Text and Name only: a Number's `begin` is no place in `text_`.
        const auto text = [&] { return all.substr( p.begin, p.size ); };
        switch( p.kind ) {
            case Kind::Text:
                out += text();
                break;
            case Kind::Number:
                if( p.begin == 0 ) {
                    out += subject.substr( match.begin, match.end - match.begin );
                } else if( p.begin <= match.captures.size() ) {
                    out += match.captures[p.begin - 1].value;
                } else {
                    return std::unexpected(
                        PatternError{ PatternErrorCode::NoSuchCaptureNumber, 0, p.at } );
                }
                break;
            case Kind::Name:
                if( const PatternCapture *capture = match.named( text() ); capture != nullptr ) {
                    out += capture->value;
                } else {
                    return std::unexpected(
                        PatternError{ PatternErrorCode::NoSuchCaptureName, 0, p.at } );
                }
                break;
        }
    }
    return {};
}

bool Replacement::fixed() const noexcept
{
    return std::ranges::all_of( pieces_, []( const Piece &p ) { return p.kind == Kind::Text; } );
}

} // namespace sq::text
