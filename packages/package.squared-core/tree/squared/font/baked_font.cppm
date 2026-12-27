export module sq.font:baked_font;

export import :font_set;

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

/**
 * @brief A font rendered once, at one size, into one page: what a bitmap
 * font is (graphics::BitmapFont loads `descriptor`), but made at run time
 * from a font file.
 */
struct BakedFont
{
        /// BMFont's text format: info, common, one page (`page_file`), and a
        /// char line each, in pixels of the page.
        std::string descriptor{};
        /// The page: one byte a texel (coverage), `width` * `height`, rows
        /// top first.
        std::vector<std::uint8_t> coverage{};
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        /// The code points the page has.
        std::size_t glyphs = 0;
};

/**
 * @brief Render every code point of `codes` the fonts have, at `pixels`
 * (the em, as FontSet::set_pixel_size takes it), into one page.
 *
 * Each code point comes from the first face that has it (FontSet::choose);
 * one none has is left out. The page is the smallest power-of-two square,
 * or twice as wide as tall, that holds them all with a texel between, up
 * to `largest` a side. The line height and base are the first face's
 * (ascender less descender, and its ascender).
 *
 * @param page_file What the descriptor's page line names.
 * @return The font, or nothing when no face is open, `pixels` is zero, or
 * the glyphs do not fit in a page of `largest`.
 */
[[nodiscard]] std::optional<BakedFont> bake( FontSet &fonts, std::span<const CodeRange> codes,
                                             std::uint16_t pixels, std::string_view page_file,
                                             std::uint16_t largest = 2048 );

} // namespace sq::font
