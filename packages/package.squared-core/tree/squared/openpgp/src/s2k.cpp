module sq.openpgp;

import sq.crypto;
import std;
import :src.packet;
import :src.s2k;

namespace sq::openpgp::detail
{

std::optional<crypto::HashKind> hash_of( std::uint8_t number ) noexcept
{
    using enum crypto::HashKind;
    switch( number ) {
        case 2:
            return Sha1;
        case 8:
            return Sha256;
        case 9:
            return Sha384;
        case 10:
            return Sha512;
        case 11:
            return Sha224;
        case 12:
            return Sha3_256;
        case 14:
            return Sha3_512;
        default:
            return std::nullopt;
    }
}

std::uint8_t number_of( crypto::HashKind kind ) noexcept
{
    static constexpr std::array<std::uint8_t, 7> numbers{ 2, 11, 8, 9, 10, 12, 14 };
    return numbers[static_cast<std::size_t>( kind )];
}

std::optional<crypto::AeadKind> aead_of( std::uint8_t number ) noexcept
{
    using enum crypto::AeadKind;
    return number == 1   ? std::optional( Eax )
           : number == 2 ? std::optional( Ocb )
           : number == 3 ? std::optional( Gcm )
                         : std::nullopt;
}

void S2k::put( std::vector<std::uint8_t> &out ) const
{
    out.push_back( static_cast<std::uint8_t>( kind ) );
    if( kind == Kind::Argon2 ) {
        put_bytes( out, salt );
        out.push_back( static_cast<std::uint8_t>( cost.passes ) );
        out.push_back( static_cast<std::uint8_t>( cost.lanes ) );
        out.push_back( static_cast<std::uint8_t>( std::countr_zero( cost.kibibytes ) ) );
        return;
    }
    out.push_back( hash );
    if( kind != Kind::Simple ) {
        put_bytes( out, Bytes( salt ).first( 8 ) );
    }
    if( kind == Kind::Iterated ) {
        out.push_back( count );
    }
}

PgpResult<S2k> read_s2k( Fields &in )
{
    S2k out;
    const std::uint8_t kind = in.byte();
    out.kind = static_cast<S2k::Kind>( kind );
    switch( out.kind ) {
        case S2k::Kind::Simple:
        case S2k::Kind::Salted:
        case S2k::Kind::Iterated: {
            out.hash = in.byte();
            if( out.kind != S2k::Kind::Simple ) {
                std::ranges::copy( in.take( 8 ), out.salt.begin() );
            }
            if( out.kind == S2k::Kind::Iterated ) {
                out.count = in.byte();
            }
            break;
        }
        case S2k::Kind::Argon2: {
            std::ranges::copy( in.take( 16 ), out.salt.begin() );
            out.cost.passes = in.byte();
            out.cost.lanes = in.byte();
            const std::uint8_t memory = in.byte();
            if( memory < 3 || memory > 31 ) {
                return failed( PgpErrorCode::Damaged );
            }
            out.cost.kibibytes = std::uint32_t{ 1 } << memory;
            break;
        }
        case S2k::Kind::Elsewhere:
            static_cast<void>( in.rest() );
            return out;
        default:
            return failed( PgpErrorCode::UnknownVersion, kind );
    }
    if( in.bad() ) {
        return failed( PgpErrorCode::Truncated );
    }
    return out;
}

PgpResult<S2k> new_s2k()
{
    S2k out;
    if( !crypto::random( MutableBytes( out.salt ).first( 8 ) ).has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    return out;
}

PgpResult<Secret> S2k::key( Bytes passphrase, std::size_t size ) const
{
    Secret out( size );
    if( kind == Kind::Argon2 ) {
        if( auto r = crypto::argon2id( passphrase, salt, cost, out.bytes() ); !r.has_value() ) {
            return failed( r.error().code == crypto::CryptoErrorCode::OutOfMemory
                               ? PgpErrorCode::OutOfMemory
                               : PgpErrorCode::Damaged );
        }
        return out;
    }
    const auto hash_kind = hash_of( hash );
    if( !hash_kind.has_value() || kind == Kind::Elsewhere ) {
        return failed( PgpErrorCode::UnknownHash, hash );
    }
    // The salt and the passphrase, over and over, up to `count`'s bytes.
    Secret pattern( kind == Kind::Simple ? Bytes{} : Bytes( salt ).first( 8 ) );
    pattern.append( passphrase );
    std::size_t total = pattern.size();
    if( kind == Kind::Iterated ) {
        total = std::max( total, ( std::size_t{ 16 } + ( count & 15U ) )
                                     << ( ( std::size_t{ count } >> 4U ) + 6U ) );
    }
    // Repeats side by side, so the hash takes long runs.
    Secret run( std::size_t{ 0 } );
    while( !pattern.empty() && run.size() < 4096 && run.size() < total ) {
        run.append( pattern.bytes() );
    }
    std::size_t made = 0;
    for( std::size_t zeroes = 0; made < size; ++zeroes ) {
        crypto::Hash h( *hash_kind );
        for( std::size_t i = 0; i < zeroes; ++i ) {
            h.update( std::uint8_t{ 0 } );
        }
        for( std::size_t left = total; left > 0; ) {
            const std::size_t part = std::min( left, run.size() );
            h.update( run.bytes().first( part ) );
            left -= part;
        }
        crypto::Digest digest = h.finish();
        const std::size_t part = std::min( digest.size, size - made );
        std::ranges::copy( digest.bytes().first( part ), out.data() + made );
        crypto::wipe_object( digest );
        crypto::wipe_object( h );
        made += part;
    }
    return out;
}

} // namespace sq::openpgp::detail
