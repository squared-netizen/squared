module;

#include <cassert>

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

/// Four blocks: byte b of block k is bit-plane-ready at word (4k + b) / 8.
using Planes = std::array<std::uint64_t, 8>;
constexpr std::size_t planes_size = 64;

/** @brief Bits of eight words turned over their diagonal, so word i holds every byte's bit i. */
void turn( Planes &q ) noexcept
{
    const auto swap = []( std::uint64_t &a, std::uint64_t &b, std::uint64_t mask, int by ) {
        const std::uint64_t t = ( ( a >> by ) ^ b ) & mask;
        b ^= t;
        a ^= t << by;
    };
    for( std::size_t i = 0; i < 8; i += 2 ) {
        swap( q[i], q[i + 1], 0x5555555555555555, 1 );
    }
    for( const std::size_t i : { 0U, 1U, 4U, 5U } ) {
        swap( q[i], q[i + 2], 0x3333333333333333, 2 );
    }
    for( std::size_t i = 0; i < 4; ++i ) {
        swap( q[i], q[i + 4], 0x0f0f0f0f0f0f0f0f, 4 );
    }
}

/**
 * @brief AES's S-box on 64 bytes, as planes: the circuit of Boyar and
 * Peralta, "A small depth-16 circuit for the AES S-box" (2012), with their
 * names. Checked against the S-box worked out from its definition
 * (crypto/test/aes_test.cpp).
 */
