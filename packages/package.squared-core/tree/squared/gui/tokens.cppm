export module sq.gui:tokens;

export import :skin;
export import :src.drawable;
export import :src.drawable_ptr;
import std;
import sq.graphics;

export namespace sq::gui
{

/**
 * @brief What a look is made of: its colours and its measures. A skin is
 * drawn from them (`apply_tokens`): every style, new widgets' too, from the
 * same few values, so none is ever without art. A look cartridge carries
 * them (look.json). A Tokens left alone is the dark look's; the look an app
 * starts in is `default_look()`'s.
 */
struct Tokens final
{
        /// Behind everything: the screen.
        graphics::Color background{ graphics::Color::from_rgba8( 0x0B, 0x07, 0x19 ) };
        /// Where a screen draws nothing: what the Stage clears to, behind
        /// every screen (a screen of rows, Settings', shows it all through).
        /// The default keeps the slate squared always cleared to; Motif's is
        /// its surface, the ground its text and boxes are chosen for (1.70.0).
        graphics::Color screen{ .red = 0.25F, .green = 0.25F, .blue = 0.28F, .alpha = 1.0F };
        /// Panels, panes, fields: a step above the background.
        graphics::Color surface{ graphics::Color::from_rgba8( 0x1B, 0x10, 0x35 ) };
        /// Controls: buttons, tracks, the strips' items.
        graphics::Color raised{ graphics::Color::from_rgba8( 0x2E, 0x1C, 0x54 ) };
        /// A control held down.
        graphics::Color pressed{ graphics::Color::from_rgba8( 0x5B, 0x2A, 0x86 ) };
        /// What is chosen, on, focused: the look's one bright colour.
        graphics::Color accent{ graphics::Color::from_rgba8( 0x05, 0xD9, 0xE8 ) };
        /// Text on the accent.
        graphics::Color accent_text{ graphics::Color::from_rgba8( 0x0B, 0x07, 0x19 ) };
        /// Text.
        graphics::Color text{ graphics::Color::from_rgba8( 0xE6, 0xE1, 0xFF ) };
        /// Text that matters less: hints, units, what is off.
        graphics::Color muted_text{ graphics::Color::from_rgba8( 0x9E, 0x94, 0xC7 ) };
        /// Lines around fields and boxes.
        graphics::Color border{ graphics::Color::from_rgba8( 0x5B, 0x4A, 0x8A ) };
        /// What is wrong, or cannot be undone.
        graphics::Color danger{ graphics::Color::from_rgba8( 0xFF, 0x2A, 0x6D ) };
        /// What may be wrong and needs a look, not a stop: a compiler's
        /// warning (orange beside danger's red).
        graphics::Color warning{ graphics::Color::from_rgba8( 0xFF, 0xA5, 0x2E ) };
        /// Over what is beneath a modal pane.
        graphics::Color shade{ graphics::Color::from_rgba8( 0x00, 0x00, 0x00, 0x73 ) };
        /// A bevel's lit edges: the top and left of what is raised, the
        /// bottom and right of what is sunken (Motif's top shadow, 1.68.0).
        graphics::Color top_shadow{ graphics::Color::from_rgba8( 0x5B, 0x4A, 0x8A ) };
        /// A bevel's dark edges: the other two (Motif's bottom shadow).
        graphics::Color bottom_shadow{ graphics::Color::from_rgba8( 0x0B, 0x07, 0x19 ) };

