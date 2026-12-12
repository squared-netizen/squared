export module sq.gui:src.menu_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;
import std;

export namespace sq::gui
{

/**
 * @brief Style data for a ContextMenu (1.67.0): its sheet, its items and the
 * one pressed or reached with the keys, the lines between groups, and the
 * title over them.
 */
struct MenuStyle
{
        /** @brief Behind the whole menu; its content insets keep the items in. */
        DrawablePtr background;
        /** @brief Behind an item held down, or reached with the keys. */
        DrawablePtr highlighted;
        /** @brief An item's words. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief A disabled item's words, and the title's. */
        graphics::Color muted_text{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief The words of an item that destroys something (`MenuFlags::danger`). */
        graphics::Color danger_text{ graphics::Color::from_rgba8( 255, 92, 138 ) };
        /** @brief An item's hint at its right end (a key, an ex command). */
        graphics::Color hint_text{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief The highlighted item's words. */
        graphics::Color highlighted_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The line between groups (`add_separator`); transparent: none. */
        graphics::Color separator{ graphics::Color::from_rgba8( 255, 255, 255, 40 ) };
        /** @brief An item's height, in logical units: at least its words' line. */
        float item_height{ 48.0F };
        /** @brief The title's height: at least its words' line. */
        float title_height{ 36.0F };
        /** @brief A separator's height; its line is in the middle. */
        float separator_height{ 9.0F };
        /** @brief Between the menu's edges and its items' words. */
        float padding{ 12.0F };
        /** @brief Between an item's words and its hint. */
        float spacing{ 24.0F };
        /** @brief The menu at least this wide (its items' words may make it wider). */
        float minimum_width{ 160.0F };
        /** @brief The words' font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
