export module sq.gui:src.choice_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a Choice: its closed box, and the list it opens. */
struct ChoiceStyle
{
        /** @brief The closed box. */
        DrawablePtr normal;
        /** @brief The box while it is held down or its list is open. */
        DrawablePtr open;
        /** @brief The box when the choice is disabled. */
        DrawablePtr disabled;
        /** @brief Behind the open list. */
        DrawablePtr list;
        /** @brief Behind the chosen item, in the list. */
        DrawablePtr selected;
        /** @brief Behind an item held down, or reached with the keys. */
        DrawablePtr highlighted;
        /** @brief The value's color, and the items'. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The placeholder's (nothing chosen), and the text when disabled. */
        graphics::Color muted_text{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief The chosen item's text, in the list. */
        graphics::Color selected_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The arrow at the box's end. */
        graphics::Color arrow{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief The least height of the box, in logical units. */
        float minimum_height{ 44.0F };
        /** @brief Between the box's edges and its text, in logical units. */
        float horizontal_padding{ 12.0F };
        /** @brief An item's height in the list, in logical units. */
        float item_height{ 44.0F };
        /** @brief How many items the list shows before it scrolls. */
        float most_items{ 8.0F };
        /** @brief The text's font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
