export module sq.gui:src.number_field_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a NumberField: its box, its − and + and its text. */
struct NumberFieldStyle
{
        /** @brief Behind the value. */
        DrawablePtr normal;
        /** @brief Behind the value while it is typed or dragged. */
        DrawablePtr active;
        /** @brief Behind the value when the field is disabled. */
        DrawablePtr disabled;
        /** @brief Behind − and +. */
        DrawablePtr step;
        /** @brief Behind − or + held down. */
        DrawablePtr step_pressed;
        /** @brief The value's color. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The value's color when disabled, and its unit. */
        graphics::Color muted_text{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief − and +'s color. */
        graphics::Color step_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The caret, while the value is typed. */
        graphics::Color cursor{ graphics::Color::from_rgba8( 5, 217, 232 ) };
        /** @brief The least height, in logical units. */
        float minimum_height{ 44.0F };
        /** @brief − and +'s width each, in logical units. */
        float step_width{ 44.0F };
        /** @brief The value's least width, in logical units. */
        float value_width{ 64.0F };
        /** @brief The text's font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
