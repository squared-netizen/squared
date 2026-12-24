export module sq.code:font_glyphs;

export import :code_glyphs;
import sq.files;
import sq.font;
import sq.graphics;
import std;

export namespace sq::code
{

/** @brief The font files a FontGlyphs maps, by path in the app's internal files. */
struct FontFiles
{
        /** @brief The regular face: needed. */
        std::string regular;
        /** @brief The bold face; empty, bold is made by emboldening. */
        std::string bold;
        /** @brief A symbols face after it (Nerd Fonts' icons); empty for none. */
        std::string symbols;
};

/**
 * @brief CodeGlyphs from fonts the app ships: a monospace regular face, bold
 * and a symbols face if given, then the platform's own fonts for what they
 * lack (CJK, emoji). Each file is mapped from the app's files, not read into
 * memory. Glyphs are rendered once, as they first appear, into one 1024 x
 * 1024 coverage image; the texture takes only the rectangle that changed.
 * sqterm's glyphs (2026-11), moved into squared (docs/design/cell-view.md at
 * the repository's root).
 *
 * The texture is a graphics object: give `restore` to the Stage's surface
 * hook so it comes back after Android takes the surface, and call
 * `forget_texture` when the activity's context goes.
 */
class FontGlyphs final : public CodeGlyphs
{
    public:
        FontGlyphs( const files::FileSystem &files, FontFiles fonts ) noexcept;
        FontGlyphs( const FontGlyphs & ) = delete;
        FontGlyphs &operator=( const FontGlyphs & ) = delete;
        FontGlyphs( FontGlyphs && ) = delete;
        FontGlyphs &operator=( FontGlyphs && ) = delete;
        ~FontGlyphs() override = default;

        /**
         * @brief Ready to draw glyphs `pixels` high: the fonts mapped and opened
         * the first time, the size set (the atlas started again when it
         * changes). False, and said once on stderr, when the regular face does
         * not open.
         */
        bool prepare( std::uint16_t pixels ) override;
        [[nodiscard]] bool ready() const noexcept { return opened_ && pixels_ != 0; }
        /** @brief The regular face did not open: a view says so instead of drawing. */
        [[nodiscard]] bool failed() const noexcept { return failed_; }
        [[nodiscard]] font::FontMetrics metrics() const noexcept override
        {
            return fonts_.metrics();
        }
        [[nodiscard]] std::optional<font::AtlasGlyph>
        glyph( char32_t code, font::GlyphStyle style ) noexcept override;
        [[nodiscard]] std::uint32_t generation() const noexcept override
        {
            return atlas_.generation();
        }
        void upload() noexcept override;
        [[nodiscard]] const graphics::Texture &texture() const noexcept override
        {
            return texture_;
        }

        /** @brief The Stage's surface hook: the texture back after Android took the surface. */
        static void restore( void *context, graphics::Context &graphics ) noexcept;
        /** @brief The context is going: the texture forgotten without a GL call, made again next time. */
        void forget_texture() noexcept;

    private:
        static bool regenerate( void *context, graphics::TextureRecoveryTarget &target ) noexcept;

        const files::FileSystem *files_;
        FontFiles paths_;
        files::MappedFile regular_file_;
        files::MappedFile bold_file_;
        files::MappedFile symbols_file_;
        font::FontSet fonts_;
        font::GlyphAtlas atlas_{ 1024, 1024, 2048 };
        graphics::Texture texture_;
        std::uint32_t uploaded_generation_ = 0;
        std::uint16_t pixels_ = 0;
        bool opened_ = false;
        bool failed_ = false;
};

} // namespace sq::code
