module;

// stb's own, not squared's to keep clean; static, so an app with a copy of
// its own links.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#pragma clang diagnostic pop

module sq.graphics;

import std;

namespace sq::graphics
{

std::vector<std::byte> encode_png( int width, int height, std::span<const std::uint8_t> rgba )
{
    std::vector<std::byte> out;
    if( width <= 0 || height <= 0 ||
        rgba.size() != static_cast<std::size_t>( width ) * static_cast<std::size_t>( height ) * 4 ) {
        return out;
    }
    const auto take = []( void *context, void *data, int size ) {
        auto &bytes = *static_cast<std::vector<std::byte> *>( context );
        const auto *from = static_cast<const std::byte *>( data );
        bytes.insert( bytes.end(), from, from + size );
    };
    if( stbi_write_png_to_func( take, &out, width, height, 4, rgba.data(), width * 4 ) == 0 ) {
        out.clear();
    }
    return out;
}

std::optional<Picture> decode_png( std::span<const std::byte> bytes, std::size_t most )
{
    detail::DecodedImage read = detail::decode_image( bytes, most );
    if( !read ) {
        return std::nullopt;
    }
    return Picture{ read.width, read.height, std::move( read.pixels ) };
}

} // namespace sq::graphics
