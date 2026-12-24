export module sq.gui:scroll_pane;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/** @brief Which ways a ScrollPane scrolls. */
enum class ScrollAxes : std::uint8_t {
    vertical = 1,   ///< up and down; its child as wide as it (the default)
    horizontal = 2, ///< across; its child as tall as it
    both = 3,       ///< either; its child as big as it wants, or bigger
};

/**
 * @brief Container clipping and scrolling a bigger child. Scrolling up and
 * down (`ScrollAxes::vertical`), its child is as wide as it (never its
 * preferred width, which may be wider: what wraps, wraps) and as tall as it
 * is at that width; scrolling across too (`set_axes`), the child has its
 * preferred width.
 *
 * Dragged from anywhere in it, its buttons included: a finger that moves
 * more than `drag_slop` along a way it scrolls, on a button, scrolls, and
 * the button lets go without a click. One that moves the other way first is
 * the button's (a slider dragged), or a pane's around it that scrolls that
 * way. A widget inside that drags itself keeps its drags
 * (Widget::keeps_drag()), and so does a scroll pane inside one, along what
 * it scrolls; what that inner pane cannot scroll, at its end, scrolls the
 * panes around it (`scroll_outer`).
 */
class ScrollPane final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x53'43'52'4CU;

        /** @brief How far a finger moves, in logical units, before it scrolls. */
        static constexpr float drag_slop = touch_slop;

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
     * @brief Set which ways it scrolls; `ScrollAxes::vertical` until then.
     * @param axes Up and down, across, or both.
     */
        void set_axes( ScrollAxes axes ) noexcept;

        /** @brief Which ways it scrolls. */
        [[nodiscard]] ScrollAxes axes() const noexcept { return axes_; }

        /**
     * @brief Set the horizontal scroll offset (0 unless it scrolls across).
     * @param scroll_x Offset in logical units; clamped to valid range.
     */
        void set_scroll_x( float scroll_x ) noexcept;

        /** @brief Read the horizontal scroll offset, in logical units. */
        [[nodiscard]] float scroll_x() const noexcept { return scroll_x_; }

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
     * @brief Take a finger that drags, more than `drag_slop`, along a way
     * it scrolls, from the widget inside it went down on, when there is
     * somewhere to scroll that way. Allocates nothing.
     * @note The parameter matches Widget::intercept_pointer: a pointer
     * payload in this pane's local coordinates.
     * @return true when the pane takes the pointer.
     */
        bool intercept_pointer( const PointerEvent & ) override;

        /**
     * @brief Keeps a drag along a way it has somewhere to scroll: a pane
     * around it leaves those drags, and takes the others.
     */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;

        /**
     * @brief Scroll the scroll panes around `from`, the nearest first, by
     * what `from` could not scroll itself, at its end: a pane in a pane, a
     * list in one. Allocates nothing.
     * @param from The widget that scrolled as far as it goes.
     * @param dx What is left to scroll across, as set_scroll_x() counts it
     * (more: further right). On return, how far the panes scrolled across,
     * which moves `from` as far the other way: a drag that `from` follows
     * takes it off where its finger is.
     * @param dy The same, up and down.
     */
        static void scroll_outer( Actor &from, float &dx, float &dy ) noexcept;

    protected:
        /// A child taken out by Group::remove_actor or clear(): its place here goes too.
        void subtree_leaving( const Actor &subtree ) noexcept override;

    private:
        void clamp_scroll() noexcept;
        void place_content() noexcept;
        /// Scroll by (`dx`, `dy`) as far as it goes; the panes around it, the rest.
        void scroll_by( float dx, float dy ) noexcept;
        [[nodiscard]] bool scrolls( ScrollAxes axis ) const noexcept;
        [[nodiscard]] float most_scroll_x() const noexcept;
        [[nodiscard]] float most_scroll_y() const noexcept;
        Widget *content_{ nullptr };
        float scroll_x_{ 0.0F };
        float scroll_y_{ 0.0F };
        float last_pointer_x_{ 0.0F };
        float last_pointer_y_{ 0.0F };
        float down_x_{ 0.0F }; ///< where the watched pointer went down
        float down_y_{ 0.0F };
        std::optional<std::int64_t> drag_pointer_;
        std::optional<std::int64_t> watched_; ///< down on a widget inside: a tap, or a drag
        ScrollAxes axes_{ ScrollAxes::vertical };
};

} // namespace sq::gui
