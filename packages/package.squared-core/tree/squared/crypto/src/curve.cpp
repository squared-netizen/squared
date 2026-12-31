module sq.crypto;

import std;
import :src.number;

namespace sq::crypto
{

namespace
{

using namespace detail;

/// P-521's: 521 bits in nine limbs.
constexpr std::size_t curve_limbs = 9;

/** @brief A curve's numbers as their standards print them: y^2 = x^3 + a x + b modulo p. */
struct Numbers
{
        std::string_view p{};
        std::string_view a{};
        std::string_view b{};
        std::string_view x{};
        std::string_view y{};
        std::string_view n{};
};

constexpr Numbers numbers_of( CurveKind kind ) noexcept
{
    switch( kind ) {
        case CurveKind::P256: // FIPS 186-4, D.1.2.3
            return { "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
                     "ffffffff00000001000000000000000000000000fffffffffffffffffffffffc",
                     "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
                     "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
                     "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5",
                     "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551" };
        case CurveKind::P384: // D.1.2.4
            return { "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe"
                     "ffffffff0000000000000000ffffffff",
                     "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe"
                     "ffffffff0000000000000000fffffffc",
                     "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875a"
                     "c656398d8a2ed19d2a85c8edd3ec2aef",
                     "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a38"
                     "5502f25dbf55296c3a545e3872760ab7",
                     "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c0"
                     "0a60b1ce1d7e819d7a431d7c90ea0e5f",
                     "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf"
                     "581a0db248b0a77aecec196accc52973" };
        case CurveKind::P521: // D.1.2.5
            return { "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
                     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
                     "ffff",
                     "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
                     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
                     "fffc",
                     "0051953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef1"
                     "09e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b50"
                     "3f00",
                     "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d"
                     "3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5"
                     "bd66",
                     "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e"
                     "662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd1"
                     "6650",
                     "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
                     "fffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e9138"
                     "6409" };
        case CurveKind::BrainpoolP256: // RFC 5639, 3.4
            return { "a9fb57dba1eea9bc3e660a909d838d726e3bf623d52620282013481d1f6e5377",
                     "7d5a0975fc2c3057eef67530417affe7fb8055c126dc5c6ce94a4b44f330b5d9",
                     "26dc5c6ce94a4b44f330b5d9bbd77cbf958416295cf7e1ce6bccdc18ff8c07b6",
                     "8bd2aeb9cb7e57cb2c4b482ffc81b7afb9de27e1e3bd23c23a4453bd9ace3262",
                     "547ef835c3dac4fd97f8461a14611dc9c27745132ded8e545c1d54c72f046997",
                     "a9fb57dba1eea9bc3e660a909d838d718c397aa3b561a6f7901e0e82974856a7" };
        case CurveKind::BrainpoolP384: // 3.6
            return { "8cb91e82a3386d280f5d6f7e50e641df152f7109ed5456b412b1da197fb71123"
                     "acd3a729901d1a71874700133107ec53",
                     "7bc382c63d8c150c3c72080ace05afa0c2bea28e4fb22787139165efba91f90f"
                     "8aa5814a503ad4eb04a8c7dd22ce2826",
                     "04a8c7dd22ce28268b39b55416f0447c2fb77de107dcd2a62e880ea53eeb62d5"
                     "7cb4390295dbc9943ab78696fa504c11",
                     "1d1c64f068cf45ffa2a63a81b7c13f6b8847a3e77ef14fe3db7fcafe0cbd10e8"
                     "e826e03436d646aaef87b2e247d4af1e",
                     "8abe1d7520f9c2a45cb1eb8e95cfd55262b70b29feec5864e19c054ff9912928"
                     "0e4646217791811142820341263c5315",
                     "8cb91e82a3386d280f5d6f7e50e641df152f7109ed5456b31f166e6cac0425a7"
                     "cf3ab6af6b7fc3103b883202e9046565" };
        case CurveKind::BrainpoolP512: // 3.7
            return { "aadd9db8dbe9c48b3fd4e6ae33c9fc07cb308db3b3c9d20ed6639cca70330871"
                     "7d4d9b009bc66842aecda12ae6a380e62881ff2f2d82c68528aa6056583a48f3",
                     "7830a3318b603b89e2327145ac234cc594cbdd8d3df91610a83441caea9863bc"
                     "2ded5d5aa8253aa10a2ef1c98b9ac8b57f1117a72bf2c7b9e7c1ac4d77fc94ca",
                     "3df91610a83441caea9863bc2ded5d5aa8253aa10a2ef1c98b9ac8b57f1117a7"
                     "2bf2c7b9e7c1ac4d77fc94cadc083e67984050b75ebae5dd2809bd638016f723",
                     "81aee4bdd82ed9645a21322e9c4c6a9385ed9f70b5d916c1b43b62eef4d0098e"
                     "ff3b1f78e2d0d48d50d1687b93b97d5f7c6d5047406a5e688b352209bcb9f822",
                     "7dde385d566332ecc0eabfa9cf7822fdf209f70024a57b1aa000c55b881f8111"
                     "b2dcde494a5f485e5bca4bd88a2763aed1ca2b2fa8f0540678cd1e0f3ad80892",
                     "aadd9db8dbe9c48b3fd4e6ae33c9fc07cb308db3b3c9d20ed6639cca70330870"
                     "553e5c414ca92619418661197fac10471db1d381085ddaddb58796829ca90069" };
        case CurveKind::Secp256k1: // SEC 2, 2.4.1
            return { "fffffffffffffffffffffffffffffffffffffffffffffffffffffffefffffc2f",
                     "0000000000000000000000000000000000000000000000000000000000000000",
                     "0000000000000000000000000000000000000000000000000000000000000007",
                     "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798",
                     "483ada7726a3c4655da4fbfc0e1108a8fd17b448a68554199c47d08ffb10d4b8",
                     "fffffffffffffffffffffffffffffffebaaedce6af48a03bbfd25e8cd0364141" };
    }
    return {};
}

using Field = std::array<Limb, curve_limbs>;

std::uint8_t nibble( char c ) noexcept
{
    return static_cast<std::uint8_t>( c <= '9' ? c - '0' : c - 'a' + 10 );
}

std::vector<Limb> from_hex( std::string_view text )
{
    std::vector<std::uint8_t> bytes( text.size() / 2 );
    for( std::size_t i = 0; i < bytes.size(); ++i ) {
        bytes[i] = static_cast<std::uint8_t>( ( nibble( text[2 * i] ) << 4U ) |
                                              nibble( text[( 2 * i ) + 1] ) );
    }
    std::vector<Limb> out( limbs_for( bytes.size() ) );
    static_cast<void>( from_bytes( out, bytes ) );
    return out;
}

/** @brief A point as X : Y : Z, its coordinates inside the field's Montgomery form. */
struct Point
{
        Field x{};
        Field y{};
        Field z{};
};

/** @brief A curve, ready to count on. */
class Curve final
{
    public:
        explicit Curve( CurveKind kind )
            : Curve( kind, numbers_of( kind ) )
        {}

