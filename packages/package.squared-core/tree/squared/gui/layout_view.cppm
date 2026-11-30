export module sq.gui:layout_view;

export import :instantiate;
export import :layout;
export import :src.rectangle;
export import :src.size;
export import :widget;
import sq.graphics;
import std;

export namespace sq::gui
{

class List;
class Painter;
class Skin;
class Table;
struct PointerEvent;

/**
 * @brief A layout shown as its widgets, for an editor: built as a screen
 * would build it, but nothing in it acts. A touch selects the node under
 * the finger instead, and the selected node is outlined.
 *
 * Taps send nothing (no hook hears them), and the widgets never see a
 * pointer: the view takes every one. A list shows `list_rows` rows, as its
 * row's layout writes them. The layout need only outlive `show`.
 */
class LayoutView final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x4C'56'45'57U;

        /// No node: nothing selected, or nothing there.
        static constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

        /// Rows a list shows in the preview.
        static constexpr std::uint32_t list_rows = 3;

        /// Told when the selection changes: the node, or `none`.
        using Selected = void ( * )( void *context, std::size_t node ) noexcept;

        LayoutView();
        ~LayoutView() override;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief Show `layout`, in place of what was shown; nothing selected.
         * Only `custom` of `hooks` is used, to make custom types.
         * @return What `instantiate` says: a layout that fails `check` shows nothing.
         */
        LayoutCheck show( const Layout &layout, const Skin &skin, const LayoutHooks &hooks = {} );

        /// Show nothing; nothing selected.
        void clear_layout();

        /// Nodes of the layout shown.
        [[nodiscard]] std::size_t node_count() const noexcept { return widgets_.size(); }

        /// The widget node `node` became, or nullptr.
        [[nodiscard]] Widget *widget_of( std::size_t node ) const noexcept;

        /// The deepest node at (`local_x`, `local_y`), in this view's units, or `none`.
        [[nodiscard]] std::size_t node_at( float local_x, float local_y ) const noexcept;

        /**
         * @brief Where node `node`'s widget is, in this view's units; all zero
         * when there is no such node.
         */
        [[nodiscard]] Rectangle bounds_of( std::size_t node ) const noexcept;

        [[nodiscard]] std::size_t selected() const noexcept { return selected_; }

        /// Select `node` (or `none`); the hook is not told.
        void select( std::size_t node ) noexcept;

        void set_on_select( Selected selected, void *context ) noexcept
        {
            on_select_ = selected;
            on_select_context_ = context;
        }

        /// The outline's colour.
        void set_outline( graphics::Color color ) noexcept { outline_ = color; }

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        void layout( Painter &painter, const Skin &skin ) override;

        /// Every pointer in the view is the view's: its widgets see none.
        [[nodiscard]] Actor *hit( float local_x, float local_y,
                                  bool require_touchable = true ) noexcept override;

        bool pointer_event( const PointerEvent &event ) override;

    private:
        class Outline;
        friend class Outline;

        static void made( void *context, const Layout &layout, std::size_t node,
                          Widget &widget ) noexcept;
        static std::unique_ptr<Widget> custom( void *context, std::string_view name );
        static void listed( void *context, const Layout &layout, const LayoutNode &node,
                            List &list ) noexcept;

        Table *content_ = nullptr;
        const Layout *building_ = nullptr; ///< the layout `show` builds, while it does
        LayoutHooks given_{};              ///< the caller's, for `custom`
        std::vector<Widget *> widgets_;    ///< by node
        std::size_t selected_ = none;
        Selected on_select_ = nullptr;
        void *on_select_context_ = nullptr;
        graphics::Color outline_ = graphics::Color::from_rgba8( 0xFF, 0x2E, 0x97 );
};

} // namespace sq::gui
