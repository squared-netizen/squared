// clean_spirv: clang 23's unused 8-bit name strings go, and nothing else
// does. The two fixtures are clang 23's sprite shaders as it compiles them
// (graphics/src/vulkan/shaders/sprite.hlsl, -O3, Vulkan 1.3): the pixel
// shader has the strings, the vertex shader has none.
#pragma clang diagnostic ignored "-Wc23-extensions"

#include <assert.h>

import sq.graphics;

import std;

namespace
{

constexpr unsigned char k_pixel[] = {
#embed "spirv_clean_clang23.ps.spv"
};
constexpr unsigned char k_vertex[] = {
#embed "spirv_clean_clang23.vs.spv"
};

constexpr std::uint32_t k_op_capability = 17;
constexpr std::uint32_t k_op_type_int = 21;
constexpr std::uint32_t k_capability_int8 = 39;

/// A module of `N` words, as the little-endian bytes clean_spirv takes.
template<std::size_t N>
struct Bytes final
{
        unsigned char data[N * 4]{};
};
template<std::size_t N>
constexpr Bytes<N> as_bytes( const std::array<std::uint32_t, N> &words )
{
    Bytes<N> out;
    for( std::size_t i = 0; i < N; ++i ) {
        for( std::size_t b = 0; b < 4; ++b ) {
            out.data[i * 4 + b] = static_cast<unsigned char>( words[i] >> ( b * 8U ) );
        }
    }
    return out;
}

constexpr std::uint32_t inst( std::uint32_t op, std::uint32_t words )
{
    return words << 16U | op;
}

/// Whether a module declares Int8 or an 8-bit integer type, and whether
/// its instructions fill it exactly.
struct Scan final
{
        bool whole{ true };
        bool int8{ false };
        std::size_t instructions{ 0 };
};
Scan scan( std::span<const std::uint32_t> words )
{
    Scan out;
    for( std::size_t at = 5; at < words.size(); ) {
        const std::size_t length = words[at] >> 16U;
        if( length == 0 || at + length > words.size() ) {
            out.whole = false;
            return out;
        }
        const std::uint32_t op = words[at] & 0xFFFFU;
        if( op == k_op_capability && words[at + 1] == k_capability_int8 ) {
            out.int8 = true;
        }
        if( op == k_op_type_int && words[at + 2] == 8 ) {
            out.int8 = true;
        }
        ++out.instructions;
        at += length;
    }
    return out;
}

std::vector<std::uint32_t> words_of( std::span<const unsigned char> bytes )
{
    std::vector<std::uint32_t> out( bytes.size() / 4 );
    std::memcpy( out.data(), bytes.data(), bytes.size() );
    return out;
}

} // namespace

int main()
{
    using namespace sq::graphics::detail;

    // clang 23's pixel shader: the strings go, and with them Int8. The
    // build does this at compile time; so does this test.
    {
        constexpr auto cleaned = clean_spirv( k_pixel );
        static_assert( cleaned.failed == nullptr );
        static_assert( cleaned.count < sizeof( k_pixel ) / 4 );
        const auto before = scan( words_of( k_pixel ) );
        const auto after = scan( cleaned.view() );
        assert( before.whole && before.int8 );
        assert( after.whole && !after.int8 );
        // The header is kept as it was.
        for( std::size_t i = 0; i < 5; ++i ) {
            assert( cleaned.words[i] == words_of( k_pixel )[i] );
        }
        // OpTypeInt 8, the array, its pointer, 13 characters, the 2
        // strings, the 2 variables, their 2 names, and the capability.
        assert( before.instructions - after.instructions == 23 );
    }

    // clang 23's vertex shader has no strings: it comes back unchanged.
    {
        constexpr auto cleaned = clean_spirv( k_vertex );
        static_assert( cleaned.failed == nullptr );
        const auto words = words_of( k_vertex );
        assert( cleaned.count == words.size() );
        assert( std::ranges::equal( cleaned.view(), words ) );
    }

    // An 8-bit integer that is used: not clang's strings, so nothing is
    // cut. %1 is uint8 and %2 a uint8 constant in both.
    {
        // A vector of uint8 (%3): a type built from it that is not cut.
        constexpr std::array<std::uint32_t, 21> vector = { 0x07230203,
                                                           0x00010600,
                                                           0,
                                                           4,
                                                           0,
                                                           inst( k_op_capability, 2 ),
                                                           1,
                                                           inst( k_op_capability, 2 ),
                                                           k_capability_int8,
                                                           inst( k_op_type_int, 4 ),
                                                           1,
                                                           8,
                                                           0,
                                                           inst( 43, 4 ),
                                                           1,
                                                           2,
                                                           7,
                                                           inst( 23, 4 ),
                                                           3,
                                                           1,
                                                           2 };
        static constexpr auto vector_bytes = as_bytes( vector );
        constexpr auto refused = clean_spirv( vector_bytes.data );
        static_assert( refused.failed != nullptr );
        static_assert( refused.count == 0 );

        // A Private variable (%4, of pointer %3) holding the constant: read
        // from outside a function, so it is not cut.
        constexpr std::array<std::uint32_t, 26> held = { 0x07230203,
                                                         0x00010600,
                                                         0,
                                                         5,
                                                         0,
                                                         inst( k_op_capability, 2 ),
                                                         1,
                                                         inst( k_op_capability, 2 ),
                                                         k_capability_int8,
                                                         inst( k_op_type_int, 4 ),
                                                         1,
                                                         8,
                                                         0,
                                                         inst( 43, 4 ),
                                                         1,
                                                         2,
                                                         7,
                                                         inst( 32, 4 ),
                                                         3,
                                                         6,
                                                         1,
                                                         inst( 59, 5 ),
                                                         3,
                                                         4,
                                                         6,
                                                         2 };
        static constexpr auto held_bytes = as_bytes( held );
        static_assert( clean_spirv( held_bytes.data ).failed != nullptr );
    }

    // Not SPIR-V at all.
    {
        static constexpr unsigned char text[] = "not a shader";
        static_assert( clean_spirv( text ).failed != nullptr );
        static constexpr unsigned char zero[8]{};
        static_assert( clean_spirv( zero ).failed != nullptr );
    }
    return 0;
}
