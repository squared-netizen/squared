module sq.openpgp;

import sq.function;
import sq.crypto;
import std;
import :src.inside;
import :src.packet;

namespace sq::openpgp
{

namespace
{

using namespace detail;

/// The largest packet a key has any use for, and the most of each kind kept.
constexpr std::size_t packet_limit = std::size_t{ 64 } << 10U;
constexpr std::size_t most_of_each = 512;

void hash_name( crypto::Hash &hash, std::string_view name ) noexcept
{
    hash.update( std::uint8_t{ 0xb4 } );
    hash.update_number( name.size(), 4 );
    hash.update( name );
}

/** @brief Whether `by` made `signature` over the primary key and then what `more` adds. */
bool holds( const Signature &signature, const Key &by, const Key &primary,
            FunctionRef<void( crypto::Hash & )> more )
{
    std::optional<crypto::Hash> hash = begin_hash( signature );
    if( !hash.has_value() || signature.unclear || signature.version == 3 ) {
        return false;
    }
    hash_key( *hash, primary );
    more( *hash );
    return check( signature, by, *hash ).code == PgpErrorCode::None;
}

bool is_name( SignatureKind kind ) noexcept
{
    return kind >= SignatureKind::Name && kind <= SignatureKind::NamePositive;
}

bool key_holds( const Signature &signature, const Key &primary )
{
    return holds( signature, primary, primary, []( crypto::Hash & ) {} );
}

bool name_word_holds( const Signature &signature, const Key &primary, std::string_view name )
{
    return holds( signature, primary, primary,
                  [name]( crypto::Hash &hash ) { hash_name( hash, name ); } );
}

bool subkey_word_holds( const Signature &signature, const Key &by, const Key &primary,
                        const Key &subkey )
{
    return holds( signature, by, primary,
                  [&subkey]( crypto::Hash &hash ) { hash_key( hash, subkey ); } );
}

/** @brief Whether the signature's own time holds `now`. */
bool in_time( const Signature &s, std::uint32_t now ) noexcept
{
    return s.created <= now &&
           ( s.expires_after == 0 || std::uint64_t{ s.created } + s.expires_after > now );
}

/** @brief The newest signature of `kind` made by `now` that is in time and holds; null if none. */
template<class Kind, class Holds>
const Signature *newest( const std::vector<Signature> &signatures, std::uint32_t now, Kind kind,
                         Holds holds_it )
{
    const Signature *best = nullptr;
    for( const Signature &s : signatures ) {
        if( kind( s.kind ) && in_time( s, now ) &&
            ( best == nullptr || s.created > best->created ) && holds_it( s ) ) {
            best = &s;
        }
    }
    return best;
}

/** @brief The revocation that counts: whenever it was made, for it can't be trusted to say. */
template<class Holds>
const Signature *revocation( const std::vector<Signature> &signatures, SignatureKind kind,
                             Holds holds_it )
{
    for( const Signature &s : signatures ) {
        if( s.kind == kind && holds_it( s ) ) {
            return &s;
        }
    }
    return nullptr;
}

void revoked_by( Standing &out, const Signature &s )
{
    out.kind = Standing::Kind::Revoked;
    out.since = s.created;
    out.reason = s.reason;
    out.reason_text = s.reason_text;
}

/** @brief Good, or what the key's own dates say at `now`. */
void by_dates( Standing &out, const Key &key, const Signature &word, std::uint32_t now ) noexcept
{
    if( word.key_expires_after != 0 ) {
        const std::uint64_t end = std::uint64_t{ key.created } + word.key_expires_after;
        out.expires = static_cast<std::uint32_t>( std::min<std::uint64_t>( end, 0xffffffffU ) );
    }
    if( key.created > now ) {
        out.kind = Standing::Kind::Early;
        out.since = key.created;
    } else if( out.expires != 0 && out.expires <= now ) {
        out.kind = Standing::Kind::Expired;
        out.since = out.expires;
    } else {
        out.kind = Standing::Kind::Good;
    }
}

KeyUse use_of( const Signature &word, const Key &key, bool primary ) noexcept
{
    KeyUse use = word.use;
    if( !use.said ) {
        // Said by no signature (old keys): whatever it can do.
        use = { .certify = primary, .sign = key.can_sign(), .encrypt = key.can_encrypt() };
    }
    use.certify = use.certify && primary && key.can_sign();
    use.sign = use.sign && key.can_sign();
    use.encrypt = use.encrypt && key.can_encrypt();
    return use;
}

/** @brief Not done here, or too short to trust. */
bool not_done( Standing &out, const Key &key ) noexcept
{
    out.trouble = key.trouble();
    if( out.trouble.code == PgpErrorCode::None && key.curve == KeyCurve::None &&
        key.bits() < 2048 ) {
        out.trouble = { PgpErrorCode::NotUsable, static_cast<std::int32_t>( key.bits() ) };
    }
    if( out.trouble.code == PgpErrorCode::None ) {
        return false;
    }
    out.kind = Standing::Kind::NotDone;
    return true;
}

} // namespace

bool Certificate::has_secret() const noexcept
{
    for( std::size_t i = 0; i < keys(); ++i ) {
        const SecretState state = key( i ).secret_state();
        if( state == SecretState::Locked || state == SecretState::Unlocked ) {
            return true;
        }
    }
    return false;
}

Certificate Certificate::public_part() const
{
    Certificate out;
    out.primary = primary.public_part();
    out.signatures = signatures;
    out.names = names;
    for( const Subkey &s : subkeys ) {
        out.subkeys.push_back( { .key = s.key.public_part(), .signatures = s.signatures } );
    }
    return out;
}

Certificate Certificate::copy() const
{
    Certificate out = public_part();
    for( std::size_t i = 0; i < keys(); ++i ) {
        out.key( i ).secret = key( i ).secret.copy();
    }
    return out;
}

Standing Certificate::primary_standing( std::uint32_t now ) const
{
    Standing out;
    if( not_done( out, primary ) ) {
        return out;
    }
    if( const Signature *s =
            revocation( signatures, SignatureKind::KeyRevoked,
                        [this]( const Signature &r ) { return key_holds( r, primary ); } );
        s != nullptr ) {
        revoked_by( out, *s );
        return out;
    }
    const Signature *word = about( now );
    if( word == nullptr ) {
        return out;
    }
    out.use = use_of( *word, primary, true );
    by_dates( out, primary, *word, now );
    return out;
}

const Signature *Certificate::about( std::uint32_t now ) const
{
    // Version 6 keys say it of the key alone; before them, with a name (gpg
    // does too), and the key alone only when no name says it.
    const Signature *of_key = newest(
        signatures, now, []( SignatureKind k ) { return k == SignatureKind::Key; },
        [this]( const Signature &s ) { return key_holds( s, primary ); } );
    if( primary.version == 6 ) {
        return of_key;
    }
    const Signature *best = nullptr;
    for( std::size_t i = 0; i < names.size(); ++i ) {
        if( !name_holds( i, now ) ) {
            continue;
        }
        const Signature *s = newest( names[i].signatures, now, is_name, [&]( const Signature &w ) {
            return name_word_holds( w, primary, names[i].text );
        } );
        if( s != nullptr &&
            ( best == nullptr || std::pair( s->primary_name, s->created ) >
                                     std::pair( best->primary_name, best->created ) ) ) {
            best = s;
        }
    }
    return best != nullptr ? best : of_key;
}

bool Certificate::name_holds( std::size_t which, std::uint32_t now ) const
{
    const UserName &name = names[which];
    const auto checks = [&]( const Signature &s ) {
        return name_word_holds( s, primary, name.text );
    };
    const Signature *word = newest( name.signatures, now, is_name, checks );
    if( word == nullptr ) {
        return false;
    }
    const Signature *back = newest(
        name.signatures, now, []( SignatureKind k ) { return k == SignatureKind::NameRevoked; },
        checks );
    return back == nullptr || back->created < word->created;
}

std::string_view Certificate::name( std::uint32_t now ) const
{
    std::string_view best;
    std::pair<bool, std::uint32_t> best_rank{};
    for( std::size_t i = 0; i < names.size(); ++i ) {
        if( !name_holds( i, now ) ) {
            continue;
        }
        const Signature *s = newest( names[i].signatures, now, is_name, [&]( const Signature &w ) {
            return name_word_holds( w, primary, names[i].text );
        } );
        const std::pair rank( s->primary_name, s->created );
        if( best.data() == nullptr || rank > best_rank ) {
            best = names[i].text;
            best_rank = rank;
        }
    }
    if( best.data() == nullptr && !names.empty() ) {
        return names.front().text;
    }
    return best;
}

Standing Certificate::standing( std::size_t which, std::uint32_t now ) const
{
    Standing own = primary_standing( now );
    if( which == 0 ) {
        return own;
    }
    const Subkey &subkey = subkeys[which - 1];
    // A subkey is worth what its primary key is; when that one's time is
    // over, so is this one's.
    if( !own.good() && own.kind != Standing::Kind::Expired ) {
        own.use = {};
        return own;
    }
    Standing out;
    if( not_done( out, subkey.key ) ) {
        return out;
    }
    const auto checks = [&]( const Signature &s ) {
        return subkey_word_holds( s, primary, primary, subkey.key );
    };
    if( const Signature *s = revocation( subkey.signatures, SignatureKind::SubkeyRevoked, checks );
        s != nullptr ) {
        revoked_by( out, *s );
        return out;
    }
    const Signature *word = newest(
        subkey.signatures, now, []( SignatureKind k ) { return k == SignatureKind::Subkey; },
        checks );
    if( word == nullptr ) {
        return out;
    }
    out.use = use_of( *word, subkey.key, false );
    if( out.use.sign ) {
        // A signing subkey says itself that it is this key's; else anyone
        // could take another's subkey, and its signatures, for their own.
        const auto inner = read_signature( word->inner );
        out.use.sign = inner.has_value() && inner->kind == SignatureKind::PrimaryBySubkey &&
                       in_time( *inner, now ) &&
                       subkey_word_holds( *inner, subkey.key, primary, subkey.key );
        if( !out.use.sign && !out.use.encrypt && !out.use.authenticate ) {
            return out;
        }
    }
    by_dates( out, subkey.key, *word, now );
    if( own.expires != 0 && ( out.expires == 0 || own.expires < out.expires ) ) {
        out.expires = own.expires;
        if( own.kind == Standing::Kind::Expired &&
            ( out.good() || out.kind == Standing::Kind::Expired ) ) {
            out.kind = own.kind;
            out.since = own.since;
        }
    }
    return out;
}

std::optional<std::size_t> Certificate::find( const Signature &signature ) const noexcept
{
    for( std::size_t i = 0; i < keys(); ++i ) {
        if( signature.names( key( i ) ) ) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> Certificate::signing_key( std::uint32_t now ) const
{
    // The newest subkey made for it, as gpg does; else the primary key.
    std::optional<std::size_t> best;
    for( std::size_t i = keys(); i > 0; --i ) {
        const std::size_t which = i - 1;
        const SecretState state = key( which ).secret_state();
        if( ( state != SecretState::Locked && state != SecretState::Unlocked ) ||
            key( which ).algorithm == KeyAlgorithm::Dsa ) {
            continue;
        }
        if( const Standing s = standing( which, now ); !s.good() || !s.use.sign ) {
            continue;
        }
        if( !best.has_value() ||
            ( which != 0 && key( which ).created > key( *best ).created ) ) {
            best = which;
        }
    }
    return best;
}

std::vector<std::size_t> Certificate::encryption_keys( std::uint32_t now ) const
{
    std::vector<std::size_t> out;
    for( std::size_t i = 0; i < keys(); ++i ) {
        if( key( i ).can_encrypt() ) {
            if( const Standing s = standing( i, now ); s.good() && s.use.encrypt ) {
                out.push_back( i );
            }
        }
    }
    return out;
}

PgpResult<ReadNotes> read_certificates( Source &in,
                                        FunctionRef<PgpResult<bool>( Certificate && )> each )
{
    ArmorSource armor( in );
    if( const auto r = armor.start(); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    ReadNotes notes;
    std::size_t found = 0;
    for( ;; ) {
        PacketReader packets( armor );
        std::optional<Certificate> now;
        std::vector<Signature> *place = nullptr; // where the next signature goes
        bool passing = false;                    // over a key that is not known
        bool stop = false;
        const auto give = [&]() -> PgpResult<void> {
            if( now.has_value() ) {
                ++found;
                auto more = each( std::move( *now ) );
                now.reset();
                if( !more.has_value() ) {
                    return std::unexpected( more.error() );
                }
                stop = !*more;
            }
            return {};
        };
        const auto skip = [&notes]( PgpError why ) {
            ++notes.skipped;
            notes.reason = why;
        };
        while( !stop ) {
            const auto tag = packets.next();
            if( !tag.has_value() ) {
                return std::unexpected( tag.error() );
            }
            if( *tag == Tag::None ) {
                break;
            }
            switch( *tag ) {
                case Tag::PublicKey:
                case Tag::SecretKey: {
                    if( auto r = give(); !r.has_value() ) {
                        return std::unexpected( r.error() );
                    }
                    if( stop ) {
                        break;
                    }
                    auto body = packets.body( packet_limit );
                    if( !body.has_value() ) {
                        return std::unexpected( body.error() );
                    }
                    auto key = read_key( *body, *tag == Tag::SecretKey, false );
                    crypto::wipe( *body );
                    passing = !key.has_value();
                    if( passing ) {
                        skip( key.error() );
                        break;
                    }
                    now.emplace();
                    now->primary = std::move( *key );
                    place = &now->signatures;
                    break;
                }
                case Tag::PublicSubkey:
                case Tag::SecretSubkey: {
                    if( passing || !now.has_value() ) {
                        if( !passing ) {
                            return failed( PgpErrorCode::WrongKind );
                        }
                        break;
                    }
                    auto body = packets.body( packet_limit );
                    if( !body.has_value() ) {
                        return std::unexpected( body.error() );
                    }
                    auto key = read_key( *body, *tag == Tag::SecretSubkey, true );
                    crypto::wipe( *body );
                    place = nullptr;
                    if( !key.has_value() || now->subkeys.size() == most_of_each ) {
                        skip( key.has_value() ? PgpError{ PgpErrorCode::TooLarge } : key.error() );
                        break;
                    }
                    now->subkeys.push_back( { .key = std::move( *key ), .signatures = {} } );
                    place = &now->subkeys.back().signatures;
                    break;
                }
                case Tag::UserId: {
                    if( passing || !now.has_value() ) {
                        if( !passing ) {
                            return failed( PgpErrorCode::WrongKind );
                        }
                        break;
                    }
                    const auto body = packets.body( 4096 );
                    place = nullptr;
                    if( !body.has_value() ) {
                        if( body.error().code != PgpErrorCode::TooLarge ) {
                            return std::unexpected( body.error() );
                        }
                        break;
                    }
                    if( now->names.size() < most_of_each ) {
                        now->names.push_back(
                            { .text = std::string( body->begin(), body->end() ),
                              .signatures = {} } );
                        place = &now->names.back().signatures;
                    }
                    break;
                }
                case Tag::UserAttribute:
                    place = nullptr; // a picture; its signatures go with it
                    break;
                case Tag::Signature: {
                    const bool alone = !passing && !now.has_value();
                    if( !alone && ( passing || place == nullptr ) ) {
                        break;
                    }
                    const auto body = packets.body( packet_limit );
                    if( !body.has_value() ) {
                        if( body.error().code == PgpErrorCode::TooLarge ) {
                            break;
                        }
                        return std::unexpected( body.error() );
                    }
                    // One that can't be read is passed over: it can't count.
                    auto s = read_signature( *body );
                    if( alone ) {
                        if( !s.has_value() || s->kind != SignatureKind::KeyRevoked ) {
                            return failed( PgpErrorCode::WrongKind );
                        }
                        if( notes.revocations.size() < most_of_each ) {
                            notes.revocations.push_back( std::move( *s ) );
                        }
                        break;
                    }
                    if( s.has_value() && s->names( now->primary ) &&
                        place->size() < most_of_each ) {
                        place->push_back( std::move( *s ) );
                    }
                    break;
                }
                case Tag::Trust:
                case Tag::Marker:
                case Tag::Padding:
                    break;
                default:
                    if( !passing && !now.has_value() ) {
                        return failed( PgpErrorCode::WrongKind );
                    }
                    break;
            }
        }
        if( auto r = give(); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        if( stop ) {
            return notes;
        }
        if( const auto more = armor.next_block(); !more.has_value() ) {
            if( more.error().code != PgpErrorCode::NotOpenPgp ) {
                return std::unexpected( more.error() );
            }
            return found == 0 && notes.skipped == 0 && notes.revocations.empty() ? failed( PgpErrorCode::NotOpenPgp )
                                                    : PgpResult<ReadNotes>( notes );
        }
    }
}

PgpResult<void> write_certificate( Sink &out, const Certificate &certificate, bool secret )
{
    const auto write_key = [&]( const Key &key ) -> PgpResult<void> {
        const bool with = secret && !key.secret.empty();
        const Tag tag = key.subkey ? ( with ? Tag::SecretSubkey : Tag::PublicSubkey )
                                   : ( with ? Tag::SecretKey : Tag::PublicKey );
        if( !with ) {
            return write_packet( out, tag, key.body );
        }
        Secret body{ Bytes( key.body ) };
        body.append( key.secret.bytes() );
        std::vector<std::uint8_t> whole = packet( tag, body.bytes() );
        auto r = out.write( whole );
        crypto::wipe( whole );
        return r;
    };
    const auto write_all = [&]( const std::vector<Signature> &signatures ) -> PgpResult<void> {
        for( const Signature &s : signatures ) {
            if( auto r = write_packet( out, Tag::Signature, s.body ); !r.has_value() ) {
                return r;
            }
        }
        return {};
    };
    if( auto r = write_key( certificate.primary ); !r.has_value() ) {
        return r;
    }
    if( auto r = write_all( certificate.signatures ); !r.has_value() ) {
        return r;
    }
    for( const UserName &name : certificate.names ) {
        if( auto r = write_packet( out, Tag::UserId, as_bytes( name.text ) ); !r.has_value() ) {
            return r;
        }
        if( auto r = write_all( name.signatures ); !r.has_value() ) {
            return r;
        }
    }
    for( const Subkey &subkey : certificate.subkeys ) {
        if( auto r = write_key( subkey.key ); !r.has_value() ) {
            return r;
        }
        if( auto r = write_all( subkey.signatures ); !r.has_value() ) {
            return r;
        }
    }
    return {};
}

bool merge( Certificate &into, const Certificate &more )
{
    bool changed = false;
    const auto add = [&changed]( std::vector<Signature> &to, const std::vector<Signature> &from ) {
        for( const Signature &s : from ) {
            if( std::ranges::find( to, s.body, &Signature::body ) == to.end() ) {
                to.push_back( s );
                changed = true;
            }
        }
    };
    const auto add_secret = [&changed]( Key &to, const Key &from ) {
        const SecretState now = to.secret_state();
        if( !from.secret.empty() &&
            ( now == SecretState::None ||
              ( now == SecretState::Elsewhere && from.secret_state() != SecretState::Elsewhere ) ) ) {
            to.secret = from.secret.copy();
            changed = true;
        }
    };
    add_secret( into.primary, more.primary );
    add( into.signatures, more.signatures );
    for( const UserName &name : more.names ) {
        auto found = std::ranges::find( into.names, name.text, &UserName::text );
        if( found == into.names.end() ) {
            into.names.push_back( name );
            changed = true;
        } else {
            add( found->signatures, name.signatures );
        }
    }
    for( const Subkey &subkey : more.subkeys ) {
        auto found = std::ranges::find_if( into.subkeys, [&]( const Subkey &s ) {
            return s.key.fingerprint == subkey.key.fingerprint;
        } );
        if( found == into.subkeys.end() ) {
            into.subkeys.push_back( { .key = subkey.key.copy(), .signatures = subkey.signatures } );
            changed = true;
        } else {
            add_secret( found->key, subkey.key );
            add( found->signatures, subkey.signatures );
        }
    }
    return changed;
}

namespace
{

/** @brief `by`'s signature over the primary key and what `more` adds, read back. */
PgpResult<Signature> sign_over( const Key &by, const SecretNumbers &numbers, const Key &primary,
                                const SignatureWords &words,
                                FunctionRef<void( crypto::Hash & )> more )
{
    auto signing = Signing::begin( by, numbers );
    if( !signing.has_value() ) {
        return std::unexpected( signing.error() );
    }
    hash_key( signing->hash(), primary );
    more( signing->hash() );
    const auto body = signing->finish( words );
    if( !body.has_value() ) {
        return std::unexpected( body.error() );
    }
    return read_signature( *body );
}

/** @brief The primary key's word for a name, or for the key alone (no name). */
PgpResult<Signature> sign_name( const Certificate &c, const SecretNumbers &numbers,
                                const std::string *name, SignatureWords words )
{
    words.kind = name == nullptr ? SignatureKind::Key : SignatureKind::NamePositive;
    words.about_itself = true;
    return sign_over( c.primary, numbers, c.primary, words, [name]( crypto::Hash &hash ) {
        if( name != nullptr ) {
            hash_name( hash, *name );
        }
    } );
}

/** @brief The primary key's word for a subkey, with the subkey's own inside if it signs. */
PgpResult<Signature> sign_subkey( const Certificate &c, const SecretNumbers &numbers,
                                  const Subkey &subkey, SignatureWords words, Bytes passphrase )
{
    words.kind = SignatureKind::Subkey;
    const auto over = [&subkey]( crypto::Hash &hash ) { hash_key( hash, subkey.key ); };
    std::vector<std::uint8_t> inner;
    if( words.use.has_value() && words.use->sign ) {
        const auto own = unlock( subkey.key, passphrase );
        if( !own.has_value() ) {
            return std::unexpected( own.error() );
        }
        auto made = sign_over(
            subkey.key, *own, c.primary,
            { .kind = SignatureKind::PrimaryBySubkey, .created = words.created }, over );
        if( !made.has_value() ) {
            return made;
        }
        inner = std::move( made->body );
        words.inner = inner;
    }
    return sign_over( c.primary, numbers, c.primary, words, over );
}

} // namespace

PgpResult<Certificate> make_certificate( const NewKey &wanted, Bytes passphrase )
{
    Certificate out;
    auto primary = make_key( false, wanted.created );
    if( !primary.has_value() ) {
        return std::unexpected( primary.error() );
    }
    out.primary = std::move( *primary );
    const auto numbers = unlock( out.primary, {} );
    if( !numbers.has_value() ) {
        return std::unexpected( numbers.error() );
    }
    out.names.push_back( { .text = std::string( wanted.name ), .signatures = {} } );
    auto word = sign_name( out, *numbers, &out.names.front().text,
                           { .created = wanted.created,
                             .key_expires_after = wanted.expires_after,
                             .use = KeyUse{ .certify = true, .sign = true, .said = true } } );
    if( !word.has_value() ) {
        return std::unexpected( word.error() );
    }
    out.names.front().signatures.push_back( std::move( *word ) );
    if( !wanted.sign_only ) {
        auto second = make_key( true, wanted.created );
        if( !second.has_value() ) {
            return std::unexpected( second.error() );
        }
        out.subkeys.push_back( { .key = std::move( *second ), .signatures = {} } );
        auto bound = sign_subkey( out, *numbers, out.subkeys.front(),
                                  { .created = wanted.created,
                                    .key_expires_after = wanted.expires_after,
                                    .use = KeyUse{ .encrypt = true, .said = true } },
                                  {} );
        if( !bound.has_value() ) {
            return std::unexpected( bound.error() );
        }
        out.subkeys.front().signatures.push_back( std::move( *bound ) );
    }
    for( std::size_t i = 0; i < out.keys() && !passphrase.empty(); ++i ) {
        const auto own = unlock( out.key( i ), {} );
        if( !own.has_value() ) {
            return std::unexpected( own.error() );
        }
        if( auto r = lock( out.key( i ), *own, passphrase ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
    }
    return out;
}

PgpResult<Signature> make_revocation( const Certificate &certificate, const SecretNumbers &primary,
                                      std::uint32_t now, RevocationReason reason,
                                      std::string_view words )
{
    return sign_over( certificate.primary, primary, certificate.primary,
                      { .kind = SignatureKind::KeyRevoked,
                        .created = now,
                        .reason = reason,
                        .reason_text = words },
                      []( crypto::Hash & ) {} );
}

PgpResult<void> write_revocation( Sink &out, const Signature &revocation )
{
    return write_packet( out, Tag::Signature, revocation.body );
}

PgpResult<void> set_expiry( Certificate &certificate, const SecretNumbers &primary,
                            Bytes passphrase, std::uint32_t now, std::uint32_t when )
{
    const auto after = [when]( const Key &key ) {
        return when == 0 ? 0U : when > key.created ? when - key.created : 1U;
    };
    // A key past its date still says what it was for.
    Certificate &c = certificate;
    const Signature *said = c.about( now );
    if( said == nullptr ) {
        return failed( PgpErrorCode::NotUsable );
    }
    // Newer than what it replaces, even in the same second.
    const auto later = [now]( const Signature &than ) {
        return std::max( now, than.created == 0xffffffffU ? than.created : than.created + 1 );
    };
    const KeyUse use = use_of( *said, c.primary, true );
    if( c.primary.version == 6 || c.names.empty() ) {
        auto word = sign_name(
            c, primary, nullptr,
            { .created = later( *said ), .key_expires_after = after( c.primary ), .use = use } );
        if( !word.has_value() ) {
            return std::unexpected( word.error() );
        }
        c.signatures.push_back( std::move( *word ) );
    }
    for( std::size_t i = 0; i < c.names.size() && c.primary.version != 6; ++i ) {
        if( !c.name_holds( i, now ) ) {
            continue;
        }
        UserName &name = c.names[i];
        const Signature *old = newest( name.signatures, now, is_name, [&]( const Signature &w ) {
            return name_word_holds( w, c.primary, name.text );
        } );
        auto word = sign_name( c, primary, &name.text,
                               { .created = later( *old ),
                                 .key_expires_after = after( c.primary ),
                                 .use = use,
                                 .primary_name = old->primary_name } );
        if( !word.has_value() ) {
            return std::unexpected( word.error() );
        }
        name.signatures.push_back( std::move( *word ) );
    }
    for( Subkey &subkey : c.subkeys ) {
        const auto checks = [&]( const Signature &s ) {
            return subkey_word_holds( s, c.primary, c.primary, subkey.key );
        };
        const Signature *old = newest(
            subkey.signatures, now, []( SignatureKind k ) { return k == SignatureKind::Subkey; },
            checks );
        if( old == nullptr || revocation( subkey.signatures, SignatureKind::SubkeyRevoked,
                                          checks ) != nullptr ) {
            continue;
        }
        auto word = sign_subkey( c, primary, subkey,
                                 { .created = later( *old ),
                                   .key_expires_after = after( subkey.key ),
                                   .use = use_of( *old, subkey.key, false ) },
                                 passphrase );
        if( !word.has_value() ) {
            return std::unexpected( word.error() );
        }
        subkey.signatures.push_back( std::move( *word ) );
    }
    return {};
}

} // namespace sq::openpgp
