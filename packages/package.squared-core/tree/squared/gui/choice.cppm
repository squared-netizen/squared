module;
#include <stdint.h>
export module sq.gui:choice;

export import :popups;
export import :src.size;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief One value from a short list: closed, a box showing the value and an
 * arrow; tapped, the list opens under it (a popup: over it when there is no
 * room beneath, a sheet at the bottom of a phone's screen when there is room
 * neither side), and the item tapped is chosen. scene2d's `SelectBox`, Dear
 * ImGui's `Combo`.
 *
 * Keys: Enter or Space opens it; Up and Down move through the open list;
 * Enter chooses; Escape closes.
 */
class Choice final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x43'48'4F'49U;

        /** @brief No item: nothing is chosen. */
        static constexpr std::size_t none = SIZE_MAX;

        /** @brief What `set_on_change` takes: `context`, the choice, and the item chosen (or `none`). */
        using ChangeCallback = void ( * )( void *context, Choice &choice, std::size_t index );

        /**
         * @brief A choice of `items`, `selected` chosen (`none`, or one past
         * the end: nothing).
         */
        explicit Choice( std::vector<std::string> items = {}, std::size_t selected = 0 );
        ~Choice() override;
        Choice( const Choice & ) = delete;
        Choice &operator=( const Choice & ) = delete;
        Choice( Choice && ) = delete;
        Choice &operator=( Choice && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief Replace the items. The chosen one stays chosen while its
         * index is still one; else nothing is. An open list closes.
         */
        void set_items( std::vector<std::string> items );

        /** @brief The items. */
        [[nodiscard]] const std::vector<std::string> &items() const noexcept { return items_; }

        /**
         * @brief Choose item `index` (`none`, or one past the end: nothing);
         * the change callback is told when it changes.
         */
        void set_selected( std::size_t index );

        /** @brief The item chosen, or `none`. */
        [[nodiscard]] std::size_t selected() const noexcept { return selected_; }

        /** @brief The chosen item's text, or the placeholder. */
        [[nodiscard]] std::string_view text() const noexcept;

        /** @brief What the box shows when nothing is chosen. */
        void set_placeholder( std::string placeholder );

        /**
         * @brief Tell `callback` with `context` each item chosen, by a tap, a
         * key or `set_selected`; null tells nothing.
         */
        void set_on_change( ChangeCallback callback, void *context ) noexcept;

        /** @brief The skin's choice style it is drawn with. */
        void set_style( std::string style );

        /** @brief Open the list (a popup); nothing while it is in no Ui. */
        void open();

        /** @brief Close the list. */
        void close();

        /** @brief Whether the list is open. */
        [[nodiscard]] bool is_open() const noexcept { return list_ != nullptr; }

        /**
         * @brief The item the keys have reached in the open list, or `none`.
         */
        [[nodiscard]] std::size_t highlighted() const noexcept { return highlighted_; }

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        void focus_changed( bool focused ) override;
        [[nodiscard]] bool focusable() const noexcept override;

    private:
        friend class ChoiceList;
        /// From the open list: `index` chosen, the list closed.
        void choose( std::size_t index );
        [[nodiscard]] const std::string &style_name() const noexcept { return style_; }

        std::vector<std::string> items_;
        std::size_t selected_ = none;
        std::size_t highlighted_ = none;
        std::string placeholder_;
        std::string style_{ "default" };
        ChangeCallback callback_ = nullptr;
        void *context_ = nullptr;
        /// The open list's closed callback: it is gone.
        static void list_closed( void *choice ) noexcept;
        Popups *popups_ = nullptr;
        Widget *list_ = nullptr;
        std::optional<std::int64_t> press_;
        bool focused_ = false;
};

} // namespace sq::gui