        [[nodiscard]] std::size_t limbs() const noexcept { return p.size(); }
        [[nodiscard]] Limbs of( Field &f ) const noexcept { return Limbs( f ).first( limbs() ); }
        [[nodiscard]] ConstLimbs of( const Field &f ) const noexcept
        {
            return ConstLimbs( f ).first( limbs() );
        }

        /**
         * @brief one + two, for any two points: the same, opposite or zero
         * too. Algorithm 1 of Renes, Costello and Batina, "Complete addition
         * formulas for prime order elliptic curves" (2016), in its steps.
         */
        void add( Point &out, const Point &one, const Point &two ) const noexcept
        {
            Field t0;
            Field t1;
            Field t2;
            Field t3;
            Field t4;
            Field t5;
            Field x3;
            Field y3;
            Field z3;
            const auto mul = [this]( Field &to, const Field &u, const Field &v ) {
                p.multiply( of( to ), of( u ), of( v ) );
            };
            const auto sum = [this]( Field &to, const Field &u, const Field &v ) {
                p.add( of( to ), of( u ), of( v ) );
            };
            const auto less = [this]( Field &to, const Field &u, const Field &v ) {
                p.subtract( of( to ), of( u ), of( v ) );
            };
            mul( t0, one.x, two.x );
            mul( t1, one.y, two.y );
            mul( t2, one.z, two.z );
            sum( t3, one.x, one.y );
            sum( t4, two.x, two.y );
            mul( t3, t3, t4 );
            sum( t4, t0, t1 );
            less( t3, t3, t4 );
            sum( t4, one.x, one.z );
            sum( t5, two.x, two.z );
            mul( t4, t4, t5 );
            sum( t5, t0, t2 );
            less( t4, t4, t5 );
            sum( t5, one.y, one.z );
            sum( x3, two.y, two.z );
            mul( t5, t5, x3 );
            sum( x3, t1, t2 );
            less( t5, t5, x3 );
            mul( z3, a, t4 );
            mul( x3, b3, t2 );
            sum( z3, x3, z3 );
            less( x3, t1, z3 );
            sum( z3, t1, z3 );
            mul( y3, x3, z3 );
            sum( t1, t0, t0 );
            sum( t1, t1, t0 );
            mul( t2, a, t2 );
            mul( t4, b3, t4 );
            sum( t1, t1, t2 );
            less( t2, t0, t2 );
            mul( t2, a, t2 );
            sum( t4, t4, t2 );
            mul( t0, t1, t4 );
            sum( y3, y3, t0 );
            mul( t0, t5, t4 );
            mul( x3, t3, x3 );
            less( x3, x3, t0 );
            mul( t0, t3, t1 );
            mul( z3, t5, z3 );
            sum( z3, z3, t0 );
            out.x = x3;
            out.y = y3;
            out.z = z3;
        }

