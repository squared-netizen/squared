module sq.openpgp;

import sq.crypto;
import std;
import :src.inflate;
import :src.inside;
import :src.packet;
import :src.s2k;
import :src.session;

namespace sq::openpgp
{

namespace
{

using namespace detail;

constexpr std::size_t packet_limit = std::size_t{ 64 } << 10U;
constexpr std::size_t most_signatures = 64;
constexpr std::size_t most_recipients = 256;

/** @brief A hash of a file, its line ends made "\r\n" first if it is signed as text. */
class DataHash final
{
    public:
        DataHash( crypto::Hash hash, bool text ) noexcept
            : hash_( hash )
            , text_( text )
        {}

        void update( Bytes bytes ) noexcept
        {
            if( !text_ ) {
                hash_.update( bytes );
                return;
            }
            std::size_t from = 0;
            for( std::size_t i = 0; i < bytes.size(); ++i ) {
                if( bytes[i] == '\n' && !after_return_ ) {
                    hash_.update( bytes.subspan( from, i - from ) );
                    hash_.update( std::string_view( "\r\n" ) );
                    from = i + 1;
                }
                after_return_ = bytes[i] == '\r';
            }
            hash_.update( bytes.subspan( from ) );
        }
        [[nodiscard]] const crypto::Hash &hash() const noexcept { return hash_; }

    private:
        crypto::Hash hash_;
        bool text_;
        bool after_return_{ false };
};

SignatureReport judge_with( const Signature &s, const crypto::Hash &hash, const Certificate &c,
                            std::size_t which, std::uint32_t now )
{
    using enum SignatureReport::Verdict;
    const Key &key = c.key( which );
    SignatureReport out{ .signer = key.fingerprint,
                         .primary = c.fingerprint(),
                         .signer_id = key.fingerprint.key_id(),
                         .name = std::string( c.name( now ) ),
                         .created = s.created,
                         .expires = s.expires_after == 0
                                        ? 0U
                                        : static_cast<std::uint32_t>( std::min<std::uint64_t>(
                                              std::uint64_t{ s.created } + s.expires_after,
                                              0xffffffffU ) ),
                         .algorithm = s.algorithm,
                         .hash_number = s.hash_number,
                         .kind = s.kind,
                         .standing = c.standing( which, now ) };
    const auto say = [&out]( SignatureReport::Verdict verdict, PgpError why = {} ) {
        out.verdict = verdict;
        out.trouble = why;
        return out;
    };
    // First whether it is a signature at all; then whether it may count.
    const auto kind = s.hash_kind();
    if( kind.has_value() && *kind == crypto::HashKind::Sha1 ) {
        return say( NotDone, { PgpErrorCode::UnknownHash, s.hash_number } );
    }
    if( const PgpError e = check( s, key, hash ); e.code != PgpErrorCode::None ) {
        return e.code == PgpErrorCode::WrongKind ? say( Bad ) : say( NotDone, e );
    }
    if( s.unclear ) {
        return say( NotDone, { PgpErrorCode::Unclear } );
    }
    const Standing &standing = out.standing;
    switch( standing.kind ) {
        case Standing::Kind::Revoked:
            return say( KeyRevoked );
        case Standing::Kind::Unproven:
            return say( KeyUnproven );
        case Standing::Kind::NotDone:
            return say( NotDone, standing.trouble );
        case Standing::Kind::Early:
            return say( WrongTime );
        case Standing::Kind::Expired:
        case Standing::Kind::Good:
            break;
    }
    if( !standing.use.sign ) {
        return say( NotForSigning );
    }
    if( s.created < key.created || s.created > std::uint64_t{ now } + clock_slack ) {
        return say( WrongTime );
    }
    if( standing.kind == Standing::Kind::Expired && s.created >= standing.since ) {
        return say( KeyExpired );
    }
    if( out.expires != 0 && out.expires <= now ) {
        return say( Expired );
    }
    return say( standing.good() ? Good : GoodKeyExpired );
}

SignatureReport judge( const Signature &s, const std::optional<crypto::Hash> &hash, FindSigner find,
                       std::uint32_t now )
{
    SignatureReport out{ .verdict = SignatureReport::Verdict::NoKey,
                         .signer = s.signer,
                         .signer_id = s.signer_id,
                         .created = s.created,
                         .algorithm = s.algorithm,
                         .hash_number = s.hash_number,
                         .kind = s.kind };
    if( !hash.has_value() ) {
        out.verdict = SignatureReport::Verdict::NotDone;
        out.trouble = { PgpErrorCode::UnknownHash, s.hash_number };
        return out;
    }
    // More than one key may have the short name: the one that made it is
    // the one it checks with.
    for( const Certificate &c : find( s ) ) {
        const auto which = c.find( s );
        if( !which.has_value() ) {
            continue;
        }
        SignatureReport made = judge_with( s, *hash, c, *which, now );
        if( made.good() ) {
            return made;
        }
        if( out.verdict == SignatureReport::Verdict::NoKey ||
            out.verdict == SignatureReport::Verdict::Bad ) {
            out = std::move( made );
        }
    }
    return out;
}

/** @brief Signatures and the hashes they need, each hash worked out once however many share it. */
class Checking final
{
    public:
        /** @brief Room for a signature whose hash is known before it comes, or with it. */
        void expect( const std::optional<crypto::Hash> &start, SignatureKind kind, bool salted )
        {
            const bool text = kind == SignatureKind::Text;
            if( start.has_value() && !salted ) {
                for( std::size_t i = 0; i < hashes_.size(); ++i ) {
                    if( !salted_[i] && texts_[i] == text &&
                        hashes_[i].hash().kind() == start->kind() ) {
                        which_.push_back( i );
                        return;
                    }
                }
            }
            if( !start.has_value() ) {
                which_.push_back( std::nullopt );
                return;
            }
            which_.push_back( hashes_.size() );
            hashes_.emplace_back( *start, text );
            salted_.push_back( salted );
            texts_.push_back( text );
        }
        void update( Bytes bytes ) noexcept
        {
            for( DataHash &h : hashes_ ) {
                h.update( bytes );
            }
        }
        [[nodiscard]] std::optional<crypto::Hash> hash( std::size_t signature ) const
        {
            const auto which = which_[signature];
            return which.has_value() ? std::optional( hashes_[*which].hash() ) : std::nullopt;
        }
        [[nodiscard]] std::size_t count() const noexcept { return which_.size(); }

