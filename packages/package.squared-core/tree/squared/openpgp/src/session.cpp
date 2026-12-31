module sq.openpgp;

import sq.crypto;
import std;
import :src.inside;
import :src.packet;
import :src.s2k;
import :src.session;

namespace sq::openpgp::detail
{

namespace
{

constexpr std::size_t check_size = 22; // the last packet of a message with a SHA-1: d3 14, then it

/** @brief ECDH's key to wrap with: a hash of the shared secret and whose it is (RFC 9580, 11.5). */
std::optional<Secret> ecdh_wrap_key( const Key &key, Bytes shared )
{
    const auto hash_kind = hash_of( key.kdf_hash );
    const std::size_t size = cipher_key( key.kdf_cipher );
    if( !hash_kind.has_value() || *hash_kind == crypto::HashKind::Sha1 || size == 0 ||
        crypto::hash_size( *hash_kind ) < size ) {
        return std::nullopt;
    }
    crypto::Hash h( *hash_kind );
    h.update_number( 1, 4 );
    h.update( shared );
    // The curve's name with its size, as the key packet has it after 6 bytes.
    const std::size_t at = key.version == 6 ? 10 : 6;
    h.update( Bytes( key.body ).subspan( at, key.body[at] + 1U ) );
    h.update( static_cast<std::uint8_t>( KeyAlgorithm::Ecdh ) );
    h.update( std::array<std::uint8_t, 4>{ 3, 1, key.kdf_hash, key.kdf_cipher } );
    h.update( std::string_view( "Anonymous Sender    " ) );
    h.update( key.fingerprint.bytes() );
    const crypto::Digest digest = h.finish();
    return Secret( digest.bytes().first( size ) );
}

/** @brief X25519's key to wrap with (RFC 9580, 5.1.6). */
Secret x25519_wrap_key( Bytes theirs, Bytes own, Bytes shared )
{
    Secret all{ theirs };
    all.append( own );
    all.append( shared );
    Secret out( 16 );
    crypto::hkdf( crypto::HashKind::Sha256, all.bytes(), {}, as_bytes( "OpenPGP X25519" ),
                  out.bytes() );
    return out;
}

/** @brief The cipher's number, the key and the key's sum, as RSA and ECDH carry them. */
Secret with_sum( const SessionKey &session, bool v2 )
{
    Secret out( std::size_t{ 0 } );
    if( !v2 ) {
        out.append( Bytes( &session.cipher, 1 ) );
    }
    out.append( session.key.bytes() );
    unsigned sum = 0;
    for( const std::uint8_t b : session.key.bytes() ) {
        sum += b;
    }
    out.append( std::array<std::uint8_t, 2>{ static_cast<std::uint8_t>( sum >> 8U ),
                                             static_cast<std::uint8_t>( sum ) } );
    return out;
}

PgpResult<SessionKey> without_sum( Bytes bytes, bool v2 )
{
    const std::size_t head = v2 ? 0 : 1;
    if( bytes.size() < head + 2 + 16 ) {
        return failed( PgpErrorCode::Altered );
    }
    SessionKey out;
    out.cipher = v2 ? std::uint8_t{ 0 } : bytes[0];
    const Bytes key = bytes.subspan( head, bytes.size() - head - 2 );
    unsigned sum = 0;
    for( const std::uint8_t b : key ) {
        sum += b;
    }
    const std::array<std::uint8_t, 2> wanted{ static_cast<std::uint8_t>( sum >> 8U ),
                                              static_cast<std::uint8_t>( sum ) };
    if( !crypto::same( bytes.last( 2 ), wanted ) ) {
        return failed( PgpErrorCode::Altered );
    }
    out.key = Secret( key );
    return out;
}

/** @brief A key made for one message, and what both sides reach with it. */
struct Shared
{
        std::vector<std::uint8_t> point{};
        Secret secret{};
};

PgpResult<Shared> share_with( const Key &key )
{
    Shared out;
    if( key.curve == KeyCurve::Curve25519 ) {
        Secret own( 32 );
        if( !crypto::random( own.bytes() ).has_value() ) {
            return failed( PgpErrorCode::Crypto );
        }
        auto shared = crypto::x25519( own.bytes(), point_bytes( key ) );
        if( !shared.has_value() ) {
            return failed( PgpErrorCode::Crypto );
        }
        if( key.algorithm == KeyAlgorithm::Ecdh ) {
            out.point.push_back( 0x40 );
        }
        put_bytes( out.point, crypto::x25519_public( own.bytes() ) );
        out.secret = std::move( *shared );
        return out;
    }
    const auto kind = crypto_curve( key.curve );
    if( !kind.has_value() ) {
        return failed( PgpErrorCode::UnknownCurve );
    }
    const auto own = crypto::curve_secret( *kind );
    if( !own.has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    auto point = crypto::curve_public( *kind, own->bytes() );
    auto shared = crypto::ecdh( *kind, own->bytes(), key.number( 0 ) );
    if( !point.has_value() || !shared.has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    out.point = std::move( *point );
    out.secret = std::move( *shared );
    return out;
}

} // namespace

PgpResult<EncryptedKey> read_encrypted_key( Bytes body )
{
    Fields in( body );
    EncryptedKey out;
    out.version = in.byte();
    if( out.version == 3 ) {
        const std::uint64_t high = in.number( 4 );
        out.key_id = ( high << 32U ) | in.number( 4 );
    } else if( out.version == 6 ) {
        Fields name( in.take( in.byte() ) );
        if( !name.empty() ) {
            Fingerprint whose;
            static_cast<void>( name.byte() ); // the key's version: its size says it
            const Bytes bytes = name.rest();
            if( bytes.size() != 20 && bytes.size() != 32 ) {
                return failed( PgpErrorCode::Damaged );
            }
            whose.size = static_cast<std::uint8_t>( bytes.size() );
            std::ranges::copy( bytes, whose.store.begin() );
            out.key_id = whose.key_id();
        }
    } else {
        return failed( PgpErrorCode::UnknownVersion, out.version );
    }
    out.algorithm = static_cast<KeyAlgorithm>( in.byte() );
    const Bytes rest = in.rest();
    if( in.bad() ) {
        return failed( PgpErrorCode::Truncated );
    }
    out.rest.assign( rest.begin(), rest.end() );
    return out;
}

PgpResult<SessionKey> open_session( const EncryptedKey &from, const Key &key,
                                    const SecretNumbers &numbers )
{
    const bool v2 = from.version == 6;
    if( from.algorithm != key.algorithm ) {
        return failed( PgpErrorCode::Altered );
    }
    Fields in( from.rest );
    switch( key.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaEncryptOnly: {
            const Bytes locked = in.integer();
            const auto n = numbers.each( key.algorithm );
            const auto opened =
                crypto::rsa_decrypt( { .n = key.number( 0 ), .e = key.number( 1 ) },
                                     { .d = n[0], .p = n[1], .q = n[2], .u = n[3] }, locked );
            return opened.has_value() && !in.bad() ? without_sum( opened->bytes(), v2 )
                                                   : failed( PgpErrorCode::Altered );
        }
        case KeyAlgorithm::Ecdh: {
            const Bytes point = in.integer();
            const Bytes wrapped = in.take( in.byte() );
            if( in.bad() || !in.empty() ) {
                return failed( PgpErrorCode::Damaged );
            }
            const Secret own = curve_secret( key, numbers );
            crypto::CryptoResult<Secret> shared =
                std::unexpected( crypto::CryptoError{ crypto::CryptoErrorCode::BadInput } );
            if( key.curve == KeyCurve::Curve25519 ) {
                if( point.size() == 33 && point[0] == 0x40 && own.size() == 32 ) {
                    shared = crypto::x25519( own.bytes(), point.subspan( 1 ) );
                }
            } else if( const auto kind = crypto_curve( key.curve ); kind.has_value() ) {
                shared = crypto::ecdh( *kind, own.bytes(), point );
            }
            if( !shared.has_value() ) {
                return failed( PgpErrorCode::Altered );
            }
            const auto with = ecdh_wrap_key( key, shared->bytes() );
            if( !with.has_value() ) {
                return failed( PgpErrorCode::UnknownHash, key.kdf_hash );
            }
            const auto opened = crypto::unwrap_key( with->bytes(), wrapped );
            if( !opened.has_value() ) {
                return failed( PgpErrorCode::Altered );
            }
            // Filled to a multiple of 8 with its own count, over and over.
            const Bytes all = opened->bytes();
            const std::size_t fill = all.back();
            if( fill == 0 || fill > all.size() ||
                std::ranges::any_of( all.last( fill ),
                                     [fill]( std::uint8_t b ) { return b != fill; } ) ) {
                return failed( PgpErrorCode::Altered );
            }
            return without_sum( all.first( all.size() - fill ), v2 );
        }
        case KeyAlgorithm::X25519: {
            const Bytes theirs = in.take( 32 );
            Fields inner( in.take( in.byte() ) );
            if( in.bad() || !in.empty() ) {
                return failed( PgpErrorCode::Damaged );
            }
            SessionKey out;
            if( !v2 ) {
                out.cipher = inner.byte();
            }
            const auto shared = crypto::x25519( curve_secret( key, numbers ).bytes(), theirs );
            if( !shared.has_value() ) {
                return failed( PgpErrorCode::Altered );
            }
            const Secret with = x25519_wrap_key( theirs, key.number( 0 ), shared->bytes() );
            auto opened = crypto::unwrap_key( with.bytes(), inner.rest() );
            if( !opened.has_value() ) {
                return failed( PgpErrorCode::Altered );
            }
            out.key = std::move( *opened );
            return out;
        }
        default:
            return failed( PgpErrorCode::UnknownAlgorithm, static_cast<int>( key.algorithm ) );
    }
}

PgpResult<std::vector<std::uint8_t>> give_session( const SessionKey &session, const Key &key,
                                                   bool v2 )
{
    std::vector<std::uint8_t> out;
    if( v2 ) {
        out = { 6, static_cast<std::uint8_t>( key.fingerprint.size + 1 ), key.version };
        put_bytes( out, key.fingerprint.bytes() );
    } else {
        out = { 3 };
        put_number( out, key.fingerprint.key_id(), 8 );
    }
    out.push_back( static_cast<std::uint8_t>( key.algorithm ) );
    switch( key.algorithm ) {
        case KeyAlgorithm::Rsa:
        case KeyAlgorithm::RsaEncryptOnly: {
            const auto locked = crypto::rsa_encrypt( { .n = key.number( 0 ), .e = key.number( 1 ) },
                                                     with_sum( session, v2 ).bytes() );
            if( !locked.has_value() ) {
                return failed( PgpErrorCode::Crypto );
            }
            put_integer( out, *locked );
            return out;
        }
        case KeyAlgorithm::Ecdh: {
            const auto shared = share_with( key );
            if( !shared.has_value() ) {
                return std::unexpected( shared.error() );
            }
            const auto with = ecdh_wrap_key( key, shared->secret.bytes() );
            if( !with.has_value() ) {
                return failed( PgpErrorCode::UnknownHash, key.kdf_hash );
            }
            // To 40 bytes, so the size does not say which cipher it is.
            Secret filled = with_sum( session, v2 );
            const auto fill = static_cast<std::uint8_t>( 40 - filled.size() );
            filled.append( std::vector<std::uint8_t>( fill, fill ) );
            const std::vector<std::uint8_t> wrapped =
                crypto::wrap_key( with->bytes(), filled.bytes() );
            put_integer( out, shared->point );
            out.push_back( static_cast<std::uint8_t>( wrapped.size() ) );
            put_bytes( out, wrapped );
            return out;
        }
        case KeyAlgorithm::X25519: {
            const auto shared = share_with( key );
            if( !shared.has_value() ) {
                return std::unexpected( shared.error() );
            }
            const Secret with =
                x25519_wrap_key( shared->point, key.number( 0 ), shared->secret.bytes() );
            const std::vector<std::uint8_t> wrapped =
                crypto::wrap_key( with.bytes(), session.key.bytes() );
            put_bytes( out, shared->point );
            out.push_back( static_cast<std::uint8_t>( wrapped.size() + ( v2 ? 0 : 1 ) ) );
            if( !v2 ) {
                out.push_back( session.cipher );
            }
            put_bytes( out, wrapped );
            return out;
        }
        default:
            return failed( PgpErrorCode::UnknownAlgorithm, static_cast<int>( key.algorithm ) );
    }
}

PgpResult<SessionKey> open_password_session( Bytes body, Bytes password )
{
    Fields in( body );
    const std::uint8_t version = in.byte();
    if( version != 4 && version != 5 && version != 6 ) {
        return failed( PgpErrorCode::UnknownVersion, version );
    }
    if( version == 6 ) {
        static_cast<void>( in.byte() );
    }
    const std::uint8_t cipher = in.byte();
    const std::size_t size = cipher_key( cipher );
    if( size == 0 ) {
        return failed( PgpErrorCode::UnknownCipher, cipher );
    }
    const std::uint8_t mode_number = version == 4 ? std::uint8_t{ 0 } : in.byte();
    if( version == 6 ) {
        static_cast<void>( in.byte() );
    }
    const auto s2k = read_s2k( in );
    if( !s2k.has_value() ) {
        return std::unexpected( s2k.error() );
    }
    auto from_password = s2k->key( password, size );
    if( !from_password.has_value() ) {
        return std::unexpected( from_password.error() );
    }
    SessionKey out;
    if( version == 4 ) {
        if( in.empty() ) {
            out.cipher = cipher; // the password's key is the message's
            out.key = std::move( *from_password );
            return out;
        }
        Secret inner( in.rest() );
        crypto::Cfb( from_password->bytes() ).decrypt( inner.bytes() );
        out.cipher = inner.data()[0];
        out.key = Secret( Bytes( inner.bytes() ).subspan( 1 ) );
        // Nothing checks it here; a cipher and a size that do not fit show most wrong ones.
        return cipher_key( out.cipher ) == out.key.size() && !out.key.empty()
                   ? PgpResult<SessionKey>( std::move( out ) )
                   : failed( PgpErrorCode::WrongPassphrase );
    }
    const auto mode = aead_of( mode_number );
    if( !mode.has_value() ) {
        return failed( PgpErrorCode::UnknownCipher, mode_number );
    }
    const std::array<std::uint8_t, 4> info{ 0xc3, version, cipher, mode_number };
    Secret own( size );
    if( version == 6 ) {
        crypto::hkdf( crypto::HashKind::Sha256, from_password->bytes(), {}, info, own.bytes() );
    } else {
        own = std::move( *from_password );
    }
    const Bytes nonce = in.take( crypto::aead_nonce( *mode ) );
    const Bytes rest = in.rest();
    if( in.bad() || rest.size() < crypto::aes_tag + 16 ) {
        return failed( PgpErrorCode::Truncated );
    }
    out.key = Secret( rest.first( rest.size() - crypto::aes_tag ) );
    if( !crypto::Aead( *mode, own.bytes() )
             .open( nonce, info, out.key.bytes(), rest.last( crypto::aes_tag ) ) ) {
        return failed( PgpErrorCode::WrongPassphrase );
    }
    return out;
}

PgpResult<std::vector<std::uint8_t>> give_password_session( const SessionKey &session,
                                                            Bytes password )
{
    constexpr std::uint8_t aes256 = 9;
    const auto s2k = new_s2k();
    if( !s2k.has_value() ) {
        return std::unexpected( s2k.error() );
    }
    const auto with = s2k->key( password, cipher_key( aes256 ) );
    if( !with.has_value() ) {
        return std::unexpected( with.error() );
    }
    Secret inner{ Bytes( &session.cipher, 1 ) };
    inner.append( session.key.bytes() );
    crypto::Cfb( with->bytes() ).encrypt( inner.bytes() );
    std::vector<std::uint8_t> out{ 4, aes256 };
    s2k->put( out );
    put_bytes( out, inner.bytes() );
    return out;
}

namespace
{

/** @brief A message in CFB with a SHA-1 of it at its end (RFC 9580, 5.13.1). */
class CfbSource final : public Source
{
    public:
        CfbSource( Source &under, Bytes key )
            : under_( under )
            , cipher_( key )
            , held_( stream_buffer + check_size )
        {}
        ~CfbSource() override { crypto::wipe( held_ ); }
        CfbSource( const CfbSource & ) = delete;
        CfbSource &operator=( const CfbSource & ) = delete;
        CfbSource( CfbSource && ) = delete;
        CfbSource &operator=( CfbSource && ) = delete;

        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override
        {
            if( out.empty() ) {
                return 0U;
            }
            // The last 22 bytes held are never given out: they may be the check.
            while( end_ - at_ <= check_size && !ended_ ) {
                if( auto r = more(); !r.has_value() ) {
                    return std::unexpected( r.error() );
                }
            }
            if( ended_ && end_ - at_ <= check_size ) {
                if( !checked_ ) {
                    checked_ = true;
                    good_ = finish();
                }
                return good_ ? PgpResult<std::size_t>( 0U ) : failed( PgpErrorCode::Altered );
            }
            const std::size_t size = std::min( out.size(), end_ - at_ - check_size );
            std::copy_n( held_.begin() + static_cast<std::ptrdiff_t>( at_ ), size, out.begin() );
            hash_.update( Bytes( held_ ).subspan( at_, size ) );
            at_ += size;
            return size;
        }

    private:
        PgpResult<void> more()
        {
            std::copy( held_.begin() + static_cast<std::ptrdiff_t>( at_ ),
                       held_.begin() + static_cast<std::ptrdiff_t>( end_ ), held_.begin() );
            end_ -= at_;
            at_ = 0;
            const MutableBytes room = MutableBytes( held_ ).subspan( end_ );
            const auto got = under_.read( room );
            if( !got.has_value() ) {
                return std::unexpected( got.error() );
            }
            ended_ = *got == 0;
            cipher_.decrypt( room.first( *got ) );
            end_ += *got;
            // The first block is random and its last two bytes come again.
            if( !begun_ && end_ >= crypto::aes_block + 2 ) {
                hash_.update( Bytes( held_ ).first( crypto::aes_block + 2 ) );
                at_ = crypto::aes_block + 2;
                begun_ = true;
            }
            return {};
        }

        bool finish()
        {
            if( !begun_ || end_ - at_ != check_size || held_[at_] != 0xd3 ||
                held_[at_ + 1] != 0x14 ) {
                return false;
            }
            hash_.update( Bytes( held_ ).subspan( at_, 2 ) );
            return crypto::same( hash_.finish().bytes(),
                                 Bytes( held_ ).subspan( at_ + 2, check_size - 2 ) );
        }

        Source &under_;
        crypto::Cfb cipher_;
        crypto::Hash hash_{ crypto::HashKind::Sha1 };
        std::vector<std::uint8_t> held_;
        std::size_t at_{ 0 };
        std::size_t end_{ 0 };
        bool begun_{ false };
        bool ended_{ false };
        bool checked_{ false };
        bool good_{ false };
};

class CfbSink final : public ProtectedSink
{
    public:
        CfbSink( Sink &under, Bytes key )
            : packet_( under, Tag::Protected )
            , cipher_( key )
        {}

        [[nodiscard]] PgpResult<void> begin()
        {
            const std::uint8_t version = 1;
            if( auto r = packet_.write( Bytes( &version, 1 ) ); !r.has_value() ) {
                return r;
            }
            std::array<std::uint8_t, crypto::aes_block + 2> start{};
            if( !crypto::random( MutableBytes( start ).first( crypto::aes_block ) ).has_value() ) {
                return failed( PgpErrorCode::Crypto );
            }
            start[16] = start[14];
            start[17] = start[15];
            return write( start );
        }
        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override
        {
            hash_.update( bytes );
            return encrypt( bytes );
        }
        [[nodiscard]] PgpResult<void> finish() override
        {
            const std::array<std::uint8_t, 2> head{ 0xd3, 0x14 };
            hash_.update( head );
            const crypto::Digest digest = hash_.finish();
            if( auto r = encrypt( head ); !r.has_value() ) {
                return r;
            }
            if( auto r = encrypt( digest.bytes() ); !r.has_value() ) {
                return r;
            }
            return packet_.finish();
        }

    private:
        PgpResult<void> encrypt( Bytes bytes )
        {
            std::array<std::uint8_t, 4096> part{};
            while( !bytes.empty() ) {
                const std::size_t size = std::min( part.size(), bytes.size() );
                std::ranges::copy( bytes.first( size ), part.begin() );
                cipher_.encrypt( MutableBytes( part ).first( size ) );
                if( auto r = packet_.write( Bytes( part ).first( size ) ); !r.has_value() ) {
                    return r;
                }
                bytes = bytes.subspan( size );
            }
            return {};
        }

        PartsSink packet_;
        crypto::Cfb cipher_;
        crypto::Hash hash_{ crypto::HashKind::Sha1 };
};

/**
 * @brief The chunks both authenticated forms are cut into: RFC 9580's
 * (packet 18, version 2) and GnuPG's own (packet 20). They differ in where a
 * chunk's nonce comes from and what is checked beside it.
 */
class Chunks final
{
    public:
        Chunks( crypto::AeadKind kind, Bytes key, Bytes head, Bytes start, bool libre )
            : aead_( kind, key )
            , extra_( head.begin(), head.end() )
            , nonce_( start.begin(), start.end() )
            , libre_( libre )
        {
            nonce_.resize( crypto::aead_nonce( kind ) );
        }

        [[nodiscard]] bool open( MutableBytes data, Bytes tag )
        {
            const bool good = aead_.open( nonce(), extra(), data, tag );
            ++index_;
            total_ += data.size();
            return good;
        }
        [[nodiscard]] bool open_end( Bytes tag )
        {
            return aead_.open( nonce(), last_extra(), {}, tag );
        }
        void seal( MutableBytes data, std::span<std::uint8_t, crypto::aes_tag> tag )
        {
            aead_.seal( nonce(), extra(), data, tag );
            ++index_;
            total_ += data.size();
        }
        void seal_end( std::span<std::uint8_t, crypto::aes_tag> tag )
        {
            aead_.seal( nonce(), last_extra(), {}, tag );
        }

    private:
        /** @brief The chunk's number put in (GnuPG's: mixed in) at the start's end. */
        std::vector<std::uint8_t> nonce() const
        {
            std::vector<std::uint8_t> out = nonce_;
            for( std::size_t i = 0; i < 8; ++i ) {
                const auto byte = static_cast<std::uint8_t>( index_ >> ( 8 * i ) );
                std::uint8_t &place = out[out.size() - 1 - i];
                place = libre_ ? static_cast<std::uint8_t>( place ^ byte ) : byte;
            }
            return out;
        }
        std::vector<std::uint8_t> extra() const
        {
            std::vector<std::uint8_t> out = extra_;
            if( libre_ ) {
                put_number( out, index_, 8 );
            }
            return out;
        }
        std::vector<std::uint8_t> last_extra() const
        {
            std::vector<std::uint8_t> out = extra();
            put_number( out, total_, 8 );
            return out;
        }

        crypto::Aead aead_;
        std::vector<std::uint8_t> extra_;
        std::vector<std::uint8_t> nonce_;
        std::uint64_t index_{ 0 };
        std::uint64_t total_{ 0 };
        bool libre_;
};

class ChunkSource final : public Source
{
    public:
        ChunkSource( Source &under, Chunks chunks, std::size_t chunk )
            : under_( under )
            , chunks_( std::move( chunks ) )
            , chunk_( chunk )
        {}
        ~ChunkSource() override { crypto::wipe( held_ ); }
        ChunkSource( const ChunkSource & ) = delete;
        ChunkSource &operator=( const ChunkSource & ) = delete;
        ChunkSource( ChunkSource && ) = delete;
        ChunkSource &operator=( ChunkSource && ) = delete;

        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override
        {
            while( at_ == ready_ ) {
                if( bad_ ) {
                    return failed( PgpErrorCode::Altered );
                }
                if( ended_ ) {
                    return 0U;
                }
                if( auto r = next(); !r.has_value() ) {
                    return std::unexpected( r.error() );
                }
            }
            const std::size_t size = std::min( out.size(), ready_ - at_ );
            std::copy_n( held_.begin() + static_cast<std::ptrdiff_t>( at_ ), size, out.begin() );
            at_ += size;
            return size;
        }

    private:
        PgpResult<void> next()
        {
            // A chunk, its check, and the last check, which may follow it.
            constexpr std::size_t tag = crypto::aes_tag;
            std::copy( held_.begin() + static_cast<std::ptrdiff_t>( after_ ),
                       held_.begin() + static_cast<std::ptrdiff_t>( end_ ), held_.begin() );
            end_ -= after_;
            after_ = 0;
            at_ = 0;
            ready_ = 0;
            const std::size_t wanted = chunk_ + ( 2 * tag );
            bool last = false;
            while( end_ < wanted && !last ) {
                // Grown as it fills: a small message with large chunks takes little.
                if( held_.size() == end_ ) {
                    std::vector<std::uint8_t> larger(
                        std::min( wanted, std::max( stream_buffer, held_.size() * 2 ) ) );
                    std::ranges::copy( Bytes( held_ ).first( end_ ), larger.begin() );
                    crypto::wipe( held_ );
                    held_ = std::move( larger );
                }
                const auto got = under_.read( MutableBytes( held_ ).subspan( end_ ) );
                if( !got.has_value() ) {
                    return std::unexpected( got.error() );
                }
                last = *got == 0;
                end_ += *got;
            }
            const MutableBytes all = MutableBytes( held_ ).first( end_ );
            if( last ) {
                if( end_ < tag || ( end_ > tag && end_ < 2 * tag ) ) {
                    bad_ = true;
                    return {};
                }
                if( end_ > tag ) {
                    const std::size_t size = end_ - ( 2 * tag );
                    bad_ = !chunks_.open( all.first( size ), all.subspan( size, tag ) );
                    ready_ = bad_ ? 0 : size;
                }
                // The end's own check is over how much there was: a message
                // cut at a chunk's edge fails here.
                bad_ = bad_ || !chunks_.open_end( all.last( tag ) );
                ended_ = true;
                after_ = end_;
                return {};
            }
            bad_ = !chunks_.open( all.first( chunk_ ), all.subspan( chunk_, tag ) );
            ready_ = bad_ ? 0 : chunk_;
            after_ = chunk_ + tag;
            return {};
        }

        Source &under_;
        Chunks chunks_;
        std::vector<std::uint8_t> held_{};
        std::size_t chunk_;
        std::size_t at_{ 0 };
        std::size_t ready_{ 0 };
        std::size_t after_{ 0 };
        std::size_t end_{ 0 };
        bool ended_{ false };
        bool bad_{ false };
};

constexpr std::uint8_t sink_chunk = 9; // 32 KiB: 2^(9 + 6)

class ChunkSink final : public ProtectedSink
{
    public:
        ChunkSink( Sink &under, Chunks chunks )
            : packet_( under, Tag::Protected )
            , chunks_( std::move( chunks ) )
        {
            held_.reserve( stream_buffer );
        }
        ~ChunkSink() override { crypto::wipe( held_ ); }
        ChunkSink( const ChunkSink & ) = delete;
        ChunkSink &operator=( const ChunkSink & ) = delete;
        ChunkSink( ChunkSink && ) = delete;
        ChunkSink &operator=( ChunkSink && ) = delete;

        [[nodiscard]] PgpResult<void> begin( Bytes head ) { return packet_.write( head ); }
        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override
        {
            while( !bytes.empty() ) {
                const std::size_t size = std::min( bytes.size(), stream_buffer - held_.size() );
                put_bytes( held_, bytes.first( size ) );
                bytes = bytes.subspan( size );
                if( held_.size() == stream_buffer ) {
                    if( auto r = chunk(); !r.has_value() ) {
                        return r;
                    }
                }
            }
            return {};
        }
        [[nodiscard]] PgpResult<void> finish() override
        {
            if( !held_.empty() ) {
                if( auto r = chunk(); !r.has_value() ) {
                    return r;
                }
            }
            std::array<std::uint8_t, crypto::aes_tag> tag{};
            chunks_.seal_end( tag );
            if( auto r = packet_.write( tag ); !r.has_value() ) {
                return r;
            }
            return packet_.finish();
        }

    private:
        PgpResult<void> chunk()
        {
            std::array<std::uint8_t, crypto::aes_tag> tag{};
            chunks_.seal( held_, tag );
            if( auto r = packet_.write( held_ ); !r.has_value() ) {
                return r;
            }
            held_.clear();
            return packet_.write( tag );
        }

        PartsSink packet_;
        Chunks chunks_;
        std::vector<std::uint8_t> held_{};
};

/** @brief RFC 9580's: the message's own key and nonce, from the session key and a salt. */
Chunks v2_chunks( Bytes key, std::uint8_t cipher, std::uint8_t mode, std::uint8_t chunk,
                  Bytes salt )
{
    // Whoever calls has asked aead_of already: a mode not known is their error.
    const std::array<std::uint8_t, 5> info{ 0xd2, 2, cipher, mode, chunk };
    const crypto::AeadKind kind = aead_of( mode ).value_or( crypto::AeadKind::Ocb );
    Secret made( cipher_key( cipher ) + crypto::aead_nonce( kind ) - 8 );
    crypto::hkdf( crypto::HashKind::Sha256, key, salt, info, made.bytes() );
    return Chunks( kind, made.bytes().first( cipher_key( cipher ) ), info,
                   made.bytes().subspan( cipher_key( cipher ) ), false );
}

} // namespace

PgpResult<std::unique_ptr<Source>> open_protected( PacketReader &packet, const SessionKey &session )
{
    const auto take = [&packet]( MutableBytes out ) -> PgpResult<void> {
        while( !out.empty() ) {
            const auto got = packet.read( out );
            if( !got.has_value() ) {
                return std::unexpected( got.error() );
            }
            if( *got == 0 ) {
                return failed( PgpErrorCode::Truncated );
            }
            out = out.subspan( *got );
        }
        return {};
    };
    std::array<std::uint8_t, 36> head{};
    if( auto r = take( MutableBytes( head ).first( 1 ) ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    if( packet.tag() == Tag::Protected && head[0] == 1 ) {
        const std::size_t size = cipher_key( session.cipher );
        if( size == 0 || size != session.key.size() ) {
            return failed( size == 0 ? PgpErrorCode::UnknownCipher : PgpErrorCode::Altered,
                           session.cipher );
        }
        return std::make_unique<CfbSource>( packet, session.key.bytes() );
    }
    const bool libre = packet.tag() == Tag::LibreProtected && head[0] == 1;
    if( !libre && head[0] != 2 ) {
        return failed( PgpErrorCode::UnknownVersion, head[0] );
    }
    if( auto r = take( MutableBytes( head ).subspan( 1, 3 ) ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    const std::uint8_t cipher = head[1];
    const std::uint8_t mode = head[2];
    const std::uint8_t chunk = head[3];
    const auto kind = aead_of( mode );
    if( cipher_key( cipher ) == 0 || !kind.has_value() || ( libre && mode == 3 ) ) {
        return failed( PgpErrorCode::UnknownCipher, cipher_key( cipher ) == 0 ? cipher : mode );
    }
    if( chunk > 16 ) { // 4 MiB, RFC 9580's most
        return failed( PgpErrorCode::TooLarge );
    }
    if( cipher_key( cipher ) != session.key.size() ) {
        return failed( PgpErrorCode::Altered );
    }
    const MutableBytes start =
        MutableBytes( head ).subspan( 4, libre ? crypto::aead_nonce( *kind ) : 32 );
    if( auto r = take( start ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    const std::size_t chunk_size = std::size_t{ 1 } << ( chunk + 6U );
    if( libre ) {
        const std::array<std::uint8_t, 5> extra{ 0xd4, 1, cipher, mode, chunk };
        return std::make_unique<ChunkSource>(
            packet, Chunks( *kind, session.key.bytes(), extra, start, true ), chunk_size );
    }
    return std::make_unique<ChunkSource>(
        packet, v2_chunks( session.key.bytes(), cipher, mode, chunk, start ), chunk_size );
}

PgpResult<std::unique_ptr<ProtectedSink>> protect( Sink &out, const SessionKey &session, bool v2 )
{
    if( !v2 ) {
        auto made = std::make_unique<CfbSink>( out, session.key.bytes() );
        if( auto r = made->begin(); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        return made;
    }
    constexpr std::uint8_t ocb = 2;
    std::array<std::uint8_t, 36> head{ 2, session.cipher, ocb, sink_chunk };
    if( !crypto::random( MutableBytes( head ).subspan( 4 ) ).has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    auto made =
        std::make_unique<ChunkSink>( out, v2_chunks( session.key.bytes(), session.cipher, ocb,
                                                     sink_chunk, Bytes( head ).subspan( 4 ) ) );
    if( auto r = made->begin( head ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return made;
}

} // namespace sq::openpgp::detail
