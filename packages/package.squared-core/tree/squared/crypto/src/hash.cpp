module;

#if defined( __aarch64__ )
#include <arm_neon.h>
#include <asm/hwcap.h>
#include <sys/auxv.h>
#endif

module sq.crypto;

import std;

namespace sq::crypto
{

namespace
{

template<class Word>
Word load_big( const std::uint8_t *at ) noexcept
{
    Word value{ 0 };
    std::memcpy( &value, at, sizeof( Word ) );
    return std::endian::native == std::endian::little ? std::byteswap( value ) : value;
}

std::uint64_t load_little( const std::uint8_t *at ) noexcept
{
    std::uint64_t value = 0;
    std::memcpy( &value, at, sizeof( value ) );
    return std::endian::native == std::endian::little ? value : std::byteswap( value );
}

void sha1_block( std::array<std::uint64_t, 25> &state, const std::uint8_t *data ) noexcept
{
    std::array<std::uint32_t, 80> w{};
    for( std::size_t i = 0; i < 16; ++i ) {
        w[i] = load_big<std::uint32_t>( data + ( 4 * i ) );
    }
    for( std::size_t i = 16; i < 80; ++i ) {
        w[i] = std::rotl( w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1 );
    }
    auto a = static_cast<std::uint32_t>( state[0] );
    auto b = static_cast<std::uint32_t>( state[1] );
    auto c = static_cast<std::uint32_t>( state[2] );
    auto d = static_cast<std::uint32_t>( state[3] );
    auto e = static_cast<std::uint32_t>( state[4] );
    for( std::size_t i = 0; i < 80; ++i ) {
        std::uint32_t f = 0;
        std::uint32_t k = 0;
        if( i < 20 ) {
            f = ( b & c ) | ( ~b & d );
            k = 0x5a827999;
        } else if( i < 40 ) {
            f = b ^ c ^ d;
            k = 0x6ed9eba1;
        } else if( i < 60 ) {
            f = ( b & c ) | ( b & d ) | ( c & d );
            k = 0x8f1bbcdc;
        } else {
            f = b ^ c ^ d;
            k = 0xca62c1d6;
        }
        const std::uint32_t next = std::rotl( a, 5 ) + f + e + k + w[i];
        e = d;
        d = c;
        c = std::rotl( b, 30 );
        b = a;
        a = next;
    }
    const std::array<std::uint32_t, 5> add{ a, b, c, d, e };
    for( std::size_t i = 0; i < 5; ++i ) {
        state[i] = static_cast<std::uint32_t>( state[i] ) + add[i];
        state[i] &= 0xffffffffU;
    }
}

// SHA-2's constants: the first bits of the cube roots of the first primes.
// SHA-256's are the high halves of SHA-512's first 64.
constexpr std::array<std::uint64_t, 80> round_constants{
    0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc,
    0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118,
    0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
    0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694,
    0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
    0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
    0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4,
    0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x06ca6351e003826f, 0x142929670a0e6e70,
    0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
    0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
    0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30,
    0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
    0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8,
    0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
    0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
    0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b,
    0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178,
    0x06f067aa72176fba, 0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
    0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c,
    0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817
};

/** @brief What differs between SHA-256 and SHA-512: the word, the rounds and the turns. */
template<class Word>
struct Sha2;

template<>
struct Sha2<std::uint32_t>
{
        static constexpr std::size_t rounds = 64;
        static constexpr std::array<int, 6> sigma{ 2, 13, 22, 6, 11, 25 };
        static constexpr std::array<int, 6> spread{ 7, 18, 3, 17, 19, 10 };
        static constexpr std::uint32_t constant( std::size_t i ) noexcept
        {
            return static_cast<std::uint32_t>( round_constants[i] >> 32U );
        }
};

template<>
struct Sha2<std::uint64_t>
{
        static constexpr std::size_t rounds = 80;
        static constexpr std::array<int, 6> sigma{ 28, 34, 39, 14, 18, 41 };
        static constexpr std::array<int, 6> spread{ 1, 8, 7, 19, 61, 6 };
        static constexpr std::uint64_t constant( std::size_t i ) noexcept
        {
            return round_constants[i];
        }
};

#if defined( __aarch64__ )

/**
 * @brief SHA-256 by ARMv8's own instructions, five to ten times as fast. A
 * locked key's passphrase is hashed 65 million bytes long: on a phone that
 * is the wait there is.
 */
[[gnu::target( "sha2" )]] void sha256_hardware( std::array<std::uint64_t, 25> &state,
                                                const std::uint8_t *data,
                                                std::size_t count ) noexcept
{
    std::array<std::uint32_t, 64> k{};
    for( std::size_t i = 0; i < 64; ++i ) {
        k[i] = static_cast<std::uint32_t>( round_constants[i] >> 32U );
    }
    std::array<std::uint32_t, 8> v{};
    for( std::size_t i = 0; i < 8; ++i ) {
        v[i] = static_cast<std::uint32_t>( state[i] );
    }
    uint32x4_t abcd = vld1q_u32( v.data() );
    uint32x4_t efgh = vld1q_u32( v.data() + 4 );
    for( ; count > 0; --count, data += 64 ) {
        const uint32x4_t abcd_before = abcd;
        const uint32x4_t efgh_before = efgh;
        std::array<uint32x4_t, 4> w{};
        for( std::size_t i = 0; i < 4; ++i ) {
            w[i] = vreinterpretq_u32_u8( vrev32q_u8( vld1q_u8( data + ( 16 * i ) ) ) );
        }
        for( std::size_t i = 0; i < 16; ++i ) {
            const uint32x4_t now = w[i & 3U];
            if( i < 12 ) { // the words four rounds of four from now
                w[i & 3U] = vsha256su1q_u32( vsha256su0q_u32( now, w[( i + 1 ) & 3U] ),
                                             w[( i + 2 ) & 3U], w[( i + 3 ) & 3U] );
            }
            const uint32x4_t with = vaddq_u32( now, vld1q_u32( k.data() + ( 4 * i ) ) );
            const uint32x4_t next = vsha256hq_u32( abcd, efgh, with );
            efgh = vsha256h2q_u32( efgh, abcd, with );
            abcd = next;
        }
        abcd = vaddq_u32( abcd, abcd_before );
        efgh = vaddq_u32( efgh, efgh_before );
    }
    vst1q_u32( v.data(), abcd );
    vst1q_u32( v.data() + 4, efgh );
    std::ranges::copy( v, state.begin() );
}

bool has_sha256() noexcept
{
    static const bool has = ( ::getauxval( AT_HWCAP ) & HWCAP_SHA2 ) != 0;
    return has;
}

#else

void sha256_hardware( std::array<std::uint64_t, 25> &, const std::uint8_t *, std::size_t ) noexcept
{}

constexpr bool has_sha256() noexcept
{
    return false;
}

#endif

template<class Word>
void sha2_block( std::array<std::uint64_t, 25> &state, const std::uint8_t *data ) noexcept
{
    using S = Sha2<Word>;
    std::array<Word, 16> w{};
    for( std::size_t i = 0; i < 16; ++i ) {
        w[i] = load_big<Word>( data + ( sizeof( Word ) * i ) );
    }
    std::array<Word, 8> v{};
    for( std::size_t i = 0; i < 8; ++i ) {
        v[i] = static_cast<Word>( state[i] );
    }
    auto [a, b, c, d, e, f, g, h] = v;
    for( std::size_t i = 0; i < S::rounds; ++i ) {
        if( i >= 16 ) {
            const Word x = w[( i + 1 ) & 15U];
            const Word y = w[( i + 14 ) & 15U];
            const Word s0 =
                std::rotr( x, S::spread[0] ) ^ std::rotr( x, S::spread[1] ) ^ ( x >> S::spread[2] );
            const Word s1 =
                std::rotr( y, S::spread[3] ) ^ std::rotr( y, S::spread[4] ) ^ ( y >> S::spread[5] );
            w[i & 15U] += s0 + w[( i + 9 ) & 15U] + s1;
        }
        const Word big1 =
            std::rotr( e, S::sigma[3] ) ^ std::rotr( e, S::sigma[4] ) ^ std::rotr( e, S::sigma[5] );
        const Word big0 =
            std::rotr( a, S::sigma[0] ) ^ std::rotr( a, S::sigma[1] ) ^ std::rotr( a, S::sigma[2] );
        const Word t1 = h + big1 + ( ( e & f ) ^ ( ~e & g ) ) + S::constant( i ) + w[i & 15U];
        const Word t2 = big0 + ( ( a & b ) ^ ( a & c ) ^ ( b & c ) );
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    const std::array<Word, 8> add{ a, b, c, d, e, f, g, h };
    for( std::size_t i = 0; i < 8; ++i ) {
        state[i] = static_cast<Word>( v[i] + add[i] );
    }
}

void keccak( std::array<std::uint64_t, 25> &a ) noexcept
{
    static constexpr std::array<std::uint64_t, 24> iota{
        0x0000000000000001, 0x0000000000008082, 0x800000000000808a, 0x8000000080008000,
        0x000000000000808b, 0x0000000080000001, 0x8000000080008081, 0x8000000000008009,
        0x000000000000008a, 0x0000000000000088, 0x0000000080008009, 0x000000008000000a,
        0x000000008000808b, 0x800000000000008b, 0x8000000000008089, 0x8000000000008003,
        0x8000000000008002, 0x8000000000000080, 0x000000000000800a, 0x800000008000000a,
        0x8000000080008081, 0x8000000000008080, 0x0000000080000001, 0x8000000080008008
    };
    static constexpr std::array<int, 24> turn{ 1,  3,  6,  10, 15, 21, 28, 36, 45, 55, 2,  14,
                                               27, 41, 56, 8,  25, 43, 62, 18, 39, 61, 20, 44 };
    static constexpr std::array<std::size_t, 24> lane{
        10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1
    };
    for( const std::uint64_t round : iota ) {
        std::array<std::uint64_t, 5> c{};
        for( std::size_t x = 0; x < 5; ++x ) {
            c[x] = a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20];
        }
        for( std::size_t x = 0; x < 5; ++x ) {
            const std::uint64_t d = c[( x + 4 ) % 5] ^ std::rotl( c[( x + 1 ) % 5], 1 );
            for( std::size_t y = 0; y < 25; y += 5 ) {
                a[x + y] ^= d;
            }
        }
        std::uint64_t moving = a[1];
        for( std::size_t i = 0; i < 24; ++i ) {
            const std::uint64_t next = a[lane[i]];
            a[lane[i]] = std::rotl( moving, turn[i] );
            moving = next;
        }
        for( std::size_t y = 0; y < 25; y += 5 ) {
            const std::array<std::uint64_t, 5> row{ a[y], a[y + 1], a[y + 2], a[y + 3], a[y + 4] };
            for( std::size_t x = 0; x < 5; ++x ) {
                a[y + x] = row[x] ^ ( ~row[( x + 1 ) % 5] & row[( x + 2 ) % 5] );
            }
        }
        a[0] ^= round;
    }
}

constexpr bool is_sha3( HashKind kind ) noexcept
{
    return kind == HashKind::Sha3_256 || kind == HashKind::Sha3_512;
}

} // namespace

Hash::Hash( HashKind kind ) noexcept
    : kind_( kind )
{
    switch( kind ) {
        case HashKind::Sha1:
            state_ = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };
            break;
        case HashKind::Sha224:
            state_ = { 0xc1059ed8, 0x367cd507, 0x3070dd17, 0xf70e5939,
                       0xffc00b31, 0x68581511, 0x64f98fa7, 0xbefa4fa4 };
            break;
        case HashKind::Sha256:
            state_ = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                       0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
            break;
        case HashKind::Sha384:
            state_ = { 0xcbbb9d5dc1059ed8, 0x629a292a367cd507, 0x9159015a3070dd17,
                       0x152fecd8f70e5939, 0x67332667ffc00b31, 0x8eb44a8768581511,
                       0xdb0c2e0d64f98fa7, 0x47b5481dbefa4fa4 };
            break;
        case HashKind::Sha512:
            state_ = { 0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b,
                       0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f,
                       0x1f83d9abfb41bd6b, 0x5be0cd19137e2179 };
            break;
        case HashKind::Sha3_256:
        case HashKind::Sha3_512:
            break;
    }
}