    private:
        std::vector<DataHash> hashes_{};
        std::vector<bool> salted_{};
        std::vector<bool> texts_{};
        std::vector<std::optional<std::size_t>> which_{};
};

bool over_data( SignatureKind kind ) noexcept
{
    return kind == SignatureKind::Binary || kind == SignatureKind::Text;
}

PgpResult<std::vector<Signature>> read_signatures( Source &in, std::vector<PgpError> &unread )
{
    std::vector<Signature> out;
    PacketReader packets( in );
    for( ;; ) {
        const auto tag = packets.next();
        if( !tag.has_value() ) {
            return std::unexpected( tag.error() );
        }
        if( *tag == Tag::None ) {
            break;
        }
        if( *tag == Tag::Marker || *tag == Tag::Padding ) {
            continue;
        }
        if( *tag != Tag::Signature ) {
            return failed( PgpErrorCode::WrongKind );
        }
        const auto body = packets.body( packet_limit );
        if( !body.has_value() ) {
            return std::unexpected( body.error() );
        }
        auto s = read_signature( *body );
        if( !s.has_value() ) {
            if( unread.size() < most_signatures ) {
                unread.push_back( s.error() );
            }
            continue;
        }
        if( !over_data( s->kind ) ) {
            return failed( PgpErrorCode::WrongKind );
        }
        if( out.size() == most_signatures ) {
            return failed( PgpErrorCode::TooLarge );
        }
        out.push_back( std::move( *s ) );
    }
    if( out.empty() ) {
        return unread.empty()
                   ? failed( PgpErrorCode::NotOpenPgp )
                   : PgpResult<std::vector<Signature>>( std::unexpected( unread.back() ) );
    }
    return out;
}

/** @brief The signatures that could not be read, reported as such: they don't count, and are not hidden. */
void report_unread( std::vector<SignatureReport> &to, const std::vector<PgpError> &unread )
{
    for( const PgpError &error : unread ) {
        SignatureReport r{ .verdict = SignatureReport::Verdict::NotDone };
        r.trouble = error;
        to.push_back( std::move( r ) );
    }
}

/** @brief A message's packets, whichever layers they are in, and what is known of it so far. */
class Opening final
{
    public:
        Opening( const OpenWith &with, Sink &out ) noexcept
            : with_( &with )
            , out_( &out )
        {}

