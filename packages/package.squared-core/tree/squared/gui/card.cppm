export module sq.gui:card;

export import :src.size;
export import :src.drawable_ptr;
export import :widget;
export import :wrapped_text;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
class FontResource;

/**
 * @brief A card: a panel with a title over quieter lines (each a paragraph,
 * wrapped to the card's width), tapped as a whole, as a button is. A list
 * of things to choose from (workspaces, templates) is a column of them.
 *
 * It prefers its lines unwrapped; given less room, they wrap, and its
 * height at a width is `height_for_width`, which its parent asks.
 *
 * It may have a picture (`set_picture`): a drawable at its left, a square
 * `picture_size` across (the touch size when 0), its text beside it, the
 * card at least as tall as the picture. A game's look list shows each
 * thing's tile there.
 *
 * It may have actions (`set_actions`): small buttons in rows under its
 * lines, each at least the touch size high, drawn as the skin's default
 * button, so they read as buttons on the card and not as the card. A tap
 * on one calls `set_on_action`'s function with its place; a tap anywhere
 * else on the card is the card's own. A file manager's card shows Open and
 * Share there, a game's look list a door's Open and Peek. A card with no
 * tap of its own (no callback), only actions, is never drawn pressed, and
 * a press on its body is left to what holds it (a pane that scrolls).
 */
class Card final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x43'41'52'44U; // "CARD"

        /** @brief What a tap (or Enter, or Space, while focused) does. */
        using Callback = std::function<void()>;
        /** @brief An action's button tapped: its place in `set_actions`' list. */
        using Action = void ( * )( void *context, std::size_t index ) noexcept;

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
        /** @brief Its action buttons' labels, in order; empty: none. */
        void set_actions( std::vector<std::string> actions );
        [[nodiscard]] const std::vector<std::string> &actions() const noexcept { return actions_; }
        void set_on_action( Action action, void *context ) noexcept
        {
            action_ = action;
            action_context_ = context;
        }
        /**
         * @brief Each action's button style, by the skin's names ("danger",
         * "warning", "accent"), in the order of `set_actions`; an
         * action with none, or an empty name, is "default". A build's count
         * of errors drawn red and of warnings orange (sqIDE's Home).
         */
        void set_action_styles( std::vector<std::string> styles );
        [[nodiscard]] const std::vector<std::string> &action_styles() const noexcept
        {
            return action_styles_;
        }
        /** @brief Where action `index`'s button is, in the card's own units (empty before a paint). */
        [[nodiscard]] Rectangle action_bounds( std::size_t index ) const noexcept;
        /** @brief A picture at its left, `size` across (0: the touch size); empty: none. */
        void set_picture( DrawablePtr picture, float size = 0.0F );
        [[nodiscard]] const DrawablePtr &picture() const noexcept { return picture_; }

        /** @brief The skin's card style it is drawn with ("default"). */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief Held down, now. */
        [[nodiscard]] bool pressed() const noexcept { return pressed_; }

        /** @brief Its title's width or the touch size, and the height of its lines at that. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Every line on one line. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Its lines wrapped to `width`, the padding inside it. */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /** @brief Enter or Space, while focused: as a tap. */
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        [[nodiscard]] bool focusable() const noexcept override;
        void focus_changed( bool focused ) override;

    private:
        /** @brief Its height when what it says wraps to `width` (its whole width). */
        [[nodiscard]] float height_at( Painter &painter, const Skin &skin, float width ) const;
        /** @brief The picture's side, 0 without one. */
        [[nodiscard]] float picture_side( const Skin &skin ) const noexcept;

        /** @brief The title and lines wrapped to `inner` in `font`, kept until either changes. */
        void wrap_for( Painter &painter, float inner, const FontResource *font ) const;

        std::string title_;
        std::vector<std::string> lines_;
        /// What paint() drew last, kept so a frame that changes nothing allocates nothing.
        mutable WrappedText wrapped_title_;
        /// Every paragraph's lines, one after another, and where each
        /// paragraph's end (a count of lines): reused at each new width.
        mutable WrappedText wrapped_lines_;
        mutable std::vector<std::size_t> paragraph_ends_;
        mutable float wrapped_inner_ = -1.0F;
        mutable const FontResource *wrapped_font_ = nullptr;
        std::vector<std::string> actions_;
        std::vector<std::string> action_styles_;
        Action action_ = nullptr;
        void *action_context_ = nullptr;
        /// Each action's button, in the card's units, from the last layout of them.
        mutable std::vector<Rectangle> action_rects_;
        mutable float actions_width_ = -1.0F;
        /// Where the first row of actions starts, in the card's units (set when painted).
        mutable float actions_left_ = 0.0F;
        mutable float actions_top_ = 0.0F;
        /// The action held down (-1: none).
        std::ptrdiff_t pressed_action_ = -1;
        /** @brief The actions' buttons laid in rows `inner` wide; their height. */
        float place_actions( Painter &painter, const Skin &skin, float inner ) const;
        Callback callback_;
        DrawablePtr picture_;
        float picture_size_ = 0.0F;
        std::string style_{ "default" };
        bool pressed_ = false;
        bool focused_ = false;
};

} // namespace sq::gui
