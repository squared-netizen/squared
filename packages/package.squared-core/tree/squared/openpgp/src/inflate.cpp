module sq.openpgp;

import sq.crypto;
import std;
import :src.inflate;
import :src.packet;

namespace sq::openpgp::detail
{

bool InflateSource::Code::make( std::span<const std::uint8_t> lengths ) noexcept
{
    count.fill( 0 );
    for( const std::uint8_t length : lengths ) {
        ++count[length];
    }
    count[0] = 0;
    int left = 1;
    for( std::size_t length = 1; length < 16; ++length ) {
        left = ( left * 2 ) - count[length];
        if( left < 0 ) {
            return false; // more codes than there is room for
        }
    }
    std::array<std::uint16_t, 16> at{};
    for( std::size_t length = 1; length < 15; ++length ) {
        at[length + 1] = static_cast<std::uint16_t>( at[length] + count[length] );
    }
    unsigned used = 0;
    for( std::size_t i = 0; i < lengths.size(); ++i ) {
        if( lengths[i] != 0 ) {
            symbol[at[lengths[i]]++] = static_cast<std::uint16_t>( i );
            ++used;
        }
    }
    // A code with room left over is allowed only to a lone symbol, or none.
    return left == 0 || used <= 1;
}

PgpResult<std::uint32_t> InflateSource::bits( unsigned count )
{
    while( held_count_ < count ) {
        const auto c = in_.get();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( *c < 0 ) {
            return failed( PgpErrorCode::Truncated );
        }
        held_ |= static_cast<std::uint32_t>( *c ) << held_count_;
        held_count_ = static_cast<std::uint8_t>( held_count_ + 8 );
    }
    const std::uint32_t out = held_ & ( ( std::uint32_t{ 1 } << count ) - 1U );
    held_ >>= count;
    held_count_ = static_cast<std::uint8_t>( held_count_ - count );
    return out;
}

PgpResult<unsigned> InflateSource::symbol( const Code &code )
{
    unsigned value = 0;
    unsigned first = 0;
    unsigned at = 0;
    for( std::size_t length = 1; length < 16; ++length ) {
        const auto bit = bits( 1 );
        if( !bit.has_value() ) {
            return std::unexpected( bit.error() );
        }
        value |= *bit;
        const unsigned count = code.count[length];
        if( value < first + count ) {
            return unsigned{ code.symbol[at + ( value - first )] };
        }
        at += count;
        first = ( first + count ) << 1U;
        value <<= 1U;
    }
    return failed( PgpErrorCode::Damaged );
}

PgpResult<void> InflateSource::read_codes()
{
    static constexpr std::array<std::uint8_t, 19> order{ 16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                         11, 4,  12, 3, 13, 2, 14, 1, 15 };
    const auto counts = bits( 14 );
    if( !counts.has_value() ) {
        return std::unexpected( counts.error() );
    }
    const std::size_t letters = ( *counts & 31U ) + 257;
    const std::size_t distances = ( ( *counts >> 5U ) & 31U ) + 1;
    const std::size_t named = ( *counts >> 10U ) + 4;
    if( letters > 286 || distances > 30 ) {
        return failed( PgpErrorCode::Damaged );
    }
    std::array<std::uint8_t, 320> lengths{};
    for( std::size_t i = 0; i < named; ++i ) {
        const auto length = bits( 3 );
        if( !length.has_value() ) {
            return std::unexpected( length.error() );
        }
        lengths[order[i]] = static_cast<std::uint8_t>( *length );
    }
    Code code;
    if( !code.make( std::span( lengths ).first( 19 ) ) ) {
        return failed( PgpErrorCode::Damaged );
    }
    lengths.fill( 0 );
    for( std::size_t i = 0; i < letters + distances; ) {
        const auto s = symbol( code );
        if( !s.has_value() ) {
            return std::unexpected( s.error() );
        }
        if( *s < 16 ) {
            lengths[i++] = static_cast<std::uint8_t>( *s );
            continue;
        }
        const auto more = bits( *s == 16 ? 2 : *s == 17 ? 3 : 7 );
        if( !more.has_value() ) {
            return std::unexpected( more.error() );
        }
        const std::size_t repeat = *more + ( *s == 18 ? 11U : 3U );
        if( ( *s == 16 && i == 0 ) || i + repeat > letters + distances ) {
            return failed( PgpErrorCode::Damaged );
        }
        const std::uint8_t length = *s == 16 ? lengths[i - 1] : std::uint8_t{ 0 };
        std::fill_n( lengths.begin() + static_cast<std::ptrdiff_t>( i ), repeat, length );
        i += repeat;
    }
    if( lengths[256] == 0 || !letters_.make( std::span( lengths ).first( letters ) ) ||
        !distances_.make( std::span( lengths ).subspan( letters, distances ) ) ) {
        return failed( PgpErrorCode::Damaged );
    }
    return {};
}

PgpResult<void> InflateSource::begin_block()
{
    if( last_ ) {
        if( zlib_ ) {
            // What is left of the byte goes; then Adler's sum, highest first.
            held_ = 0;
            held_count_ = 0;
            std::uint32_t sum = 0;
            for( int i = 0; i < 4; ++i ) {
                const auto b = bits( 8 );
                if( !b.has_value() ) {
                    return std::unexpected( b.error() );
                }
                sum = ( sum << 8U ) | *b;
            }
            if( sum != ( ( sum_b_ << 16U ) | sum_a_ ) ) {
                return failed( PgpErrorCode::Damaged );
            }
        }
        state_ = State::End;
        return {};
    }
    const auto head = bits( 3 );
    if( !head.has_value() ) {
        return std::unexpected( head.error() );
    }
    last_ = ( *head & 1U ) != 0;
    switch( *head >> 1U ) {
        case 0: {
            held_ = 0;
            held_count_ = 0;
            const auto size = bits( 16 );
            const auto check = size.has_value() ? bits( 16 ) : size;
            if( !check.has_value() ) {
                return std::unexpected( check.error() );
            }
            if( *size != ( *check ^ 0xffffU ) ) {
                return failed( PgpErrorCode::Damaged );
            }
            left_ = *size;
            state_ = State::Stored;
            return {};
        }
        case 1: {
            std::array<std::uint8_t, 288> lengths{};
            for( std::size_t i = 0; i < lengths.size(); ++i ) {
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            }
            static_cast<void>( letters_.make( lengths ) );
            lengths.fill( 5 );
            static_cast<void>( distances_.make( std::span( lengths ).first( 30 ) ) );
            break;
        }
        case 2:
            if( auto r = read_codes(); !r.has_value() ) {
                return r;
            }
            break;
        default:
            return failed( PgpErrorCode::Damaged );
    }
    left_ = 0;
    state_ = State::Coded;
    return {};
}

PgpResult<std::size_t> InflateSource::read( MutableBytes out )
{
    static constexpr std::array<std::uint16_t, 29> run_base{ 3,   4,   5,   6,   7,  8,  9,  10,
                                                             11,  13,  15,  17,  19, 23, 27, 31,
                                                             35,  43,  51,  59,  67, 83, 99, 115,
                                                             131, 163, 195, 227, 258 };
    static constexpr std::array<std::uint8_t, 29> run_more{ 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
                                                            1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                                            4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static constexpr std::array<std::uint16_t, 30> back_base{
        1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    if( state_ == State::Start ) {
        if( zlib_ ) {
            const auto head = bits( 16 );
            if( !head.has_value() ) {
                return std::unexpected( head.error() );
            }
            const std::uint32_t swapped = ( ( *head & 0xffU ) << 8U ) | ( *head >> 8U );
            if( ( *head & 15U ) != 8 || swapped % 31 != 0 || ( *head & 0x2000U ) != 0 ) {
                return failed( PgpErrorCode::Damaged );
            }
        }
        state_ = State::Block;
    }
    std::size_t made = 0;
    while( made < out.size() && state_ != State::End ) {
        if( state_ == State::Block ) {
            if( auto r = begin_block(); !r.has_value() ) {
                return std::unexpected( r.error() );
            }
            continue;
        }
        if( state_ == State::Stored ) {
            if( left_ == 0 ) {
                state_ = State::Block;
                continue;
            }
            const auto b = bits( 8 );
            if( !b.has_value() ) {
                return std::unexpected( b.error() );
            }
            put( static_cast<std::uint8_t>( *b ) );
            out[made++] = static_cast<std::uint8_t>( *b );
            --left_;
            continue;
        }
        if( left_ != 0 ) {
            const std::uint8_t byte = window_[( written_ - distance_ ) % window_size];
            put( byte );
            out[made++] = byte;
            --left_;
            continue;
        }
        const auto s = symbol( letters_ );
        if( !s.has_value() ) {
            return std::unexpected( s.error() );
        }
        if( *s < 256 ) {
            put( static_cast<std::uint8_t>( *s ) );
            out[made++] = static_cast<std::uint8_t>( *s );
            continue;
        }
        if( *s == 256 ) {
            state_ = State::Block;
            continue;
        }
        const std::size_t run = *s - 257U;
        if( run >= run_base.size() ) {
            return failed( PgpErrorCode::Damaged );
        }
        const auto longer = bits( run_more[run] );
        if( !longer.has_value() ) {
            return std::unexpected( longer.error() );
        }
        const auto back = symbol( distances_ );
        if( !back.has_value() ) {
            return std::unexpected( back.error() );
        }
        if( *back >= back_base.size() ) {
            return failed( PgpErrorCode::Damaged );
        }
        const auto further = bits( *back < 4 ? 0 : ( *back / 2 ) - 1 );
        if( !further.has_value() ) {
            return std::unexpected( further.error() );
        }
        left_ = run_base[run] + *longer;
        distance_ = back_base[*back] + *further;
        if( distance_ > written_ ) {
            return failed( PgpErrorCode::Damaged );
        }
    }
    return made;
}

} // namespace sq::openpgp::detail