        [[nodiscard]] PgpResult<void> read( Source &in, int depth );
        [[nodiscard]] MessageReport &report() noexcept { return report_; }

    private:
        [[nodiscard]] PgpResult<void> text( PacketReader &packets );
        [[nodiscard]] PgpResult<void> compressed( PacketReader &packets, int depth );
        [[nodiscard]] PgpResult<void> encrypted( PacketReader &packets, int depth );
        [[nodiscard]] PgpResult<SessionKey> session();
        /** @brief One signature packet: before the text (an old way) or after it. */
        [[nodiscard]] PgpResult<void> signature( PacketReader &packets, bool before,
                                                 std::size_t outside );
        [[nodiscard]] PgpResult<void> one_pass( PacketReader &packets );

        const OpenWith *with_;
        Sink *out_;
        MessageReport report_{};
        Checking checking_{};
        /// Signatures whose packet came before the text, with their place in checking_.
        std::vector<std::pair<Signature, std::size_t>> before_{};
        /// One-pass packets not yet answered by their signature.
        std::vector<std::size_t> waiting_{};
        std::vector<std::vector<std::uint8_t>> salts_{};
        std::vector<EncryptedKey> keys_{};
        std::vector<std::vector<std::uint8_t>> password_keys_{};
        bool has_text_{ false };
};

PgpResult<void> Opening::one_pass( PacketReader &packets )
{
    const auto body = packets.body( 1024 );
    if( !body.has_value() ) {
        return std::unexpected( body.error() );
    }
    if( checking_.count() == most_signatures ) {
        return failed( PgpErrorCode::TooLarge );
    }
    Fields in( *body );
    const std::uint8_t version = in.byte();
    const auto kind = static_cast<SignatureKind>( in.byte() );
    const std::uint8_t hash_number = in.byte();
    static_cast<void>( in.byte() );
    Signature stand_in;
    stand_in.hash_number = hash_number;
    if( version == 6 ) {
        const Bytes salt = in.take( in.byte() );
        stand_in.salt.assign( salt.begin(), salt.end() );
    }
    if( in.bad() || !over_data( kind ) ) {
        return failed( PgpErrorCode::Damaged );
    }
    const std::size_t place = checking_.count();
    // A version not known here: its signature will not be read either.
    const bool known = version == 3 || version == 6;
    checking_.expect( known ? begin_hash( stand_in ) : std::nullopt, kind, !stand_in.salt.empty() );
    waiting_.push_back( place );
    salts_.push_back( std::move( stand_in.salt ) );
    return {};
}

PgpResult<void> Opening::signature( PacketReader &packets, bool before, std::size_t outside )
{
    const auto body = packets.body( packet_limit );
    if( !body.has_value() ) {
        return std::unexpected( body.error() );
    }
    auto s = read_signature( *body );
    if( !before && waiting_.size() == outside ) {
        return failed( PgpErrorCode::Damaged ); // nothing said it would come
    }
    std::size_t place = 0;
    std::vector<std::uint8_t> salt;
    if( !before ) {
        place = waiting_.back();
        salt = std::move( salts_.back() );
        waiting_.pop_back();
        salts_.pop_back();
    }
    report_.is_signed = true;
    if( !s.has_value() ) {
        report_unread( report_.signatures, { s.error() } );
        return {};
    }
    if( !over_data( s->kind ) ) {
        return failed( PgpErrorCode::WrongKind );
    }
    if( before ) {
        if( checking_.count() == most_signatures ) {
            return failed( PgpErrorCode::TooLarge );
        }
        place = checking_.count();
        checking_.expect( begin_hash( *s ), s->kind, !s->salt.empty() );
        before_.emplace_back( std::move( *s ), place );
        return {};
    }
    const auto hash = checking_.hash( place );
    // What was said before the text and what came after it must agree, or the
    // hash is of something else.
    if( s->salt != salt || ( hash.has_value() && s->hash_kind() != hash->kind() ) ) {
        return failed( PgpErrorCode::Damaged );
    }
    report_.signatures.push_back( judge( *s, hash, with_->signer, with_->now ) );
    return {};
}

PgpResult<void> Opening::text( PacketReader &packets )
{
    // How it is to be read, a name for it and a date: none of them signed, so
    // none is passed on.
    std::array<std::uint8_t, 256> head{};
    const auto take = [&]( std::size_t size ) -> PgpResult<void> {
        for( std::size_t at = 0; at < size; ) {
            const auto got = packets.read( MutableBytes( head ).subspan( at, size - at ) );
            if( !got.has_value() ) {
                return std::unexpected( got.error() );
            }
            if( *got == 0 ) {
                return failed( PgpErrorCode::Truncated );
            }
            at += *got;
        }
        return {};
    };
    if( auto r = take( 2 ); !r.has_value() ) {
        return r;
    }
    for( const std::size_t size : { std::size_t{ head[1] }, std::size_t{ 4 } } ) {
        if( auto r = take( size ); !r.has_value() ) {
            return r;
        }
    }
    has_text_ = true;
    std::vector<std::uint8_t> part( stream_buffer );
    for( ;; ) {
        const auto got = packets.read( part );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            break;
        }
        const Bytes bytes = Bytes( part ).first( *got );
        checking_.update( bytes );
        if( auto r = out_->write( bytes ); !r.has_value() ) {
            return r;
        }
    }
    crypto::wipe( part );
    return {};
}

PgpResult<void> Opening::compressed( PacketReader &packets, int depth )
{
    std::uint8_t how = 0;
    const auto got = packets.read( MutableBytes( &how, 1 ) );
    if( !got.has_value() || *got == 0 ) {
        return got.has_value() ? failed( PgpErrorCode::Truncated ) : std::unexpected( got.error() );
    }
    if( how == 0 ) {
        return read( packets, depth + 1 );
    }
    if( how > 2 ) {
        return failed( PgpErrorCode::UnknownCompression, how );
    }
    InflateSource inflated( packets, how == 2 );
    return read( inflated, depth + 1 );
}

PgpResult<SessionKey> Opening::session()
{
    // Each key it was encrypted to, whichever is here; then its password.
    PgpError best{ PgpErrorCode::NoSecretKey };
    const auto open = [&]( const EncryptedKey &from ) -> std::optional<SessionKey> {
        if( !with_->secret ) {
            return std::nullopt;
        }
        auto secrets = with_->secret( from.key_id );
        if( !secrets.has_value() ) {
            best = secrets.error();
            return std::nullopt;
        }
        for( const OpenKey &own : *secrets ) {
            auto session = open_session( from, own.key, own.numbers );
            if( session.has_value() ) {
                report_.opened_by = own.key.fingerprint;
                return std::move( *session );
            }
            best = session.error();
        }
        return std::nullopt;
    };
    for( const bool named : { true, false } ) {
        for( const EncryptedKey &from : keys_ ) {
            if( ( from.key_id != 0 ) == named ) {
                if( auto session = open( from ); session.has_value() ) {
                    return std::move( *session );
                }
            }
        }
    }
    if( password_keys_.empty() || !with_->password ) {
        return std::unexpected( best );
    }
    const auto password = with_->password();
    if( !password.has_value() ) {
        return std::unexpected( password.error() );
    }
    for( const std::vector<std::uint8_t> &body : password_keys_ ) {
        auto session = open_password_session( body, password->bytes() );
        if( session.has_value() ) {
            report_.by_password = true;
            return session;
        }
        best = session.error();
    }
    return std::unexpected( best );
}

PgpResult<void> Opening::encrypted( PacketReader &packets, int depth )
{
    report_.encrypted = true;
    for( const EncryptedKey &key : keys_ ) {
        report_.recipients.push_back( key.key_id );
    }
    const auto key = session();
    if( !key.has_value() ) {
        return std::unexpected( key.error() );
    }
    const auto inside = open_protected( packets, *key );
    if( !inside.has_value() ) {
        return std::unexpected( inside.error() );
    }
    const PgpResult<void> result = read( **inside, depth + 1 );
    if( !result.has_value() && result.error().code == PgpErrorCode::File ) {
        return result;
    }
    // Whatever went wrong inside, the data's own check comes first: a changed
    // message is said to be changed, and in no other way.
    std::vector<std::uint8_t> rest( stream_buffer );
    for( ;; ) {
        const auto got = ( *inside )->read( rest );
        if( !got.has_value() ) {
            // A wrong password with nothing to tell it by looks the same.
            return got.error().code == PgpErrorCode::Altered && report_.by_password
                       ? failed( PgpErrorCode::WrongPassphrase )
                       : std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            return result;
        }
    }
}

PgpResult<void> Opening::read( Source &in, int depth )
{
    if( depth > 4 ) {
        return failed( PgpErrorCode::TooLarge );
    }
    PacketReader packets( in );
    const std::size_t outside = waiting_.size(); // what the layers round this one wait for
    bool done = false;                           // the one thing this layer holds has been read
    for( ;; ) {
        const auto tag = packets.next();
        if( !tag.has_value() ) {
            return std::unexpected( tag.error() );
        }
        PgpResult<void> result;
        switch( *tag ) {
            case Tag::None:
                if( !done ) {
                    return failed( depth == 0 ? PgpErrorCode::NotOpenPgp
                                              : PgpErrorCode::Truncated );
                }
                return waiting_.size() == outside ? PgpResult<void>()
                                                  : failed( PgpErrorCode::Truncated );
            case Tag::Marker:
            case Tag::Padding:
                continue;
            case Tag::OnePass:
                result = done ? failed( PgpErrorCode::Ambiguous ) : one_pass( packets );
                break;
            case Tag::Signature:
                result = signature( packets, !done, outside );
                break;
            case Tag::Literal:
            case Tag::Compressed:
                if( done || has_text_ ) {
                    return failed( PgpErrorCode::Ambiguous );
                }
                result = *tag == Tag::Literal ? text( packets ) : compressed( packets, depth );
                if( result.has_value() ) {
                    for( const auto &[s, place] : before_ ) {
                        report_.signatures.push_back(
                            judge( s, checking_.hash( place ), with_->signer, with_->now ) );
                    }
                    before_.clear();
                }
                done = true;
                break;
            case Tag::EncryptedKey: {
                if( done || report_.encrypted ) {
                    return failed( PgpErrorCode::Ambiguous );
                }
                const auto body = packets.body( packet_limit );
                if( !body.has_value() ) {
                    return std::unexpected( body.error() );
                }
                if( auto key = read_encrypted_key( *body ); key.has_value() ) {
                    keys_.push_back( std::move( *key ) );
                }
                break;
            }
            case Tag::PasswordKey: {
                if( done || report_.encrypted ) {
                    return failed( PgpErrorCode::Ambiguous );
                }
                auto body = packets.body( packet_limit );
                if( !body.has_value() ) {
                    return std::unexpected( body.error() );
                }
                password_keys_.push_back( std::move( *body ) );
                break;
            }
            case Tag::Protected:
            case Tag::LibreProtected:
                if( done || report_.encrypted || checking_.count() != 0 ) {
                    return failed( PgpErrorCode::Ambiguous );
                }
                result = encrypted( packets, depth );
                done = true;
                break;
            case Tag::Unprotected:
                return failed( PgpErrorCode::Unprotected );
            default:
                return failed( PgpErrorCode::WrongKind );
        }
        if( !result.has_value() ) {
            return result;
        }
        if( keys_.size() + password_keys_.size() > most_recipients ) {
            return failed( PgpErrorCode::TooLarge );
        }
    }
}

/** @brief Bytes passed on, and seen by a hash as they go. */
class Tee final : public Source
{
    public:
        Tee( Source &under, crypto::Hash &hash ) noexcept
            : under_( under )
            , hash_( hash )
        {}
        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override
        {
            auto got = under_.read( out );
            if( got.has_value() ) {
                hash_.update( Bytes( out ).first( *got ) );
            }
            return got;
        }

