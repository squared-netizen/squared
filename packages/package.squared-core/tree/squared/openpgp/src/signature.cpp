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

/// A signature's pieces, by OpenPGP's numbers.
enum class Piece : std::uint8_t {
    Created = 2,
    ExpiresAfter = 3,
    Exportable = 4,
    KeyExpiresAfter = 9,
    Ciphers = 11,
    SignerId = 16,
    Notation = 20,
    Hashes = 21,
    Compressions = 22,
    PrimaryName = 25,
    KeyFlags = 27,
    Reason = 29,
    Features = 30,
    Inner = 32,
    Signer = 33,
    AeadCiphers = 39,
};

/** @brief How long a version 6 signature's salt is for its hash. */
std::size_t salt_size( crypto::HashKind kind ) noexcept
{
    switch( kind ) {
        case crypto::HashKind::Sha384:
            return 24;
        case crypto::HashKind::Sha512:
        case crypto::HashKind::Sha3_512:
            return 32;
        default:
            return 16;
    }
}

/**
 * @brief The pieces of a signature, signed or not. From the part that is not
 * signed only who made it is taken, and the signature inside (it is checked
 * by itself): anyone can change the rest.
 */
bool read_pieces( Signature &out, Bytes area, bool is_signed, bool &has_time )
{
    Fields in( area );
    while( !in.empty() ) {
        std::size_t size = in.byte();
        if( size == 255 ) {
            size = in.number( 4 );
        } else if( size >= 192 ) {
            size = ( ( size - 192 ) << 8U ) + in.byte() + 192;
        }
        Fields piece( in.take( size ) );
        if( in.bad() || size == 0 ) {
            return false;
        }
        const std::uint8_t mark = piece.byte();
        const bool critical = ( mark & 0x80U ) != 0;
        const auto what = static_cast<Piece>( mark & 0x7fU );
        if( what == Piece::SignerId ) {
            const std::uint64_t high = piece.number( 4 );
            const std::uint64_t id = ( high << 32U ) | piece.number( 4 );
            if( out.signer_id == 0 ) {
                out.signer_id = id;
            }
            continue;
        }
        if( what == Piece::Signer ) {
            const std::uint8_t version = piece.byte();
            const Bytes name = piece.rest();
            if( out.signer.empty() && ( ( version == 4 && name.size() == 20 ) ||
                                        ( version == 6 && name.size() == 32 ) ) ) {
                out.signer.size = static_cast<std::uint8_t>( name.size() );
                std::ranges::copy( name, out.signer.store.begin() );
            }
            continue;
        }
        if( what == Piece::Inner ) {
            const Bytes inner = piece.rest();
            if( out.inner.empty() || is_signed ) {
                out.inner.assign( inner.begin(), inner.end() );
            }
            continue;
        }
        if( !is_signed ) {
            continue;
        }
        switch( what ) {
            case Piece::Created:
                out.created = piece.number( 4 );
                has_time = !piece.bad();
                break;
            case Piece::ExpiresAfter:
                out.expires_after = piece.number( 4 );
                break;
            case Piece::KeyExpiresAfter:
                out.key_expires_after = piece.number( 4 );
                break;
            case Piece::Ciphers: {
                const Bytes list = piece.rest();
                out.ciphers.assign( list.begin(), list.end() );
                break;
            }
            case Piece::PrimaryName:
                out.primary_name = piece.byte() != 0;
                break;
            case Piece::KeyFlags: {
                const std::uint8_t flags = piece.empty() ? std::uint8_t{ 0 } : piece.byte();
                out.use = { .certify = ( flags & 1U ) != 0,
                            .sign = ( flags & 2U ) != 0,
                            .encrypt = ( flags & 0x0cU ) != 0,
                            .authenticate = ( flags & 0x20U ) != 0,
                            .said = true };
                break;
            }
            case Piece::Reason: {
                out.reason = static_cast<RevocationReason>( piece.byte() );
                const Bytes words = piece.rest();
                out.reason_text.assign( words.begin(), words.end() );
                break;
            }
            case Piece::Features: {
                const std::uint8_t features = piece.empty() ? std::uint8_t{ 0 } : piece.byte();
                out.reads_protected = ( features & 1U ) != 0;
                out.reads_v2 = ( features & 8U ) != 0;
                break;
            }
            case Piece::Exportable:
            case Piece::Hashes:
            case Piece::Compressions:
            case Piece::AeadCiphers:
                break;
            default:
                // Something its maker insists on being understood, and it isn't.
                out.unclear = out.unclear || critical;
                break;
        }
        if( piece.bad() ) {
            return false;
        }
    }
    return !in.bad();
}