void sbox_planes( Planes &q ) noexcept
{
    const std::uint64_t x0 = q[7];
    const std::uint64_t x1 = q[6];
    const std::uint64_t x2 = q[5];
    const std::uint64_t x3 = q[4];
    const std::uint64_t x4 = q[3];
    const std::uint64_t x5 = q[2];
    const std::uint64_t x6 = q[1];
    const std::uint64_t x7 = q[0];

    const std::uint64_t y14 = x3 ^ x5;
    const std::uint64_t y13 = x0 ^ x6;
    const std::uint64_t y9 = x0 ^ x3;
    const std::uint64_t y8 = x0 ^ x5;
    const std::uint64_t t0 = x1 ^ x2;
    const std::uint64_t y1 = t0 ^ x7;
    const std::uint64_t y4 = y1 ^ x3;
    const std::uint64_t y12 = y13 ^ y14;
    const std::uint64_t y2 = y1 ^ x0;
    const std::uint64_t y5 = y1 ^ x6;
    const std::uint64_t y3 = y5 ^ y8;
    const std::uint64_t t1 = x4 ^ y12;
    const std::uint64_t y15 = t1 ^ x5;
    const std::uint64_t y20 = t1 ^ x1;
    const std::uint64_t y6 = y15 ^ x7;
    const std::uint64_t y10 = y15 ^ t0;
    const std::uint64_t y11 = y20 ^ y9;
    const std::uint64_t y7 = x7 ^ y11;
    const std::uint64_t y17 = y10 ^ y11;
    const std::uint64_t y19 = y10 ^ y8;
    const std::uint64_t y16 = t0 ^ y11;
    const std::uint64_t y21 = y13 ^ y16;
    const std::uint64_t y18 = x0 ^ y16;

    const std::uint64_t t2 = y12 & y15;
    const std::uint64_t t4 = ( y3 & y6 ) ^ t2;
    const std::uint64_t t6 = ( y4 & x7 ) ^ t2;
    const std::uint64_t t7 = y13 & y16;
    const std::uint64_t t9 = ( y5 & y1 ) ^ t7;
    const std::uint64_t t11 = ( y2 & y7 ) ^ t7;
    const std::uint64_t t12 = y9 & y11;
    const std::uint64_t t14 = ( y14 & y17 ) ^ t12;
    const std::uint64_t t16 = ( y8 & y10 ) ^ t12;
    const std::uint64_t t21 = t4 ^ t14 ^ y20;
    const std::uint64_t t22 = t6 ^ t16 ^ y19;
    const std::uint64_t t23 = t9 ^ t14 ^ y21;
    const std::uint64_t t24 = t11 ^ t16 ^ y18;

    const std::uint64_t t25 = t21 ^ t22;
    const std::uint64_t t26 = t21 & t23;
    const std::uint64_t t27 = t24 ^ t26;
    const std::uint64_t t29 = ( t25 & t27 ) ^ t22;
    const std::uint64_t t30 = t23 ^ t24;
    const std::uint64_t t31 = t22 ^ t26;
    const std::uint64_t t33 = ( t31 & t30 ) ^ t24;
    const std::uint64_t t34 = t23 ^ t33;
    const std::uint64_t t35 = t27 ^ t33;
    const std::uint64_t t36 = t24 & t35;
    const std::uint64_t t37 = t36 ^ t34;
    const std::uint64_t t38 = t27 ^ t36;
    const std::uint64_t t40 = t25 ^ ( t29 & t38 );
    const std::uint64_t t41 = t40 ^ t37;
    const std::uint64_t t42 = t29 ^ t33;
    const std::uint64_t t43 = t29 ^ t40;
    const std::uint64_t t44 = t33 ^ t37;
    const std::uint64_t t45 = t42 ^ t41;

    const std::uint64_t z0 = t44 & y15;
    const std::uint64_t z1 = t37 & y6;
    const std::uint64_t z2 = t33 & x7;
    const std::uint64_t z3 = t43 & y16;
    const std::uint64_t z4 = t40 & y1;
    const std::uint64_t z5 = t29 & y7;
    const std::uint64_t z6 = t42 & y11;
    const std::uint64_t z7 = t45 & y17;
    const std::uint64_t z8 = t41 & y10;
    const std::uint64_t z9 = t44 & y12;
    const std::uint64_t z10 = t37 & y3;
    const std::uint64_t z11 = t33 & y4;
    const std::uint64_t z12 = t43 & y13;
    const std::uint64_t z13 = t40 & y5;
    const std::uint64_t z14 = t29 & y2;
    const std::uint64_t z15 = t42 & y9;
    const std::uint64_t z16 = t45 & y14;
    const std::uint64_t z17 = t41 & y8;

    const std::uint64_t t46 = z15 ^ z16;
    const std::uint64_t t47 = z10 ^ z11;
    const std::uint64_t t48 = z5 ^ z13;
    const std::uint64_t t49 = z9 ^ z10;
    const std::uint64_t t50 = z2 ^ z12;
    const std::uint64_t t51 = z2 ^ z5;
    const std::uint64_t t52 = z7 ^ z8;
    const std::uint64_t t53 = z0 ^ z3;
    const std::uint64_t t54 = z6 ^ z7;
    const std::uint64_t t55 = z16 ^ z17;
    const std::uint64_t t56 = z12 ^ t48;
    const std::uint64_t t57 = t50 ^ t53;
    const std::uint64_t t58 = z4 ^ t46;
    const std::uint64_t t59 = z3 ^ t54;
    const std::uint64_t t60 = t46 ^ t57;
    const std::uint64_t t61 = z14 ^ t57;
    const std::uint64_t t62 = t52 ^ t58;
    const std::uint64_t t63 = t49 ^ t58;
    const std::uint64_t t64 = z4 ^ t59;
    const std::uint64_t t65 = t61 ^ t62;
    const std::uint64_t t66 = z1 ^ t63;
    const std::uint64_t t67 = t64 ^ t65;

    const std::uint64_t s3 = t53 ^ t66;
    q[7] = t59 ^ t63;
    q[6] = t64 ^ ~s3;
    q[5] = t55 ^ ~t67;
    q[4] = s3;
    q[3] = t51 ^ t66;
    q[2] = t47 ^ t65;
    q[1] = t56 ^ ~t62;
    q[0] = t48 ^ ~t60;
}

/** @brief The S-box's affine step undone, on planes: bit i takes i+2, i+5 and i+7, then 0x05. */
void affine_back( Planes &q ) noexcept
{
    const Planes from = q;
    for( std::size_t i = 0; i < 8; ++i ) {
        q[i] = from[( i + 2 ) % 8] ^ from[( i + 5 ) % 8] ^ from[( i + 7 ) % 8];
    }
    q[0] = ~q[0];
    q[2] = ~q[2];
}