        /** @brief 0 : 1 : 0, the curve's zero. */
        [[nodiscard]] Point zero() const noexcept
        {
            Point out;
            std::ranges::copy( p.one(), out.y.begin() );
            return out;
        }

        /** @brief `scalar` times a point, four bits at a time, every table entry read for each. */
        [[nodiscard]] Point times( ConstLimbs scalar, const Point &point ) const noexcept
        {
            std::array<Point, 16> table{};
            table[0] = zero();
            for( std::size_t i = 1; i < 16; ++i ) {
                add( table[i], table[i - 1], point );
            }
            Point sum = zero();
            Point chosen;
            for( std::size_t i = scalar.size() * 16; i > 0; --i ) {
                for( int twice = 0; twice < 4; ++twice ) {
                    add( sum, sum, sum );
                }
                const Limb digit = ( scalar[( i - 1 ) / 16] >> ( 4 * ( ( i - 1 ) % 16 ) ) ) & 15U;
                chosen = Point{};
                for( std::size_t k = 0; k < 16; ++k ) {
                    const Limb mask = Limb{ 0 } - ( ( ( digit ^ k ) - 1U ) >> 63U );
                    for( std::size_t j = 0; j < limbs(); ++j ) {
                        chosen.x[j] |= table[k].x[j] & mask;
                        chosen.y[j] |= table[k].y[j] & mask;
                        chosen.z[j] |= table[k].z[j] & mask;
                    }
                }
                add( sum, sum, chosen );
            }
            wipe_object( table );
            wipe_object( chosen );
            return sum;
        }

        /** @brief A point's x and y as plain numbers; false for the zero. */
        [[nodiscard]] bool plain( Field &x, Field &y, const Point &point ) const
        {
            if( zero_mask( of( point.z ) ) != 0 ) {
                return false;
            }
            Field inverse{};
            p.invert( of( inverse ), of( point.z ) );
            p.multiply( of( x ), of( point.x ), of( inverse ) );
            p.multiply( of( y ), of( point.y ), of( inverse ) );
            p.out( of( x ), of( x ) );
            p.out( of( y ), of( y ) );
            return true;
        }

        /** @brief A point from 0x04, x, y, if it is one of the curve's. */
        [[nodiscard]] std::optional<Point> read( Bytes bytes ) const
        {
            if( bytes.size() != ( 2 * size ) + 1 || bytes[0] != 4 ) {
                return std::nullopt;
            }
            Point out;
            if( !from_bytes( of( out.x ), bytes.subspan( 1, size ) ) ||
                !from_bytes( of( out.y ), bytes.subspan( 1 + size ) ) ||
                less_mask( of( out.x ), p.value() ) == 0 ||
                less_mask( of( out.y ), p.value() ) == 0 ) {
                return std::nullopt;
            }
            p.in( of( out.x ), of( out.x ) );
            p.in( of( out.y ), of( out.y ) );
            std::ranges::copy( p.one(), out.z.begin() );
            // y^2 - ((x^2 + a) x + b) = 0
            Field left{};
            Field right{};
            p.multiply( of( right ), of( out.x ), of( out.x ) );
            p.add( of( right ), of( right ), of( a ) );
            p.multiply( of( right ), of( right ), of( out.x ) );
            p.add( of( right ), of( right ), of( b ) );
            p.multiply( of( left ), of( out.y ), of( out.y ) );
            p.subtract( of( left ), of( left ), of( right ) );
            if( zero_mask( of( left ) ) == 0 ) {
                return std::nullopt;
            }
            return out;
        }

        /** @brief A private number in [1, n), or nothing. */
        [[nodiscard]] std::optional<Scratch> secret( Bytes bytes ) const
        {
            Scratch out( n.size() );
            if( !from_bytes( out.all(), bytes ) || zero_mask( out.all() ) != 0 ||
                less_mask( out.all(), n.value() ) == 0 ) {
                return std::nullopt;
            }
            return out;
        }