        /// A corner's radius, in logical units.
        float radius{ 10.0F };
        /// A line's width (an outline, a focus ring), in logical units.
        float stroke{ 2.0F };
        /// Inside a control, between its edge and its text.
        float padding{ 12.0F };
        /// Between one widget and the next.
        float spacing{ 8.0F };
        /// The least a finger is given: anything tapped is at least this tall.
        float touch{ 48.0F };
        /// A bevel's width, in logical units: above 0, controls are drawn
        /// raised and fields sunken, with `top_shadow` and `bottom_shadow`
        /// (Motif); 0, flat, edged with `border` (the default, 1.68.0).
        float bevel{ 0.0F };
        /// Code's syntax colours (a look.json's "code"), on the surface:
        /// a language's words, types, strings, numbers, comments, preprocessor
        /// lines, names called (1.61.0).
        graphics::Color code_keyword{ graphics::Color::from_rgba8( 0xFF, 0x7E, 0xDB ) };
        graphics::Color code_type{ graphics::Color::from_rgba8( 0x72, 0xF1, 0xB8 ) };
        graphics::Color code_string{ graphics::Color::from_rgba8( 0xFE, 0xDE, 0x5D ) };
        graphics::Color code_number{ graphics::Color::from_rgba8( 0xF9, 0x7E, 0x72 ) };
        graphics::Color code_comment{ graphics::Color::from_rgba8( 0x84, 0x8B, 0xBD ) };
        graphics::Color code_preprocessor{ graphics::Color::from_rgba8( 0xFE, 0x44, 0x50 ) };
        graphics::Color code_function{ graphics::Color::from_rgba8( 0x36, 0xF9, 0xF6 ) };
        /// Behind the code (a look.json's "code" "background"); none: the
        /// surface. Motif dark's is black.
        std::optional<graphics::Color> code_background;
        /// A completion's rest drawn after the caret (CodeView's ghost text,
        /// "code" "ghost"): fainter than a comment, still readable on the
        /// code's ground; none: the comment's colour, faded.
        std::optional<graphics::Color> code_ghost;
};

/** @brief Dark's tokens (look.dark): a deep purple ground, rounded corners, flat. */
[[nodiscard]] Tokens dark_tokens() noexcept;

/**
 * @brief Motif light's tokens (look.motif-light): industrial greys, square
 * corners, controls raised and fields sunken by a two-unit bevel, a steel
 * blue for what is chosen, dark text (1.59.0; the bevel since 1.68.0).
 */
[[nodiscard]] Tokens motif_light_tokens() noexcept;

/**
 * @brief Motif dark's tokens (look.motif-dark): Motif's shapes and bevels in
 * charcoal, light text, a paler steel blue (1.68.0).
 */
[[nodiscard]] Tokens motif_dark_tokens() noexcept;

/**
 * @brief Bunker's tokens (look.bunker): flat and square, hard black ground
 * and edges, panels a step up from it, light grey text, a hard green for
 * what is chosen, red for danger, code in hard colours on black (1.68.0;
 * docs/design/looks/bunker).
 */
[[nodiscard]] Tokens bunker_tokens() noexcept;

/** @brief Motif light's tokens: what it was called before 1.68.0. */
[[nodiscard]] Tokens motif_tokens() noexcept;

/** @brief A look squared has built in: its cartridge's id, its title, its tokens. */
struct BuiltInLook final
{
        std::string_view id;
        std::string_view title;
        Tokens ( *tokens )() noexcept;
};

/**
 * @brief The looks squared has built in, the default first: Motif light
 * (`look.motif-light`), Motif dark (`look.motif-dark`), Dark (`look.dark`),
 * Bunker (`look.bunker`). Each is a cartridge in the SDK's `assets/` too, with
 * the same tokens (1.68.0).
 */
[[nodiscard]] std::span<const BuiltInLook> built_in_looks() noexcept;

/**
 * @brief The look every squared app starts in, until the person chooses
 * another in Settings: the first of `built_in_looks()`, Motif light
 * (1.90.0; docs/plans/shared-settings.md). The one place that says so: the
 * Stage draws in it before any look is set, and Settings falls back to it.
 */
[[nodiscard]] const BuiltInLook &default_look() noexcept;

/** @brief The built-in look with cartridge id `id`; null when there is none. */
[[nodiscard]] const BuiltInLook *find_built_in_look( std::string_view id ) noexcept;

/**
 * @brief A look.json's tokens (a look cartridge's): "colors" by token name,
 * "#rrggbb" or "#rrggbbaa" (`screen` among them since 1.70.0), "code"
 * (keyword, type, string, number, comment, preprocessor, function) the
 * same way, and "measures" in logical units (radius, stroke, padding,
 * spacing, touch, bevel). A token it does not name keeps `base`'s.
 * Nothing, with `why`, when it is not such a file: not JSON, a colour that
 * is not one, a measure out of reason.
 */
[[nodiscard]] std::optional<Tokens> parse_look( std::string_view json, std::string &why,
                                                const Tokens &base = Tokens{} );

/**
 * @brief The art a token skin draws with, made on the CPU: white shapes,
 * coloured when drawn (tinted). One image, RGBA8888, its pieces where
 * `TokenArt::Piece` says; a texture is made from it (`Texture::create_rgba`)
 * and the pieces become regions of it.
 */
struct TokenArt final
{
        /** @brief A piece's place in the image, in pixels. */
        struct Piece
        {
                int x = 0;
                int y = 0;
                int width = 0;
                int height = 0;
        };
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> pixels; ///< width * height * 4, RGBA
        Piece white;                      ///< a filled square: fills of any size
        Piece round_fill;                 ///< a rounded square, filled: nine-patched
        Piece round_line;                 ///< its outline, `stroke` wide
        Piece circle_fill;                ///< a circle: knobs, pills (nine-patched at its middle)
        Piece circle_line;                ///< its outline
        Piece bevel_top;    ///< a square's top and left edges, mitred: a bevel's one side
        Piece bevel_bottom; ///< its bottom and right edges: the other side
        int corner = 0;     ///< each nine-patch's corner, in pixels (the radius)
        int bevel = 0;      ///< the bevel pieces' corner, in pixels (the bevel's width)
};

/** @brief Draw the art for `tokens`' radius, stroke and bevel. */
[[nodiscard]] TokenArt make_token_art( const Tokens &tokens );

/** @brief The art's pieces, as regions of the texture made from it. */
struct TokenRegions final
{
        graphics::TextureRegion white;
        graphics::TextureRegion round_fill;
        graphics::TextureRegion round_line;
        graphics::TextureRegion circle_fill;
        graphics::TextureRegion circle_line;
        int corner = 0;
        graphics::TextureRegion bevel_top{};
        graphics::TextureRegion bevel_bottom{};
        int bevel = 0;
};

/** @brief The art's pieces, in `texture` (made from `art`'s pixels). */
[[nodiscard]] TokenRegions token_regions( const graphics::Texture &texture, const TokenArt &art );

/**
 * @brief Another drawable, coloured: its colour multiplied by `color`. One
 * white shape serves every colour of a look.
 */
class TintedDrawable final : public Drawable
{
    public:
        TintedDrawable( DrawablePtr base, graphics::Color color ) noexcept;
        [[nodiscard]] Size minimum_size() const noexcept override;
        [[nodiscard]] Insets content_insets() const noexcept override;
        void draw( Painter &painter, const Rectangle &rectangle,
                   graphics::Color tint = graphics::Color::white() ) const override;

