export module sq.files:sniff;

import std;

export namespace sq::files
{

/**
 * @brief What a file's first bytes say it is, whatever its name says.
 *
 * `kind` is a short name a person reads ("PNG image", "ELF shared object",
 * "UTF-8 text"); `mime` is its media type, or "application/octet-stream"
 * when nothing matched. Both point at static text. `magic_offset` and
 * `magic_length` place the bytes that matched (length 0: no signature, as for
 * text or unknown data).
 */
struct Sniffed
{
        std::string_view kind;
        std::string_view mime;
        std::uint16_t magic_offset = 0;
        std::uint8_t magic_length = 0;

        [[nodiscard]] bool operator==( const Sniffed & ) const = default;
};

/** @brief How many leading bytes `sniff` reads at most; hand it that many or fewer. */
inline constexpr std::size_t sniff_length = 512;

/**
 * @brief Names what `head`, a file's first bytes, holds: a signature
 * (magic number) from a fixed table, else text or binary data by a look at
 * the bytes. Reads only `head`, so a caller maps or reads just the start of a
 * file, and only when asked (an "i" button, not every listing). Text means
 * valid UTF-8 with no NUL; a `#!` line names the script's interpreter.
 */
[[nodiscard]] Sniffed sniff( std::span<const std::byte> head ) noexcept;

/**
 * @brief The first `count` bytes of `head` as upper-case hex pairs separated
 * by spaces ("89 50 4E 47"), for showing a magic number; fewer if `head` is
 * shorter.
 */
[[nodiscard]] std::string magic_hex( std::span<const std::byte> head, std::size_t count = 8 );

} // namespace sq::files