        /** @brief A hash as a number modulo n: its first bits, as many as n has (FIPS 186-5, 6.4). */
        void hashed( Limbs out, Bytes hash_bytes ) const
        {
            const std::size_t bits = bits_public( n.value() );
            Bytes taken = hash_bytes;
            if( taken.size() * 8 > bits ) {
                taken = taken.first( ( bits + 7 ) / 8 );
            }
            static_cast<void>( from_bytes( out, taken ) );
            const std::size_t over = taken.size() * 8 > bits ? ( taken.size() * 8 ) - bits : 0;
            if( over != 0 ) {
                for( std::size_t i = 0; i < out.size(); ++i ) {
                    const Limb high = i + 1 < out.size() ? out[i + 1] : 0;
                    out[i] = ( out[i] >> over ) | ( high << ( 64 - over ) );
                }
            }
            modulo( out, std::vector<Limb>( out.begin(), out.end() ), n.value() );
        }

        std::size_t size{ 0 };
        Modulus p;
        Modulus n;
        Field a{};
        Field b{};
        Field b3{};
        Point base{};

    private:
        Curve( CurveKind kind, const Numbers &numbers )
            : size( curve_size( kind ) )
            , p( from_hex( numbers.p ) )
            , n( from_hex( numbers.n ) )
        {
            p.in( of( a ), from_hex( numbers.a ) );
            p.in( of( b ), from_hex( numbers.b ) );
            p.add( of( b3 ), of( b ), of( b ) );
            p.add( of( b3 ), of( b3 ), of( b ) );
            p.in( of( base.x ), from_hex( numbers.x ) );
            p.in( of( base.y ), from_hex( numbers.y ) );
            std::ranges::copy( p.one(), base.z.begin() );
        }
};

/** @brief RFC 6979's generator: numbers that follow from the key and the hash alone. */
class NonceSource final
{
    public:
        NonceSource( const Curve &curve, HashKind kind, ConstLimbs secret, ConstLimbs hashed )
            : curve_( curve )
            , kind_( kind )
            , key_( hash_size( kind ) )
            , value_( hash_size( kind ) )
        {
            std::ranges::fill( value_.bytes(), std::uint8_t{ 1 } );
            const std::size_t size = ( bits_public( curve.n.value() ) + 7 ) / 8;
            Secret seed( 2 * size );
            to_bytes( seed.bytes().first( size ), secret );
            to_bytes( seed.bytes().subspan( size ), hashed );
            stir( 0, seed.bytes() );
            stir( 1, seed.bytes() );
        }

        /** @brief The next number in [1, n). */
        [[nodiscard]] Scratch next()
        {
            const std::size_t bits = bits_public( curve_.n.value() );
            const std::size_t size = ( bits + 7 ) / 8;
            for( ;; ) {
                Secret drawn( std::size_t{ 0 } );
                while( drawn.size() < size ) {
                    advance();
                    drawn.append( value_.bytes() );
                }
                // The first bits, as many as n has.
                Scratch out( curve_.n.size() );
                static_cast<void>( from_bytes( out.all(), drawn.bytes().first( size ) ) );
                const std::size_t over = ( size * 8 ) - bits;
                if( over != 0 ) {
                    const Limbs all = out.all();
                    for( std::size_t i = 0; i < all.size(); ++i ) {
                        const Limb high = i + 1 < all.size() ? all[i + 1] : 0;
                        all[i] = ( all[i] >> over ) | ( high << ( 64 - over ) );
                    }
                }
                if( ( less_mask( out.all(), curve_.n.value() ) & ~zero_mask( out.all() ) ) != 0 ) {
                    return out;
                }
                stir( 0, {} );
            }
        }

        void again() { stir( 0, {} ); }

    private:
        void stir( std::uint8_t mark, Bytes seed )
        {
            Hmac mac( kind_, key_.bytes() );
            mac.update( value_.bytes() );
            mac.update( mark );
            mac.update( seed );
            const Digest key = mac.finish();
            std::ranges::copy( key.bytes(), key_.bytes().begin() );
            advance();
        }
        void advance()
        {
            Hmac mac( kind_, key_.bytes() );
            mac.update( value_.bytes() );
            const Digest value = mac.finish();
            std::ranges::copy( value.bytes(), value_.bytes().begin() );
        }

