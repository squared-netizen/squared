export module sq.graphics:src.bitmap_font_error;

export import :src.bitmap_font_error_code;
export import sq.errors;
import std;

export namespace sq::graphics
{

/**
 * @brief Why `BitmapFont::load` or `GlyphLayout::set_text` failed
 * (`sq::errors::Error`, 12 bytes, owns nothing).
 *
 * `code` says exactly what, `what()` says it in words and `kind( code )` gives
 * the broad kind. `at` is the one-based descriptor line for `load` (0 when the
 * failure is not about a line) and the offset of the bad byte for
 * `set_text`'s `invalid_utf8`. `system` names the descriptor field for
 * `missing_field` and `not_an_integer`: `bitmap_font_field( error )` reads it.
 */
using BitmapFontError = errors::Error<BitmapFontErrorCode>;

/** @brief What `load` and `set_text` return: true when they worked. */
using BitmapFontResult = errors::Result<void, BitmapFontErrorCode>;

/** @brief The descriptor fields a failure can name; `system` is one past the index. */
inline constexpr std::array<std::string_view, 22> bitmap_font_fields{
    { "amount",     "base", "bold",     "count",   "first",  "height", "id",   "italic",
      "lineHeight", "page", "pages",    "scaleH",  "scaleW", "second", "size", "unicode",
      "width",      "x",    "xadvance", "xoffset", "y",      "yoffset" }
};

/** @brief The descriptor field `error` is about, or "" when none. */
[[nodiscard]] constexpr std::string_view bitmap_font_field( const BitmapFontError &error ) noexcept
{
    return error.system > 0 && static_cast<std::size_t>( error.system ) <= bitmap_font_fields.size()
               ? bitmap_font_fields[static_cast<std::size_t>( error.system ) - 1]
               : std::string_view{};
}

static_assert( std::is_trivially_copyable_v<BitmapFontError>,
               "BitmapFontError owns nothing, so it copies without allocating" );

} // namespace sq::graphics