/** @brief The trailer: the signature's own first part, and how long that is. */
void finish_trailer( std::vector<std::uint8_t> &trailer )
{
    const std::size_t size = trailer.size();
    trailer.push_back( trailer[0] );
    trailer.push_back( 0xff );
    put_number( trailer, size, 4 );
}

} // namespace

std::optional<crypto::HashKind> Signature::hash_kind() const noexcept
{
    return hash_of( hash_number );
}

bool Signature::names( const Key &key ) const noexcept
{
    if( !signer.empty() ) {
        return signer == key.fingerprint;
    }
    return signer_id == key.fingerprint.key_id();
}

PgpResult<Signature> read_signature( Bytes body )
{
    Fields in( body );
    Signature out;
    out.body.assign( body.begin(), body.end() );
    out.version = in.byte();
    if( out.version == 3 ) {
        // What gpg made for files until about 2010.
        if( in.byte() != 5 ) {
            return failed( PgpErrorCode::Damaged );
        }
        put_bytes( out.trailer, body.subspan( 2, std::min<std::size_t>( 5, body.size() - 2 ) ) );
        out.kind = static_cast<SignatureKind>( in.byte() );
        out.created = in.number( 4 );
        const std::uint64_t high = in.number( 4 );
        out.signer_id = ( high << 32U ) | in.number( 4 );
        out.algorithm = static_cast<KeyAlgorithm>( in.byte() );
        out.hash_number = in.byte();
    } else if( out.version == 4 || out.version == 6 ) {
        const std::size_t count = out.version == 6 ? 4 : 2;
        out.kind = static_cast<SignatureKind>( in.byte() );
        out.algorithm = static_cast<KeyAlgorithm>( in.byte() );
        out.hash_number = in.byte();
        const Bytes known = in.take( in.number( count ) );
        if( in.bad() ) {
            return failed( PgpErrorCode::Truncated );
        }
        put_bytes( out.trailer, body.first( 4 + count + known.size() ) );
        finish_trailer( out.trailer );
        bool has_time = false;
        if( !read_pieces( out, known, true, has_time ) ||
            !read_pieces( out, in.take( in.number( count ) ), false, has_time ) ) {
            return failed( PgpErrorCode::Damaged );
        }
        out.unclear = out.unclear || !has_time;
        if( !out.signer.empty() ) {
            out.signer_id = out.signer.key_id();
        }
    } else {
        return failed( PgpErrorCode::UnknownVersion, out.version );
    }
    std::ranges::copy( in.take( 2 ), out.hash_start.begin() );
    if( out.version == 6 ) {
        const Bytes salt = in.take( in.byte() );
        const auto kind = out.hash_kind();
        if( kind.has_value() && salt.size() != salt_size( *kind ) ) {
            return failed( PgpErrorCode::Damaged );
        }
        out.salt.assign( salt.begin(), salt.end() );
    }
    const auto keep = [&]( std::size_t which, Bytes bytes ) {
        out.numbers[which].assign( bytes.begin(), bytes.end() );
    };
    switch( out.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaSignOnly:
            keep( 0, in.integer() );
            break;
        case KeyAlgorithm::Dsa:
        case KeyAlgorithm::Ecdsa:
        case KeyAlgorithm::EdDsa:
            keep( 0, in.integer() );
            keep( 1, in.integer() );
            break;
        case KeyAlgorithm::Ed25519:
            keep( 0, in.take( 64 ) );
            break;
        default:
            static_cast<void>( in.rest() );
            break;
    }
    if( in.bad() ) {
        return failed( PgpErrorCode::Truncated );
    }
    if( in.left() != 0 ) {
        return failed( PgpErrorCode::Damaged );
    }
    return out;
}

std::optional<crypto::Hash> begin_hash( const Signature &signature ) noexcept
{
    const auto kind = signature.hash_kind();
    if( !kind.has_value() ) {
        return std::nullopt;
    }
    crypto::Hash hash( *kind );
    hash.update( signature.salt );
    return hash;
}

