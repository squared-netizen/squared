export module sq.gui:src.drawer_style;

export import :src.drawable_ptr;
import sq.graphics;

export namespace sq::gui
{

/** @brief Style data for a Drawer: its panel, the shade beside it, and its tag. */
struct DrawerStyle
{
        /** @brief Behind the panel's content. */
        DrawablePtr panel;
        /** @brief Over what the open drawer covers; transparent: none. */
        graphics::Color scrim{ graphics::Color::from_rgba8( 0, 0, 0, 96 ) };
        /** @brief Behind the tag: the small button on the edge, closed. The default
         *  skin's is see-through (since 1.34.0), so it hides nothing under it. */
        DrawablePtr tag;
        /** @brief Behind the tag while it is held. */
        DrawablePtr tag_pressed;
        /** @brief The tag's arrow. */
        graphics::Color arrow{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The tag as drawn: small. Touched, it is at least the skin's touch size
         *  (21 by 60 since 1.31.0; 14 by 40 was too small to find with a thumb). */
        float tag_width{ 21.0F };
        float tag_height{ 60.0F };
        /** @brief The panel's share of the drawer's width, at most; its content may ask for less. */
        float share{ 0.85F };
        /** @brief Opening or closing, the share of the way a second (8: an eighth of a second). */
        float speed{ 8.0F };
};

} // namespace sq::gui
