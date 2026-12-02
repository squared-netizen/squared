export module sq.gui:src.tabbed_pane_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a TabbedPane: its strip of tabs, along its bottom. */
struct TabbedPaneStyle
{
        /** @brief Behind the whole strip. */
        DrawablePtr strip;
        /** @brief Behind a tab that is not the one shown. */
        DrawablePtr tab;
        /** @brief Behind the tab of the page shown. */
        DrawablePtr tab_selected;
        /** @brief Behind a tab held down. */
        DrawablePtr tab_pressed;
        /** @brief A tab's title, and its "x". */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The shown tab's title, and its "x". */
        graphics::Color selected_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The strip's height; at least the skin's touch size. */
        float tab_height{ 48.0F };
        /** @brief Between a tab's edge and its title, in logical units. */
        float padding{ 12.0F };
        /** @brief Between one tab and the next, in logical units. */
        float spacing{ 2.0F };
        /** @brief The titles' font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
