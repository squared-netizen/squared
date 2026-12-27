export module sq.gui:selectable_text;

export import :text_selection;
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
 * It selects as every squared text does (TextSelection): a finger held on
 * it selects the word under it and shows a handle at each end; dragging
 * then grows the selection a word at a time; lifting shows the menu, Copy
 * and Select all. Each handle moves its end a character at a time, and a
 * tap inside the selection grows it to the line, then all of it. Copy puts
 * it on the clipboard (`set_clipboard`) and says so (`set_on_copy`);
 * nothing is copied before. A tap outside the selection clears it and tells
 * its owner which byte it landed on (`set_on_tap`), so a part of the text
 * can act as a link: sqIDE opens a problem's file and line from a tap on
 * them. A drag that starts as a scroll stays the scroller's; one after the
 * hold, or on a handle, is the text's.
 *
 * A touch leaves the focus and the keyboard where they were
 * (focus_on_touch is false); keys can still bring the focus to it, where
 * Ctrl+A selects all of it and Ctrl+C copies. Allocates
 * when its text changes and when it lays out at a new width.
 */
class SelectableText final : public Widget, private SelectionHost
{
    public:
        /** @brief Told the byte of the text a tap landed on (its end: past the text). */
        using Tapped = void ( * )( void *context, SelectableText &text,
                                   std::size_t offset ) noexcept;
        /** @brief Told what was just copied. */
        using Copied = void ( * )( void *context, SelectableText &text,
                                   std::string_view copied ) noexcept;

        /** @brief How long a finger is held still before it selects, in seconds. */
        static constexpr double long_press = TextSelection::long_press;

        explicit SelectableText( std::string text = {} );

        void set_text( std::string_view text );
        [[nodiscard]] const std::string &text() const noexcept { return text_; }
        /** @brief Its colour; the skin's label text when none is set. */
        void set_color( std::optional<graphics::Color> color ) noexcept { color_ = color; }
        /**
     * @brief Drawn in the muted text colour, as a muted Label is (a set
     * colour wins): a secondary line, such as what a screen ran.
     */
        void set_muted( bool muted ) noexcept { muted_ = muted; }
        [[nodiscard]] bool muted() const noexcept { return muted_; }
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
        void clear_selection() noexcept { selection_.set_caret( {} ); }
        [[nodiscard]] bool has_selection() const noexcept { return selection_.has_selection(); }
        [[nodiscard]] std::string_view selected_text() const noexcept;
        /** @brief The selection onto the clipboard; false when nothing is selected or it refused. */
        bool copy();
        /** @brief The selection's handles, taps and menu (also for a test). */
        [[nodiscard]] TextSelection &selection() noexcept { return selection_; }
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
        [[nodiscard]] bool focusable() const noexcept override { return true; }
        /** @brief Ctrl+A selects all of it, Ctrl+C copies, when it has the focus. */
        bool key_text( std::string_view text, app::KeyModifiers modifiers ) override;

    private:
        /// A row as wrapped: the bytes [first, last) of the text.
        struct Row
        {
                std::size_t first = 0;
                std::size_t last = 0;
        };
        /// Its rows at `width`, into `rows` (cleared first): its
        /// storage stays, so wrapping again allocates nothing once
        /// it has held as many rows.
        void wrap( Painter &painter, const Skin &skin, float width, std::vector<Row> &rows ) const;
        [[nodiscard]] float line_height( Painter &painter, const Skin &skin ) const;
        /// The word (letters, digits, `_`; else one character) around `at`.
        [[nodiscard]] std::pair<std::size_t, std::size_t> word_at( std::size_t at ) const noexcept;
        /// The row `at` is drawn on.
        [[nodiscard]] std::size_t row_of( std::size_t at ) const noexcept;

        // What the selection asks (SelectionHost).
        [[nodiscard]] TextPosition selection_place( Painter &painter, const Skin &skin, float x,
                                                    float y ) const override;
        [[nodiscard]] std::pair<float, float> selection_point( Painter &painter, const Skin &skin,
                                                               TextPosition at ) const override;
        [[nodiscard]] float selection_row_height() const noexcept override { return line_h_; }
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_word( TextPosition at ) const noexcept override;
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_line( TextPosition at ) const noexcept override;
        [[nodiscard]] TextPosition selection_end() const noexcept override
        {
            return { 0, text_.size() };
        }
        [[nodiscard]] bool selection_offers( SelectionCommand command ) const noexcept override
        {
            return command == SelectionCommand::copy || command == SelectionCommand::select_all;
        }
        void selection_command( SelectionCommand command ) override;

        std::string text_;
        std::optional<graphics::Color> color_;
        bool muted_ = false;
        std::vector<Row> rows_;
        /// Rows wrapped to measure (height_for_width, a tap before
        /// layout), kept for their storage.
        mutable std::vector<Row> measured_;
        float laid_width_ = -1.0F;
        float line_h_ = 0.0F;
        TextSelection selection_{ *this, *this };
        app::ClipboardService *clipboard_ = nullptr;
        Tapped tapped_ = nullptr;
        void *tapped_context_ = nullptr;
        Copied copied_ = nullptr;
        void *copied_context_ = nullptr;
};

} // namespace sq::gui
