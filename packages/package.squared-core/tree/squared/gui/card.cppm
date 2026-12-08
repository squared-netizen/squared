export module sq.gui:card;

export import :src.size;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;

/**
 * @brief A card: a panel with a title over quieter lines (each a paragraph,
 * wrapped to the card's width), tapped as a whole, as a button is. A list
 * of things to choose from (workspaces, templates) is a column of them.
 *
 * Its height is its lines' at its width: until it is laid out it asks for
 * them unwrapped; laid out, for what they wrap to, its parent laying it out
 * again the next frame when that changed (`act`), as Flow does.
 */
class Card final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x43'41'52'44U; // "CARD"

        /** @brief What a tap (or Enter, or Space, while focused) does. */
        using Callback = std::function<void()>;

        explicit Card( std::string title = {}, Callback callback = {} );

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        void set_title( std::string title );
        [[nodiscard]] const std::string &title() const noexcept { return title_; }

        /** @brief The quieter lines under the title, each a paragraph, wrapped. */
        void set_lines( std::vector<std::string> lines );
        [[nodiscard]] const std::vector<std::string> &lines() const noexcept { return lines_; }

        void set_on_click( Callback callback );

        /** @brief The skin's card style it is drawn with ("default"). */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief Held down, now. */
        [[nodiscard]] bool pressed() const noexcept { return pressed_; }

        /** @brief Its title's width or the touch size, and the height of its lines at that. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Every line on one line until laid out; then wrapped at its width. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        /** @brief Laid out again when its last layout wrapped to another height. */
        void act( double delta_seconds ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /** @brief Enter or Space, while focused: as a tap. */
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        [[nodiscard]] bool focusable() const noexcept override;
        void focus_changed( bool focused ) override;

    private:
        /** @brief Its height when what it says wraps to `width` (its whole width). */
        [[nodiscard]] float height_at( Painter &painter, const Skin &skin, float width ) const;

        std::string title_;
        std::vector<std::string> lines_;
        Callback callback_;
        std::string style_{ "default" };
        bool pressed_ = false;
        bool focused_ = false;
        float height_ = 0.0F; ///< what its last layout wrapped to
        bool laid_out_ = false;
        bool relayout_ = false;
};

} // namespace sq::gui