void Hash::blocks( const std::uint8_t *data, std::size_t count ) noexcept
{
    const std::size_t size = hash_block( kind_ );
    if( ( kind_ == HashKind::Sha256 || kind_ == HashKind::Sha224 ) && has_sha256() ) {
        sha256_hardware( state_, data, count );
        return;
    }
    for( ; count > 0; --count, data += size ) {
        switch( kind_ ) {
            case HashKind::Sha1:
                sha1_block( state_, data );
                break;
            case HashKind::Sha224:
            case HashKind::Sha256:
                sha2_block<std::uint32_t>( state_, data );
                break;
            case HashKind::Sha384:
            case HashKind::Sha512:
                sha2_block<std::uint64_t>( state_, data );
                break;
            case HashKind::Sha3_256:
            case HashKind::Sha3_512:
                for( std::size_t i = 0; i < size / 8; ++i ) {
                    state_[i] ^= load_little( data + ( 8 * i ) );
                }
                keccak( state_ );
                break;
        }
    }
}

void Hash::update( Bytes bytes ) noexcept
{
    const std::size_t block = hash_block( kind_ );
    total_ += bytes.size();
    if( held_size_ != 0 ) {
        const std::size_t taken = std::min( bytes.size(), block - held_size_ );
        std::ranges::copy( bytes.first( taken ), held_.begin() + held_size_ );
        held_size_ = static_cast<std::uint8_t>( held_size_ + taken );
        bytes = bytes.subspan( taken );
        if( held_size_ < block ) {
            return;
        }
        blocks( held_.data(), 1 );
        held_size_ = 0;
    }
    const std::size_t whole = bytes.size() / block;
    if( whole != 0 ) {
        blocks( bytes.data(), whole );
        bytes = bytes.subspan( whole * block );
    }
    std::ranges::copy( bytes, held_.begin() );
    held_size_ = static_cast<std::uint8_t>( bytes.size() );
}