/** @brief The S-box on up to 64 bytes. */
void substitute( std::uint8_t *bytes, std::size_t size, bool back ) noexcept
{
    Planes q{};
    std::memcpy( q.data(), bytes, size );
    turn( q );
    // Undone: the S-box is the affine step after the inverse in the field,
    // so the affine step undone either side of it leaves the inverse box.
    if( back ) {
        affine_back( q );
    }
    sbox_planes( q );
    if( back ) {
        affine_back( q );
    }
    turn( q );
    std::memcpy( bytes, q.data(), size );
}

std::uint8_t twice( std::uint8_t b ) noexcept
{
    return static_cast<std::uint8_t>( ( unsigned{ b } << 1U ) ^ ( ( b >> 7U ) * 0x1bU ) );
}

/** @brief `twice` on each byte of a word. */
std::uint64_t twice_each( std::uint64_t w ) noexcept
{
    const std::uint64_t high = ( w >> 7U ) & 0x0101010101010101;
    return ( ( w & 0x7f7f7f7f7f7f7f7f ) << 1U ) ^ ( high * 0x1b );
}

/** @brief Each four bytes of a word turned by `by` bytes. */
std::uint64_t turn_columns( std::uint64_t w, unsigned by ) noexcept
{
    const unsigned bits = 8 * by;
    const std::uint64_t low = ( std::uint64_t{ 0xffffffff } >> bits ) * 0x0000000100000001;
    return ( ( w >> bits ) & low ) | ( ( w << ( 32 - bits ) ) & ~low );
}

void mix( std::uint8_t *bytes, std::size_t size, bool back ) noexcept
{
    for( std::size_t at = 0; at < size; at += 8 ) {
        std::uint64_t w = 0;
        std::memcpy( &w, bytes + at, 8 );
        if( back ) {
            // The inverse is the step itself after a smaller one: 4 (a + a2).
            const std::uint64_t four = twice_each( twice_each( w ^ turn_columns( w, 2 ) ) );
            w ^= four;
        }
        const std::uint64_t next = turn_columns( w, 1 );
        w = twice_each( w ^ next ) ^ next ^ turn_columns( w ^ next, 2 );
        std::memcpy( bytes + at, &w, 8 );
    }
}

void shift_rows( std::uint8_t *block, bool back ) noexcept
{
    Block from{};
    std::memcpy( from.data(), block, aes_block );
    for( std::size_t i = 0; i < aes_block; ++i ) {
        const std::size_t column = back ? 16 - ( 4 * ( i % 4 ) ) : 4 * ( i % 4 );
        block[i] = from[( i + column ) % aes_block];
    }
}

void add_key( std::uint8_t *blocks, std::size_t size, const Block &key ) noexcept
{
    for( std::size_t at = 0; at < size; ++at ) {
        blocks[at] ^= key[at % aes_block];
    }
}

/** @brief One to four blocks through AES, in logic. */
void logic( std::uint8_t *blocks, std::size_t size, std::span<const Block> keys,
            bool back ) noexcept
{
    const std::size_t rounds = keys.size() - 1;
    add_key( blocks, size, keys[back ? rounds : 0] );
    for( std::size_t round = 1; round <= rounds; ++round ) {
        if( back ) {
            for( std::size_t at = 0; at < size; at += aes_block ) {
                shift_rows( blocks + at, true );
            }
            substitute( blocks, size, true );
            add_key( blocks, size, keys[rounds - round] );
            if( round != rounds ) {
                mix( blocks, size, true );
            }
        } else {
            substitute( blocks, size, false );
            for( std::size_t at = 0; at < size; at += aes_block ) {
                shift_rows( blocks + at, false );
            }
            if( round != rounds ) {
                mix( blocks, size, false );
            }
            add_key( blocks, size, keys[round] );
        }
    }
}

#if defined( __aarch64__ )