    private:
        Source &under_;
        crypto::Hash &hash_;
};

PgpResult<void> copy_all( Source &in, Sink &out )
{
    std::vector<std::uint8_t> part( stream_buffer );
    for( ;; ) {
        const auto got = in.read( part );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            crypto::wipe( part );
            return {};
        }
        if( auto r = out.write( Bytes( part ).first( *got ) ); !r.has_value() ) {
            return r;
        }
    }
}

/** @brief The text, and a signature round it if there is a signer. */
PgpResult<void> write_text( Source &in, const SealWith &with, Sink &out )
{
    std::optional<Signing> signing;
    if( with.signer != nullptr ) {
        const Key &key = with.signer->key;
        auto begun = Signing::begin( key, with.signer->numbers );
        if( !begun.has_value() ) {
            return std::unexpected( begun.error() );
        }
        signing.emplace( std::move( *begun ) );
        std::vector<std::uint8_t> head{ static_cast<std::uint8_t>( key.version == 6 ? 6 : 3 ),
                                        static_cast<std::uint8_t>( SignatureKind::Binary ),
                                        signing->hash_number(),
                                        static_cast<std::uint8_t>( key.algorithm ) };
        if( key.version == 6 ) {
            head.push_back( static_cast<std::uint8_t>( signing->salt().size() ) );
            put_bytes( head, signing->salt() );
            put_bytes( head, key.fingerprint.bytes() );
        } else {
            put_number( head, key.fingerprint.key_id(), 8 );
        }
        head.push_back( 1 );
        if( auto r = write_packet( out, Tag::OnePass, head ); !r.has_value() ) {
            return r;
        }
    }
    PartsSink literal( out, Tag::Literal );
    // Binary, no name, no date: what is said here is not signed.
    if( auto r = literal.write( std::array<std::uint8_t, 6>{ 'b', 0, 0, 0, 0, 0 } );
        !r.has_value() ) {
        return r;
    }
    if( signing.has_value() ) {
        Tee tee( in, signing->hash() );
        if( auto r = copy_all( tee, literal ); !r.has_value() ) {
            return r;
        }
    } else if( auto r = copy_all( in, literal ); !r.has_value() ) {
        return r;
    }
    if( auto r = literal.finish(); !r.has_value() ) {
        return r;
    }
    if( signing.has_value() ) {
        const auto body = signing->finish( { .kind = SignatureKind::Binary, .created = with.now } );
        if( !body.has_value() ) {
            return std::unexpected( body.error() );
        }
        return write_packet( out, Tag::Signature, *body );
    }
    return {};
}

} // namespace