PgpError check( const Signature &signature, const Key &key, crypto::Hash hash )
{
    const auto kind = signature.hash_kind();
    if( !kind.has_value() ) {
        return { PgpErrorCode::UnknownHash, signature.hash_number };
    }
    if( const PgpError trouble = key.trouble(); trouble.code != PgpErrorCode::None ) {
        return trouble;
    }
    if( signature.algorithm != key.algorithm || !key.can_sign() ||
        ( signature.version == 6 ) != ( key.version == 6 ) ) {
        return { PgpErrorCode::WrongKind };
    }
    // Short keys of the old kinds can be broken: what they sign proves nothing.
    const bool old_kind = key.curve == KeyCurve::None;
    if( old_kind && key.bits() < 2048 ) {
        return { PgpErrorCode::NotUsable, static_cast<std::int32_t>( key.bits() ) };
    }
    hash.update( signature.trailer );
    const crypto::Digest digest = hash.finish();
    const Bytes hashed = digest.bytes();
    const auto &[one, two] = signature.numbers;
    bool good = false;
    switch( key.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaSignOnly:
            good = crypto::rsa_verify( { .n = key.number( 0 ), .e = key.number( 1 ) }, *kind,
                                       hashed, one );
            break;
        case KeyAlgorithm::Dsa:
            good = crypto::dsa_verify( { .p = key.number( 0 ),
                                         .q = key.number( 1 ),
                                         .g = key.number( 2 ),
                                         .y = key.number( 3 ) },
                                       hashed, one, two );
            break;
        case KeyAlgorithm::Ecdsa:
            if( const auto curve = crypto_curve( key.curve ); curve.has_value() ) {
                good = crypto::ecdsa_verify( *curve, key.number( 0 ), hashed, one, two );
            }
            break;
        case KeyAlgorithm::EdDsa: {
            // Each half as a whole number, which loses its zeroes.
            std::array<std::uint8_t, 64> whole{};
            if( one.size() > 32 || two.size() > 32 ) {
                break;
            }
            std::ranges::copy_backward( one, whole.begin() + 32 );
            std::ranges::copy_backward( two, whole.end() );
            good = crypto::ed25519_verify( point_bytes( key ), hashed, whole );
            break;
        }
        case KeyAlgorithm::Ed25519:
            good = crypto::ed25519_verify( key.number( 0 ), hashed, one );
            break;
        default:
            break;
    }
    return { good ? PgpErrorCode::None : PgpErrorCode::WrongKind };
}

PgpResult<Signing> Signing::begin( const Key &key, const SecretNumbers &numbers )
{
    crypto::HashKind hash = crypto::HashKind::Sha512;
    if( key.curve == KeyCurve::P256 || key.curve == KeyCurve::BrainpoolP256 ||
        key.curve == KeyCurve::Secp256k1 ) {
        hash = crypto::HashKind::Sha256;
    } else if( key.curve == KeyCurve::P384 || key.curve == KeyCurve::BrainpoolP384 ) {
        hash = crypto::HashKind::Sha384;
    }
    Signing out( key, numbers, hash );
    if( key.version == 6 ) {
        out.salt_.resize( salt_size( hash ) );
        if( !crypto::random( out.salt_ ).has_value() ) {
            return failed( PgpErrorCode::Crypto );
        }
        out.hash_.update( out.salt_ );
    }
    return out;
}

std::uint8_t Signing::hash_number() const noexcept
{
    return number_of( hash_.kind() );
}