void Hash::update_number( std::uint64_t value, std::size_t size ) noexcept
{
    for( std::size_t i = size; i > 0; --i ) {
        update( static_cast<std::uint8_t>( value >> ( 8 * ( i - 1 ) ) ) );
    }
}

Digest Hash::finish() noexcept
{
    const std::size_t block = hash_block( kind_ );
    const std::uint64_t bits = total_ * 8;
    std::fill( held_.begin() + held_size_, held_.end(), std::uint8_t{ 0 } );
    if( is_sha3( kind_ ) ) {
        held_[held_size_] = 0x06;
        held_[block - 1] = static_cast<std::uint8_t>( held_[block - 1] | 0x80U );
    } else {
        // The length takes 8 bytes (SHA-512: 16, whose high half is zero here).
        held_[held_size_] = 0x80;
        if( held_size_ + 1U > block - ( block / 8 ) ) {
            blocks( held_.data(), 1 );
            held_.fill( 0 );
        }
        for( std::size_t i = 0; i < 8; ++i ) {
            held_[block - 1 - i] = static_cast<std::uint8_t>( bits >> ( 8 * i ) );
        }
    }
    blocks( held_.data(), 1 );

    Digest out;
    out.size = hash_size( kind_ );
    const std::size_t word = block == 64 ? 4 : 8;
    for( std::size_t i = 0; i < out.size; ++i ) {
        const std::size_t turn = is_sha3( kind_ ) ? i % 8 : word - 1 - ( i % word );
        out.store[i] = static_cast<std::uint8_t>( state_[i / word] >> ( 8 * turn ) );
    }
    return out;
}

Digest hash( HashKind kind, Bytes bytes ) noexcept
{
    Hash h( kind );
    h.update( bytes );
    return h.finish();
}

Hmac::Hmac( HashKind kind, Bytes key ) noexcept
    : inner_( kind )
    , outer_( kind )
{
    std::array<std::uint8_t, max_hash_block> pad{};
    const std::size_t block = hash_block( kind );
    if( key.size() > block ) {
        const Digest shorter = hash( kind, key );
        std::ranges::copy( shorter.bytes(), pad.begin() );
    } else {
        std::ranges::copy( key, pad.begin() );
    }
    for( std::uint8_t &b : pad ) {
        b ^= 0x36U;
    }
    inner_.update( Bytes( pad ).first( block ) );
    for( std::uint8_t &b : pad ) {
        b ^= 0x36U ^ 0x5cU;
    }
    outer_.update( Bytes( pad ).first( block ) );
    wipe( pad );
}

Digest Hmac::finish() noexcept
{
    const Digest inner = inner_.finish();
    outer_.update( inner.bytes() );
    return outer_.finish();
}

} // namespace sq::crypto