/** @brief Whole blocks by ARMv8's own instructions, four abreast where there are four. */
[[gnu::target( "aes" )]] void hardware( std::uint8_t *blocks, std::size_t size,
                                        std::span<const Block> keys, bool back ) noexcept
{
    const std::size_t rounds = keys.size() - 1;
    std::array<uint8x16_t, 15> k{};
    for( std::size_t i = 0; i <= rounds; ++i ) {
        k[i] = vld1q_u8( keys[back ? rounds - i : i].data() );
        if( back && i != 0 && i != rounds ) {
            k[i] = vaesimcq_u8( k[i] );
        }
    }
    const auto round = [&]( uint8x16_t s, std::size_t i ) __attribute__( ( target( "aes" ) ) ) {
        return back ? vaesimcq_u8( vaesdq_u8( s, k[i] ) ) : vaesmcq_u8( vaeseq_u8( s, k[i] ) );
    };
    const auto last = [&]( uint8x16_t s ) __attribute__( ( target( "aes" ) ) ) {
        return veorq_u8( back ? vaesdq_u8( s, k[rounds - 1] ) : vaeseq_u8( s, k[rounds - 1] ),
                         k[rounds] );
    };
    std::size_t at = 0;
    for( ; at + 64 <= size; at += 64 ) {
        std::array<uint8x16_t, 4> s{ vld1q_u8( blocks + at ), vld1q_u8( blocks + at + 16 ),
                                     vld1q_u8( blocks + at + 32 ), vld1q_u8( blocks + at + 48 ) };
        for( std::size_t i = 0; i + 1 < rounds; ++i ) {
            for( uint8x16_t &one : s ) {
                one = round( one, i );
            }
        }
        for( std::size_t b = 0; b < 4; ++b ) {
            vst1q_u8( blocks + at + ( 16 * b ), last( s[b] ) );
        }
    }
    for( ; at < size; at += 16 ) {
        uint8x16_t s = vld1q_u8( blocks + at );
        for( std::size_t i = 0; i + 1 < rounds; ++i ) {
            s = round( s, i );
        }
        vst1q_u8( blocks + at, last( s ) );
    }
}

bool has_hardware() noexcept
{
    return ( ::getauxval( AT_HWCAP ) & HWCAP_AES ) != 0;
}

#else

void hardware( std::uint8_t *, std::size_t, std::span<const Block>, bool ) noexcept
{}

bool has_hardware() noexcept
{
    return false;
}

#endif

/// 0 not looked yet, 1 the instructions, 2 the logic.
std::atomic<std::uint8_t> way{ 0 };

void run_blocks( std::uint8_t *blocks, std::size_t size, std::span<const Block> keys,
                 bool back ) noexcept
{
    if( aes_in_hardware() ) {
        hardware( blocks, size, keys, back );
        return;
    }
    for( std::size_t at = 0; at < size; at += planes_size ) {
        logic( blocks + at, std::min( planes_size, size - at ), keys, back );
    }
}

void add( Block &to, const Block &from ) noexcept
{
    for( std::size_t i = 0; i < aes_block; ++i ) {
        to[i] ^= from[i];
    }
}

/** @brief A block doubled in GF(2^128), its first byte the highest (OCB's and CMAC's). */
Block doubled( const Block &b ) noexcept
{
    Block out{};
    for( std::size_t i = 0; i < aes_block; ++i ) {
        const unsigned next = i + 1 < aes_block ? b[i + 1] >> 7U : 0U;
        out[i] = static_cast<std::uint8_t>( ( unsigned{ b[i] } << 1U ) | next );
    }
    out[aes_block - 1] ^= static_cast<std::uint8_t>( ( b[0] >> 7U ) * 0x87U );
    return out;
}

/// How much OCB, EAX and GCM take at once.
constexpr std::size_t stride = 512;

/** @brief OCB3's hash of what is checked but not hidden (RFC 7253, HASH). */
Block ocb_hash( const Aes &aes, const Block &star, Bytes extra ) noexcept
{
    const Block dollar = doubled( star );
    Block offset{};
    Block sum{};
    for( std::uint64_t i = 1; extra.size() >= aes_block; ++i ) {
        Block step = doubled( dollar );
        for( int twos = std::countr_zero( i ); twos > 0; --twos ) {
            step = doubled( step );
        }
        add( offset, step );
        Block block = offset;
        for( std::size_t b = 0; b < aes_block; ++b ) {
            block[b] ^= extra[b];
        }
        aes.encrypt( block );
        add( sum, block );
        extra = extra.subspan( aes_block );
    }
    if( !extra.empty() ) {
        add( offset, star );
        Block block = offset;
        for( std::size_t b = 0; b < extra.size(); ++b ) {
            block[b] ^= extra[b];
        }
        block[extra.size()] ^= 0x80;
        aes.encrypt( block );
        add( sum, block );
    }
    return sum;
}

