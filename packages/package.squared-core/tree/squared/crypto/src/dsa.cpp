module sq.crypto;

import std;
import :src.number;

namespace sq::crypto
{

bool dsa_verify( const DsaPublic &key, Bytes hashed, Bytes r, Bytes s )
{
    using namespace detail;
    const std::size_t q_bits = bit_size( key.q );
    const std::size_t p_bits = bit_size( key.p );
    if( ( q_bits != 160 && q_bits != 224 && q_bits != 256 ) || p_bits < 1024 || p_bits > 3072 ||
        ( key.p.back() & 1U ) == 0 || ( key.q.back() & 1U ) == 0 ) {
        return false;
    }
    std::vector<Limb> numbers( limbs_for( key.p.size() ) );
    static_cast<void>( from_bytes( numbers, key.p ) );
    const Modulus p( numbers );
    numbers.assign( limbs_for( key.q.size() ), 0 );
    static_cast<void>( from_bytes( numbers, key.q ) );
    const Modulus q( numbers );

    const auto within = []( Bytes in, const Modulus &m ) -> std::optional<std::vector<Limb>> {
        std::vector<Limb> out( m.size() );
        if( !from_bytes( out, in ) || zero_mask( out ) != 0 || less_mask( out, m.value() ) == 0 ) {
            return std::nullopt;
        }
        return out;
    };
    auto g = within( key.g, p );
    auto y = within( key.y, p );
    const auto r_number = within( r, q );
    auto w = within( s, q );
    if( !g.has_value() || !y.has_value() || !r_number.has_value() || !w.has_value() ) {
        return false;
    }
    // The hash's first bits, as many as q has: q's are whole bytes.
    std::vector<Limb> e( q.size() );
    static_cast<void>( from_bytes( e, hashed.first( std::min( hashed.size(), q_bits / 8 ) ) ) );
    modulo( e, std::vector<Limb>( e ), q.value() );
    q.in( *w, *w );
    q.invert( *w, *w );
    std::vector<Limb> u1( q.size() );
    std::vector<Limb> u2( q.size() );
    q.multiply( u1, *w, e );
    q.multiply( u2, *w, *r_number );
    p.in( *g, *g );
    p.in( *y, *y );
    p.power_public( *g, *g, u1 );
    p.power_public( *y, *y, u2 );
    p.multiply( *g, *g, *y );
    p.out( *g, *g );
    std::vector<Limb> got( q.size() );
    modulo( got, *g, q.value() );
    return got == *r_number;
}

} // namespace sq::crypto
