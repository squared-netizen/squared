module;

#include <cassert>

module sq.crypto;

import std;
import :src.number;

namespace sq::crypto::detail
{

namespace
{

__extension__ using Wide = unsigned __int128;

/** @brief a * b + c + d, which always fits: its low limb, the high one in `carry`. */
Limb multiply_add( Limb a, Limb b, Limb c, Limb &carry ) noexcept
{
    const Wide sum = ( Wide{ a } * b ) + c + carry;
    carry = static_cast<Limb>( sum >> 64U );
    return static_cast<Limb>( sum );
}

} // namespace

bool from_bytes( Limbs out, Bytes in ) noexcept
{
    std::ranges::fill( out, 0U );
    std::uint8_t over = 0;
    for( std::size_t i = 0; i < in.size(); ++i ) {
        const std::uint8_t byte = in[in.size() - 1 - i];
        if( i / 8 < out.size() ) {
            out[i / 8] |= Limb{ byte } << ( 8 * ( i % 8 ) );
        } else {
            over |= byte;
        }
    }
    return over == 0;
}

void to_bytes( MutableBytes out, ConstLimbs in ) noexcept
{
    for( std::size_t i = 0; i < out.size(); ++i ) {
        const Limb limb = i / 8 < in.size() ? in[i / 8] : 0;
        out[out.size() - 1 - i] = static_cast<std::uint8_t>( limb >> ( 8 * ( i % 8 ) ) );
    }
}

Limb add( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept
{
    Limb carry = 0;
    for( std::size_t i = 0; i < out.size(); ++i ) {
        const Wide sum = Wide{ a[i] } + b[i] + carry;
        out[i] = static_cast<Limb>( sum );
        carry = static_cast<Limb>( sum >> 64U );
    }
    return carry;
}

Limb subtract( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept
{
    Limb borrow = 0;
    for( std::size_t i = 0; i < out.size(); ++i ) {
        const Wide difference = Wide{ a[i] } - b[i] - borrow;
        out[i] = static_cast<Limb>( difference );
        borrow = static_cast<Limb>( difference >> 64U ) & 1U;
    }
    return borrow;
}

void multiply( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept
{
    assert( out.size() == a.size() + b.size() );
    std::ranges::fill( out, 0U );
    for( std::size_t i = 0; i < a.size(); ++i ) {
        Limb carry = 0;
        for( std::size_t j = 0; j < b.size(); ++j ) {
            out[i + j] = multiply_add( a[i], b[j], out[i + j], carry );
        }
        out[i + b.size()] = carry;
    }
}

void modulo( Limbs out, ConstLimbs in, ConstLimbs m )
{
    assert( out.size() == m.size() );
    const std::size_t n = m.size();
    Scratch kept( 2 * n );
    const Limbs r = kept.all().first( n );
    const Limbs less = kept.all().subspan( n );
    std::ranges::fill( r, 0U );
    for( std::size_t i = in.size() * 64; i > 0; --i ) {
        Limb bit = ( in[( i - 1 ) / 64] >> ( ( i - 1 ) % 64 ) ) & 1U;
        for( Limb &limb : r ) {
            const Limb next = limb >> 63U;
            limb = ( limb << 1U ) | bit;
            bit = next;
        }
        const Limb borrow = subtract( less, r, m );
        // Taken away when it fits, or when the shift carried out of the top.
        select( r, Limb{ 0 } - ( bit | ( borrow ^ 1U ) ), less, r );
    }
    std::ranges::copy( r, out.begin() );
}

Limb zero_mask( ConstLimbs a ) noexcept
{
    Limb any = 0;
    for( const Limb limb : a ) {
        any |= limb;
    }
    return ( ( any | ( Limb{ 0 } - any ) ) >> 63U ) - 1U;
}

void select( Limbs out, Limb mask, ConstLimbs a, ConstLimbs b ) noexcept
{
    for( std::size_t i = 0; i < out.size(); ++i ) {
        out[i] = ( a[i] & mask ) | ( b[i] & ~mask );
    }
}

Limb less_mask( ConstLimbs a, ConstLimbs b ) noexcept
{
    Limb borrow = 0;
    for( std::size_t i = 0; i < a.size(); ++i ) {
        const Wide difference = Wide{ a[i] } - b[i] - borrow;
        borrow = static_cast<Limb>( difference >> 64U ) & 1U;
    }
    return Limb{ 0 } - borrow;
}

std::size_t bits_public( ConstLimbs a ) noexcept
{
    for( std::size_t i = a.size(); i > 0; --i ) {
        if( a[i - 1] != 0 ) {
            return ( ( i - 1 ) * 64 ) + static_cast<std::size_t>( std::bit_width( a[i - 1] ) );
        }
    }
    return 0;
}

Modulus::Modulus( ConstLimbs m )
    : m_( m.size() )
    , r2_( m.size() )
    , one_( m.size() )
{
    std::ranges::copy( m, m_.all().begin() );
    assert( !m.empty() && m.size() <= max_limbs && ( m[0] & 1U ) == 1 );
    // -1/m modulo 2^64, by Newton's steps: each doubles the bits that are right.
    Limb inverse = 1;
    for( int i = 0; i < 6; ++i ) {
        inverse *= 2U - ( m[0] * inverse );
    }
    negative_inverse_ = Limb{ 0 } - inverse;

    std::vector<Limb> power( ( 2 * m.size() ) + 1 );
    power[m.size()] = 1;
    modulo( one_.all(), ConstLimbs( power ).first( m.size() + 1 ), m );
    power[m.size()] = 0;
    power[2 * m.size()] = 1;
    modulo( r2_.all(), power, m );
}

void Modulus::multiply( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept
{
    const std::size_t n = size();
    const ConstLimbs m = value();
    std::array<Limb, max_limbs + 2> t; // only the first n + 2 are used, zeroed here
    std::fill_n( t.begin(), n + 2, Limb{ 0 } );
    for( std::size_t i = 0; i < n; ++i ) {
        Limb carry = 0;
        for( std::size_t j = 0; j < n; ++j ) {
            t[j] = multiply_add( a[i], b[j], t[j], carry );
        }
        const Wide top = Wide{ t[n] } + carry;
        t[n] = static_cast<Limb>( top );
        t[n + 1] = static_cast<Limb>( top >> 64U );

        const Limb q = t[0] * negative_inverse_;
        carry = 0;
        static_cast<void>( multiply_add( q, m[0], t[0], carry ) );
        for( std::size_t j = 1; j < n; ++j ) {
            t[j - 1] = multiply_add( q, m[j], t[j], carry );
        }
        const Wide next = Wide{ t[n] } + carry;
        t[n - 1] = static_cast<Limb>( next );
        t[n] = t[n + 1] + static_cast<Limb>( next >> 64U );
    }
    // Below 2m: m taken away once, or not, by a mask.
    std::array<Limb, max_limbs> less;
    const Limb borrow =
        detail::subtract( Limbs( less ).first( n ), Limbs( t ).first( n ), value() );
    const Limb keep = Limb{ 0 } - ( borrow & ( t[n] ^ 1U ) );
    select( out, keep, Limbs( t ).first( n ), Limbs( less ).first( n ) );
}

void Modulus::out( Limbs out, ConstLimbs a ) const noexcept
{
    std::array<Limb, max_limbs> one{};
    one[0] = 1;
    multiply( out, a, ConstLimbs( one ).first( size() ) );
}

void Modulus::add( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept
{
    const std::size_t n = size();
    std::array<Limb, max_limbs> sum;
    std::array<Limb, max_limbs> less;
    const Limb carry = detail::add( Limbs( sum ).first( n ), a, b );
    const Limb borrow =
        detail::subtract( Limbs( less ).first( n ), Limbs( sum ).first( n ), value() );
    select( out, Limb{ 0 } - ( borrow & ( carry ^ 1U ) ), Limbs( sum ).first( n ),
            Limbs( less ).first( n ) );
}

void Modulus::subtract( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept
{
    const std::size_t n = size();
    std::array<Limb, max_limbs> difference;
    std::array<Limb, max_limbs> more;
    const Limb borrow = detail::subtract( Limbs( difference ).first( n ), a, b );
    detail::add( Limbs( more ).first( n ), Limbs( difference ).first( n ), value() );
    select( out, Limb{ 0 } - borrow, Limbs( more ).first( n ), Limbs( difference ).first( n ) );
}

void Modulus::power( Limbs out, ConstLimbs a, ConstLimbs e ) const
{
    // Four bits at a time; every entry of the table is read for each.
    const std::size_t n = size();
    Scratch kept( 18 * n );
    const Limbs table = kept.all().first( 16 * n );
    const Limbs sum = kept.all().subspan( 16 * n, n );
    const Limbs chosen = kept.all().subspan( 17 * n, n );
    std::ranges::copy( one(), table.begin() );
    for( std::size_t i = 1; i < 16; ++i ) {
        multiply( table.subspan( i * n, n ), table.subspan( ( i - 1 ) * n, n ), a );
    }
    std::ranges::copy( one(), sum.begin() );
    for( std::size_t i = e.size() * 16; i > 0; --i ) {
        for( int twice = 0; twice < 4; ++twice ) {
            multiply( sum, sum, sum );
        }
        const Limb digit = ( e[( i - 1 ) / 16] >> ( 4 * ( ( i - 1 ) % 16 ) ) ) & 15U;
        std::ranges::fill( chosen, 0U );
        for( std::size_t k = 0; k < 16; ++k ) {
            const Limb differs = digit ^ k;
            const Limb mask = Limb{ 0 } - ( ( differs - 1U ) >> 63U );
            for( std::size_t j = 0; j < n; ++j ) {
                chosen[j] |= table[( k * n ) + j] & mask;
            }
        }
        multiply( sum, sum, chosen );
    }
    std::ranges::copy( sum, out.begin() );
}

void Modulus::power_public( Limbs out, ConstLimbs a, ConstLimbs e ) const
{
    std::vector<Limb> sum( one().begin(), one().end() );
    const std::vector<Limb> base( a.begin(), a.end() );
    for( std::size_t i = bits_public( e ); i > 0; --i ) {
        multiply( sum, sum, sum );
        if( ( ( e[( i - 1 ) / 64] >> ( ( i - 1 ) % 64 ) ) & 1U ) != 0 ) {
            multiply( sum, sum, base );
        }
    }
    std::ranges::copy( sum, out.begin() );
}

void Modulus::invert( Limbs out, ConstLimbs a ) const
{
    std::vector<Limb> two( size() );
    two[0] = 2;
    Scratch e( size() );
    detail::subtract( e.all(), value(), two );
    power( out, a, e.all() );
}

} // namespace sq::crypto::detail
