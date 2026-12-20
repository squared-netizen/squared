export module sq.gui:selectable_text;

export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief Text to read and copy: wrapped at spaces to its width (a word wider
 * than it at a character), never cut, never edited, and never a button.
 *
 * A finger held on it selects the word under it; dragging then grows the
 * selection a word at a time; lifting copies what is selected to the
 * clipboard (`set_clipboard`) and says so (`set_on_copy`). A tap clears the
 * selection and tells its owner which byte it landed on (`set_on_tap`), so
 * a part of the text can act as a link: sqIDE opens a problem's file and
 * line from a tap on them. A drag that starts as a scroll stays the
 * scroller's; one after the hold is the text's.
 *
 * Not focusable: the keyboard and the focus stay where they were. Allocates
 * when its text changes and when it lays out at a new width.
 */
class SelectableText final : public Widget
{
    public:
        /** @brief Told the byte of the text a tap landed on (its end: past the text). */
        using Tapped = void ( * )( void *context, SelectableText &text,
                                   std::size_t offset ) noexcept;
        /** @brief Told what was just copied. */
        using Copied = void ( * )( void *context, SelectableText &text,
                                   std::string_view copied ) noexcept;

        /** @brief How long a finger is held still before it selects, in seconds. */
        static constexpr double long_press = 0.5;

        explicit SelectableText( std::string text = {} );

        void set_text( std::string text );
        [[nodiscard]] const std::string &text() const noexcept { return text_; }
        /** @brief Its colour; the skin's label text when none is set. */
        void set_color( std::optional<graphics::Color> color ) noexcept { color_ = color; }
        void set_clipboard( app::ClipboardService *clipboard ) noexcept { clipboard_ = clipboard; }
        void set_on_tap( Tapped tapped, void *context ) noexcept
        {
            tapped_ = tapped;
            tapped_context_ = context;
        }
        void set_on_copy( Copied copied, void *context ) noexcept
        {
            copied_ = copied;
            copied_context_ = context;
        }

        /** @brief Bytes `from` up to `to` selected (either order), kept at characters. */
        void select( std::size_t from, std::size_t to ) noexcept;
        void clear_selection() noexcept { anchor_ = caret_ = 0; }
        [[nodiscard]] bool has_selection() const noexcept { return anchor_ != caret_; }
        [[nodiscard]] std::string_view selected_text() const noexcept;
        /** @brief The byte at `x`, `y` (local), as the last layout wrapped the text. */
        [[nodiscard]] std::size_t offset_at( Painter &painter, const Skin &skin, float x,
                                             float y ) const;

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void act( double delta_seconds ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /** @brief After the hold, a drag selects: no scroller around it takes it. */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;

    private:
        /// A row as wrapped: the bytes [first, last) of the text.
        struct Row
        {
                std::size_t first = 0;
                std::size_t last = 0;
        };
        [[nodiscard]] std::vector<Row> wrap( Painter &painter, const Skin &skin,
                                             float width ) const;
        [[nodiscard]] float line_height( Painter &painter, const Skin &skin ) const;
        /// The word (letters, digits, `_`; else one character) around `at`.
        [[nodiscard]] std::pair<std::size_t, std::size_t> word_at( std::size_t at ) const noexcept;
        void hold_at( std::size_t at ) noexcept;
        void drag_to( std::size_t at ) noexcept;
        void copy();

        std::string text_;
        std::optional<graphics::Color> color_;
        std::vector<Row> rows_;
        float laid_width_ = -1.0F;
        float line_h_ = 0.0F;
        std::size_t anchor_ = 0;
        std::size_t caret_ = 0;
        /// The word first held: the selection never shrinks past it.
        std::pair<std::size_t, std::size_t> held_word_{};
        std::optional<std::int64_t> finger_;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        double held_ = 0.0;
        bool moved_ = false;
        bool pressed_long_ = false;
        /// A hold or a drag to place at the next layout, where the painter is.
        std::optional<std::pair<float, float>> hold_;
        std::optional<std::pair<float, float>> drag_;
        bool copy_on_layout_ = false;
        app::ClipboardService *clipboard_ = nullptr;
        Tapped tapped_ = nullptr;
        void *tapped_context_ = nullptr;
        std::optional<std::pair<float, float>> tap_;
        Copied copied_ = nullptr;
        void *copied_context_ = nullptr;
};

} // namespace sq::gui
