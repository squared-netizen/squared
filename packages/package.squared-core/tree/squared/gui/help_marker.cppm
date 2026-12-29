export module sq.gui:help_marker;

export import :popups;
export import :wrapped_text;
export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class FontResource;
class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief Dear ImGui's "(?)": a small round "?" beside what it explains; a tap
 * opens a card of its text under it (a popup: over it when there is no room,
 * a sheet at the bottom of a phone's screen when there is room neither
 * side), and a tap anywhere closes it. For what needs a sentence, where a
 * long-press tooltip (`Widget::set_tooltip`) is too hidden.
 */
class HelpMarker final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x48'45'4C'50U;

        explicit HelpMarker( std::string text = {} );
        ~HelpMarker() override;
        HelpMarker( const HelpMarker & ) = delete;
        HelpMarker &operator=( const HelpMarker & ) = delete;
        HelpMarker( HelpMarker && ) = delete;
        HelpMarker &operator=( HelpMarker && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief What its card says. */
        void set_text( std::string text );
        [[nodiscard]] const std::string &text() const noexcept { return text_; }

        /** @brief The skin's help marker style it is drawn with. */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief Open its card (a popup); nothing while it is in no Ui. */
        void open();
        /** @brief Close its card. */
        void close();
        [[nodiscard]] bool is_open() const noexcept { return card_ != nullptr; }

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;

    private:
        static void card_closed( void *marker ) noexcept;

        std::string text_;
        std::string style_{ "default" };
        Popups *popups_ = nullptr;
        Widget *card_ = nullptr;
        std::optional<std::int64_t> press_;
};

/**
 * @brief `text` in lines no wider than `width` (at spaces; a word wider than
 * it on a line of its own), as `painter` measures it with `font`.
 */
[[nodiscard]] std::vector<std::string> wrap_text( Painter &painter, std::string_view text,
                                                  float width, const FontResource *font );

/**
 * @brief How many lines wrap_text makes of `text`: the same walk, and no
 * strings made, so measuring a widget again allocates nothing.
 */
[[nodiscard]] std::size_t wrapped_line_count( Painter &painter, std::string_view text, float width,
                                              const FontResource *font );

} // namespace sq::gui
