export module sq.gui:stack;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;

/**
 * @brief Container overlaying children into the same box, later on top.
 *
 * A layer that is a Table takes no touch of its own: where none of its
 * widgets is, the touch goes to the layer under it. So a table of HUD
 * parts can lie over a game's map and leave the map its taps (sqgame's
 * play.json, 2026-12-28).
 */
class Stack final : public Widget
{
    public:
        /** @brief Identifier published for actor_cast<Stack>(). */
        static constexpr ActorInterfaceId actor_interface_id = 0x53'54'43'4BU; // "STCK"

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
     * @brief Add a child widget to the stack.
     * @param child Widget to adopt; ownership transfers to the stack.
     * @return Reference to the added child.
     */
        Widget &add( std::unique_ptr<Widget> child );

        /**
     * @brief Report the largest child as preferred.
     * @param painter Active painter used for measurement.
     * @param skin Skin forwarded to every child widget.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief The tallest of its widgets at that width (each is as wide as it). */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;

        /**
     * @brief Expand every child to the stack box.
     * @note Parameters match Widget::layout: an active painter and the skin
     * providing style values.
     */
        void layout( Painter &, const Skin & ) override;
        /** @brief The top layer's widget at the point; a table's own empty space passes through. */
        [[nodiscard]] Actor *hit( float local_x, float local_y,
                                  bool require_touchable = true ) noexcept override;
};

} // namespace sq::gui
