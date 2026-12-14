// sq.data's zstd: round trips, several frames, the limit, and what is not
// a frame; and <zstd.h> reachable through the library, for what wants more.

#include <zstd.h>

#include <cassert>
#include <cstdio>

import std;
import sq.data;

namespace
{

std::span<const std::byte> bytes( std::string_view s )
{
    return std::as_bytes( std::span( s.data(), s.size() ) );
}

std::string text( const std::vector<std::byte> &b )
{
    return { reinterpret_cast<const char *>( b.data() ), b.size() };
}

} // namespace

int main()
{
    // A round trip, and smaller for being repetitive.
    std::string plain;
    for( int i = 0; i < 20000; ++i ) {
        plain += "squared settings " + std::to_string( i % 7 ) + "\n";
    }
    const sq::data::ZstdResult packed = sq::data::compress( bytes( plain ) );
    assert( packed.has_value() && packed->size() < plain.size() / 10 );
    const sq::data::ZstdResult back = sq::data::decompress( *packed );
    assert( back.has_value() && text( *back ) == plain );

    // Levels out of range are clamped, not refused; nothing compresses too.
    assert( sq::data::compress( bytes( plain ), 1000 ).has_value() );
    assert( sq::data::compress( bytes( plain ), -1000000 ).has_value() );
    const sq::data::ZstdResult none = sq::data::compress( {} );
    assert( none.has_value() && !none->empty() );
    const sq::data::ZstdResult empty = sq::data::decompress( *none );
    assert( empty.has_value() && empty->empty() );

    // Two frames, one after the other: one output.
    std::vector<std::byte> two = *sq::data::compress( bytes( "one " ) );
    const std::vector<std::byte> second = *sq::data::compress( bytes( "two" ) );
    two.insert( two.end(), second.begin(), second.end() );
    const sq::data::ZstdResult both = sq::data::decompress( two );
    assert( both.has_value() && text( *both ) == "one two" );

    // The limit: exactly it is fine, one byte more is not.
    assert( sq::data::decompress( *packed, plain.size() ).has_value() );
    const sq::data::ZstdResult over = sq::data::decompress( *packed, plain.size() - 1 );
    assert( !over.has_value() && over.error().code == sq::data::ZstdErrorCode::TooLarge &&
            over.error().at == plain.size() - 1 );

    // Truncated, and not zstd at all: zstd's own code kept.
    const std::span<const std::byte> cut( packed->data(), packed->size() / 2 );
    const sq::data::ZstdResult short_frame = sq::data::decompress( cut );
    assert( !short_frame.has_value() &&
            short_frame.error().code == sq::data::ZstdErrorCode::Truncated &&
            short_frame.error().at == cut.size() );
    const sq::data::ZstdResult junk = sq::data::decompress( bytes( "not a zstd frame" ) );
    assert( !junk.has_value() && junk.error().code == sq::data::ZstdErrorCode::Refused &&
            junk.error().system == ZSTD_error_prefix_unknown );
    assert( !sq::data::decompress( {} ).has_value() );
    static_assert( sizeof( sq::data::ZstdError ) == 12 );
    assert( std::string_view( junk.error().what() ).starts_with( "zstd:" ) );

    // The C API, from the same library.
    assert( ZSTD_versionNumber() == ZSTD_VERSION_NUMBER && ZSTD_VERSION_NUMBER == 10507 );

    std::printf( "zstd: all assertions passed\n" );
    return 0;
}
