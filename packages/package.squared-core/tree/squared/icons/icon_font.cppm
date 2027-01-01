export module sq.icons:icon_font;

export import :names;
import std;
export import sq.font; // open() says why in its words: font::FaceResult
export import sq.gui;  // icons are gui drawables
import sq.files;
import sq.graphics;

export namespace sq::icons
{

/**
 * @brief Icons drawn from a symbols font (Nerd Fonts'): each rendered once,
 * the first time it is drawn, into an 8-bit atlas, its texture updated with
 * what changed. `icon(name)` gives a gui drawable that draws it, its
 * colour the tint it is drawn with (a button's text colour, a style's).
 *
 * UI thread only (it renders and uploads as it draws). Neither copied nor
 * moved: its drawables point at it, and the face reads the font's bytes in
 * place.
 *
 * @code
 * sq::icons::IconFont icons;
 * icons.open( std::move( *files.map( type, path ) ) ); // SymbolsNerdFontMono-Regular.ttf
 * button.set_icon( icons.icon( "md-pencil" ) );
 * @endcode
 */
class IconFont final
{
    public:
        /** @brief How tall a glyph is rendered, in pixels: drawn scaled to its box. */
        static constexpr std::uint16_t render_pixels = 64;

        /**
         * @brief Room for icons in an atlas `side` texels square, in memory
         * and in its texture: 1024 holds about 250, an IDE's; 256 a dozen, a
         * settings screen's. Full, it starts again with what is drawn.
         */
        explicit IconFont( std::uint16_t side = 1024 );
        ~IconFont();
        IconFont( const IconFont & ) = delete;
        IconFont &operator=( const IconFont & ) = delete;
        IconFont( IconFont && ) = delete;
        IconFont &operator=( IconFont && ) = delete;

        /**
         * @brief Read the symbols font from its file, in place: the 2.5 MB of
         * one stay the file's own pages, and only what is drawn is read.
         */
        [[nodiscard]] font::FaceResult open( files::MappedFile file );

        /** @brief The same from bytes, which are copied and kept. */
        [[nodiscard]] font::FaceResult open( std::span<const std::byte> ttf );

        /** @brief Whether a font is open. */
        [[nodiscard]] bool ready() const noexcept { return open_; }

        /**
         * @brief The icon `name` ("md-pencil"), a drawable `size` logical
         * units square at least; nullptr for a name that is not one.
         */
        [[nodiscard]] gui::DrawablePtr icon( std::string_view name, float size = 24.0F );

        /** @brief The same, by codepoint. */
        [[nodiscard]] gui::DrawablePtr glyph( char32_t code, float size = 24.0F );

        /**
         * @brief Where `code` is in the atlas texture, rendered and uploaded
         * now if it was not; nothing when the font has no such glyph (or no
         * font is open). The drawables call it as they draw.
         */
        [[nodiscard]] std::optional<graphics::TextureRegion> region( char32_t code ) noexcept;

        /**
         * @brief The texture's graphics context is gone with its app's window
         * (an Exit that left the process): forgotten without a call to it, and
         * made again in the next one's. For an IconFont that outlives its Stage:
         * call it as the next app starts.
         */
        void forget_texture() noexcept;
        /** @brief The texture again, after a lost context (from the atlas). */
        [[nodiscard]] bool restore( const graphics::Context &graphics ) noexcept;

    private:
        [[nodiscard]] font::FaceResult read( std::span<const std::byte> ttf );
        static bool regenerate( void *icons, graphics::TextureRecoveryTarget &target ) noexcept;

        files::MappedFile file_;       ///< what the face reads from, or
        std::vector<std::byte> bytes_; ///< a copy of it
        font::FontSet fonts_;
        font::GlyphAtlas atlas_;
        graphics::Texture texture_;
        std::uint32_t uploaded_generation_ = 0;
        bool open_ = false;
        bool texture_made_ = false;
};

} // namespace sq::icons