bool all_good( std::span<const SignatureReport> reports ) noexcept
{
    bool good = false;
    for( const SignatureReport &r : reports ) {
        if( r.good() ) {
            good = true;
        } else if( r.verdict != SignatureReport::Verdict::NoKey &&
                   r.verdict != SignatureReport::Verdict::NotDone ) {
            return false;
        }
    }
    return good;
}

PgpResult<std::vector<SignatureReport>> verify_beside( Source &signatures, Source &data,
                                                       FindSigner find, std::uint32_t now )
{
    ArmorSource armor( signatures );
    if( const auto r = armor.start(); !r.has_value() ) {
        return std::unexpected( r.error() );
    } else if( *r == ArmorKind::SignedText ) {
        return failed( PgpErrorCode::WrongKind );
    }
    std::vector<PgpError> unread;
    const auto found = read_signatures( armor, unread );
    if( !found.has_value() ) {
        return std::unexpected( found.error() );
    }
    Checking checking;
    for( const Signature &s : *found ) {
        checking.expect( begin_hash( s ), s.kind, !s.salt.empty() );
    }
    std::vector<std::uint8_t> part( stream_buffer );
    for( ;; ) {
        const auto got = data.read( part );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            break;
        }
        checking.update( Bytes( part ).first( *got ) );
    }
    std::vector<SignatureReport> out;
    out.reserve( found->size() + unread.size() );
    for( std::size_t i = 0; i < found->size(); ++i ) {
        out.push_back( judge( ( *found )[i], checking.hash( i ), find, now ) );
    }
    report_unread( out, unread );
    return out;
}

