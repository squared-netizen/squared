export module sq.gui:scaled_painter;

export import :src.painter;
export import :src.rectangle;
export import :src.size;
import sq.graphics;
import std;

export namespace sq::gui
{

class FontResource;

/**
 * @brief A painter that draws through another, moved and scaled: what is
 * painted at (x, y) lands at (offset_x + x * scale, offset_y + y * scale),
 * sizes, clips, lines and text included. For a zoomed view of widgets laid
 * out at their own size (`LayoutView`'s camera); `paint_tree` paints them.
 *
 * Text is measured as the target measures it, unscaled, since layouts are in
 * the widgets' units; drawn, its glyphs are scaled as the rest is. Text in
 * a font that is not a bitmap font (a test's painter) is only moved.
 */
class ScaledPainter final : public Painter
{
    public:
        explicit ScaledPainter( Painter &target ) noexcept;
        /// Text laid out in `kept`, which outlives it: a widget that makes
        /// one each paint keeps the layout, so drawing text allocates only
        /// when a text is longer than any before.
        ScaledPainter( Painter &target, graphics::GlyphLayout &kept ) noexcept;

        ScaledPainter( const ScaledPainter & ) = delete;
        ScaledPainter &operator=( const ScaledPainter & ) = delete;
        ScaledPainter( ScaledPainter && ) = delete;
        ScaledPainter &operator=( ScaledPainter && ) = delete;
        ~ScaledPainter() override = default;

        /// Where things go: `scale` greater than zero (other values are ignored).
        void set_transform( float offset_x, float offset_y, float scale ) noexcept;

        [[nodiscard]] float scale() const noexcept { return scale_; }

        /// Where the point (x, y) is drawn.
        [[nodiscard]] Rectangle map( const Rectangle &rectangle ) const noexcept;

        [[nodiscard]] Size measure_text( std::string_view text ) override;
        [[nodiscard]] Size measure_text( std::string_view text, const FontResource *font ) override;
        [[nodiscard]] const FontResource *default_font() const noexcept override;
        void fill_rectangle( const Rectangle &rectangle, graphics::Color color ) override;
        void stroke_rectangle( const Rectangle &rectangle, graphics::Color color,
                               float thickness ) override;
        void draw_region( const graphics::TextureRegion &region, const Rectangle &rectangle,
                          graphics::Color color = graphics::Color::white() ) override;
        void draw_text( std::string_view text, float x, float y, graphics::Color color ) override;
        void draw_text( std::string_view text, float x, float y, const FontResource *font,
                        graphics::Color color ) override;
        void push_clip( const Rectangle &rectangle ) override;
        void pop_clip() override;

    private:
        Painter &target_;
        float offset_x_ = 0.0F;
        float offset_y_ = 0.0F;
        float scale_ = 1.0F;
        graphics::GlyphLayout own_;
        graphics::GlyphLayout *glyphs_ = &own_; ///< own_, or a kept one
};

} // namespace sq::gui