/** @brief OCB3 (RFC 7253) with a 16-byte tag and a 15-byte nonce. */
void ocb( const Aes &aes, const Block &star, bool sealing, Bytes nonce, Bytes extra,
          MutableBytes data, Block &tag ) noexcept
{
    // The nonce, a one before it, its last 6 bits taken out to turn the stretch.
    Block top{};
    top[aes_block - nonce.size() - 1] = 1;
    std::ranges::copy( nonce, top.end() - static_cast<std::ptrdiff_t>( nonce.size() ) );
    const unsigned bottom = top[15] & 63U;
    top[15] &= 0xc0;
    aes.encrypt( top );
    std::array<std::uint8_t, 25> stretch{};
    std::ranges::copy( top, stretch.begin() );
    for( std::size_t i = 0; i < 8; ++i ) {
        stretch[16 + i] = top[i] ^ top[i + 1];
    }
    Block offset{};
    for( std::size_t i = 0; i < aes_block; ++i ) {
        const std::size_t from = i + ( bottom / 8 );
        const unsigned pair = ( unsigned{ stretch[from] } << 8U ) | stretch[from + 1];
        offset[i] = static_cast<std::uint8_t>( pair >> ( 8U - ( bottom % 8 ) ) );
    }

    const Block dollar = doubled( star );
    std::array<Block, 60> steps{}; // L_0 and on, made as they are first asked for
    std::size_t made = 0;
    Block sum{};
    std::uint64_t count = 0;
    while( data.size() >= aes_block ) {
        const std::size_t size = std::min( stride, data.size() / aes_block * aes_block );
        std::array<Block, stride / aes_block> offsets{};
        const MutableBytes part = data.first( size );
        for( std::size_t at = 0; at < size; at += aes_block ) {
            const auto step = static_cast<std::size_t>( std::countr_zero( ++count ) );
            for( ; made <= step; ++made ) {
                steps[made] = doubled( made == 0 ? dollar : steps[made - 1] );
            }
            add( offset, steps[step] );
            offsets[at / aes_block] = offset;
            for( std::size_t b = 0; b < aes_block; ++b ) {
                if( sealing ) {
                    sum[b] ^= part[at + b];
                }
                part[at + b] ^= offset[b];
            }
        }
        if( sealing ) {
            aes.encrypt( part );
        } else {
            aes.decrypt( part );
        }
        for( std::size_t at = 0; at < size; ++at ) {
            part[at] ^= offsets[at / aes_block][at % aes_block];
            if( !sealing ) {
                sum[at % aes_block] ^= part[at];
            }
        }
        data = data.subspan( size );
    }
    if( !data.empty() ) {
        add( offset, star );
        Block pad = offset;
        aes.encrypt( pad );
        for( std::size_t b = 0; b < data.size(); ++b ) {
            const std::uint8_t before = data[b];
            data[b] ^= pad[b];
            sum[b] ^= sealing ? before : data[b];
        }
        sum[data.size()] ^= 0x80;
    }
    tag = sum;
    add( tag, offset );
    add( tag, dollar );
    aes.encrypt( tag );
    add( tag, ocb_hash( aes, star, extra ) );
}