    private:
        DrawablePtr base_;
        graphics::Color color_;
};

/**
 * @brief Drawables over one another, the first beneath: a fill and its
 * outline. The size is the largest, the insets the first's.
 */
class LayeredDrawable final : public Drawable
{
    public:
        explicit LayeredDrawable( std::vector<DrawablePtr> layers ) noexcept;
        [[nodiscard]] Size minimum_size() const noexcept override;
        [[nodiscard]] Insets content_insets() const noexcept override;
        void draw( Painter &painter, const Rectangle &rectangle,
                   graphics::Color tint = graphics::Color::white() ) const override;

    private:
        std::vector<DrawablePtr> layers_;
};

/**
 * @brief Fill `skin` from `tokens`, drawn with `regions`: its colours and
 * measures, and every style's `default` (panel, label, button, text field,
 * check box, slider, progress bar, touchpad, window, choice, number field, help marker, tabbed pane, drawer), and `accent` and
 * `danger` buttons. With a `bevel`, controls are raised (their top and left
 * edges `top_shadow`, the others `bottom_shadow`), held ones and fields
 * sunken (the other way), and boxes framed by the bevel, not `border`. Each is the skin's own, changed: its colours, drawables
 * and measures from the tokens; what tokens do not say (its font) is kept,
 * and styles it does not name are left as they are.
 */
void apply_tokens( Skin &skin, const Tokens &tokens, const TokenRegions &regions );

} // namespace sq::gui
