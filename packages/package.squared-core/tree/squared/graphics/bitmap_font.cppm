export module sq.graphics:bitmap_font;

export import :src.bitmap_font_error;
export import :src.bitmap_font_info;
export import :src.bitmap_font_page;
export import :src.bitmap_font_parse_limits;
export import :src.bitmap_font_parts;
export import :src.bitmap_glyph;
export import :src.bitmap_kerning;
import std;

export namespace sq::graphics
{

/**
 * @brief Transactionally parsed text BMFont resource.
 *
 * The resource owns only portable metadata and relative texture-page paths.
 * Applications resolve those pages through their selected asset and graphics
 * systems. The class is value-semantic and not thread-safe during mutation.
 */
class BitmapFont final
{
    public:
        /**
     * @brief Parse a text BMFont descriptor transactionally.
     * @param descriptor Complete UTF-8/ASCII BMFont text; not retained.
     * @param limits Positive resource bounds applied before allocation.
     * @return True after committing a complete font; else the first failure.
     * A failure leaves this font unchanged.
     *
     * `if( const auto loaded = font.load( text ); !loaded ) { ... loaded.error().what() ... }`
     */
        [[nodiscard]] BitmapFontResult load( std::string_view descriptor,
                                             const BitmapFontParseLimits &limits = {} ) noexcept;

        /**
         * @brief A font from its numbers, with no descriptor to write and read
         * back (`font::BakedFont`'s). Held to what `load` holds one to.
         * @return True after taking the parts; else the first failure, `at` the
         * glyph's place in the parts, and this font unchanged.
         */
        [[nodiscard]] BitmapFontResult set( BitmapFontParts parts ) noexcept;

        /** @brief Remove all parsed metadata and return to the invalid state. */
        void clear() noexcept;

        /** @brief Return true when required metadata, pages, and glyphs exist. */
        [[nodiscard]] bool valid() const noexcept;
        [[nodiscard]] const BitmapFontInfo &info() const noexcept { return info_; }
        [[nodiscard]] int line_height() const noexcept { return line_height_; }
        [[nodiscard]] int baseline() const noexcept { return baseline_; }
        [[nodiscard]] int page_width() const noexcept { return page_width_; }
        [[nodiscard]] int page_height() const noexcept { return page_height_; }
        [[nodiscard]] std::span<const BitmapFontPage> pages() const noexcept { return pages_; }
        [[nodiscard]] std::span<const BitmapGlyph> glyphs() const noexcept { return glyphs_; }
        [[nodiscard]] std::span<const BitmapKerning> kernings() const noexcept { return kernings_; }

        /** @brief Find a glyph by Unicode scalar; returns null on a miss. */
        [[nodiscard]] const BitmapGlyph *glyph( char32_t codepoint ) const noexcept;

        /** @brief Return the pair adjustment, or zero when no pair is declared. */
        [[nodiscard]] int kerning( char32_t first, char32_t second ) const noexcept;

    private:
        friend class GlyphLayout;
        static std::uint64_t kerning_key( char32_t first, char32_t second ) noexcept;

        BitmapFontInfo info_;
        int line_height_{ 0 };
        int baseline_{ 0 };
        int page_width_{ 0 };
        int page_height_{ 0 };
        std::vector<BitmapFontPage> pages_;
        /// By code point, and by pair: found by halving, no map beside them.
        std::vector<BitmapGlyph> glyphs_;
        std::vector<BitmapKerning> kernings_;
};

} // namespace sq::graphics
