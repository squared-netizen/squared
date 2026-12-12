export module sq.gui:src.tree_style;

export import :src.drawable_ptr;
export import :src.font_ptr;
import sq.graphics;
import std;

export namespace sq::gui
{

/**
 * @brief Style data for a Tree (1.66.0): its rows, the one chosen, the one
 * held, the marks that open and close a branch, and the lines down each
 * level.
 */
struct TreeStyle
{
        /** @brief Behind the whole tree; empty: nothing (what is under it shows). */
        DrawablePtr background;
        /** @brief Behind the chosen row. */
        DrawablePtr selected;
        /** @brief Behind a row held down. */
        DrawablePtr pressed;
        /** @brief A shut branch's mark; empty: `closed_mark` drawn as text. */
        DrawablePtr expander;
        /** @brief An open branch's mark; empty: `open_mark` drawn as text. */
        DrawablePtr expander_open;
        /** @brief A row's words. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The chosen row's words. */
        graphics::Color selected_text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The text marks, when there are no drawables for them. */
        graphics::Color mark{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief A line down each level a row is in; transparent: none. */
        graphics::Color guide{ graphics::Color::from_rgba8( 0, 0, 0, 0 ) };
        /** @brief A row's height, in logical units: at least its words' line. */
        float row_height{ 48.0F };
        /** @brief How far each level is in from the one it is in. */
        float indent{ 16.0F };
        /** @brief Between the tree's edges and its rows' marks and words. */
        float padding{ 8.0F };
        /** @brief Between a row's mark, icon and words. */
        float spacing{ 6.0F };
        /** @brief An icon's side; 0: the words' line height. */
        float icon_size{ 0.0F };
        /** @brief A shut branch's mark as text (an expander drawable, if any, instead). */
        std::string_view closed_mark{ "+" };
        /** @brief An open branch's mark as text. */
        std::string_view open_mark{ "-" };
        /** @brief The words' font, or empty for the painter's. */
        FontPtr font;
};

} // namespace sq::gui
