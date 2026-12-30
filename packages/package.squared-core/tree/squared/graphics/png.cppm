export module sq.graphics:png;

import std;

export namespace sq::graphics
{

/**
 * @brief `rgba` (four bytes a pixel, the top row first, colours not
 * multiplied by their alpha) as a PNG file's bytes (1.79.0). Empty when the
 * size and the bytes disagree. For what an app keeps or a tool writes; a
 * texture reads one back (`Texture::load`).
 */
[[nodiscard]] std::vector<std::byte> encode_png( int width, int height,
                                                 std::span<const std::uint8_t> rgba );

/** @brief A picture in memory: four bytes a pixel, the top row first. */
struct Picture final
{
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> rgba;
};

/**
 * @brief A PNG file's bytes, read (1.79.0); nothing when they are not one, or
 * it has more than `most` pixels. For a file that is not the app's own asset
 * (a workspace's, a download): `Texture::create_rgba` makes a texture of it.
 */
[[nodiscard]] std::optional<Picture> decode_png( std::span<const std::byte> bytes,
                                                 std::size_t most = 4096U * 4096U );

} // namespace sq::graphics
