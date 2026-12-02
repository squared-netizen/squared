export module sq.gui:src.help_marker_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a HelpMarker: its "?", and the card it opens. */
struct HelpMarkerStyle
{
        /** @brief Behind the "?". */
        DrawablePtr marker;
        /** @brief Behind the "?" while held down or its card is open. */
        DrawablePtr marker_open;
        /** @brief The "?"'s color. */
        graphics::Color marker_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief Behind the card's text. */
        DrawablePtr card;
        /** @brief The card's text color. */
        graphics::Color card_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The "?"'s side, drawn; it is touched in a cell at least the skin's touch size. */
        float size{ 24.0F };
        /** @brief The card's widest, in logical units; its text wraps inside it. */
        float card_width{ 280.0F };
        /** @brief Between the card's edge and its text, in logical units. */
        float padding{ 12.0F };
        /** @brief The text's font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
