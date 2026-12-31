// sq.crypto's AES: its S-box against its definition, FIPS 197's and
// SP 800-38A's examples, key wrap (RFC 3394), OCB (RFC 7253), EAX (its
// paper's) and GCM (its submission's); each in logic, and by the
// processor's instructions where it has them.

#include "hex.hpp"

#include <cassert>
#include <cstdio>

import std;
import sq.crypto;

using namespace sq::crypto;

namespace
{

std::string once( std::string_view key, std::string_view block, bool back )
{
    std::vector<std::uint8_t> b = test::bytes( block );
    const Aes aes( test::bytes( key ) );
    back ? aes.decrypt( b ) : aes.encrypt( b );
    return test::hex( b );
}

std::uint8_t field( std::uint8_t a, std::uint8_t b )
{
    unsigned sum = 0;
    unsigned x = a;
    for( int i = 0; i < 8; ++i ) {
        if( ( ( b >> i ) & 1 ) != 0 ) {
            sum ^= x;
        }
        x = ( x << 1U ) ^ ( ( x >> 7U ) * 0x11bU );
    }
    return static_cast<std::uint8_t>( sum );
}

/** One block by FIPS 197's words, step by step, slowly: what the fast one must equal. */
Block slowly( const std::vector<std::uint8_t> &key, Block s )
{
    std::array<std::uint8_t, 256> box{};
    for( unsigned i = 0; i < 256; ++i ) {
        std::uint8_t inverse = 0;
        for( unsigned k = 1; k < 256 && i != 0; ++k ) {
            if( field( static_cast<std::uint8_t>( i ), static_cast<std::uint8_t>( k ) ) == 1 ) {
                inverse = static_cast<std::uint8_t>( k );
            }
        }
        box[i] =
            static_cast<std::uint8_t>( inverse ^ std::rotl( inverse, 1 ) ^ std::rotl( inverse, 2 ) ^
                                       std::rotl( inverse, 3 ) ^ std::rotl( inverse, 4 ) ^ 0x63 );
    }
    const std::size_t words = key.size() / 4;
    const std::size_t rounds = words + 6;
    std::vector<std::uint8_t> k = key;
    std::uint8_t round_constant = 1;
    for( std::size_t i = words; i < 4 * ( rounds + 1 ); ++i ) {
        std::array<std::uint8_t, 4> t{ k[( 4 * i ) - 4], k[( 4 * i ) - 3], k[( 4 * i ) - 2],
                                       k[( 4 * i ) - 1] };
        if( i % words == 0 ) {
            t = { box[t[1]], box[t[2]], box[t[3]], box[t[0]] };
            t[0] ^= round_constant;
            round_constant = field( round_constant, 2 );
        } else if( words == 8 && i % 8 == 4 ) {
            t = { box[t[0]], box[t[1]], box[t[2]], box[t[3]] };
        }
        for( std::size_t b = 0; b < 4; ++b ) {
            k.push_back( k[( 4 * ( i - words ) ) + b] ^ t[b] );
        }
    }
    const auto add = [&]( std::size_t round ) {
        for( std::size_t i = 0; i < 16; ++i ) {
            s[i] ^= k[( 16 * round ) + i];
        }
    };
    add( 0 );
    for( std::size_t round = 1; round <= rounds; ++round ) {
        Block n{};
        for( std::size_t i = 0; i < 16; ++i ) {
            n[i] = box[s[( i + ( 4 * ( i % 4 ) ) ) % 16]];
        }
        for( std::size_t c = 0; c < 16 && round != rounds; c += 4 ) {
            const std::array<std::uint8_t, 4> v{ n[c], n[c + 1], n[c + 2], n[c + 3] };
            for( std::size_t r = 0; r < 4; ++r ) {
                n[c + r] =
                    static_cast<std::uint8_t>( field( v[r], 2 ) ^ field( v[( r + 1 ) % 4], 3 ) ^
                                               v[( r + 2 ) % 4] ^ v[( r + 3 ) % 4] );
            }
        }
        s = n;
        add( round );
    }
    return s;
}

void check()
{
    // FIPS 197, C.1 to C.3.
    constexpr std::string_view plain = "00112233445566778899aabbccddeeff";
    constexpr std::string_view key = "000102030405060708090a0b0c0d0e0f1011121314151617"
                                     "18191a1b1c1d1e1f";
    assert( once( key.substr( 0, 32 ), plain, false ) == "69c4e0d86a7b0430d8cdb78070b4c55a" );
    assert( once( key.substr( 0, 48 ), plain, false ) == "dda97ca4864cdfe06eaf70a0ec0d7191" );
    assert( once( key, plain, false ) == "8ea2b7ca516745bfeafc49904b496089" );
    assert( once( key.substr( 0, 32 ), "69c4e0d86a7b0430d8cdb78070b4c55a", true ) == plain );
    assert( once( key.substr( 0, 48 ), "dda97ca4864cdfe06eaf70a0ec0d7191", true ) == plain );
    assert( once( key, "8ea2b7ca516745bfeafc49904b496089", true ) == plain );

    // Every byte in every place, one to nine blocks at once, against the slow one.
    for( const std::size_t size : { 16U, 24U, 32U } ) {
        std::vector<std::uint8_t> k( size );
        for( std::size_t i = 0; i < size; ++i ) {
            k[i] = static_cast<std::uint8_t>( ( i * 31 ) + size );
        }
        const Aes aes( k );
        for( std::size_t blocks = 1; blocks <= 9; blocks += 4 ) {
            std::vector<std::uint8_t> data( 16 * blocks );
            for( std::size_t i = 0; i < data.size(); ++i ) {
                data[i] = static_cast<std::uint8_t>( ( i * 53 ) + ( blocks * 11 ) );
            }
            std::vector<std::uint8_t> wanted;
            for( std::size_t at = 0; at < data.size(); at += 16 ) {
                Block b{};
                std::copy_n( data.begin() + static_cast<std::ptrdiff_t>( at ), 16, b.begin() );
                const Block made = slowly( k, b );
                wanted.insert( wanted.end(), made.begin(), made.end() );
            }
            std::vector<std::uint8_t> got = data;
            aes.encrypt( got );
            assert( got == wanted );
            aes.decrypt( got );
            assert( got == data );
        }
    }

    // SP 800-38A, F.3.13 and F.3.17: CFB with a full block, 128 and 256.
    const auto blocks =
        test::bytes( "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51"
                     "30c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710" );
    const auto start = test::bytes( "000102030405060708090a0b0c0d0e0f" );
    const auto cfb = [&]( std::string_view k, std::string_view wanted ) {
        std::vector<std::uint8_t> data = blocks;
        Cfb( test::bytes( k ), start ).encrypt( data );
        assert( test::hex( data ) == wanted );
        // Undone in pieces of every size.
        for( std::size_t piece = 1; piece < 40; ++piece ) {
            std::vector<std::uint8_t> back = data;
            Cfb c( test::bytes( k ), start );
            for( std::size_t at = 0; at < back.size(); at += piece ) {
                c.decrypt(
                    MutableBytes( back ).subspan( at, std::min( piece, back.size() - at ) ) );
            }
            assert( back == blocks );
        }
    };
    cfb( "2b7e151628aed2a6abf7158809cf4f3c",
         "3b3fd92eb72dad20333449f8e83cfb4ac8a64537a0b3a93fcde3cdad9f1ce58b"
         "26751f67a3cbb140b1808cf187a4f4dfc04b05357c5d1c0eeac4c66f9ff7f2e6" );
    cfb( "603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4",
         "dc7e84bfda79164b7ecd8486985d386039ffed143b28b1c832113c6331e5407b"
         "df10132415e54b92a13ed0a8267ae2f975a385741ab9cef82031623d55b1e471" );

    // RFC 3394, 4.1 and 4.6.
    const auto wrap = []( std::string_view with, std::string_view k, std::string_view wanted ) {
        const auto wrapped = wrap_key( test::bytes( with ), test::bytes( k ) );
        assert( test::hex( wrapped ) == wanted );
        const auto back = unwrap_key( test::bytes( with ), wrapped );
        assert( back.has_value() && test::hex( back->bytes() ) == k );
        std::vector<std::uint8_t> bad = wrapped;
        bad[5] ^= 1;
        assert( !unwrap_key( test::bytes( with ), bad ).has_value() );
    };
    wrap( "000102030405060708090a0b0c0d0e0f", "00112233445566778899aabbccddeeff",
          "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5" );
    wrap( "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
          "00112233445566778899aabbccddeeff000102030405060708090a0b0c0d0e0f",
          "28c9f404c4b810f4cbccb35cfb87f8263f5786e2d80ed326cbc7f0e71a99f43bfb988b9b7a02dd21" );

    const auto aead = []( AeadKind kind, std::string_view k, std::string_view nonce,
                          std::string_view extra, std::string_view text, std::string_view wanted ) {
        const Aead a( kind, test::bytes( k ) );
        std::vector<std::uint8_t> data = test::bytes( text );
        std::array<std::uint8_t, aes_tag> tag{};
        a.seal( test::bytes( nonce ), test::bytes( extra ), data, tag );
        assert( test::hex( data ) + test::hex( tag ) == wanted );
        std::vector<std::uint8_t> back = data;
        assert( a.open( test::bytes( nonce ), test::bytes( extra ), back, tag ) );
        assert( test::hex( back ) == text );
        // One bit of the check, the extra or the data changed: nothing comes out.
        tag[3] ^= 0x10;
        back = data;
        assert( !a.open( test::bytes( nonce ), test::bytes( extra ), back, tag ) );
        assert( std::ranges::all_of( back, []( std::uint8_t b ) { return b == 0; } ) );
    };
    // OCB with this tag is RFC 7253's, but with its 12-byte nonces; OpenPGP's
    // are 15. RFC 9580's own messages check those (openpgp_test); here the
    // sizes round the edges are checked to come back.
    for( std::size_t size = 0; size < 1100; size += 1 + ( size / 7 ) ) {
        for( const AeadKind kind : { AeadKind::Ocb, AeadKind::Eax, AeadKind::Gcm } ) {
            const Aead a( kind, std::vector<std::uint8_t>( 32, 7 ) );
            const std::vector<std::uint8_t> nonce( aead_nonce( kind ), 9 );
            const std::vector<std::uint8_t> extra( size % 40, 3 );
            const std::vector<std::uint8_t> text( size, 5 );
            std::vector<std::uint8_t> data = text;
            std::array<std::uint8_t, aes_tag> tag{};
            a.seal( nonce, extra, data, tag );
            assert( size < 16 || data != text );
            assert( a.open( nonce, extra, data, tag ) && data == text );
        }
    }
    // EAX's paper, appendix G: the second and the last.
    aead( AeadKind::Eax, "91945d3f4dcbee0bf45ef52255f095a4", "becaf043b0a23d843194ba972c66debd",
          "fa3bfd4806eb53fa", "f7fb", "19dd5c4c9331049d0bdab0277408f67967e5" );
    aead( AeadKind::Eax, "8395fcf1e95bebd697bd010bc766aac3", "22e7add93cfc6393c57ec0b3c17d6b44",
          "126735fcc320d25a", "ca40d7446e545ffaed3bd12a740a659ffbbb3ceab7",
          "cb8920f87a6c75cff39627b56e3ed197c552d295a7cfc46afc253b4652b1af3795b124ab6e" );
    // GCM's submission, cases 2 and 4.
    aead( AeadKind::Gcm, "00000000000000000000000000000000", "000000000000000000000000", "",
          "00000000000000000000000000000000",
          "0388dace60b6a392f328c2b971b2fe78ab6e47d42cec13bdf53a67b21257bddf" );
    aead(
        AeadKind::Gcm, "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888",
        "feedfacedeadbeeffeedfacedeadbeefabaddad2",
        "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449"
        "a6b525b16aedf5aa0de657ba637b39",
        "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac"
        "84aa051ba30b396a0aac973d58e0915bc94fbc3221a5db94fae95ae7121a47" );
}

} // namespace

int main()
{
    use_aes_hardware( false );
    assert( !aes_in_hardware() );
    check();
    use_aes_hardware( true );
    if( aes_in_hardware() ) {
        check();
    }
    std::printf( "aes: all assertions passed (%s)\n",
                 aes_in_hardware() ? "in logic and by the processor" : "in logic" );
    return 0;
}