/** @brief CMAC (SP 800-38B) of a block holding `number`, then `bytes`: EAX's OMAC. */
Block omac( const Aes &aes, const Block &zero, std::uint8_t number, Bytes bytes ) noexcept
{
    const Block once = doubled( zero );
    Block sum{};
    sum[15] = number;
    if( bytes.empty() ) {
        add( sum, once );
        aes.encrypt( sum );
        return sum;
    }
    aes.encrypt( sum );
    while( bytes.size() > aes_block ) {
        for( std::size_t b = 0; b < aes_block; ++b ) {
            sum[b] ^= bytes[b];
        }
        aes.encrypt( sum );
        bytes = bytes.subspan( aes_block );
    }
    for( std::size_t b = 0; b < bytes.size(); ++b ) {
        sum[b] ^= bytes[b];
    }
    if( bytes.size() == aes_block ) {
        add( sum, once );
    } else {
        sum[bytes.size()] ^= 0x80;
        add( sum, doubled( once ) );
    }
    aes.encrypt( sum );
    return sum;
}

/** @brief The counter's low `width` bytes counted up by one. */
void count_up( Block &counter, std::size_t width ) noexcept
{
    unsigned carry = 1;
    for( std::size_t i = 0; i < width; ++i ) {
        const unsigned sum = counter[15 - i] + carry;
        counter[15 - i] = static_cast<std::uint8_t>( sum );
        carry = sum >> 8U;
    }
}

/** @brief Counter mode from `counter`, whose low `width` bytes count. */
void ctr( const Aes &aes, Block counter, std::size_t width, MutableBytes data ) noexcept
{
    while( !data.empty() ) {
        std::array<std::uint8_t, stride> pad{};
        const std::size_t size = std::min( stride, data.size() );
        const std::size_t whole = ( size + aes_block - 1 ) / aes_block * aes_block;
        for( std::size_t at = 0; at < whole; at += aes_block ) {
            std::ranges::copy( counter, pad.begin() + static_cast<std::ptrdiff_t>( at ) );
            count_up( counter, width );
        }
        aes.encrypt( MutableBytes( pad ).first( whole ) );
        for( std::size_t i = 0; i < size; ++i ) {
            data[i] ^= pad[i];
        }
        data = data.subspan( size );
    }
}

/** @brief GCM's hash (SP 800-38D, GHASH), one bit at a time so that no table is read. */
class Ghash final
{
    public:
        explicit Ghash( const Block &h ) noexcept
            : h_( halves( h ) )
        {}

        void update( Bytes bytes ) noexcept
        {
            while( !bytes.empty() ) {
                Block block{};
                const std::size_t size = std::min( aes_block, bytes.size() );
                std::ranges::copy( bytes.first( size ), block.begin() );
                step( block );
                bytes = bytes.subspan( size );
            }
        }

        [[nodiscard]] Block finish( std::uint64_t extra_size, std::uint64_t data_size ) noexcept
        {
            sum_[0] ^= extra_size * 8;
            sum_[1] ^= data_size * 8;
            multiply();
            Block out{};
            for( std::size_t i = 0; i < aes_block; ++i ) {
                out[i] = static_cast<std::uint8_t>( sum_[i / 8] >> ( 56 - ( 8 * ( i % 8 ) ) ) );
            }
            return out;
        }

    private:
        using Halves = std::array<std::uint64_t, 2>;

        static Halves halves( const Block &b ) noexcept
        {
            Halves out{};
            for( std::size_t i = 0; i < aes_block; ++i ) {
                out[i / 8] = ( out[i / 8] << 8U ) | b[i];
            }
            return out;
        }

        void step( const Block &block ) noexcept
        {
            const Halves in = halves( block );
            sum_[0] ^= in[0];
            sum_[1] ^= in[1];
            multiply();
        }

        void multiply() noexcept
        {
            Halves v = h_;
            Halves z{};
            for( std::size_t i = 0; i < 128; ++i ) {
                const std::uint64_t mask =
                    std::uint64_t{ 0 } - ( ( sum_[i / 64] >> ( 63 - ( i % 64 ) ) ) & 1U );
                z[0] ^= v[0] & mask;
                z[1] ^= v[1] & mask;
                const std::uint64_t out = std::uint64_t{ 0 } - ( v[1] & 1U );
                v[1] = ( v[1] >> 1U ) | ( v[0] << 63U );
                v[0] = ( v[0] >> 1U ) ^ ( out & 0xe100000000000000 );
            }
            sum_ = z;
        }

        Halves h_{};
        Halves sum_{};
};

} // namespace

