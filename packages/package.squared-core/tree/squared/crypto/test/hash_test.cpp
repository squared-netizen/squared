// sq.crypto's hashes against their standards' own examples (FIPS 180-4, FIPS
// 202), HMAC (RFC 4231), HKDF (RFC 5869) and Argon2id (RFC 9106); and that a
// text cut anywhere hashes the same.

#include "hex.hpp"

#include <cassert>
#include <cstdio>

import std;
import sq.crypto;

using namespace sq::crypto;

namespace
{

std::string of( HashKind kind, std::string_view text )
{
    return test::hex( hash( kind, test::text( text ) ).bytes() );
}

} // namespace

int main()
{
    assert( of( HashKind::Sha1, "abc" ) == "a9993e364706816aba3e25717850c26c9cd0d89d" );
    assert( of( HashKind::Sha1, "" ) == "da39a3ee5e6b4b0d3255bfef95601890afd80709" );
    assert( of( HashKind::Sha224, "abc" ) ==
            "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7" );
    assert( of( HashKind::Sha256, "abc" ) ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" );
    assert( of( HashKind::Sha384, "abc" ) ==
            "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358bae"
            "ca134c825a7" );
    assert( of( HashKind::Sha512, "abc" ) ==
            "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3"
            "c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f" );
    assert( of( HashKind::Sha3_256, "abc" ) ==
            "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532" );
    assert( of( HashKind::Sha3_512, "abc" ) ==
            "b751850b1a57168a5693cd924b6b096e08f621827444f70d884f5d0240d2712e10e116e9192af3c91a7ec"
            "57647e3934057340b4cf408d5a56592f8274eec53f0" );
    assert( of( HashKind::Sha256, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" ) ==
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" );
    assert( of( HashKind::Sha1, std::string( 1000000, 'a' ) ) ==
            "34aa973cd4c4daa4f61eeb2bdbad27316534016f" );
    assert( of( HashKind::Sha512, std::string( 1000000, 'a' ) ) ==
            "e718483d0ce769644e2e42c7bc15b4638e1f98b13b2044285632a803afa973ebde0ff244877ea60a4cb04"
            "32ce577c31beb009c5c2c49aa2e4eadb217ad8cc09b" );

    // Every size round the blocks' edges, whole and cut in two.
    std::string text;
    for( int i = 0; i < 300; ++i ) {
        text.push_back( static_cast<char>( i * 7 ) );
    }
    for( const HashKind kind :
         { HashKind::Sha1, HashKind::Sha224, HashKind::Sha256, HashKind::Sha384, HashKind::Sha512,
           HashKind::Sha3_256, HashKind::Sha3_512 } ) {
        for( std::size_t size = 0; size <= text.size(); size += 1 + ( size % 5 ) ) {
            const std::string_view part( text.data(), size );
            const std::string whole = of( kind, part );
            for( std::size_t cut = 0; cut <= size; cut += 37 ) {
                Hash h( kind );
                h.update( part.substr( 0, cut ) );
                h.update( part.substr( cut ) );
                assert( test::hex( h.finish().bytes() ) == whole );
            }
        }
    }

    // RFC 4231, cases 1, 2 and 6 (a key longer than the block).
    const auto mac = []( HashKind kind, Bytes key, std::string_view data ) {
        Hmac h( kind, key );
        h.update( test::text( data ) );
        return test::hex( h.finish().bytes() );
    };
    assert( mac( HashKind::Sha256, std::vector<std::uint8_t>( 20, 0x0b ), "Hi There" ) ==
            "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7" );
    assert( mac( HashKind::Sha512, test::text( "Jefe" ), "what do ya want for nothing?" ) ==
            "164b7a7bfcf819e2e395fbe73b56e0a387bd64222e831fd610270cd7ea2505549758bf75c05a994a6d034"
            "f65f8f0e6fdcaeab1a34d4a6b4b636e070a38bce737" );
    assert( mac( HashKind::Sha256, std::vector<std::uint8_t>( 131, 0xaa ),
                 "Test Using Larger Than Block-Size Key - Hash Key First" ) ==
            "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54" );

    // RFC 5869, A.1 and A.3 (no salt, no info).
    std::array<std::uint8_t, 42> made{};
    const std::vector<std::uint8_t> secret( 22, 0x0b );
    hkdf( HashKind::Sha256, secret, test::bytes( "000102030405060708090a0b0c" ),
          test::bytes( "f0f1f2f3f4f5f6f7f8f9" ), made );
    assert( test::hex( made ) == "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf3"
                                 "4007208d5b887185865" );
    hkdf( HashKind::Sha256, secret, {}, {}, made );
    assert( test::hex( made ) == "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9"
                                 "d201395faa4b61a96c8" );

    // Argon2id is Monocypher's; that its costs arrive in their places is ours.
    // The value is libsodium's own test's: 1 lane, 4 MiB, 5 passes, 32 bytes.
    std::array<std::uint8_t, 32> key{};
    assert( argon2id( test::text( "password" ), test::text( "somesalt" ),
                      { .passes = 2, .lanes = 1, .kibibytes = 65536 }, key )
                .has_value() );
    assert( test::hex( key ) ==
            "09316115d5cf24ed5a15a31a3ba326e5cf32edc24702987c02b6566f61913cf7" );
    const auto refused = argon2id( test::text( "password" ), test::text( "somesalt" ),
                                   { .passes = 1, .lanes = 4, .kibibytes = 0xffffffff }, key );
    assert( !refused.has_value() && refused.error().code == CryptoErrorCode::OutOfMemory );

    // Secrets move, and are wiped.
    Secret one( test::text( "passphrase" ) );
    const std::uint8_t *const at = one.data();
    Secret two = std::move( one );
    assert( one.empty() && two.data() == at &&
            two.size() == 10 ); // NOLINT(bugprone-use-after-move)
    two.shrink( 4 );
    assert( same( two.bytes(), test::text( "pass" ) ) );
#if !__has_feature( address_sanitizer ) // it is past the end, on purpose
    assert( at[4] == 0 );
#endif
    two.append( test::text( "word" ) );
    assert( same( two.bytes(), test::text( "password" ) ) );
    std::array<std::uint8_t, 32> a{};
    std::array<std::uint8_t, 32> b{};
    assert( random( a ).has_value() && random( b ).has_value() && !same( a, b ) );

    std::printf( "hash: all assertions passed\n" );
    return 0;
}
