export module sq.gui:text_reader;

export import :src.painter;
export import :src.rectangle;
export import :src.size;
import sq.graphics;
import std;

export namespace sq::gui
{

class FontResource;

/**
 * @brief A Painter that draws nothing and keeps the words: each text as it
 * would show and where, for a test or a tool to read the screen with.
 *
 * What it keeps is what a person could read: a text outside its clip is not
 * there, one cut by it is there as the part that shows, and one that an
 * opaque fill was drawn over after it (a pane, a sheet) is gone. Text covered
 * only by a texture (a picture, a nine-patch) is still counted: a texture's
 * holes are not known here.
 *
 * Measures as the painter it was made with, so what it is painted with lays
 * out the same. Allocates freely: never in a frame.
 */
class TextReader final : public Painter
{
    public:
        struct Text final
        {
                std::string text;
                /// The part of it that shows, in logical units.
                Rectangle area;
        };

        /** @param measures Measures text for this one; outlives it. */
        explicit TextReader( Painter &measures ) noexcept
            : measures_( &measures )
        {}

        /** @brief What shows, in the order it was drawn. */
        [[nodiscard]] const std::vector<Text> &texts() const noexcept { return texts_; }

        [[nodiscard]] Size measure_text( std::string_view text ) override;
        [[nodiscard]] Size measure_text( std::string_view text, const FontResource *font ) override;
        void fill_rectangle( const Rectangle &rectangle, graphics::Color color ) override;
        void stroke_rectangle( const Rectangle &rectangle, graphics::Color color,
                               float thickness ) override;
        void draw_region( const graphics::TextureRegion &region, const Rectangle &rectangle,
                          graphics::Color color = graphics::Color::white() ) override;
        void draw_text( std::string_view text, float x, float y, graphics::Color color ) override;
        void draw_text( std::string_view text, float x, float y, const FontResource *font,
                        graphics::Color color ) override;
        [[nodiscard]] const FontResource *default_font() const noexcept override;
        void push_clip( const Rectangle &rectangle ) override;
        void pop_clip() override;

    private:
        /// `rectangle` as the clips leave it.
        [[nodiscard]] Rectangle shown( const Rectangle &rectangle ) const noexcept;

        Painter *measures_;
        std::vector<Text> texts_;
        std::vector<Rectangle> clips_;
};

} // namespace sq::gui