PgpResult<std::vector<std::uint8_t>> Signing::finish( const SignatureWords &words )
{
    const Key &key = *key_;
    std::vector<std::uint8_t> said;
    const auto piece = [&said]( Piece what, Bytes bytes, bool critical = false ) {
        const std::size_t size = bytes.size() + 1;
        if( size < 192 ) {
            put_number( said, size, 1 );
        } else {
            put_number( said, 255, 1 );
            put_number( said, size, 4 );
        }
        said.push_back( static_cast<std::uint8_t>( static_cast<unsigned>( what ) |
                                                   ( critical ? 0x80U : 0U ) ) );
        put_bytes( said, bytes );
    };
    const auto number = [&piece]( Piece what, std::uint32_t value ) {
        std::vector<std::uint8_t> bytes;
        put_number( bytes, value, 4 );
        piece( what, bytes );
    };
    std::vector<std::uint8_t> name{ key.version };
    put_bytes( name, key.fingerprint.bytes() );
    piece( Piece::Signer, name );
    number( Piece::Created, words.created );
    if( words.expires_after != 0 ) {
        number( Piece::ExpiresAfter, words.expires_after );
    }
    if( words.use.has_value() ) {
        const KeyUse &use = *words.use;
        const auto flags = static_cast<std::uint8_t>(
            ( use.certify ? 1U : 0U ) | ( use.sign ? 2U : 0U ) | ( use.encrypt ? 0x0cU : 0U ) |
            ( use.authenticate ? 0x20U : 0U ) );
        piece( Piece::KeyFlags, Bytes( &flags, 1 ) );
    }
    if( words.key_expires_after != 0 ) {
        number( Piece::KeyExpiresAfter, words.key_expires_after );
    }
    if( words.about_itself ) {
        // What to write to this key with: AES-256 or AES-128, SHA-512 or
        // SHA-256, not compressed or zlib; and that changes are noticed.
        piece( Piece::Ciphers, std::array<std::uint8_t, 3>{ 9, 8, 7 } );
        piece( Piece::Hashes, std::array<std::uint8_t, 3>{ 10, 9, 8 } );
        piece( Piece::Compressions, std::array<std::uint8_t, 3>{ 0, 2, 1 } );
        const std::uint8_t features = key.version == 6 ? 9 : 1;
        piece( Piece::Features, Bytes( &features, 1 ) );
    }
    if( words.primary_name ) {
        const std::uint8_t yes = 1;
        piece( Piece::PrimaryName, Bytes( &yes, 1 ) );
    }
    if( words.reason.has_value() ) {
        std::vector<std::uint8_t> why{ static_cast<std::uint8_t>( *words.reason ) };
        why.insert( why.end(), words.reason_text.begin(), words.reason_text.end() );
        piece( Piece::Reason, why );
    }
    if( !words.inner.empty() ) {
        piece( Piece::Inner, words.inner );
    }

    const std::size_t count = key.version == 6 ? 4 : 2;
    std::vector<std::uint8_t> body{ key.version, static_cast<std::uint8_t>( words.kind ),
                                    static_cast<std::uint8_t>( key.algorithm ), hash_number() };
    put_number( body, said.size(), count );
    put_bytes( body, said );
    std::vector<std::uint8_t> trailer = body;
    finish_trailer( trailer );
    const crypto::HashKind kind = hash_.kind();
    hash_.update( trailer );
    const crypto::Digest digest = hash_.finish();
    const Bytes hashed = digest.bytes();
    // Not signed: the key's short name, which older programs look by.
    if( key.version == 6 ) {
        put_number( body, 0, count );
    } else {
        put_number( body, 10, count );
        body.push_back( 9 );
        body.push_back( static_cast<std::uint8_t>( Piece::SignerId ) );
        put_number( body, key.fingerprint.key_id(), 8 );
    }
    put_bytes( body, hashed.first( 2 ) );
    if( key.version == 6 ) {
        body.push_back( static_cast<std::uint8_t>( salt_.size() ) );
        put_bytes( body, salt_ );
    }

    const auto refused = [] { return failed( PgpErrorCode::Crypto ); };
    switch( key.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaSignOnly: {
            const auto n = numbers_->each( key.algorithm );
            const auto made =
                crypto::rsa_sign( { .n = key.number( 0 ), .e = key.number( 1 ) },
                                  { .d = n[0], .p = n[1], .q = n[2], .u = n[3] }, kind, hashed );
            if( !made.has_value() ) {
                return refused();
            }
            put_integer( body, *made );
            break;
        }
        case KeyAlgorithm::Ecdsa: {
            const auto curve = crypto_curve( key.curve );
            if( !curve.has_value() ) {
                return refused();
            }
            const Secret own = curve_secret( key, *numbers_ );
            const auto made = crypto::ecdsa_sign( *curve, own.bytes(), kind, hashed );
            if( !made.has_value() ) {
                return refused();
            }
            put_integer( body, made->r );
            put_integer( body, made->s );
            break;
        }
        case KeyAlgorithm::EdDsa:
        case KeyAlgorithm::Ed25519: {
            const Secret own = curve_secret( key, *numbers_ );
            if( own.size() != 32 ) {
                return refused();
            }
            const auto made = crypto::ed25519_sign( own.bytes(), hashed );
            if( key.algorithm == KeyAlgorithm::Ed25519 ) {
                put_bytes( body, made );
            } else {
                put_integer( body, Bytes( made ).first( 32 ) );
                put_integer( body, Bytes( made ).last( 32 ) );
            }
            break;
        }
        default:
            return failed( PgpErrorCode::UnknownAlgorithm, static_cast<int>( key.algorithm ) );
    }
    return body;
}

} // namespace sq::openpgp
