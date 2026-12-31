// sq.openpgp alone, with no other program: RFC 9580's own keys and messages,
// what a key says of itself over time, and everything that must not pass.
// A message is changed at every byte and cut at every length, and none of it
// may come out as good; gnupg_test has the other half, that gpg agrees.

#include "openpgp_fixtures.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

import std;
import sq.crypto;
import sq.openpgp;

using namespace sq::openpgp;
using Verdict = SignatureReport::Verdict;

namespace
{

constexpr std::uint32_t day = 86400;
constexpr std::uint32_t start = 1'700'000'000;

std::vector<std::uint8_t> from_hex( std::string_view text )
{
    std::vector<std::uint8_t> out( text.size() / 2 );
    for( std::size_t i = 0; i < out.size(); ++i ) {
        std::from_chars( text.data() + ( 2 * i ), text.data() + ( 2 * i ) + 2, out[i], 16 );
    }
    return out;
}

std::vector<Certificate> read( Bytes bytes )
{
    std::vector<Certificate> out;
    MemorySource in( bytes );
    const auto r = read_certificates( in, [&]( Certificate &&c ) -> PgpResult<bool> {
        out.push_back( std::move( c ) );
        return true;
    } );
    assert( r.has_value() );
    return out;
}
Certificate one( std::string_view text )
{
    std::vector<Certificate> all = read( as_bytes( text ) );
    assert( all.size() == 1 );
    return std::move( all.front() );
}

std::vector<std::uint8_t> written( const Certificate &c, bool secret = false )
{
    MemorySink out;
    assert( write_certificate( out, c, secret ).has_value() );
    return std::move( out.kept );
}

/** @brief Somebody with keys, opened: what a message is opened and signed with. */
struct Person
{
        Certificate certificate{};
        std::string passphrase{};

