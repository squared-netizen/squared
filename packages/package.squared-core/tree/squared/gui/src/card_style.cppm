export module sq.gui:src.card_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a Card: its panel, held, and its title's and lines' colours (1.30.0). */
struct CardStyle
{
        /** @brief Behind the card. */
        DrawablePtr normal;
        /** @brief Behind the card while it is held down. */
        DrawablePtr pressed;
        /** @brief The title's color. */
        graphics::Color title{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The quieter lines' color. */
        graphics::Color text{ graphics::Color::from_rgba8( 160, 166, 182 ) };
        /** @brief Between the card's edge and what it says, in logical units. */
        float padding{ 12.0F };
        /** @brief Between the title and the lines, and between paragraphs. */
        float spacing{ 4.0F };
        /** @brief The text's font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
