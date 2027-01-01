export module sq.font:baked_font;

import std;

export namespace sq::font
{

/**
 * @brief A run of code points, both ends included.
 */
struct CodeRange
{
        char32_t first = 0;
        char32_t last = 0;
};

/**
 * @brief The code points an interface's text uses: ASCII, Latin-1 and
 * Latin Extended-A, Greek and Cyrillic, general punctuation (dashes,
 * quotes, the bullet, the ellipsis), the euro, arrows, a few operators and
 * keys (minus, not equal, command, return), box drawing, block elements,
 * geometric shapes, stars, check marks and crosses. bake leaves out what no
 * face has.
 */
[[nodiscard]] std::span<const CodeRange> interface_codes() noexcept;

/** @brief A glyph on a baked page: where it is, and how it is placed, in the page's pixels. */
struct BakedGlyph
{
        char32_t code = 0;
        std::uint16_t x = 0;
        std::uint16_t y = 0;
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::int16_t x_offset = 0; ///< from the pen to its left edge
        std::int16_t y_offset = 0; ///< from the line's top down to its top edge
        std::int16_t advance = 0;
};

/**
 * @brief A font rendered once, at one size, into one page: what a bitmap
 * font is (`graphics::BitmapFont::set` takes these), but made at run time
 * from a font file. Numbers, not a descriptor's text: writing one and
 * reading it back was most of a bake's time, and of its allocations
 * (docs/plans/shared-settings.md).
 */
struct BakedFont
{
        /// What the page has, by code point.
        std::vector<BakedGlyph> glyphs{};
        /// The page: one byte a texel (coverage), `width` * `height`, rows
        /// top first.
        std::vector<std::uint8_t> coverage{};
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::uint16_t pixels = 0;      ///< the em, as asked for
        std::uint16_t line_height = 0; ///< the first face's: ascender less descender
        std::int16_t base = 0;         ///< a line's top down to its baseline: its ascender
};

} // namespace sq::font