        const Curve &curve_;
        HashKind kind_;
        Secret key_;
        Secret value_;
};

} // namespace

bool curve_has( CurveKind kind, Bytes point )
{
    return Curve( kind ).read( point ).has_value();
}

CryptoResult<std::vector<std::uint8_t>> curve_public( CurveKind kind, Bytes secret )
{
    const Curve curve( kind );
    const std::optional<Scratch> d = curve.secret( secret );
    if( !d.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    Field x{};
    Field y{};
    if( !curve.plain( x, y, curve.times( d->all(), curve.base ) ) ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    std::vector<std::uint8_t> out( ( 2 * curve.size ) + 1 );
    out[0] = 4;
    to_bytes( MutableBytes( out ).subspan( 1, curve.size ), curve.of( x ) );
    to_bytes( MutableBytes( out ).subspan( 1 + curve.size ), curve.of( y ) );
    return out;
}

bool ecdsa_verify( CurveKind kind, Bytes point, Bytes hashed, Bytes r, Bytes s )
{
    const Curve curve( kind );
    const std::optional<Point> key = curve.read( point );
    const std::optional<Scratch> r_number = curve.secret( r );
    const std::optional<Scratch> s_number = curve.secret( s );
    if( !key.has_value() || !r_number.has_value() || !s_number.has_value() ) {
        return false;
    }
    const Modulus &n = curve.n;
    std::vector<Limb> e( n.size() );
    curve.hashed( e, hashed );
    std::vector<Limb> w( n.size() );
    n.in( w, s_number->all() );
    n.invert( w, w );
    std::vector<Limb> u1( n.size() );
    std::vector<Limb> u2( n.size() );
    n.multiply( u1, w, e ); // one inside, one not: the product is not
    n.multiply( u2, w, r_number->all() );
    Point sum;
    curve.add( sum, curve.times( u1, curve.base ), curve.times( u2, *key ) );
    Field x{};
    Field y{};
    if( !curve.plain( x, y, sum ) ) {
        return false;
    }
    std::vector<Limb> got( n.size() );
    modulo( got, curve.of( x ), n.value() );
    return std::ranges::equal( got, r_number->all() );
}

CryptoResult<EcdsaSignature> ecdsa_sign( CurveKind kind, Bytes secret, HashKind hash_kind,
                                         Bytes hashed )
{
    const Curve curve( kind );
    const Modulus &n = curve.n;
    const std::optional<Scratch> d = curve.secret( secret );
    if( !d.has_value() || hashed.size() != hash_size( hash_kind ) ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    std::vector<Limb> e( n.size() );
    curve.hashed( e, hashed );
    NonceSource nonces( curve, hash_kind, d->all(), e );
    for( ;; nonces.again() ) {
        const Scratch k = nonces.next();
        Field x{};
        Field y{};
        if( !curve.plain( x, y, curve.times( k.all(), curve.base ) ) ) {
            continue;
        }
        std::vector<Limb> r( n.size() );
        modulo( r, curve.of( x ), n.value() );
        // s = (e + r d) / k
        Scratch s( n.size() );
        Scratch part( n.size() );
        n.in( part.all(), d->all() );
        n.multiply( part.all(), part.all(), r );
        n.add( s.all(), part.all(), e );
        n.in( part.all(), k.all() );
        n.invert( part.all(), part.all() );
        n.multiply( s.all(), s.all(), part.all() );
        if( zero_mask( r ) != 0 || zero_mask( s.all() ) != 0 ) {
            continue;
        }
        EcdsaSignature out{ .r = std::vector<std::uint8_t>( curve.size ),
                            .s = std::vector<std::uint8_t>( curve.size ) };
        to_bytes( out.r, r );
        to_bytes( out.s, s.all() );
        return out;
    }
}

CryptoResult<Secret> ecdh( CurveKind kind, Bytes secret, Bytes point )
{
    const Curve curve( kind );
    const std::optional<Point> other = curve.read( point );
    if( !other.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    const std::optional<Scratch> d = curve.secret( secret );
    if( !d.has_value() ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadKey } );
    }
    Point shared = curve.times( d->all(), *other );
    Field x{};
    Field y{};
    const bool good = curve.plain( x, y, shared );
    Secret out( curve.size );
    to_bytes( out.bytes(), curve.of( x ) );
    wipe_object( shared );
    wipe_object( x );
    wipe_object( y );
    if( !good ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    return out;
}

CryptoResult<Secret> curve_secret( CurveKind kind )
{
    const Curve curve( kind );
    const std::size_t bits = bits_public( curve.n.value() );
    for( ;; ) {
        Secret out( curve.size );
        if( auto r = random( out.bytes() ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        out.data()[0] &= static_cast<std::uint8_t>( 0xffU >> ( ( curve.size * 8 ) - bits ) );
        if( curve.secret( out.bytes() ).has_value() ) {
            return out;
        }
    }
}

} // namespace sq::crypto
