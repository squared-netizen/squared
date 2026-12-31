module sq.openpgp;

import sq.crypto;
import std;
import :src.inside;
import :src.packet;
import :src.s2k;

namespace sq::openpgp
{

namespace
{

using namespace detail;

struct CurveName
{
        KeyCurve curve{ KeyCurve::None };
        std::string_view name{};
        std::uint16_t bits{ 0 };
        std::array<std::uint8_t, 11> id{}; // its object identifier's size, then its bytes
};

constexpr std::array<CurveName, 9> curve_names{ {
    { KeyCurve::P256, "nistp256", 256, { 8, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07 } },
    { KeyCurve::P384, "nistp384", 384, { 5, 0x2b, 0x81, 0x04, 0x00, 0x22 } },
    { KeyCurve::P521, "nistp521", 521, { 5, 0x2b, 0x81, 0x04, 0x00, 0x23 } },
    { KeyCurve::BrainpoolP256,
      "brainpoolP256r1",
      256,
      { 9, 0x2b, 0x24, 0x03, 0x03, 0x02, 0x08, 0x01, 0x01, 0x07 } },
    { KeyCurve::BrainpoolP384,
      "brainpoolP384r1",
      384,
      { 9, 0x2b, 0x24, 0x03, 0x03, 0x02, 0x08, 0x01, 0x01, 0x0b } },
    { KeyCurve::BrainpoolP512,
      "brainpoolP512r1",
      512,
      { 9, 0x2b, 0x24, 0x03, 0x03, 0x02, 0x08, 0x01, 0x01, 0x0d } },
    { KeyCurve::Secp256k1, "secp256k1", 256, { 5, 0x2b, 0x81, 0x04, 0x00, 0x0a } },
    { KeyCurve::Ed25519,
      "ed25519",
      255,
      { 9, 0x2b, 0x06, 0x01, 0x04, 0x01, 0xda, 0x47, 0x0f, 0x01 } },
    { KeyCurve::Curve25519,
      "cv25519",
      255,
      { 10, 0x2b, 0x06, 0x01, 0x04, 0x01, 0x97, 0x55, 0x01, 0x05, 0x01 } },
} };

const CurveName *find_curve( KeyCurve curve ) noexcept
{
    const auto found = std::ranges::find( curve_names, curve, &CurveName::curve );
    return found == curve_names.end() ? nullptr : &*found;
}

KeyCurve curve_of( Bytes id ) noexcept
{
    for( const CurveName &c : curve_names ) {
        if( std::ranges::equal( Bytes( c.id ).subspan( 1, c.id[0] ), id ) ) {
            return c.curve;
        }
    }
    return KeyCurve::Other;
}

bool is_rsa( KeyAlgorithm a ) noexcept
{
    return a == KeyAlgorithm::Rsa || a == KeyAlgorithm::RsaEncryptOnly ||
           a == KeyAlgorithm::RsaSignOnly;
}

/** @brief How a secret packet says its numbers are kept, read from after the public key. */
struct Wrapping
{
        /// 0 open; 254 with a SHA-1 inside; 255 with a sum inside; 253 authenticated.
        std::uint8_t usage{ 0 };
        std::uint8_t cipher{ 0 };
        std::uint8_t aead{ 0 };
        S2k s2k{};
        Bytes start{};
        Bytes data{};
};

PgpResult<Wrapping> read_wrapping( const Key &key )
{
    Fields in( key.secret.bytes() );
    Wrapping out;
    out.usage = in.byte();
    if( out.usage == 0 ) {
        out.data = in.rest();
        return in.bad() ? failed( PgpErrorCode::Truncated ) : PgpResult<Wrapping>( out );
    }
    if( out.usage < 253 ) {
        // Before 1998's format: a cipher's number, and MD5 of the passphrase.
        return failed( PgpErrorCode::UnknownHash, 1 );
    }
    if( key.version == 6 ) {
        static_cast<void>( in.byte() ); // how long what follows is
    }
    out.cipher = in.byte();
    if( out.usage == 253 ) {
        out.aead = in.byte();
    }
    if( key.version == 6 ) {
        static_cast<void>( in.byte() ); // how long the next piece is
    }
    auto s2k = read_s2k( in );
    if( !s2k.has_value() ) {
        return std::unexpected( s2k.error() );
    }
    out.s2k = *s2k;
    if( out.s2k.kind == S2k::Kind::Elsewhere ) {
        return out;
    }
    std::size_t start = crypto::aes_block;
    if( out.usage == 253 ) {
        const auto mode = aead_of( out.aead );
        if( !mode.has_value() ) {
            return failed( PgpErrorCode::UnknownCipher, out.aead );
        }
        start = crypto::aead_nonce( *mode );
    } else if( cipher_key( out.cipher ) == 0 ) {
        return failed( PgpErrorCode::UnknownCipher, out.cipher );
    }
    out.start = in.take( start );
    out.data = in.rest();
    return in.bad() ? failed( PgpErrorCode::Truncated ) : PgpResult<Wrapping>( out );
}

std::uint16_t sum_of( Bytes bytes ) noexcept
{
    std::uint16_t sum = 0;
    for( const std::uint8_t b : bytes ) {
        sum = static_cast<std::uint16_t>( sum + b );
    }
    return sum;
}

/** @brief Whether the secret numbers are the public key's. */
bool belongs( const Key &key, const SecretNumbers &numbers )
{
    const std::array<Bytes, 4> n = numbers.each( key.algorithm );
    if( n[0].empty() ) {
        return false;
    }
    if( is_rsa( key.algorithm ) ) {
        return crypto::rsa_matches( { .n = key.number( 0 ), .e = key.number( 1 ) },
                                    { .d = n[0], .p = n[1], .q = n[2], .u = n[3] } );
    }
    const Secret own = curve_secret( key, numbers );
    switch( key.curve ) {
        case KeyCurve::Ed25519:
            return own.size() == 32 &&
                   crypto::same( crypto::ed25519_public( own.bytes() ), point_bytes( key ) );
        case KeyCurve::Curve25519:
            return own.size() == 32 &&
                   crypto::same( crypto::x25519_public( own.bytes() ), point_bytes( key ) );
        case KeyCurve::None:
        case KeyCurve::Other:
            return true; // not worked with, only kept
        default: {
            const auto curve = crypto_curve( key.curve );
            if( !curve.has_value() ) {
                return false;
            }
            const auto point = crypto::curve_public( *curve, own.bytes() );
            return point.has_value() && crypto::same( *point, key.number( 0 ) );
        }
    }
}

} // namespace

namespace detail
{

std::optional<crypto::CurveKind> crypto_curve( KeyCurve curve ) noexcept
{
    if( curve < KeyCurve::P256 || curve > KeyCurve::Secp256k1 ) {
        return std::nullopt;
    }
    return static_cast<crypto::CurveKind>( static_cast<std::uint8_t>( curve ) - 1 );
}

Bytes point_bytes( const Key &key ) noexcept
{
    const Bytes point = key.number( 0 );
    // GnuPG's Curve25519 and Ed25519 points have 0x40 before them.
    if( ( key.algorithm == KeyAlgorithm::EdDsa || key.algorithm == KeyAlgorithm::Ecdh ) &&
        ( key.curve == KeyCurve::Ed25519 || key.curve == KeyCurve::Curve25519 ) ) {
        return point.size() == 33 && point[0] == 0x40 ? point.subspan( 1 ) : Bytes{};
    }
    return point;
}

Secret curve_secret( const Key &key, const SecretNumbers &numbers )
{
    const Bytes number = numbers.each( key.algorithm )[0];
    if( key.algorithm == KeyAlgorithm::X25519 || key.algorithm == KeyAlgorithm::Ed25519 ) {
        return Secret( number );
    }
    // A whole number loses its zeroes; the curve wants its own size.
    const std::optional<crypto::CurveKind> kind = crypto_curve( key.curve );
    const std::size_t size = kind.has_value() ? crypto::curve_size( *kind ) : 32;
    if( number.size() > size ) {
        return {};
    }
    Secret out( size );
    std::ranges::copy( number, out.data() + ( size - number.size() ) );
    if( key.curve == KeyCurve::Curve25519 ) {
        std::ranges::reverse( out.bytes() ); // kept highest first here alone
    }
    return out;
}

} // namespace detail

std::uint64_t Fingerprint::key_id() const noexcept
{
    const Bytes all = bytes();
    if( all.size() < 8 ) {
        return 0;
    }
    std::uint64_t out = 0;
    for( const std::uint8_t b : size == 32 ? all.first( 8 ) : all.last( 8 ) ) {
        out = ( out << 8U ) | b;
    }
    return out;
}

std::string Fingerprint::text() const
{
    std::string out;
    for( const std::uint8_t b : bytes() ) {
        std::format_to( std::back_inserter( out ), "{:02X}", b );
    }
    return out;
}

std::array<Bytes, 4> SecretNumbers::each( KeyAlgorithm algorithm ) const noexcept
{
    std::array<Bytes, 4> out{};
    Fields in( packed.bytes() );
    if( algorithm == KeyAlgorithm::X25519 || algorithm == KeyAlgorithm::Ed25519 ) {
        out[0] = in.take( 32 );
        return out;
    }
    for( std::size_t i = 0; i < ( is_rsa( algorithm ) ? 4U : 1U ); ++i ) {
        out[i] = in.integer();
    }
    if( in.bad() ) {
        return {};
    }
    return out;
}

SecretState Key::secret_state() const noexcept
{
    if( secret.empty() ) {
        return SecretState::None;
    }
    if( secret.data()[0] == 0 ) {
        return SecretState::Unlocked;
    }
    const auto how = read_wrapping( *this );
    return how.has_value() && how->s2k.kind == S2k::Kind::Elsewhere ? SecretState::Elsewhere
                                                                    : SecretState::Locked;
}

std::size_t Key::bits() const noexcept
{
    if( const CurveName *c = find_curve( curve ); c != nullptr ) {
        return c->bits;
    }
    return curve == KeyCurve::Other ? 0 : crypto::bit_size( number( 0 ) );
}

std::string Key::algorithm_name() const
{
    if( const CurveName *c = find_curve( curve ); c != nullptr ) {
        return std::string( algorithm == KeyAlgorithm::X25519 ? "x25519" : c->name );
    }
    switch( algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaEncryptOnly:
        case KeyAlgorithm::RsaSignOnly:
            return std::format( "rsa{}", bits() );
        case KeyAlgorithm::Dsa:
            return std::format( "dsa{}", bits() );
        case KeyAlgorithm::ElGamal:
            return "elgamal";
        case KeyAlgorithm::X448:
            return "x448";
        case KeyAlgorithm::Ed448:
            return "ed448";
        default:
            return curve == KeyCurve::Other
                       ? "a curve this does not do"
                       : std::format( "algorithm {}", static_cast<int>( algorithm ) );
    }
}

bool Key::can_sign() const noexcept
{
    return algorithm == KeyAlgorithm::Rsa || algorithm == KeyAlgorithm::RsaSignOnly ||
           algorithm == KeyAlgorithm::Dsa || algorithm == KeyAlgorithm::Ecdsa ||
           algorithm == KeyAlgorithm::EdDsa || algorithm == KeyAlgorithm::Ed25519 ||
           algorithm == KeyAlgorithm::Ed448;
}

bool Key::can_encrypt() const noexcept
{
    return algorithm == KeyAlgorithm::Rsa || algorithm == KeyAlgorithm::RsaEncryptOnly ||
           algorithm == KeyAlgorithm::ElGamal || algorithm == KeyAlgorithm::Ecdh ||
           algorithm == KeyAlgorithm::X25519 || algorithm == KeyAlgorithm::X448;
}

PgpError Key::trouble() const noexcept
{
    switch( algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaEncryptOnly:
        case KeyAlgorithm::RsaSignOnly:
            return bits() <= crypto::max_rsa_bits ? PgpError{} : PgpError{ PgpErrorCode::TooLarge };
        case KeyAlgorithm::Dsa:
        case KeyAlgorithm::Ed25519:
        case KeyAlgorithm::X25519:
            return {};
        case KeyAlgorithm::Ecdh:
        case KeyAlgorithm::Ecdsa:
        case KeyAlgorithm::EdDsa:
            return curve == KeyCurve::Other ? PgpError{ PgpErrorCode::UnknownCurve } : PgpError{};
        default:
            return { PgpErrorCode::UnknownAlgorithm, static_cast<std::int32_t>( algorithm ) };
    }
}

Key Key::copy() const
{
    Key out = public_part();
    out.secret = secret.copy();
    return out;
}

Key Key::public_part() const
{
    return { .version = version,
             .algorithm = algorithm,
             .curve = curve,
             .kdf_hash = kdf_hash,
             .kdf_cipher = kdf_cipher,
             .subkey = subkey,
             .created = created,
             .fingerprint = fingerprint,
             .body = body,
             .parts = parts,
             .secret = {} };
}

void hash_key( crypto::Hash &hash, const Key &key ) noexcept
{
    if( key.version == 6 ) {
        hash.update( std::uint8_t{ 0x9b } );
        hash.update_number( key.body.size(), 4 );
    } else {
        hash.update( std::uint8_t{ 0x99 } );
        hash.update_number( key.body.size(), 2 );
    }
    hash.update( key.body );
}

PgpResult<Key> read_key( Bytes body, bool secret, bool subkey )
{
    Fields in( body );
    Key out;
    out.subkey = subkey;
    out.version = in.byte();
    if( out.version != 4 && out.version != 6 ) {
        return failed( PgpErrorCode::UnknownVersion, out.version );
    }
    out.created = in.number( 4 );
    out.algorithm = static_cast<KeyAlgorithm>( in.byte() );
    const std::size_t wanted = out.version == 6 ? in.number( 4 ) : 0;
    const std::size_t begin = body.size() - in.left();

    const auto part = [&]( std::size_t which, Bytes bytes ) {
        out.parts[which] = { .at = static_cast<std::uint32_t>( bytes.data() - body.data() ),
                             .size = static_cast<std::uint32_t>( bytes.size() ) };
        if( bytes.empty() ) {
            out.parts[which] = {};
        }
    };
    switch( out.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaEncryptOnly:
        case KeyAlgorithm::RsaSignOnly:
            part( 0, in.integer() );
            part( 1, in.integer() );
            break;
        case KeyAlgorithm::Dsa:
            for( std::size_t i = 0; i < 4; ++i ) {
                part( i, in.integer() );
            }
            break;
        case KeyAlgorithm::ElGamal:
            for( std::size_t i = 0; i < 3; ++i ) {
                part( i, in.integer() );
            }
            break;
        case KeyAlgorithm::Ecdsa:
        case KeyAlgorithm::EdDsa:
        case KeyAlgorithm::Ecdh:
            out.curve = curve_of( in.take( in.byte() ) );
            part( 0, in.integer() );
            if( out.algorithm == KeyAlgorithm::Ecdh ) {
                const Bytes kdf = in.take( in.byte() );
                if( kdf.size() == 3 && kdf[0] == 1 ) {
                    out.kdf_hash = kdf[1];
                    out.kdf_cipher = kdf[2];
                }
            }
            // A curve for the wrong use is one not done.
            if( ( out.algorithm == KeyAlgorithm::EdDsa ) != ( out.curve == KeyCurve::Ed25519 ) ||
                ( out.algorithm == KeyAlgorithm::Ecdsa && out.curve == KeyCurve::Curve25519 ) ) {
                out.curve = KeyCurve::Other;
            }
            break;
        case KeyAlgorithm::Ed25519:
            out.curve = KeyCurve::Ed25519;
            part( 0, in.take( 32 ) );
            break;
        case KeyAlgorithm::X25519:
            out.curve = KeyCurve::Curve25519;
            part( 0, in.take( 32 ) );
            break;
        case KeyAlgorithm::X448:
            part( 0, in.take( 56 ) );
            break;
        case KeyAlgorithm::Ed448:
            part( 0, in.take( 57 ) );
            break;
        default:
            // Kept as it is, and named; where its secret part begins is not known.
            if( secret && out.version == 4 ) {
                return failed( PgpErrorCode::UnknownAlgorithm,
                               static_cast<std::int32_t>( out.algorithm ) );
            }
            static_cast<void>( in.take( out.version == 6 ? wanted : in.left() ) );
            break;
    }
    if( in.bad() ) {
        return failed( PgpErrorCode::Truncated );
    }
    const std::size_t end = body.size() - in.left();
    if( ( out.version == 6 && end - begin != wanted ) || ( !secret && in.left() != 0 ) ||
        end > 0xffff ) {
        return failed( PgpErrorCode::Damaged );
    }
    out.body.assign( body.begin(), body.begin() + static_cast<std::ptrdiff_t>( end ) );
    if( secret ) {
        out.secret = Secret( in.rest() );
        if( out.secret.empty() ) {
            return failed( PgpErrorCode::Truncated );
        }
    }
    crypto::Hash name( out.version == 6 ? crypto::HashKind::Sha256 : crypto::HashKind::Sha1 );
    hash_key( name, out );
    const crypto::Digest digest = name.finish();
    out.fingerprint.size = static_cast<std::uint8_t>( digest.size );
    std::ranges::copy( digest.bytes(), out.fingerprint.store.begin() );
    return out;
}

PgpResult<SecretNumbers> unlock( const Key &key, Bytes passphrase )
{
    if( key.secret.empty() ) {
        return failed( PgpErrorCode::PublicOnly );
    }
    if( const PgpError trouble = key.trouble(); trouble.code != PgpErrorCode::None ) {
        return std::unexpected( trouble );
    }
    if( key.algorithm == KeyAlgorithm::Dsa ) {
        return failed( PgpErrorCode::UnknownAlgorithm, static_cast<int>( key.algorithm ) );
    }
    const auto how = read_wrapping( key );
    if( !how.has_value() ) {
        return std::unexpected( how.error() );
    }
    SecretNumbers out;
    if( how->usage == 0 ) {
        if( key.version == 6 ) {
            out.packed = Secret( how->data );
        } else {
            if( how->data.size() < 2 ) {
                return failed( PgpErrorCode::Truncated );
            }
            const Bytes data = how->data.first( how->data.size() - 2 );
            Fields sum( how->data.last( 2 ) );
            if( sum.number( 2 ) != sum_of( data ) ) {
                return failed( PgpErrorCode::Damaged );
            }
            out.packed = Secret( data );
        }
        return belongs( key, out ) ? PgpResult<SecretNumbers>( std::move( out ) )
                                   : failed( PgpErrorCode::Crypto );
    }
    if( how->s2k.kind == S2k::Kind::Elsewhere ) {
        return failed( PgpErrorCode::PublicOnly );
    }
    const std::size_t key_size = cipher_key( how->cipher );
    if( key_size == 0 ) {
        return failed( PgpErrorCode::UnknownCipher, how->cipher );
    }
    const auto secret_key = how->s2k.key( passphrase, key_size );
    if( !secret_key.has_value() ) {
        return std::unexpected( secret_key.error() );
    }
    Secret data( how->data );
    if( how->usage == 253 ) {
        const auto mode = aead_of( how->aead );
        if( !mode.has_value() ) {
            return failed( PgpErrorCode::UnknownCipher, how->cipher );
        }
        const auto tag = static_cast<std::uint8_t>(
            0xc0U | static_cast<unsigned>( key.subkey ? Tag::SecretSubkey : Tag::SecretKey ) );
        const std::array<std::uint8_t, 4> info{ tag, key.version, how->cipher, how->aead };
        Secret own( key_size );
        crypto::hkdf( crypto::HashKind::Sha256, secret_key->bytes(), {}, info, own.bytes() );
        std::vector<std::uint8_t> extra{ tag };
        put_bytes( extra, key.body );
        if( data.size() < crypto::aes_tag ) {
            return failed( PgpErrorCode::Truncated );
        }
        const std::size_t size = data.size() - crypto::aes_tag;
        const crypto::Aead aead( *mode, own.bytes() );
        if( !aead.open( how->start, extra, data.bytes().first( size ),
                        how->data.subspan( size ) ) ) {
            return failed( PgpErrorCode::WrongPassphrase );
        }
        data.shrink( size );
    } else {
        crypto::Cfb( secret_key->bytes(), how->start ).decrypt( data.bytes() );
        const std::size_t check = how->usage == 254 ? 20 : 2;
        if( data.size() < check ) {
            return failed( PgpErrorCode::Truncated );
        }
        const Bytes inside = data.bytes().first( data.size() - check );
        const Bytes found = data.bytes().subspan( inside.size() );
        std::array<std::uint8_t, 2> sum{};
        const std::uint16_t added = sum_of( inside );
        sum = { static_cast<std::uint8_t>( added >> 8U ), static_cast<std::uint8_t>( added ) };
        const crypto::Digest digest = crypto::hash( crypto::HashKind::Sha1, inside );
        if( !crypto::same( found, check == 20 ? digest.bytes() : Bytes( sum ) ) ) {
            return failed( PgpErrorCode::WrongPassphrase );
        }
        data.shrink( inside.size() );
    }
    out.packed = std::move( data );
    // A file whose public numbers were changed would have the secret sign with
    // them and give itself away: the two must belong together.
    return belongs( key, out ) ? PgpResult<SecretNumbers>( std::move( out ) )
                               : failed( PgpErrorCode::Crypto );
}

PgpResult<void> lock( Key &key, const SecretNumbers &numbers, Bytes passphrase )
{
    std::vector<std::uint8_t> head;
    if( passphrase.empty() ) {
        Secret out( std::size_t{ 1 } );
        out.append( numbers.packed.bytes() );
        if( key.version == 4 ) {
            const std::uint16_t sum = sum_of( numbers.packed.bytes() );
            put_number( head, sum, 2 );
            out.append( head );
        }
        key.secret = std::move( out );
        return {};
    }
    const auto s2k = new_s2k();
    if( !s2k.has_value() ) {
        return std::unexpected( s2k.error() );
    }
    constexpr std::uint8_t aes256 = 9;
    crypto::Block start{};
    if( !crypto::random( start ).has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    std::vector<std::uint8_t> way;
    s2k->put( way );
    head.push_back( 254 );
    if( key.version == 6 ) {
        head.push_back( static_cast<std::uint8_t>( 1 + 1 + way.size() + start.size() ) );
    }
    head.push_back( aes256 );
    if( key.version == 6 ) {
        head.push_back( static_cast<std::uint8_t>( way.size() ) );
    }
    put_bytes( head, way );
    put_bytes( head, start );
    const auto secret_key = s2k->key( passphrase, cipher_key( aes256 ) );
    if( !secret_key.has_value() ) {
        return std::unexpected( secret_key.error() );
    }
    Secret data = numbers.packed.copy();
    data.append( crypto::hash( crypto::HashKind::Sha1, numbers.packed.bytes() ).bytes() );
    crypto::Cfb( secret_key->bytes(), start ).encrypt( data.bytes() );
    Secret out{ Bytes( head ) };
    out.append( data.bytes() );
    key.secret = std::move( out );
    return {};
}

PgpResult<Key> make_key( bool encryption, std::uint32_t created )
{
    Secret secret( 32 );
    if( !crypto::random( secret.bytes() ).has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    if( encryption ) {
        // As RFC 7748 has the number used, so it is kept as it is used.
        secret.data()[0] &= 0xf8;
        secret.data()[31] = static_cast<std::uint8_t>( ( secret.data()[31] & 0x7fU ) | 0x40U );
    }
    const CurveName &curve = *find_curve( encryption ? KeyCurve::Curve25519 : KeyCurve::Ed25519 );
    std::vector<std::uint8_t> body{ 4 };
    put_number( body, created, 4 );
    body.push_back(
        static_cast<std::uint8_t>( encryption ? KeyAlgorithm::Ecdh : KeyAlgorithm::EdDsa ) );
    put_bytes( body, Bytes( curve.id ).first( curve.id[0] + 1U ) );
    std::vector<std::uint8_t> point{ 0x40 };
    put_bytes( point, encryption ? crypto::x25519_public( secret.bytes() )
                                 : crypto::ed25519_public( secret.bytes() ) );
    put_integer( body, point );
    if( encryption ) {
        put_bytes( body, std::array<std::uint8_t, 4>{ 3, 1, 8, 7 } ); // SHA-256, AES-128, as gpg
        std::ranges::reverse( secret.bytes() );
    }
    auto key = read_key( body, false, encryption );
    if( !key.has_value() ) {
        return key;
    }
    SecretNumbers numbers;
    put_integer( numbers.packed, secret.bytes() );
    if( auto r = lock( *key, numbers, {} ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return key;
}

} // namespace sq::openpgp
