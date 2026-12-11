export module sq.gui:scroll_pane;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief Container clipping and vertically scrolling a taller child. Its
 * child is as wide as it (never its preferred width, which may be wider:
 * what wraps, wraps) and as tall as it is at that width.
 *
 * Dragged from anywhere in it, its buttons included: a finger that moves up
 * or down more than `drag_slop` on a button scrolls, and the button lets go
 * without a click. One that moves across first is the button's (a slider
 * dragged). A widget inside that drags itself keeps its drags
 * (Widget::keeps_drag()), a scroll pane inside one that can scroll too.
 */
class ScrollPane final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x53'43'52'4CU;

        /** @brief How far a finger moves, in logical units, before it scrolls. */
        static constexpr float drag_slop = 8.0F;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
     * @brief Set the single scrollable child.
     * @param content Widget to adopt; ownership transfers to the pane.
     * @return Reference to the adopted content widget.
     */
        Widget &set_content( std::unique_ptr<Widget> content );

        /**
     * @brief Set the vertical scroll offset.
     * @param scroll_y Offset in logical units; clamped to valid range.
     */
        void set_scroll_y( float scroll_y ) noexcept;

        /**
     * @brief Read the vertical scroll offset.
     * @return Current offset in logical units.
     */
        [[nodiscard]] float scroll_y() const noexcept { return scroll_y_; }

        /**
     * @brief Report the content size.
     * @param painter Active painter used for measurement.
     * @param skin Skin forwarded to the content widget.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        /** @brief As narrow as its content can be; any height (it scrolls). */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;

        /**
     * @brief Position the content and clamp the scroll offset.
     * @note Parameters match Widget::layout: an active painter and the skin
     * providing style values.
     */
        void layout( Painter &, const Skin & ) override;

        /**
     * @brief Handle drag-to-scroll pointer events.
     * @note The parameter matches Widget::pointer_event: a pointer payload in
     * widget-local coordinates.
     * @return true when the event was handled.
     */
        bool pointer_event( const PointerEvent & ) override;

        /**
     * @brief Take a finger that drags up or down, more than `drag_slop`,
     * from the widget inside it went down on, when there is somewhere to
     * scroll. Allocates nothing.
     * @note The parameter matches Widget::intercept_pointer: a pointer
     * payload in this pane's local coordinates.
     * @return true when the pane takes the pointer.
     */
        bool intercept_pointer( const PointerEvent & ) override;

        /** @brief While it has somewhere to scroll: a pane around it leaves its drags. */
        [[nodiscard]] bool keeps_drag() const noexcept override;

    private:
        void clamp_scroll() noexcept;
        [[nodiscard]] float most_scroll() const noexcept;
        Widget *content_{ nullptr };
        float scroll_y_{ 0.0F };
        float last_pointer_y_{ 0.0F };
        float down_x_{ 0.0F }; ///< where the watched pointer went down
        float down_y_{ 0.0F };
        std::optional<std::int64_t> drag_pointer_;
        std::optional<std::int64_t> watched_; ///< down on a widget inside: a tap, or a drag
};

} // namespace sq::gui
