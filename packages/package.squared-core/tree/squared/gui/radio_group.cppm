export module sq.gui:radio_group;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Flow;
class Painter;
class RadioButton;
class Skin;

/**
 * @brief One of its items, each a radio button: every item in sight, where a
 * Choice shows only the one chosen (1.79.0). For two to five items; more are
 * a Choice's. HTML's radio buttons, Android's RadioGroup.
 *
 * One item is chosen, or none at first; a tap on the one chosen leaves it
 * chosen. Its items are one under another, or in a row that wraps
 * (`set_across`).
 */
class RadioGroup final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x52'41'44'49U; // "RADI"

        /** @brief No item: nothing is chosen. */
        static constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

        /** @brief What `set_on_change` takes: `context`, the group, and the item chosen. */
        using ChangeCallback = void ( * )( void *context, RadioGroup &group, std::size_t index );

        /** @brief A group of `items`, `selected` chosen (`none`: nothing). */
        explicit RadioGroup( std::vector<std::string> items = {}, std::size_t selected = none );

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief Other items; the one chosen stays while its index is still one. */
        void set_items( std::vector<std::string> items );
        [[nodiscard]] const std::vector<std::string> &items() const noexcept { return items_; }

        /** @brief Choose item `index` (`none`, or past the end: nothing); told when it changes. */
        void set_selected( std::size_t index );
        [[nodiscard]] std::size_t selected() const noexcept { return selected_; }

        /** @brief Side by side, wrapping (true), or one under another (false, the default). */
        void set_across( bool across );
        [[nodiscard]] bool across() const noexcept;

        /** @brief Tell `callback` with `context` each item chosen; null tells nothing. */
        void set_on_change( ChangeCallback callback, void *context ) noexcept
        {
            callback_ = callback;
            context_ = context;
        }

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;
        void layout( Painter &painter, const Skin &skin ) override;

    private:
        void build();
        void tapped( std::size_t index, bool on );
        void show();

        std::vector<std::string> items_;
        std::vector<RadioButton *> buttons_;
        Flow *flow_ = nullptr;
        std::size_t selected_ = none;
        ChangeCallback callback_ = nullptr;
        void *context_ = nullptr;
        bool showing_ = false; ///< the buttons set to what is chosen: not a tap's
};

} // namespace sq::gui