bool aes_in_hardware() noexcept
{
    std::uint8_t now = way.load( std::memory_order_relaxed );
    if( now == 0 ) {
        now = has_hardware() ? 1 : 2;
        way.store( now, std::memory_order_relaxed );
    }
    return now == 1;
}

void use_aes_hardware( bool on ) noexcept
{
    way.store( on && has_hardware() ? 1 : 2, std::memory_order_relaxed );
}

Aes::Aes( Bytes key ) noexcept
{
    assert( key.size() == 16 || key.size() == 24 || key.size() == 32 );
    const std::size_t words = key.size() / 4;
    rounds_ = static_cast<std::uint8_t>( words + 6 );
    auto *const bytes = reinterpret_cast<std::uint8_t *>( keys_.data() );
    std::ranges::copy( key, bytes );
    std::uint8_t round = 1;
    for( std::size_t i = words; i < std::size_t{ 4 } * ( rounds_ + 1U ); ++i ) {
        std::array<std::uint8_t, 4> t{};
        std::memcpy( t.data(), bytes + ( 4 * ( i - 1 ) ), 4 );
        if( i % words == 0 ) {
            std::ranges::rotate( t, t.begin() + 1 );
            substitute( t.data(), 4, false );
            t[0] ^= round;
            round = twice( round );
        } else if( words == 8 && i % words == 4 ) {
            substitute( t.data(), 4, false );
        }
        for( std::size_t b = 0; b < 4; ++b ) {
            bytes[( 4 * i ) + b] = bytes[( 4 * ( i - words ) ) + b] ^ t[b];
        }
        wipe( t );
    }
}

void Aes::encrypt( MutableBytes blocks ) const noexcept
{
    assert( blocks.size() % aes_block == 0 );
    run_blocks( blocks.data(), blocks.size(), std::span( keys_ ).first( rounds_ + 1U ), false );
}

void Aes::decrypt( MutableBytes blocks ) const noexcept
{
    assert( blocks.size() % aes_block == 0 );
    run_blocks( blocks.data(), blocks.size(), std::span( keys_ ).first( rounds_ + 1U ), true );
}

Cfb::Cfb( Bytes key, Bytes start ) noexcept
    : aes_( key )
{
    assert( start.size() == aes_block );
    std::ranges::copy( start, feed_.begin() );
}

void Cfb::encrypt( MutableBytes bytes ) noexcept
{
    for( std::uint8_t &b : bytes ) {
        if( used_ == aes_block ) {
            mask_ = feed_;
            aes_.encrypt( mask_ );
            used_ = 0;
        }
        b ^= mask_[used_];
        feed_[used_++] = b;
    }
}

void Cfb::decrypt( MutableBytes bytes ) noexcept
{
    while( !bytes.empty() ) {
        if( used_ == aes_block && bytes.size() >= aes_block ) {
            // Whole blocks: every mask is known before any is needed.
            const std::size_t size = std::min( stride, bytes.size() / aes_block * aes_block );
            std::array<std::uint8_t, stride> masks{};
            std::ranges::copy( feed_, masks.begin() );
            std::ranges::copy( bytes.first( size - aes_block ), masks.begin() + aes_block );
            std::ranges::copy( bytes.subspan( size - aes_block, aes_block ), feed_.begin() );
            aes_.encrypt( MutableBytes( masks ).first( size ) );
            for( std::size_t i = 0; i < size; ++i ) {
                bytes[i] ^= masks[i];
            }
            bytes = bytes.subspan( size );
            continue;
        }
        if( used_ == aes_block ) {
            mask_ = feed_;
            aes_.encrypt( mask_ );
            used_ = 0;
        }
        feed_[used_] = bytes[0];
        bytes[0] ^= mask_[used_++];
        bytes = bytes.subspan( 1 );
    }
}

Aead::Aead( AeadKind kind, Bytes key ) noexcept
    : aes_( key )
    , kind_( kind )
{
    aes_.encrypt( sub_ );
}