PgpResult<MessageReport> open_message( Source &in, const OpenWith &with, Sink &out )
{
    ArmorSource armor( in );
    const auto kind = armor.start();
    if( !kind.has_value() ) {
        return std::unexpected( kind.error() );
    }
    if( *kind == ArmorKind::SignedText ) {
        // What is hashed is what is written out: never the file as it stood.
        const auto text = armor.signed_text();
        if( !text.has_value() ) {
            return std::unexpected( text.error() );
        }
        std::vector<PgpError> unread;
        const auto found = read_signatures( armor, unread );
        if( !found.has_value() ) {
            return std::unexpected( found.error() );
        }
        MessageReport report{ .is_signed = true };
        for( const Signature &s : *found ) {
            std::optional<crypto::Hash> hash = begin_hash( s );
            if( hash.has_value() ) {
                hash->update( *text );
            }
            report.signatures.push_back( judge( s, hash, with.signer, with.now ) );
        }
        report_unread( report.signatures, unread );
        std::vector<std::uint8_t> shown;
        shown.reserve( text->size() + 1 );
        for( std::size_t i = 0; i < text->size(); ++i ) {
            // Only a line's own end is made this system's.
            if( ( *text )[i] != '\r' || i + 1 == text->size() || ( *text )[i + 1] != '\n' ) {
                shown.push_back( ( *text )[i] );
            }
        }
        shown.push_back( '\n' );
        if( auto r = out.write( shown ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        return report;
    }
    if( *kind != ArmorKind::None && *kind != ArmorKind::Message ) {
        return failed( PgpErrorCode::WrongKind );
    }
    Opening opening( with, out );
    if( auto r = opening.read( armor, 0 ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return std::move( opening.report() );
}

PgpResult<void> seal_message( Source &in, const SealWith &with, Sink &out )
{
    if( with.recipients.empty() && with.password == nullptr ) {
        return write_text( in, with, out );
    }
    // The newest form only when every reader says it reads it.
    bool v2 = with.password == nullptr;
    bool all_aes256 = true;
    std::vector<const Key *> keys;
    for( const Certificate *c : with.recipients ) {
        const std::vector<std::size_t> which = c->encryption_keys( with.now );
        if( which.empty() ) {
            return failed( PgpErrorCode::NotUsable );
        }
        for( const std::size_t i : which ) {
            keys.push_back( &c->key( i ) );
        }
        const Signature *about = c->about( with.now );
        v2 = v2 && about != nullptr && about->reads_v2;
        all_aes256 = all_aes256 && about != nullptr &&
                     std::ranges::find( about->ciphers, std::uint8_t{ 9 } ) != about->ciphers.end();
    }
    SessionKey session;
    session.cipher = all_aes256 ? 9 : 7;
    session.key = Secret( cipher_key( session.cipher ) );
    if( !crypto::random( session.key.bytes() ).has_value() ) {
        return failed( PgpErrorCode::Crypto );
    }
    for( const Key *key : keys ) {
        const auto body = give_session( session, *key, v2 );
        if( !body.has_value() ) {
            return std::unexpected( body.error() );
        }
        if( auto r = write_packet( out, Tag::EncryptedKey, *body ); !r.has_value() ) {
            return r;
        }
    }
    if( with.password != nullptr ) {
        const auto body = give_password_session( session, with.password->bytes() );
        if( !body.has_value() ) {
            return std::unexpected( body.error() );
        }
        if( auto r = write_packet( out, Tag::PasswordKey, *body ); !r.has_value() ) {
            return r;
        }
    }
    const auto protected_out = protect( out, session, v2 );
    if( !protected_out.has_value() ) {
        return std::unexpected( protected_out.error() );
    }
    if( auto r = write_text( in, with, **protected_out ); !r.has_value() ) {
        return r;
    }
    return ( *protected_out )->finish();
}

PgpResult<std::vector<std::uint8_t>> sign_beside( Source &in, const OpenKey &signer,
                                                  std::uint32_t now )
{
    auto signing = Signing::begin( signer.key, signer.numbers );
    if( !signing.has_value() ) {
        return std::unexpected( signing.error() );
    }
    std::vector<std::uint8_t> part( stream_buffer );
    for( ;; ) {
        const auto got = in.read( part );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            break;
        }
        signing->hash().update( Bytes( part ).first( *got ) );
    }
    const auto body = signing->finish( { .kind = SignatureKind::Binary, .created = now } );
    if( !body.has_value() ) {
        return std::unexpected( body.error() );
    }
    return packet( Tag::Signature, *body );
}

PgpResult<void> sign_text( Source &in, const OpenKey &signer, std::uint32_t now, Sink &out )
{
    const auto text = read_all( in, std::size_t{ 64 } << 20U );
    if( !text.has_value() ) {
        return std::unexpected( text.error() );
    }
    auto signing = Signing::begin( signer.key, signer.numbers );
    if( !signing.has_value() ) {
        return std::unexpected( signing.error() );
    }
    std::string shown = "-----BEGIN PGP SIGNED MESSAGE-----\n";
    if( signer.key.version != 6 ) {
        shown += std::format( "Hash: {}\n", signing->hash_number() == 8   ? "SHA256"
                                            : signing->hash_number() == 9 ? "SHA384"
                                                                          : "SHA512" );
    }
    shown += '\n';
    // Each line without what follows its last visible character, which mail
    // loses and no signature may hang on; the last line's end is not signed.
    std::string_view left( reinterpret_cast<const char *>( text->data() ), text->size() );
    if( left.ends_with( '\n' ) ) {
        left.remove_suffix( 1 );
    }
    for( bool first = true, more = true; more; first = false ) {
        const std::size_t end = left.find( '\n' );
        more = end != std::string_view::npos;
        std::string_view line = left.substr( 0, end );
        left = more ? left.substr( end + 1 ) : std::string_view();
        const std::size_t last = line.find_last_not_of( " \t\r" );
        line = last == std::string_view::npos ? std::string_view() : line.substr( 0, last + 1 );
        if( !first ) {
            signing->hash().update( std::string_view( "\r\n" ) );
        }
        signing->hash().update( line );
        if( line.starts_with( '-' ) || line.starts_with( "From " ) ) {
            shown += "- ";
        }
        shown += line;
        shown += '\n';
    }
    if( auto r = out.write( as_bytes( shown ) ); !r.has_value() ) {
        return r;
    }
    const auto body = signing->finish( { .kind = SignatureKind::Text, .created = now } );
    if( !body.has_value() ) {
        return std::unexpected( body.error() );
    }
    ArmorSink armor( out, ArmorKind::Signature );
    if( auto r = armor.write( packet( Tag::Signature, *body ) ); !r.has_value() ) {
        return r;
    }
    return armor.finish();
}

} // namespace sq::openpgp
