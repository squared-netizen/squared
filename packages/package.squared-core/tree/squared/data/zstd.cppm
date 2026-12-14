// sq.data's zstd: bytes compressed and decompressed, squared's one copy of
// zstd (third_party/zstd, the library squared.zstd) behind two functions.
// What wants more (streaming, dictionaries) includes <zstd.h> itself and
// links the same library.

export module sq.data:zstd;

export import sq.errors;
import std;

export namespace sq::data
{

/** @brief Why compress or decompress failed; `None` when it did not. */
enum class ZstdErrorCode : std::uint8_t {
    None,
    /// No memory for zstd's context or the output.
    OutOfMemory,
    /// zstd refused: `system` holds its error code (ZSTD_ErrorCode), `at` the input byte.
    Refused,
    /// More than the limit: `at` is the limit (saturated to 32 bits).
    TooLarge,
    /// The input ends inside a frame: `at` is its length.
    Truncated,
    /// zstd took no input and made no output: `at` is the input byte.
    Stalled,
};

/** @brief Fixed text for `code` (what `ZstdError::what()` gives). */
[[nodiscard]] constexpr const char *describe( ZstdErrorCode code ) noexcept
{
    switch( code ) {
        case ZstdErrorCode::None:
            return "no error";
        case ZstdErrorCode::OutOfMemory:
            return "zstd: out of memory";
        case ZstdErrorCode::Refused:
            return "zstd: not a valid frame, or the frame is damaged";
        case ZstdErrorCode::TooLarge:
            return "zstd: it decompresses to more than the limit";
        case ZstdErrorCode::Truncated:
            return "zstd: the frame ends early";
        case ZstdErrorCode::Stalled:
            return "zstd: no progress";
    }
    return "zstd: unknown error";
}

/** @brief What went wrong: sq.errors' shape (12 bytes, owns nothing). */
using ZstdError = errors::Error<ZstdErrorCode>;

/** @brief The bytes made, or the ZstdError that says why not. */
using ZstdResult = errors::Result<std::vector<std::byte>, ZstdErrorCode>;

/** @brief zstd's own default: quick, and most of the gain. */
inline constexpr int default_zstd_level = 3;
/** @brief The most decompress makes unless told otherwise: 256 MiB. */
inline constexpr std::size_t default_decompress_limit = std::size_t{ 256 } << 20U;

/**
 * @brief `bytes` as one zstd frame. `level` is clamped to zstd's range
 * (1 to 22; below 1 are its faster levels).
 */
[[nodiscard]] ZstdResult compress( std::span<const std::byte> bytes,
                                   int level = default_zstd_level ) noexcept;

/**
 * @brief One zstd frame or several, one after another, decompressed whole.
 * More than `limit` bytes is an error (a frame need not say its size, and
 * a small one can say a great deal), as are a truncated frame and bytes
 * that are none.
 */
[[nodiscard]] ZstdResult decompress( std::span<const std::byte> frames,
                                     std::size_t limit = default_decompress_limit ) noexcept;

} // namespace sq::data