void Aead::run( bool sealing, Bytes nonce, Bytes extra, MutableBytes data,
                Block &tag ) const noexcept
{
    assert( nonce.size() == aead_nonce( kind_ ) );
    switch( kind_ ) {
        case AeadKind::Ocb:
            ocb( aes_, sub_, sealing, nonce, extra, data, tag );
            return;
        case AeadKind::Eax: {
            const Block start = omac( aes_, sub_, 0, nonce );
            if( sealing ) {
                ctr( aes_, start, aes_block, data );
            }
            tag = omac( aes_, sub_, 2, data );
            add( tag, start );
            add( tag, omac( aes_, sub_, 1, extra ) );
            if( !sealing ) {
                ctr( aes_, start, aes_block, data );
            }
            return;
        }
        case AeadKind::Gcm: {
            Block counter{};
            std::ranges::copy( nonce, counter.begin() );
            counter[15] = 1;
            tag = counter;
            count_up( counter, 4 );
            if( sealing ) {
                ctr( aes_, counter, 4, data );
            }
            Ghash sum( sub_ );
            sum.update( extra );
            sum.update( data );
            const Block hashed = sum.finish( extra.size(), data.size() );
            if( !sealing ) {
                ctr( aes_, counter, 4, data );
            }
            aes_.encrypt( tag );
            add( tag, hashed );
            return;
        }
    }
}

void Aead::seal( Bytes nonce, Bytes extra, MutableBytes data,
                 std::span<std::uint8_t, aes_tag> tag ) const noexcept
{
    Block made{};
    run( true, nonce, extra, data, made );
    std::ranges::copy( made, tag.begin() );
}

bool Aead::open( Bytes nonce, Bytes extra, MutableBytes data, Bytes tag ) const noexcept
{
    Block made{};
    run( false, nonce, extra, data, made );
    if( !same( made, tag ) ) {
        wipe( data );
        return false;
    }
    return true;
}

std::vector<std::uint8_t> wrap_key( Bytes with, Bytes key )
{
    assert( key.size() >= 16 && key.size() % 8 == 0 );
    const Aes aes( with );
    std::vector<std::uint8_t> out( 8, 0xa6 );
    out.insert( out.end(), key.begin(), key.end() );
    Block block{};
    std::copy_n( out.begin(), 8, block.begin() );
    std::uint64_t step = 0;
    for( int pass = 0; pass < 6; ++pass ) {
        for( std::size_t at = 8; at < out.size(); at += 8 ) {
            std::memcpy( block.data() + 8, out.data() + at, 8 );
            aes.encrypt( block );
            ++step;
            for( std::size_t i = 0; i < 8; ++i ) {
                block[7 - i] ^= static_cast<std::uint8_t>( step >> ( 8 * i ) );
            }
            std::memcpy( out.data() + at, block.data() + 8, 8 );
        }
    }
    std::copy_n( block.begin(), 8, out.begin() );
    wipe( block );
    return out;
}

CryptoResult<Secret> unwrap_key( Bytes with, Bytes wrapped )
{
    if( wrapped.size() < 24 || wrapped.size() % 8 != 0 ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    const Aes aes( with );
    Secret out( wrapped.subspan( 8 ) );
    Block block{};
    std::ranges::copy( wrapped.first( 8 ), block.begin() );
    std::uint64_t step = 6 * ( out.size() / 8 );
    for( int pass = 0; pass < 6; ++pass ) {
        for( std::size_t at = out.size(); at > 0; at -= 8 ) {
            for( std::size_t i = 0; i < 8; ++i ) {
                block[7 - i] ^= static_cast<std::uint8_t>( step >> ( 8 * i ) );
            }
            --step;
            std::memcpy( block.data() + 8, out.data() + at - 8, 8 );
            aes.decrypt( block );
            std::memcpy( out.data() + at - 8, block.data() + 8, 8 );
        }
    }
    static constexpr std::array<std::uint8_t, 8> mark{ 0xa6, 0xa6, 0xa6, 0xa6,
                                                       0xa6, 0xa6, 0xa6, 0xa6 };
    const bool good = same( Bytes( block ).first( 8 ), mark );
    wipe( block );
    if( !good ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadTag } );
    }
    return out;
}

} // namespace sq::crypto
