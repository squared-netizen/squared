export module sq.gui:src.detail.pane_frame;

export import :src.size;
export import :widget;
export import :src.rectangle;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
class Table;
struct PointerEvent;

/**
 * @brief A pane's frame: the skin's window background around a table, over
 * the screen. What the Stage opens a pane in; the Ui keeps it above the
 * content, and a modal one takes every tap and dims what is beneath.
 *
 * Internal (7.7): it took the place of `gui::Window`, of which a pane used
 * only the frame. With a title, or a close button (1.15.0), a bar across
 * its top: the title at its start, an "×" at its end. No dragging or
 * resizing: the Stage places a pane.
 */
class PaneFrame final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x50'41'4E'45U;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief A frame drawn with the skin's window style `style`, which
         * must outlive it (a literal does); a style the skin lacks is its
         * `default`.
         */
        explicit PaneFrame( std::string_view style = "pane" );

        /** @brief The table inside the frame: the pane's content. */
        [[nodiscard]] Table &content_table() noexcept { return *content_; }
        [[nodiscard]] const Table &content_table() const noexcept { return *content_; }

        /** @brief The skin's window style it is drawn with. */
        [[nodiscard]] std::string_view style() const noexcept { return style_; }

        /** @brief Told, with its context, when the close button is tapped. */
        using Closed = void ( * )( void *context ) noexcept;

        /** @brief The words in its title bar; empty and not closable: no bar. */
        void set_title( std::string title );
        [[nodiscard]] const std::string &title() const noexcept { return title_; }

        /** @brief An "×" in the title bar that tells `closed`; null: none. */
        void set_on_close( Closed closed, void *context ) noexcept
        {
            closed_ = closed;
            closed_context_ = context;
        }

        /** @brief Whether it has a title bar: a title, or a close button. */
        [[nodiscard]] bool has_title_bar() const noexcept
        {
            return !title_.empty() || closed_ != nullptr;
        }

        /** @brief Its close button, in its own units; all zero without one. */
        [[nodiscard]] Rectangle close_button( const Skin &skin ) const noexcept;

        /** @brief Modal: it takes every tap, and the Ui dims what is beneath it. */
        void set_modal( bool modal ) noexcept { modal_ = modal; }
        [[nodiscard]] bool modal() const noexcept { return modal_; }

        /** @brief The content's, and the style's insets around it. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        /** @brief The content inside the style's insets. */
        void layout( Painter &painter, const Skin &skin ) override;

        /** @brief The style's background, behind the content. */
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;

        /** @brief A tap on the frame stays there; a modal frame takes any. */
        bool pointer_event( const PointerEvent &event ) override;

    private:
        [[nodiscard]] float bar_height( const Skin &skin ) const noexcept;
        std::string_view style_;
        std::string title_;
        Closed closed_ = nullptr;
        void *closed_context_ = nullptr;
        std::optional<std::int64_t> close_press_;
        Rectangle close_at_{}; ///< the close button, as last laid out
        Table *content_ = nullptr;
        bool modal_ = false;
};

} // namespace sq::gui
