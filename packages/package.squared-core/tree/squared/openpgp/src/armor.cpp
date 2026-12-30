module sq.openpgp;

import sq.crypto;
import std;

namespace sq::openpgp
{

namespace
{

constexpr std::string_view alphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/// The longest header, and the longest line of a text signed as it stands.
constexpr std::size_t header_limit = std::size_t{ 8 } << 10U;
constexpr std::size_t text_limit = std::size_t{ 64 } << 20U;

int value_of( int c ) noexcept
{
    if( c >= 'A' && c <= 'Z' ) {
        return c - 'A';
    }
    if( c >= 'a' && c <= 'z' ) {
        return c - 'a' + 26;
    }
    if( c >= '0' && c <= '9' ) {
        return c - '0' + 52;
    }
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

struct Name
{
        std::string_view text{};
        ArmorKind kind{ ArmorKind::None };
};

constexpr std::array<Name, 6> names{ {
    { "MESSAGE", ArmorKind::Message },
    { "PUBLIC KEY BLOCK", ArmorKind::PublicKey },
    { "PRIVATE KEY BLOCK", ArmorKind::PrivateKey },
    { "SIGNATURE", ArmorKind::Signature },
    { "SIGNED MESSAGE", ArmorKind::SignedText },
    { "SECRET KEY BLOCK", ArmorKind::PrivateKey }, // PGP's old word for it
} };

std::string_view name_of( ArmorKind kind ) noexcept
{
    for( const Name &name : names ) {
        if( name.kind == kind ) {
            return name.text;
        }
    }
    return {};
}

std::string_view without_end( std::string_view line, std::string_view what ) noexcept
{
    const std::size_t last = line.find_last_not_of( what );
    return last == std::string_view::npos ? std::string_view() : line.substr( 0, last + 1 );
}

constexpr std::string_view blanks = " \t\r";

} // namespace

PgpResult<int> ArmorSource::peek()
{
    if( at_ == end_ ) {
        const auto got = under_.read( held_ );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        at_ = 0;
        end_ = *got;
        if( end_ == 0 ) {
            return -1;
        }
    }
    return held_[at_];
}

PgpResult<int> ArmorSource::get()
{
    auto c = peek();
    if( c.has_value() && *c >= 0 ) {
        ++at_;
        ++taken_;
    }
    return c;
}

PgpResult<bool> ArmorSource::line( std::string &out, std::size_t limit )
{
    // A line past the limit is an error, never a shorter line.
    out.clear();
    for( ;; ) {
        const auto c = get();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( *c < 0 ) {
            return !out.empty();
        }
        if( *c == '\n' ) {
            return true;
        }
        if( out.size() == limit ) {
            return failed( PgpErrorCode::TooLarge, 0, taken_ );
        }
        out.push_back( static_cast<char>( *c ) );
    }
}

PgpResult<ArmorKind> ArmorSource::find_block()
{
    constexpr std::string_view begin = "-----BEGIN PGP ";
    // A line that is no beginning may be of any length: only its start is kept.
    std::string line_text;
    for( bool ended = false; !ended; ) {
        line_text.clear();
        for( ;; ) {
            const auto c = get();
            if( !c.has_value() ) {
                return std::unexpected( c.error() );
            }
            if( *c < 0 || *c == '\n' ) {
                ended = *c < 0;
                break;
            }
            if( line_text.size() < 80 ) {
                line_text.push_back( static_cast<char>( *c ) );
            }
        }
        std::string_view text = without_end( line_text, blanks );
        if( !text.starts_with( begin ) || !text.ends_with( "-----" ) ) {
            continue;
        }
        text = text.substr( begin.size(), text.size() - begin.size() - 5 );
        for( const Name &name : names ) {
            if( name.text == text ) {
                name_ = text;
                kind_ = name.kind;
                bits_ = 0;
                bit_count_ = 0;
                done_ = false;
                if( kind_ != ArmorKind::SignedText ) {
                    if( auto r = skip_headers(); !r.has_value() ) {
                        return std::unexpected( r.error() );
                    }
                }
                return kind_;
            }
        }
    }
    return failed( PgpErrorCode::NotOpenPgp );
}

PgpResult<void> ArmorSource::skip_headers()
{
    std::string text;
    for( ;; ) {
        const auto more = line( text, header_limit );
        if( !more.has_value() ) {
            return std::unexpected( more.error() );
        }
        if( !*more ) {
            return failed( PgpErrorCode::Truncated, 0, taken_ );
        }
        if( without_end( text, blanks ).empty() ) {
            line_start_ = true;
            return {};
        }
        // "Version: ...", "Comment: ...": nothing goes by them.
        if( text.find( ':' ) == std::string::npos ) {
            return failed( PgpErrorCode::Damaged, 0, taken_ );
        }
    }
}

PgpResult<ArmorKind> ArmorSource::start()
{
    const auto first = peek();
    if( !first.has_value() ) {
        return std::unexpected( first.error() );
    }
    if( *first < 0 ) {
        return failed( PgpErrorCode::NotOpenPgp );
    }
    // Every packet's first byte has its high bit set, and no ASCII has.
    if( ( *first & 0x80 ) != 0 && *first != 0xef ) { // 0xef: a text's byte order mark
        return kind_ = ArmorKind::None;
    }
    return find_block();
}

PgpResult<ArmorKind> ArmorSource::next_block()
{
    if( kind_ == ArmorKind::None ) {
        return failed( PgpErrorCode::NotOpenPgp );
    }
    return find_block();
}

PgpResult<std::size_t> ArmorSource::read( MutableBytes out )
{
    if( kind_ == ArmorKind::None ) {
        // Binary: what is held, then straight from below.
        if( at_ < end_ ) {
            const std::size_t size = std::min( out.size(), end_ - at_ );
            std::copy_n( held_.begin() + static_cast<std::ptrdiff_t>( at_ ), size, out.begin() );
            at_ += size;
            return size;
        }
        return under_.read( out );
    }
    std::size_t made = 0;
    while( made < out.size() && !done_ ) {
        const auto c = peek();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( *c < 0 ) {
            return failed( PgpErrorCode::Truncated, 0, taken_ );
        }
        if( ( *c == '=' && line_start_ ) || ( *c == '-' && line_start_ ) || *c == '=' ) {
            // The padding, the checksum's line and the last line.
            std::string text;
            for( ;; ) {
                const auto more = line( text, 128 );
                if( !more.has_value() ) {
                    return std::unexpected( more.error() );
                }
                if( !*more ) {
                    return failed( PgpErrorCode::Truncated, 0, taken_ );
                }
                const std::string_view shown = without_end( text, blanks );
                if( shown.starts_with( "-----END PGP " ) ) {
                    if( shown != std::format( "-----END PGP {}-----", name_ ) ) {
                        return failed( PgpErrorCode::Damaged, 0, taken_ );
                    }
                    break;
                }
                if( !shown.empty() && shown.front() != '=' ) {
                    return failed( PgpErrorCode::Damaged, 0, taken_ );
                }
            }
            // Fewer than a byte's bits are left over, and they are zero.
            if( bit_count_ >= 6 || bits_ != 0 ) {
                return failed( PgpErrorCode::Damaged, 0, taken_ );
            }
            done_ = true;
            break;
        }
        ++at_;
        ++taken_;
        if( *c == '\n' ) {
            line_start_ = true;
            continue;
        }
        if( *c == ' ' || *c == '\t' || *c == '\r' ) {
            continue;
        }
        const int value = value_of( *c );
        if( value < 0 ) {
            return failed( PgpErrorCode::Damaged, 0, taken_ );
        }
        line_start_ = false;
        bits_ = ( bits_ << 6U ) | static_cast<std::uint32_t>( value );
        bit_count_ = static_cast<std::uint8_t>( bit_count_ + 6 );
        if( bit_count_ >= 8 ) {
            bit_count_ = static_cast<std::uint8_t>( bit_count_ - 8 );
            out[made++] = static_cast<std::uint8_t>( bits_ >> bit_count_ );
            bits_ &= ( 1U << bit_count_ ) - 1U;
        }
    }
    return made;
}

PgpResult<std::vector<std::uint8_t>> ArmorSource::signed_text()
{
    if( kind_ != ArmorKind::SignedText ) {
        return failed( PgpErrorCode::WrongKind );
    }
    // "Hash: SHA512" is the one header there may be. Any other is refused:
    // a reader that ignored it would show a text that was not what was meant.
    std::string text;
    for( ;; ) {
        const auto more = line( text, header_limit );
        if( !more.has_value() ) {
            return std::unexpected( more.error() );
        }
        if( !*more ) {
            return failed( PgpErrorCode::Truncated, 0, taken_ );
        }
        if( text.empty() || text == "\r" ) {
            break;
        }
        if( !text.starts_with( "Hash: " ) ) {
            return failed( PgpErrorCode::Damaged, 0, taken_ );
        }
    }
    std::vector<std::uint8_t> out;
    for( bool first = true;; first = false ) {
        const auto more = line( text, text_limit );
        if( !more.has_value() ) {
            return std::unexpected( more.error() );
        }
        if( !*more ) {
            return failed( PgpErrorCode::Truncated, 0, taken_ );
        }
        std::string_view shown = text;
        if( shown.starts_with( "-----BEGIN PGP SIGNATURE-----" ) &&
            without_end( shown, blanks ).size() == 29 ) {
            break;
        }
        if( shown.starts_with( '-' ) ) {
            if( !shown.starts_with( "- " ) ) {
                return failed( PgpErrorCode::Damaged, 0, taken_ );
            }
            shown.remove_prefix( 2 );
        }
        shown = without_end( shown, blanks );
        if( out.size() + shown.size() > text_limit ) {
            return failed( PgpErrorCode::TooLarge );
        }
        if( !first ) {
            out.push_back( '\r' );
            out.push_back( '\n' );
        }
        out.insert( out.end(), shown.begin(), shown.end() );
    }
    name_ = "SIGNATURE";
    kind_ = ArmorKind::Signature;
    if( auto r = skip_headers(); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return out;
}

PgpResult<void> ArmorSink::begin()
{
    begun_ = true;
    const std::string line_text = std::format( "-----BEGIN PGP {}-----\n\n", name_of( kind_ ) );
    return under_.write( as_bytes( line_text ) );
}

PgpResult<void> ArmorSink::line()
{
    std::array<std::uint8_t, 65> text{};
    std::size_t size = 0;
    for( std::size_t i = 0; i < held_size_; i += 3 ) {
        const auto at = [&]( std::size_t k ) {
            return i + k < held_size_ ? std::uint32_t{ held_[i + k] } : 0U;
        };
        const std::uint32_t three = ( at( 0 ) << 16U ) | ( at( 1 ) << 8U ) | at( 2 );
        for( std::size_t k = 0; k < 4; ++k ) {
            text[size++] = i + k > held_size_
                               ? std::uint8_t{ '=' }
                               : static_cast<std::uint8_t>(
                                     alphabet[( three >> ( 18 - ( 6 * k ) ) ) & 63U] );
        }
    }
    text[size++] = '\n';
    held_size_ = 0;
    return under_.write( Bytes( text ).first( size ) );
}

PgpResult<void> ArmorSink::write( Bytes bytes )
{
    if( !begun_ ) {
        if( auto r = begin(); !r.has_value() ) {
            return r;
        }
    }
    for( const std::uint8_t b : bytes ) {
        sum_ ^= std::uint32_t{ b } << 16U;
        for( int i = 0; i < 8; ++i ) {
            sum_ = ( sum_ << 1U ) ^ ( ( ( sum_ >> 23U ) & 1U ) * 0x1864cfbU );
        }
        held_[held_size_++] = b;
        if( held_size_ == held_.size() ) {
            if( auto r = line(); !r.has_value() ) {
                return r;
            }
        }
    }
    return {};
}

PgpResult<void> ArmorSink::finish()
{
    if( !begun_ ) {
        if( auto r = begin(); !r.has_value() ) {
            return r;
        }
    }
    if( held_size_ != 0 ) {
        if( auto r = line(); !r.has_value() ) {
            return r;
        }
    }
    std::string end = "=";
    for( int i = 3; i >= 0; --i ) {
        end.push_back( alphabet[( sum_ >> ( 6 * i ) ) & 63U] );
    }
    end += std::format( "\n-----END PGP {}-----\n", name_of( kind_ ) );
    return under_.write( as_bytes( end ) );
}

} // namespace sq::openpgp
