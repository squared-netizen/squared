module sq.crypto;

import std;
import :src.number;

namespace sq::crypto
{

namespace
{

using namespace detail;

/** @brief DigestInfo's beginning for each hash (RFC 8017, 9.2, note 1). */
std::span<const std::uint8_t> digest_prefix( HashKind kind ) noexcept
{
    static constexpr std::array<std::uint8_t, 15> sha1{ 0x30, 0x21, 0x30, 0x09, 0x06,
                                                        0x05, 0x2b, 0x0e, 0x03, 0x02,
                                                        0x1a, 0x05, 0x00, 0x04, 0x14 };
    // SHA-2 and SHA-3 differ in the last number of their name and the sizes.
    static constexpr auto nist = []( std::uint8_t name, std::uint8_t size ) {
        return std::array<std::uint8_t, 19>{ 0x30, static_cast<std::uint8_t>( 0x11 + size ),
                                             0x30, 0x0d,
                                             0x06, 0x09,
                                             0x60, 0x86,
                                             0x48, 0x01,
                                             0x65, 0x03,
                                             0x04, 0x02,
                                             name, 0x05,
                                             0x00, 0x04,
                                             size };
    };
    static constexpr auto sha224 = nist( 4, 28 );
    static constexpr auto sha256 = nist( 1, 32 );
    static constexpr auto sha384 = nist( 2, 48 );
    static constexpr auto sha512 = nist( 3, 64 );
    static constexpr auto sha3_256 = nist( 8, 32 );
    static constexpr auto sha3_512 = nist( 10, 64 );
    switch( kind ) {
        case HashKind::Sha1:
            return sha1;
        case HashKind::Sha224:
            return sha224;
        case HashKind::Sha256:
            return sha256;
        case HashKind::Sha384:
            return sha384;
        case HashKind::Sha512:
            return sha512;
        case HashKind::Sha3_256:
            return sha3_256;
        case HashKind::Sha3_512:
            return sha3_512;
    }
    return {};
}

Bytes without_zeroes( Bytes number ) noexcept
{
    while( !number.empty() && number.front() == 0 ) {
        number = number.subspan( 1 );
    }
    return number;
}

/** @brief The public key, ready: n odd, up to 8192 bits, e odd, above 1 and in one limb. */
struct Ready
{
        Modulus n;
        std::array<Limb, 1> e{};
        std::size_t size{ 0 };
};

std::optional<Ready> ready( const RsaPublic &key )
{
    const Bytes n = without_zeroes( key.n );
    const Bytes e = without_zeroes( key.e );
    if( n.size() < 64 || n.size() * 8 > max_rsa_bits || ( n.back() & 1U ) == 0 || e.empty() ||
        e.size() > 8 || ( e.back() & 1U ) == 0 || ( e.size() == 1 && e[0] == 1 ) ) {
        return std::nullopt;
    }
    std::vector<Limb> limbs( limbs_for( n.size() ) );
    static_cast<void>( from_bytes( limbs, n ) );
    Ready out{ .n = Modulus( limbs ), .e = {}, .size = n.size() };
    static_cast<void>( from_bytes( out.e, e ) );
    return out;
}

/** @brief in^e modulo n, as long as n; nothing if `in` is not below n. */
std::optional<std::vector<std::uint8_t>> public_power( const Ready &key, Bytes in )
{
    std::vector<Limb> x( key.n.size() );
    if( !from_bytes( x, in ) || less_mask( x, key.n.value() ) == 0 ) {
        return std::nullopt;
    }
    key.n.in( x, x );
    key.n.power_public( x, x, key.e );
    key.n.out( x, x );
    std::vector<std::uint8_t> out( key.size );
    to_bytes( out, x );
    return out;
}

/** @brief A number in [1, m), from the system's generator. */
CryptoResult<void> random_below( Limbs out, ConstLimbs m )
{
    const std::size_t bits = bits_public( m );
    for( ;; ) {
        const auto bytes =
            MutableBytes( reinterpret_cast<std::uint8_t *>( out.data() ), out.size_bytes() );
        if( auto r = random( bytes ); !r.has_value() ) {
            return r;
        }
        for( std::size_t i = 0; i < out.size(); ++i ) {
            if( ( i + 1 ) * 64 > bits ) {
                out[i] &= i * 64 >= bits ? 0 : ( ~Limb{ 0 } >> ( ( ( i + 1 ) * 64 ) - bits ) );
            }
        }
        if( ( less_mask( out, m ) & ~zero_mask( out ) ) != 0 ) {
            return {};
        }
    }
}

/**
 * @brief x^d modulo one prime of n, its input hidden behind a random factor:
 * (x r^e)^d / r.
 */
CryptoResult<void> half_power( Limbs out, ConstLimbs x, ConstLimbs d, const Modulus &prime,
                               ConstLimbs e )
{
    const std::size_t n = prime.size();
    Scratch kept( 5 * n );
    const Limbs base = kept.all().first( n );
    const Limbs r = kept.all().subspan( n, n );
    const Limbs hidden = kept.all().subspan( 2 * n, n );
    const Limbs less_one = kept.all().subspan( 3 * n, n );
    const Limbs exponent = kept.all().subspan( 4 * n, n );
    modulo( base, x, prime.value() );
    prime.in( base, base );
    if( auto made = random_below( r, prime.value() ); !made.has_value() ) {
        return made;
    }
    prime.power_public( hidden, r, e ); // e is public; r is not in what it branches on
    prime.multiply( base, base, hidden );
    less_one[0] = 1;
    detail::subtract( less_one, prime.value(), less_one );
    modulo( exponent, d, less_one );
    prime.power( base, base, exponent );
    prime.invert( r, r );
    prime.multiply( base, base, r );
    prime.out( out, base );
    return {};
}

struct Primes
{
        std::size_t limbs{ 0 };
        Scratch store;
        [[nodiscard]] Limbs p() noexcept { return store.all().first( limbs ); }
        [[nodiscard]] Limbs q() noexcept { return store.all().subspan( limbs, limbs ); }
        [[nodiscard]] Limbs u() noexcept { return store.all().subspan( 2 * limbs, limbs ); }
        [[nodiscard]] Limbs d() noexcept { return store.all().subspan( 3 * limbs ); }
};

/** @brief The secret numbers as limbs, if they are this key's. */
std::optional<Primes> primes( const Ready &key, const RsaPrivate &secret )
{
    const Bytes p = without_zeroes( secret.p );
    const Bytes q = without_zeroes( secret.q );
    if( p.empty() || q.empty() || ( p.back() & 1U ) == 0 || ( q.back() & 1U ) == 0 ) {
        return std::nullopt;
    }
    const std::size_t half = limbs_for( std::max( p.size(), q.size() ) );
    if( half > max_limbs || p.size() + q.size() > key.size + 2 ) {
        return std::nullopt;
    }
    Primes out{ .limbs = half, .store = Scratch( ( 3 * half ) + key.n.size() ) };
    if( !from_bytes( out.p(), p ) || !from_bytes( out.q(), q ) ||
        !from_bytes( out.u(), secret.u ) || !from_bytes( out.d(), secret.d ) ) {
        return std::nullopt;
    }
    Scratch product( 2 * half );
    detail::multiply( product.all(), out.p(), out.q() );
    Limb differs = 0;
    for( std::size_t i = 0; i < std::max( 2 * half, key.n.size() ); ++i ) {
        const Limb made = i < 2 * half ? product.all()[i] : 0;
        const Limb wanted = i < key.n.size() ? key.n.value()[i] : 0;
        differs |= made ^ wanted;
    }
    if( differs != 0 || less_mask( out.u(), out.q() ) == 0 ) {
        return std::nullopt;
    }
    // u p = 1 modulo q.
    detail::multiply( product.all(), out.u(), out.p() );
    Scratch left( half );
    modulo( left.all(), product.all(), out.q() );
    left.all()[0] ^= 1U;
    return zero_mask( left.all() ) != 0 ? std::optional<Primes>( std::move( out ) ) : std::nullopt;
}

/** @brief in^d modulo n by its primes (the Chinese remainder theorem), checked with e. */
CryptoResult<Secret> private_power( const RsaPublic &key, const RsaPrivate &secret, Bytes in )
{
    const std::optional<Ready> n = ready( key );
    if( !n.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    std::optional<Primes> s = primes( *n, secret );
    if( !s.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    Scratch x( n->n.size() );
    if( !from_bytes( x.all(), in ) || less_mask( x.all(), n->n.value() ) == 0 ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    const std::size_t half = s->limbs;
    Scratch kept( 5 * half );
    const Limbs by_p = kept.all().first( half );
    const Limbs by_q = kept.all().subspan( half, half );
    const Limbs h = kept.all().subspan( 2 * half, half );
    const Limbs product = kept.all().subspan( 3 * half );
    const Modulus p( s->p() );
    const Modulus q( s->q() );
    if( auto r = half_power( by_p, x.all(), s->d(), p, n->e ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    if( auto r = half_power( by_q, x.all(), s->d(), q, n->e ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    // m = m_p + p ((m_q - m_p) u modulo q)
    modulo( h, by_p, q.value() );
    q.subtract( h, by_q, h );
    q.in( h, h );
    q.multiply( h, h, s->u() ); // one side inside, one not: the product is not
    detail::multiply( product, h, p.value() );
    Limb carry = 0;
    for( std::size_t i = 0; i < product.size(); ++i ) {
        const Limb more = i < half ? by_p[i] : 0;
        const Limb sum = product[i] + more;
        const Limb out = sum + carry;
        carry = static_cast<Limb>( sum < more ) | static_cast<Limb>( out < sum );
        product[i] = out;
    }
    Secret out( n->size );
    to_bytes( out.bytes(), product );
    // A fault while making it would give the key away: the answer is put back.
    const auto back = public_power( *n, out.bytes() );
    std::vector<std::uint8_t> wanted( n->size );
    to_bytes( wanted, x.all() );
    if( !back.has_value() || !same( *back, wanted ) ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::Fault } );
    }
    return out;
}

/** @brief 0, 1, ones, 0, the hash's name and the hash (RFC 8017, 9.2). */
std::optional<std::vector<std::uint8_t>> padded_hash( std::size_t size, HashKind kind,
                                                      Bytes hashed )
{
    const Bytes prefix = digest_prefix( kind );
    if( hashed.size() != hash_size( kind ) || size < prefix.size() + hashed.size() + 11 ) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> out( size, 0xff );
    out[0] = 0;
    out[1] = 1;
    const std::size_t at = size - hashed.size() - prefix.size();
    out[at - 1] = 0;
    std::ranges::copy( prefix, out.begin() + static_cast<std::ptrdiff_t>( at ) );
    std::ranges::copy( hashed, out.end() - static_cast<std::ptrdiff_t>( hashed.size() ) );
    return out;
}

} // namespace

std::size_t bit_size( Bytes number ) noexcept
{
    number = without_zeroes( number );
    return number.empty() ? 0
                          : ( ( number.size() - 1 ) * 8 ) +
                                static_cast<std::size_t>( std::bit_width( number.front() ) );
}

bool rsa_verify( const RsaPublic &key, HashKind kind, Bytes hashed, Bytes signature )
{
    // What a right signature opens to is made and compared whole: nothing of
    // what it opens to is parsed.
    const std::optional<Ready> n = ready( key );
    if( !n.has_value() || signature.size() > n->size ) {
        return false;
    }
    const auto wanted = padded_hash( n->size, kind, hashed );
    const auto got = public_power( *n, signature );
    return wanted.has_value() && got.has_value() && same( *wanted, *got );
}

CryptoResult<std::vector<std::uint8_t>> rsa_sign( const RsaPublic &key, const RsaPrivate &secret,
                                                  HashKind kind, Bytes hashed )
{
    const auto message = padded_hash( without_zeroes( key.n ).size(), kind, hashed );
    if( !message.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    const CryptoResult<Secret> made = private_power( key, secret, *message );
    if( !made.has_value() ) {
        return std::unexpected( made.error() );
    }
    return std::vector<std::uint8_t>( made->bytes().begin(), made->bytes().end() );
}

CryptoResult<std::vector<std::uint8_t>> rsa_encrypt( const RsaPublic &key, Bytes message )
{
    const std::optional<Ready> n = ready( key );
    if( !n.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    if( message.size() + 11 > n->size ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    // 0, 2, at least eight random bytes that are not 0, 0, the message.
    Secret padded( n->size );
    const MutableBytes all = padded.bytes();
    all[1] = 2;
    const MutableBytes filler = all.subspan( 2, n->size - message.size() - 3 );
    if( auto r = random( filler ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    for( std::uint8_t &b : filler ) {
        while( b == 0 ) {
            if( auto r = random( MutableBytes( &b, 1 ) ); !r.has_value() ) {
                return std::unexpected( r.error() );
            }
        }
    }
    std::ranges::copy( message, all.end() - static_cast<std::ptrdiff_t>( message.size() ) );
    auto out = public_power( *n, padded.bytes() );
    if( !out.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    return std::move( *out );
}

CryptoResult<Secret> rsa_decrypt( const RsaPublic &key, const RsaPrivate &secret, Bytes encrypted )
{
    CryptoResult<Secret> opened = private_power( key, secret, encrypted );
    if( !opened.has_value() ) {
        return opened;
    }
    // Where the padding ends is found without stopping at it.
    const Bytes all = opened->bytes();
    std::size_t end = 0;
    std::size_t looking = ~std::size_t{ 0 };
    for( std::size_t i = 2; i < all.size(); ++i ) {
        const std::size_t is_zero =
            ( std::size_t{ all[i] } - 1U ) >> ( sizeof( std::size_t ) * 8 - 1 );
        const std::size_t found = looking & ( std::size_t{ 0 } - is_zero );
        end |= found & i;
        looking &= ~found;
    }
    const bool good = all[0] == 0 && all[1] == 2 && looking == 0 && end >= 10;
    if( !good ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadTag } );
    }
    return Secret( all.subspan( end + 1 ) );
}

bool rsa_matches( const RsaPublic &key, const RsaPrivate &secret )
{
    const std::optional<Ready> n = ready( key );
    if( !n.has_value() || !primes( *n, secret ).has_value() ) {
        return false;
    }
    // d belongs to e if it undoes it.
    std::vector<std::uint8_t> two( n->size );
    two.back() = 2;
    return private_power( key, secret, two ).has_value();
}

} // namespace sq::crypto
