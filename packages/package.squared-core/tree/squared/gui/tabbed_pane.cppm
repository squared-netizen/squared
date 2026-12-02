export module sq.gui:tabbed_pane;

export import :src.rectangle;
export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief Pages, one shown at a time, chosen by their tabs along the bottom:
 * in a thumb's reach, as every exit is. A tap on a tab shows its page; with
 * `set_closable`, an "x" at each tab's end tells the owner, who removes the
 * tab (or asks first). The pages are its children; those not shown are
 * hidden, so they are neither drawn nor touched.
 */
class TabbedPane final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'41'42'53U; // "TABS"
        /// No tab: the selection of a pane with none.
        static constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

        /// The page shown changed, to `index` (a tap, `select`, or a removal).
        using Changed = void ( * )( void *context, TabbedPane &pane, std::size_t index ) noexcept;
        /// A tab's "x" was tapped: its owner removes it, or not.
        using Closing = void ( * )( void *context, TabbedPane &pane, std::size_t index ) noexcept;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief A page and its tab's title, after the others; the first is
         * shown. The page, now the pane's; null for a null page (nothing added).
         */
        Widget *add_tab( std::string title, std::unique_ptr<Widget> page );
        /** @brief Take tab `index` out, its page given back; null past the end. */
        std::unique_ptr<Widget> remove_tab( std::size_t index );

        [[nodiscard]] std::size_t tab_count() const noexcept { return tabs_.size(); }
        /** @brief Tab `index`'s title; empty past the end. */
        [[nodiscard]] std::string_view title( std::size_t index ) const noexcept;
        void set_title( std::size_t index, std::string title );
        /** @brief Tab `index`'s page; null past the end. */
        [[nodiscard]] Widget *page( std::size_t index ) const noexcept;

        /** @brief Show page `index` (told, if it changed); nothing past the end. */
        void select( std::size_t index ) noexcept;
        /** @brief The page shown; `none` with no tabs. */
        [[nodiscard]] std::size_t selected() const noexcept { return selected_; }

        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }

        /** @brief An "x" at each tab's end, which tells `set_on_close`'s callback. */
        void set_closable( bool closable ) noexcept;
        [[nodiscard]] bool closable() const noexcept { return closable_; }
        void set_on_close( Closing closing, void *context ) noexcept
        {
            closing_ = closing;
            closing_context_ = context;
        }

        /** @brief The skin's tabbed pane style it is drawn with. */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief Where tab `index` is, in the pane's own units (after a layout). */
        [[nodiscard]] Rectangle tab_bounds( std::size_t index ) const noexcept;
        /** @brief Where tab `index`'s "x" is; empty when not closable. */
        [[nodiscard]] Rectangle close_bounds( std::size_t index ) const noexcept;

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;

    private:
        struct Tab
        {
                std::string title;
                Widget *page = nullptr;
        };

        [[nodiscard]] std::size_t tab_at( float x, float y ) const noexcept;
        void show( std::size_t index, bool tell ) noexcept;

        std::vector<Tab> tabs_;
        std::string style_{ "default" };
        std::size_t selected_ = none;
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        Closing closing_ = nullptr;
        void *closing_context_ = nullptr;
        bool closable_ = false;
        /// The strip's height and the gap between tabs, as the last layout had them.
        float strip_ = 0.0F;
        float spacing_ = 0.0F;
        /// The band the tabs are drawn in, at the strip's foot (`drawn_height`).
        float band_ = 0.0F;
        /// A finger held down on a tab (and on its "x"), until it lifts.
        std::optional<std::int64_t> press_;
        std::size_t pressed_tab_ = none;
        bool pressed_close_ = false;
};

} // namespace sq::gui