        [[nodiscard]] OpenKey open( std::size_t which ) const
        {
            auto numbers = unlock( certificate.key( which ), as_bytes( passphrase ) );
            assert( numbers.has_value() );
            return { certificate.key( which ).copy(), std::move( *numbers ) };
        }
        [[nodiscard]] OpenKey signer( std::uint32_t now ) const
        {
            const auto which = certificate.signing_key( now );
            assert( which.has_value() );
            return open( *which );
        }
};

Person make( std::string_view name, std::uint32_t expires_after = 0 )
{
    auto c = make_certificate(
        { .name = name, .created = start, .expires_after = expires_after }, {} );
    assert( c.has_value() );
    return { .certificate = std::move( *c ) };
}

struct Opened
{
        PgpResult<MessageReport> report{};
        std::string text{};
};

/** @brief A message opened by somebody who has `owner`'s secret keys and knows `known`. */
Opened open( Bytes message, const Person *owner, std::vector<const Certificate *> known,
             std::string_view password = {}, std::uint32_t now = start + day )
{
    const auto signer = [&]( const Signature &s ) {
        std::vector<Certificate> out;
        for( const Certificate *c : known ) {
            if( c->find( s ).has_value() ) {
                out.push_back( c->copy() );
            }
        }
        return out;
    };
    const auto secret = [&]( std::uint64_t id ) -> PgpResult<std::vector<OpenKey>> {
        std::vector<OpenKey> out;
        for( std::size_t i = 0; owner != nullptr && i < owner->certificate.keys(); ++i ) {
            const Key &k = owner->certificate.key( i );
            if( k.can_encrypt() && ( id == 0 || k.fingerprint.key_id() == id ) ) {
                out.push_back( owner->open( i ) );
            }
        }
        return out;
    };
    const auto ask = [&]() -> PgpResult<Secret> { return Secret( as_bytes( password ) ); };
    Opened out;
    MemorySource in( message );
    MemorySink to;
    out.report = open_message(
        in, { .signer = signer, .secret = secret, .password = ask, .now = now }, to );
    out.text = to.text();
    return out;
}

std::vector<std::uint8_t> seal( std::string_view text, const SealWith &with )
{
    MemorySource in( text );
    MemorySink out;
    assert( seal_message( in, with, out ).has_value() );
    return std::move( out.kept );
}

std::vector<SignatureReport> verify( Bytes signature, std::string_view text,
                                     std::vector<const Certificate *> known, std::uint32_t now )
{
    MemorySource signatures( signature );
    MemorySource data( text );
    const auto find = [&]( const Signature &s ) {
        std::vector<Certificate> out;
        for( const Certificate *c : known ) {
            if( c->find( s ).has_value() ) {
                out.push_back( c->copy() );
            }
        }
        return out;
    };
    auto r = verify_beside( signatures, data, find, now );
    return r.has_value() ? std::move( *r ) : std::vector<SignatureReport>();
}
Verdict verdict( Bytes signature, std::string_view text, const Certificate &by, std::uint32_t now )
{
    const auto r = verify( signature, text, { &by }, now );
    assert( r.size() == 1 && r[0].good() == all_good( r ) );
    return r[0].verdict;
}

std::vector<std::uint8_t> sign( std::string_view text, const Person &by, std::uint32_t now )
{
    MemorySource in( text );
    auto r = sign_beside( in, by.signer( now ), now );
    assert( r.has_value() );
    return std::move( *r );
}

/** @brief A packet by hand, for what the module would not write. */
std::vector<std::uint8_t> packet( int tag, Bytes body )
{
    assert( body.size() < 192 );
    std::vector<std::uint8_t> out{ static_cast<std::uint8_t>( 0xc0 | tag ),
                                   static_cast<std::uint8_t>( body.size() ) };
    out.insert( out.end(), body.begin(), body.end() );
    return out;
}
std::vector<std::uint8_t> literal( std::string_view text )
{
    std::vector<std::uint8_t> body{ 'b', 0, 0, 0, 0, 0 };
    body.insert( body.end(), text.begin(), text.end() );
    return packet( 11, body );
}
std::vector<std::uint8_t> joined( std::initializer_list<Bytes> parts )
{
    std::vector<std::uint8_t> out;
    for( const Bytes part : parts ) {
        out.insert( out.end(), part.begin(), part.end() );
    }
    return out;
}

// ---

void the_standards_own()
{
    constexpr std::uint32_t now = 1'800'000'000;
    const Certificate known = one( test::v6_public );
    assert( known.primary.version == 6 && known.names.empty() && known.subkeys.size() == 1 );
    assert( known.fingerprint().text() ==
            "CB186C4F0609A697E4D52DFA6C722B0C1F1E27C18A56708F6525EC27BAD9ACC9" );
    assert( known.key( 1 ).fingerprint.text() ==
            "12C83F1E706F6308FE151A417743A1F033790E93E9978488D1DB378DA9930885" );
    assert( known.standing( 0, now ).good() && known.standing( 0, now ).use.sign );
    assert( known.standing( 1, now ).good() && known.standing( 1, now ).use.encrypt );

    const std::string text = "What we need from the grocery store:\n\n- tofu\n- vegetables\n- "
                             "noodles\n";
    for( const std::string_view message : { test::v6_clear_signed, test::v6_signed } ) {
        const Opened o = open( as_bytes( message ), nullptr, { &known }, {}, now );
        assert( o.report.has_value() && all_good( o.report->signatures ) );
        assert( o.text.starts_with( text ) );
        std::string changed( message );
        char &letter = changed[changed.size() / 2]; // of the text in one, of the signature's in the other
        letter = letter == 'x' ? 'y' : 'x';
        const Opened bad = open( as_bytes( changed ), nullptr, { &known }, {}, now );
        assert( !bad.report.has_value() || !all_good( bad.report->signatures ) );
    }

    const Person open_owner{ .certificate = one( test::v6_secret ) };
    Opened o = open( as_bytes( test::v6_encrypted ), &open_owner, {}, {}, now );
    assert( o.report.has_value() && o.report->encrypted && o.text == "Hello, world!" );

    const Person owner{ .certificate = one( test::v6_locked ),
                        .passphrase = "correct horse battery staple" };
    assert( owner.certificate.primary.secret_state() == SecretState::Locked );
    // Once is enough: the standard's own cost here is two gigabytes.
    assert( sq::crypto::same( owner.open( 0 ).numbers.packed.bytes(),
                              open_owner.open( 0 ).numbers.packed.bytes() ) );

    std::string numbers;
    for( int i = 1; i <= 40; ++i ) {
        numbers += std::format( "{}\n", i );
    }
    for( const auto &[message, says] :
         { std::pair<std::string_view, std::string_view>{ test::eax_password, "Hello, world!" },
           { test::ocb_argon2, numbers },
           { test::gcm_argon2, numbers } } ) {
        o = open( from_hex( message ), nullptr, {}, "password", now );
        assert( o.report.has_value() && o.report->by_password && o.text == says );
        o = open( from_hex( message ), nullptr, {}, "Password", now );
        assert( !o.report.has_value() &&
                o.report.error().code == PgpErrorCode::WrongPassphrase );
    }

    // Written to such a key it is in the new form, and signed by one too.
    const Certificate *const to[]{ &open_owner.certificate };
    const OpenKey by = open_owner.signer( now );
    const auto sealed = seal( numbers, { .recipients = to, .signer = &by, .now = now } );
    o = open( sealed, &open_owner, { &known }, {}, now );
    assert( o.report.has_value() && o.text == numbers && all_good( o.report->signatures ) );
}

void a_key_over_time()
{
    Person ada = make( "Ada <ada@example.org>", 10 * day );
    Certificate &c = ada.certificate;
    assert( c.standing( 0, start ).good() && c.standing( 0, start ).expires == start + 10 * day );
    assert( c.standing( 0, start - 3600 ).kind != Standing::Kind::Good );
    assert( c.standing( 0, start + 10 * day ).kind == Standing::Kind::Expired );
    assert( c.standing( 1, start + 10 * day ).kind == Standing::Kind::Expired );
    assert( c.name( start ) == "Ada <ada@example.org>" );
    assert( c.encryption_keys( start ).size() == 1 &&
            c.encryption_keys( start + 10 * day ).empty() );
    assert( !c.signing_key( start + 10 * day ).has_value() );

    const auto early = sign( "text", ada, start + day );
    assert( verdict( early, "text", c, start + 2 * day ) == Verdict::Good );
    assert( verdict( early, "Text", c, start + 2 * day ) == Verdict::Bad );
    assert( verdict( early, "text", c, start + day - 60 ) == Verdict::Good ); // a clock a minute off
    assert( verdict( early, "text", c, start + day - 3600 ) == Verdict::WrongTime );
    assert( verdict( early, "text", c, start + 11 * day ) == Verdict::GoodKeyExpired );
    {
        // Signed by a clock past the key's end: a signature like any other, that must not count.
        const OpenKey key = ada.open( 0 );
        MemorySource in( "text" );
        const auto late = sign_beside( in, key, start + 11 * day );
        assert( verdict( *late, "text", c, start + 12 * day ) == Verdict::KeyExpired );
    }
    {
        const Person other = make( "Bob <bob@example.org>" );
        assert( verify( early, "text", { &other.certificate }, start + 2 * day )[0].verdict ==
                Verdict::NoKey );
    }

    // Given longer, its earlier signatures and its subkey live on.
    const OpenKey primary = ada.open( 0 );
    assert( set_expiry( c, primary.numbers, {}, start + 9 * day, start + 100 * day ).has_value() );
    assert( c.standing( 0, start + 50 * day ).good() && c.standing( 1, start + 50 * day ).good() );
    assert( set_expiry( c, primary.numbers, {}, start + 9 * day, 0 ).has_value() );
    assert( c.standing( 0, 0xfffffffeU ).good() );

    // Read back from what is written, it says the same.
    const std::vector<Certificate> again = read( written( c ) );
    assert( again.size() == 1 && !again[0].has_secret() );
    assert( again[0].standing( 0, start + 50 * day ).good() );
    assert( read( written( c, true ) )[0].has_secret() );

    // Revoked, nothing it ever signed is good.
    const auto word = make_revocation( c, primary.numbers, start + 20 * day,
                                       RevocationReason::Stolen, "left on a train" );
    assert( word.has_value() );
    Certificate revoked = c.copy();
    revoked.signatures.push_back( *word );
    const Standing s = revoked.standing( 0, start + 21 * day );
    assert( s.kind == Standing::Kind::Revoked && s.reason == RevocationReason::Stolen &&
            s.reason_text == "left on a train" );
    assert( verdict( early, "text", revoked, start + 21 * day ) == Verdict::KeyRevoked );
    assert( revoked.encryption_keys( start + 21 * day ).empty() );
    // Somebody else's revocation of it is nothing.
    const Person eve = make( "Eve <eve@example.org>" );
    const auto theirs = make_revocation( eve.certificate, eve.open( 0 ).numbers, start + 20 * day,
                                         RevocationReason::Stolen, "" );
    Certificate target = c.copy();
    target.signatures.push_back( *theirs );
    assert( target.standing( 0, start + 21 * day ).good() );

    // Merging adds what is new, once.
    Certificate copy = c.copy();
    assert( !merge( copy, c ) && merge( copy, revoked ) && !merge( copy, revoked ) );
    assert( copy.standing( 0, start + 21 * day ).kind == Standing::Kind::Revoked );
}

void what_is_not_its_own()
{
    const Person ada = make( "Ada <ada@example.org>" );
    const Person eve = make( "Eve <eve@example.org>" );
    const std::uint32_t now = start + day;

    // Eve's key with Ada's name on it, and the word for that name Ada's.
    Certificate c = eve.certificate.copy();
    c.names.push_back( ada.certificate.names[0] );
    assert( c.name( now ) == "Eve <eve@example.org>" && !c.name_holds( 1, now ) );
    c.names.erase( c.names.begin() );
    assert( c.name( now ).empty() && !c.standing( 0, now ).good() );

    // Ada's subkey under Eve's primary key.
    c = eve.certificate.copy();
    c.subkeys.clear();
    c.subkeys.push_back( { .key = ada.certificate.subkeys[0].key.copy(),
                           .signatures = ada.certificate.subkeys[0].signatures } );
    assert( c.standing( 1, now ).kind == Standing::Kind::Unproven );
    assert( c.encryption_keys( now ).empty() );

    // A key to write to does not sign.
    const auto signature = sign( "text", ada, now );
    Certificate swapped = ada.certificate.copy();
    swapped.primary = eve.certificate.primary.copy();
    assert( verify( signature, "text", { &swapped }, now )[0].verdict == Verdict::NoKey );
}

void messages()
{
    const Person ada = make( "Ada <ada@example.org>" );
    const Person bob = make( "Bob <bob@example.org>" );
    const std::uint32_t now = start + day;
    const OpenKey by = ada.signer( now );
    const Certificate *const to[]{ &bob.certificate, &ada.certificate };

    // Every size near where something ends: a packet's length, a buffer.
    std::string text;
    for( const std::size_t size : { 0U, 1U, 15U, 16U, 191U, 192U, 8383U, 8384U, 32767U, 32768U,
                                    32769U, 65535U, 65536U, 200000U } ) {
        text.assign( size, '\0' );
        for( std::size_t i = 0; i < size; ++i ) {
            text[i] = static_cast<char>( i * 7 );
        }
        const auto sealed = seal( text, { .recipients = to, .signer = &by, .now = now } );
        for( const Person *reader : { &ada, &bob } ) {
            const Opened o = open( sealed, reader, { &ada.certificate } );
            assert( o.report.has_value() && o.text == text && o.report->encrypted );
            assert( all_good( o.report->signatures ) && o.report->recipients.size() == 2 );
        }
        const auto only_signed = seal( text, { .signer = &by, .now = now } );
        const Opened o = open( only_signed, nullptr, { &ada.certificate } );
        assert( o.report.has_value() && o.text == text && all_good( o.report->signatures ) );
    }
    const Person eve = make( "Eve <eve@example.org>" );
    const auto sealed = seal( "a secret", { .recipients = to, .signer = &by, .now = now } );
    assert( open( sealed, &eve, {} ).report.error().code == PgpErrorCode::NoSecretKey );

    // One bit changed anywhere, or the end cut off anywhere: it does not open.
    std::vector<std::uint8_t> changed = sealed;
    for( std::size_t i = 0; i < sealed.size(); ++i ) {
        changed[i] ^= static_cast<std::uint8_t>( 1U << ( i % 8 ) );
        const Opened o = open( changed, &bob, { &ada.certificate } );
        // The one part nobody signs or needs: how Ada's own copy of the key is wrapped.
        assert( !o.report.has_value() ||
                ( o.text == "a secret" && all_good( o.report->signatures ) ) );
        changed[i] = sealed[i];
    }
    for( std::size_t size = 0; size < sealed.size(); ++size ) {
        assert( !open( Bytes( sealed ).first( size ), &bob, {} ).report.has_value() );
    }
    // The same of a signature, and of a text with its signature inside.
    const auto beside = sign( "a text", ada, now );
    changed = beside;
    for( std::size_t i = 0; i < beside.size(); ++i ) {
        changed[i] ^= static_cast<std::uint8_t>( 1U << ( i % 8 ) );
        const auto r = verify( changed, "a text", { &ada.certificate }, now );
        if( all_good( r ) ) {
            // Only what is outside the signed part may differ: the hints for finding the key.
            assert( r[0].primary == ada.certificate.fingerprint() && i > 2 );
        }
        changed[i] = beside[i];
    }
    const auto inside = seal( "a text", { .signer = &by, .now = now } );
    changed = inside;
    for( std::size_t i = 0; i < inside.size(); ++i ) {
        changed[i] ^= static_cast<std::uint8_t>( 1U << ( i % 8 ) );
        const Opened o = open( changed, nullptr, { &ada.certificate } );
        assert( !o.report.has_value() || !all_good( o.report->signatures ) || o.text == "a text" );
        changed[i] = inside[i];
    }
}

void more_than_one_text()
{
    const Person ada = make( "Ada <ada@example.org>" );
    const std::uint32_t now = start + day;
    const OpenKey by = ada.signer( now );
    const auto good = seal( "signed", { .signer = &by, .now = now } );
    const auto extra = literal( "not signed" );
    const std::vector<const Certificate *> known{ &ada.certificate };
    assert( open( good, nullptr, known ).report.has_value() );
    assert( !open( joined( { extra, good } ), nullptr, known ).report.has_value() );
    assert( !open( joined( { good, extra } ), nullptr, known ).report.has_value() );
    assert( !open( joined( { extra, extra } ), nullptr, known ).report.has_value() );
    assert( !open( joined( { good, good } ), nullptr, known ).report.has_value() );

    // A message that holds its text is no signature of another file.
    MemorySource in( good );
    MemorySource data( "signed" );
    const auto find = [&]( const Signature & ) {
        std::vector<Certificate> out;
        out.push_back( ada.certificate.copy() );
        return out;
    };
    const auto r = verify_beside( in, data, find, now );
    assert( !r.has_value() && r.error().code == PgpErrorCode::WrongKind );

    // Data that can be changed unseen is not opened (EFAIL's packet, 9), nor
    // a kind of packet nobody knows.
    const std::vector<std::uint8_t> bytes( 40, 0x55 );
    const Opened old = open( packet( 9, bytes ), &ada, {}, "password" );
    assert( !old.report.has_value() );
    assert( !open( packet( 25, bytes ), &ada, {} ).report.has_value() );
    // Nested past all sense: compressed in compressed in compressed.
    std::vector<std::uint8_t> nested = extra;
    for( int i = 0; i < 40; ++i ) {
        nested.insert( nested.begin(), { 0xa3, 0 } ); // an old packet of no stated size, stored
    }
    assert( !open( nested, nullptr, {} ).report.has_value() );
}

void readable_text()
{
    const Person ada = make( "Ada <ada@example.org>" );
    const std::uint32_t now = start + day;
    const OpenKey by = ada.signer( now );
    const std::vector<const Certificate *> known{ &ada.certificate };
    for( const std::string_view text :
         { "", "one", "one\n", "- dash\n-----BEGIN PGP MESSAGE-----\n", "spaces  \t \nfrom\n\n\n",
           "\n\nfirst\n", "caf\xc3\xa9\r\nboth\r\n" } ) {
        MemorySource in( text );
        MemorySink out;
        assert( sign_text( in, by, now, out ).has_value() );
        const Opened o = open( out.kept, nullptr, known );
        assert( o.report.has_value() && all_good( o.report->signatures ) );
        // Lines end alike, and spaces at a line's end are nobody's word.
        std::string plain;
        for( const auto part : std::views::split( text, '\n' ) ) {
            std::string line( std::string_view( part.begin(), part.end() ) );
            line.erase( line.find_last_not_of( " \t\r" ) + 1 );
            plain += line + '\n';
        }
        if( text.ends_with( '\n' ) ) {
            plain.pop_back();
        } else if( text.empty() ) {
            plain = "\n"; // as gpg has it: a text has a line
        }
        assert( o.text == plain );

        // Something added to it, wherever a careless reader lets it pass.
        const std::string whole( out.text() );
        const auto fails = [&]( std::string changed ) {
            const Opened bad = open( as_bytes( changed ), nullptr, known );
            return !bad.report.has_value() || !all_good( bad.report->signatures ) ||
                   bad.text == plain;
        };
        const std::size_t body = whole.find( "\n\n" );
        std::string changed = whole;
        assert( fails( changed.insert( body + 2, "added\n" ) ) );
        changed = whole;
        assert( fails( changed.insert( body + 1, "Comment: added\n" ) ) );
        assert( !open( as_bytes( changed ), nullptr, known ).report.has_value() );
        changed = whole;
        assert( fails( changed.insert( whole.find( "-----BEGIN PGP SIGNATURE" ), "added\n" ) ) );
        changed = whole;
        changed.replace( 0, 34, "-----BEGIN PGP SIGNED MESSAGE-----\x0b" );
        assert( fails( changed ) );
    }
}

void armor()
{
    std::vector<std::uint8_t> bytes;
    for( std::size_t size = 0; size < 200; ++size ) {
        MemorySink text;
        ArmorSink to( text, ArmorKind::Message );
        assert( to.write( bytes ).has_value() && to.finish().has_value() );
        MemorySource in( text.text() );
        ArmorSource from( in );
        const auto kind = from.start();
        assert( kind.has_value() && *kind == ArmorKind::Message );
        const auto back = read_all( from, 1000 );
        assert( back.has_value() && *back == bytes );
        bytes.push_back( static_cast<std::uint8_t>( ( size * 37 ) ^ 0x80U ) );
    }
    // As mail has it: something before it, Windows' line ends, spaces after lines.
    const Certificate c = make( "Ada <ada@example.org>" ).certificate;
    MemorySink text;
    ArmorSink to( text, ArmorKind::PublicKey );
    assert( write_certificate( to, c, false ).has_value() && to.finish().has_value() );
    std::string mailed = "Here it is.\r\n\r\n";
    for( const char letter : text.text() ) {
        mailed += letter == '\n' ? std::string( " \r\n" ) : std::string( 1, letter );
    }
    assert( one( mailed ).fingerprint() == c.fingerprint() );
    assert( read( as_bytes( mailed + "\n" + mailed ) ).size() == 2 );
    for( const std::string_view bad :
         { "", "just text\n", "-----BEGIN PGP MESSAGE-----\n", "-----BEGIN PGP PUBLIC KEY BLOCK-----"
                                                              "\n\n!!!!\n" } ) {
        MemorySource in( bad );
        const auto r = read_certificates(
            in, []( Certificate && ) -> PgpResult<bool> { return true; } );
        assert( !r.has_value() );
    }
}

/** @brief Whatever comes in, an answer comes out, and memory is not the sender's to fill. */
void noise( int rounds, unsigned seed )
{
    std::mt19937 random( seed );
    const Person ada = make( "Ada <ada@example.org>" );
    const Certificate *const to[]{ &ada.certificate };
    const OpenKey by = ada.signer( start + day );
    const std::vector<std::vector<std::uint8_t>> seeds{
        seal( "text", { .recipients = to, .signer = &by, .now = start + day } ),
        seal( "text", { .signer = &by, .now = start + day } ),
        written( ada.certificate, true ),
        sign( "text", ada, start + day ),
        std::vector<std::uint8_t>( 300 ),
    };
    for( int round = 0; round < rounds; ++round ) {
        std::vector<std::uint8_t> bytes = seeds[random() % seeds.size()];
        for( std::size_t n = 1 + ( random() % 6 ); n > 0; --n ) {
            bytes[random() % bytes.size()] = static_cast<std::uint8_t>( random() );
        }
        if( round % 5 == 0 ) {
            bytes.resize( random() % bytes.size() );
        }
        // No password: what trying one costs is the message's to say, up to seconds.
        const Opened o = open( bytes, &ada, { &ada.certificate } );
        assert( !o.report.has_value() || !all_good( o.report->signatures ) || o.text == "text" );
        MemorySource in( bytes );
        static_cast<void>( read_certificates( in, []( Certificate &&c ) -> PgpResult<bool> {
            static_cast<void>( c.standing( 0, start + day ) );
            static_cast<void>( written( c, true ) );
            return true;
        } ) );
        static_cast<void>( verify( bytes, "text", { &ada.certificate }, start + day ) );
    }
    // A packet that says it is four gigabytes long, and isn't.
    for( const int tag : { 2, 6, 13, 11, 18 } ) {
        const std::vector<std::uint8_t> huge{ static_cast<std::uint8_t>( 0xc0 | tag ), 255, 255,
                                              255, 255, 255, 1, 2, 3 };
        assert( !open( huge, &ada, {} ).report.has_value() );
    }
}

void passphrases()
{
    Person ada = make( "Ada <ada@example.org>" );
    Key &key = ada.certificate.primary;
    const OpenKey open_key = ada.open( 0 );
    assert( key.secret_state() == SecretState::Unlocked );
    assert( lock( key, open_key.numbers, as_bytes( "p\xc3\xa4ss" ) ).has_value() );
    assert( key.secret_state() == SecretState::Locked );
    assert( unlock( key, {} ).error().code == PgpErrorCode::WrongPassphrase );
    const Key back = read( written( ada.certificate, true ) )[0].primary.copy();
    const auto numbers = unlock( back, as_bytes( "p\xc3\xa4ss" ) );
    assert( numbers.has_value() && sq::crypto::same( numbers->packed.bytes(),
                                                     open_key.numbers.packed.bytes() ) );
    // A secret part changed to fit no public one: such a key would leak
    // itself in what it signs.
    Person eve = make( "Eve <eve@example.org>" );
    const OpenKey eves = eve.open( 0 );
    assert( lock( key, eves.numbers, {} ).has_value() );
    assert( !unlock( key, {} ).has_value() );
}

void the_folder()
{
    std::string path = "/tmp/openpgp-test.XXXXXX";
    assert( ::mkdtemp( path.data() ) != nullptr );
    const auto folder = KeyFolder::open( path + "/a/b/" );
    assert( folder.has_value() && folder->path() == path + "/a/b" );
    // Its clock is the real one: these keys are from 2023, and don't expire.
    const Person ada = make( "Ada L <ada@example.org>" );
    const Person bob = make( "Bob <bob@example.org>" );
    const Person ada2 = make( "Ada B <other@example.org>" );
    assert( *folder->add( ada.certificate.public_part() ) == KeyFolder::Added::New );
    assert( *folder->add( ada.certificate.public_part() ) == KeyFolder::Added::Nothing );
    assert( !( *folder->load( ada.certificate.fingerprint() ) )->has_secret() );
    assert( *folder->add( ada.certificate ) == KeyFolder::Added::More );
    assert( ( *folder->load( ada.certificate.fingerprint() ) )->has_secret() );
    assert( *folder->add( bob.certificate.public_part() ) == KeyFolder::Added::New );
    assert( *folder->add( ada2.certificate.public_part() ) == KeyFolder::Added::New );

    const auto count = [&]( std::string_view who ) { return folder->find( who )->size(); };
    assert( count( "ada@example.org" ) == 1 && count( "ADA@EXAMPLE.ORG" ) == 1 );
    assert( count( "Anything <ada@example.org>" ) == 1 );
    assert( count( "ada" ) == 2 && count( "example.org" ) == 3 && count( "nobody" ) == 0 );
    assert( count( "" ) == 0 && count( ada.certificate.fingerprint().text() ) == 1 );
    const std::uint64_t sub = ada.certificate.key( 1 ).fingerprint.key_id();
    assert( count( std::format( "0x{:016x}", sub ) ) == 1 );
    assert( folder->secret_keys( 0 ).size() == 1 && folder->secret_keys( sub ).size() == 1 );

    assert( !folder->trusted( bob.certificate.fingerprint() ) );
    assert( folder->set_trusted( bob.certificate.fingerprint(), true ).has_value() );
    assert( folder->trusted( bob.certificate.fingerprint() ) &&
            !folder->trusted( ada.certificate.fingerprint() ) );
    assert( folder->remove( ada.certificate.fingerprint(), true ).has_value() );
    assert( folder->secret_keys( 0 ).empty() && count( "ada@example.org" ) == 1 );
    assert( folder->remove( bob.certificate.fingerprint(), false ).has_value() );
    assert( count( "bob" ) == 0 && !folder->trusted( bob.certificate.fingerprint() ) );

    namespace fs = std::filesystem;
    for( const auto &entry : fs::recursive_directory_iterator( path + "/a/b" ) ) {
        assert( ( entry.status().permissions() & ( fs::perms::group_all | fs::perms::others_all ) ) ==
                fs::perms::none );
    }
    fs::remove_all( path );
}

} // namespace

int main( int argc, char **argv )
{
    // openpgp_test ROUNDS SEED: the noise alone, for as long as you like.
    if( argc == 3 ) {
        noise( std::atoi( argv[1] ), static_cast<unsigned>( std::atoi( argv[2] ) ) );
        return 0;
    }
    the_standards_own();
    a_key_over_time();
    what_is_not_its_own();
    messages();
    more_than_one_text();
    readable_text();
    armor();
    noise( 2000, 7 );
    passphrases();
    the_folder();
    std::printf( "openpgp: all assertions passed\n" );
    return 0;
}
