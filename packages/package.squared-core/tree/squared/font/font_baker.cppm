export module sq.font:font_baker;

export import :baked_font;
export import :font_set;
import std;

export namespace sq::font
{

/**
 * @brief A bake in parts, for a thread that has frames to draw: every code
 * point of `codes` the fonts have, rendered at `pixels` (the em, as
 * FontSet::set_pixel_size takes it), then placed on one page.
 *
 * Each code point comes from the first face that has it (FontSet::choose);
 * one none has is left out. The page is the smallest power-of-two square,
 * or twice as wide as tall, that holds them all with a texel between, up
 * to `largest` a side.
 *
 * `fonts`, and what `codes` views, outlive it. About twenty allocations in
 * all, none a glyph.
 *
 * @code
 * sq::font::FontBaker baker( fonts, sq::font::interface_codes(), 26 );
 * // each frame, until true:
 * if( baker.step( std::chrono::milliseconds( 4 ) ) ) { use( baker.take() ); }
 * @endcode
 */
class FontBaker final
{
    public:
        FontBaker( FontSet &fonts, std::span<const CodeRange> codes, std::uint16_t pixels,
                   std::uint16_t largest = 2048 );

        /**
         * @brief Render for about `time`, one glyph at the least.
         * @return True when all are rendered: `take` them.
         */
        bool step( std::chrono::nanoseconds time );

        /**
         * @brief The page, made from what was rendered; the baker is then empty.
         * @return The font, or nothing when no face is open, `pixels` is zero,
         * the glyphs do not fit in a page of `largest`, or `step` has not
         * said true.
         */
        [[nodiscard]] std::optional<BakedFont> take();

    private:
        void render_next();

        FontSet &fonts_;
        std::span<const CodeRange> codes_;
        std::size_t range_ = 0; ///< the one being rendered
        char32_t next_ = 0;     ///< in it
        std::uint16_t largest_ = 0;
        BakedFont baked_{};
        std::vector<std::uint8_t> ink_{};    ///< every glyph's coverage, one after another
        std::vector<std::uint32_t> inked_{}; ///< where each glyph's starts in it
};

/** @brief A bake all at once: `FontBaker` run to its end. */
[[nodiscard]] std::optional<BakedFont> bake( FontSet &fonts, std::span<const CodeRange> codes,
                                             std::uint16_t pixels, std::uint16_t largest = 2048 );

} // namespace sq::font
