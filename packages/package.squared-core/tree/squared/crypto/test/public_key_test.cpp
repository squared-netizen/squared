// sq.crypto's public keys: ECDSA's secret numbers and signatures (RFC 6979,
// appendix A.2), Ed25519 (RFC 8032, 7.1), X25519 (RFC 7748), and RSA,
// DSA and every curve against what OpenSSL made. What is changed is refused.

#include "hex.hpp"
#include "public_key_fixtures.hpp"

#include <cassert>
#include <cstdio>

import std;
import sq.crypto;

using namespace sq::crypto;
using test::bytes;
using test::text;

namespace
{

void deterministic( CurveKind kind, std::string_view secret, HashKind hash_kind,
                    std::string_view message, std::string_view r, std::string_view s )
{
    const Digest hashed = hash( hash_kind, text( message ) );
    const auto made = ecdsa_sign( kind, bytes( secret ), hash_kind, hashed.bytes() );
    assert( made.has_value() );
    assert( test::hex( made->r ) == r && test::hex( made->s ) == s );
    const auto point = curve_public( kind, bytes( secret ) );
    assert( point.has_value() );
    assert( ecdsa_verify( kind, *point, hashed.bytes(), made->r, made->s ) );
}

void curves()
{
    // RFC 6979, A.2.5 to A.2.7.
    constexpr std::string_view p256 =
        "c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721";
    deterministic( CurveKind::P256, p256, HashKind::Sha256, "sample",
                   "efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716",
                   "f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8" );
    deterministic( CurveKind::P256, p256, HashKind::Sha512, "test",
                   "461d93f31b6540894788fd206c07cfa0cc35f46fa3c91816fff1040ad1581a04",
                   "39af9f15de0db8d97e72719c74820d304ce5226e32dedae67519e840d1194e55" );
    deterministic(
        CurveKind::P384,
        "6b9d3dad2e1b8c1c05b19875b6659f4de23c3b667bf297ba9aa47740787137d896d5724e4c70a825"
        "f872c9ea60d2edf5",
        HashKind::Sha384, "sample",
        "94edbb92a5ecb8aad4736e56c691916b3f88140666ce9fa73d64c4ea95ad133c81a648152e44acf9"
        "6e36dd1e80fabe46",
        "99ef4aeb15f178cea1fe40db2603138f130e740a19624526203b6351d0a3a94fa329c145786e679e"
        "7b82c71a38628ac8" );
    deterministic(
        CurveKind::P521,
        "00fad06daa62ba3b25d2fb40133da757205de67f5bb0018fee8c86e1b68c7e75caa896eb32f1f47c"
        "70855836a6d16fcc1466f6d8fbec67db89ec0c08b0e996b83538",
        HashKind::Sha512, "sample",
        "00c328fafcbd79dd77850370c46325d987cb525569fb63c5d3bc53950e6d4c5f174e25a1ee9017b5"
        "d450606add152b534931d7d4e8455cc91f9b15bf05ec36e377fa",
        "00617cce7cf5064806c467f678d3b4080d6f1cc50af26ca209417308281b68af282623eaa63e5b5c"
        "0723d8b8c37ff0777b1a20f8ccb1dccc43997f1ee0e44da4a67a" );

    const Digest hashed = hash( HashKind::Sha256, text( "squared" ) );
    for( std::size_t i = 0; i < fixture::curves.size(); ++i ) {
        const auto kind = static_cast<CurveKind>( i );
        const fixture::CurveCase &c = fixture::curves[i];
        const std::vector<std::uint8_t> point = bytes( c.point );
        const std::vector<std::uint8_t> r = bytes( c.r );
        const std::vector<std::uint8_t> s = bytes( c.s );
        assert( curve_has( kind, point ) );
        const auto made = curve_public( kind, bytes( c.secret ) );
        assert( made.has_value() && *made == point );
        assert( ecdsa_verify( kind, point, hashed.bytes(), r, s ) );
        const auto shared = ecdh( kind, bytes( c.secret ), bytes( c.other_point ) );
        assert( shared.has_value() && test::hex( shared->bytes() ) == c.shared );

        // One bit of anything, and it is not a signature.
        std::vector<std::uint8_t> bad = r;
        bad.back() ^= 1;
        assert( !ecdsa_verify( kind, point, hashed.bytes(), bad, s ) );
        bad = s;
        bad.back() ^= 1;
        assert( !ecdsa_verify( kind, point, hashed.bytes(), r, bad ) );
        Digest other = hashed;
        other.store[0] ^= 0x80;
        assert( !ecdsa_verify( kind, point, other.bytes(), r, s ) );
        const std::vector<std::uint8_t> nothing( curve_size( kind ) );
        assert( !ecdsa_verify( kind, point, hashed.bytes(), nothing, s ) );
        assert( !ecdsa_verify( kind, point, hashed.bytes(), r, nothing ) );
        assert( !ecdsa_verify( kind, point, hashed.bytes(), nothing, nothing ) );
        const std::vector<std::uint8_t> top( curve_size( kind ), 0xff );
        assert( !ecdsa_verify( kind, point, hashed.bytes(), top, top ) );
        // A point off the curve is no key, and is not multiplied.
        std::vector<std::uint8_t> off = point;
        off.back() ^= 1;
        assert( !curve_has( kind, off ) );
        assert( !ecdsa_verify( kind, off, hashed.bytes(), r, s ) );
        assert( !ecdh( kind, bytes( c.secret ), off ).has_value() );
        assert( !curve_public( kind, nothing ).has_value() );
        assert( !curve_public( kind, top ).has_value() );
        const auto fresh = curve_secret( kind );
        assert( fresh.has_value() && curve_public( kind, fresh->bytes() ).has_value() );
    }
}

void curve25519()
{
    // RFC 8032, 7.1, tests 2 and 3.
    const auto secret = bytes( "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb" );
    const auto open = ed25519_public( secret );
    assert( test::hex( open ) ==
            "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c" );
    const auto message = bytes( "72" );
    auto signature = ed25519_sign( secret, message );
    assert( test::hex( signature ) ==
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f36"
            "13d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" );
    assert( ed25519_verify( open, message, signature ) );
    assert( !ed25519_verify( open, bytes( "73" ), signature ) );
    signature[40] ^= 1;
    assert( !ed25519_verify( open, message, signature ) );
    // A key whose y is p + 1 is the point 0, 1 in another form.
    std::vector<std::uint8_t> strange( 32, 0xff );
    strange[0] = 0xee;
    strange[31] = 0x7f;
    assert( !ed25519_verify( strange, message, signature ) );

    // RFC 7748, 5.2's first, and 6.1's second key.
    const auto one = bytes( "a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4" );
    const auto shared =
        x25519( one, bytes( "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c" ) );
    assert( shared.has_value() &&
            test::hex( shared->bytes() ) ==
                "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552" );
    const auto two = bytes( "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb" );
    assert( test::hex( x25519_public( two ) ) ==
            "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f" );
    assert( !x25519( one, std::vector<std::uint8_t>( 32 ) ).has_value() );
}

void rsa()
{
    const auto n = bytes( fixture::rsa_n );
    const auto e = bytes( "010001" );
    const auto d = bytes( fixture::rsa_d );
    const auto p = bytes( fixture::rsa_p );
    const auto q = bytes( fixture::rsa_q );
    const auto u = bytes( fixture::rsa_u );
    const RsaPublic key{ .n = n, .e = e };
    const RsaPrivate secret{ .d = d, .p = p, .q = q, .u = u };
    assert( bit_size( n ) == 2048 && bit_size( e ) == 17 && bit_size( {} ) == 0 );
    assert( rsa_matches( key, secret ) );

    const Digest hashed = hash( HashKind::Sha256, text( "squared" ) );
    auto signature = bytes( fixture::rsa_signature );
    assert( rsa_verify( key, HashKind::Sha256, hashed.bytes(), signature ) );
    // PKCS #1 has one signature for a key and a hash: ours is OpenSSL's.
    const auto made = rsa_sign( key, secret, HashKind::Sha256, hashed.bytes() );
    assert( made.has_value() && *made == signature );
    signature[100] ^= 4;
    assert( !rsa_verify( key, HashKind::Sha256, hashed.bytes(), signature ) );
    assert( !rsa_verify( key, HashKind::Sha3_256, hashed.bytes(), *made ) );
    assert( !rsa_verify( key, HashKind::Sha256, hashed.bytes(), {} ) );
    assert(
        !rsa_verify( { .n = n, .e = bytes( "01" ) }, HashKind::Sha256, hashed.bytes(), *made ) );

    const auto opened = rsa_decrypt( key, secret, bytes( fixture::rsa_encrypted ) );
    assert( opened.has_value() && same( opened->bytes(), text( "a session key" ) ) );
    const auto locked = rsa_encrypt( key, text( "another" ) );
    assert( locked.has_value() );
    const auto back = rsa_decrypt( key, secret, *locked );
    assert( back.has_value() && same( back->bytes(), text( "another" ) ) );
    assert( !rsa_decrypt( key, secret, *made ).has_value() ); // a signature is no message

    // The primes the wrong way round, a wrong d, a prime that is not one of n's.
    assert( !rsa_matches( key, { .d = d, .p = q, .q = p, .u = u } ) );
    auto wrong = d;
    wrong.back() ^= 2;
    const auto fault =
        rsa_sign( key, { .d = wrong, .p = p, .q = q, .u = u }, HashKind::Sha256, hashed.bytes() );
    assert( !fault.has_value() && fault.error().code == CryptoErrorCode::Fault );
    wrong = p;
    wrong.back() ^= 2;
    assert( !rsa_matches( key, { .d = d, .p = wrong, .q = q, .u = u } ) );
}

void dsa()
{
    const auto p = bytes( fixture::dsa_p );
    const auto q = bytes( fixture::dsa_q );
    const auto g = bytes( fixture::dsa_g );
    const auto y = bytes( fixture::dsa_y );
    const DsaPublic key{ .p = p, .q = q, .g = g, .y = y };
    const Digest hashed = hash( HashKind::Sha256, text( "squared" ) );
    const auto r = bytes( fixture::dsa_r );
    auto s = bytes( fixture::dsa_s );
    assert( dsa_verify( key, hashed.bytes(), r, s ) );
    assert( !dsa_verify( key, hash( HashKind::Sha256, text( "round" ) ).bytes(), r, s ) );
    s.back() ^= 1;
    assert( !dsa_verify( key, hashed.bytes(), r, s ) );
    assert( !dsa_verify( key, hashed.bytes(), {}, {} ) );
}

} // namespace

int main()
{
    curves();
    curve25519();
    rsa();
    dsa();
    std::printf( "public_key: all assertions passed\n" );
    return 0;
}
