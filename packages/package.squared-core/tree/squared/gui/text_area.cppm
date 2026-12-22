export module sq.gui:text_area;

export import :src.size;
export import :text_model;
export import :text_selection;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class FontResource;
class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief Lines of text to read or edit: its own TextBuffer, or a model of the
 * app's (`set_model`: a build's log, nvim's grid), shown read-only.
 *
 * Only the lines in view are drawn. A drag scrolls it either way; a tap puts
 * the caret where it lands; a long press selects the word there and, once
 * lifted, shows the menu: Cut, Copy, Paste and Select all (Copy and Select
 * all when read-only). Keys move the caret (with Shift, they select), Enter
 * breaks the line, Backspace and Delete join lines; Ctrl+A, C, X, V, Z and
 * Y select all, copy, cut, paste, undo and redo. `select_all`, `undo`,
 * `redo`, `copy`, `cut`, `paste` and `selected_text` are for a screen's
 * buttons. The clipboard is the Ui's (`clipboard_of`) unless
 * `set_clipboard` gives another. Drawn with the skin's text field style.
 *
 * UI thread only, like every widget: nothing in it waits, locks or starts a
 * thread. A model it shows is the UI's too: the app's model thread sends
 * lines as telegrams, and the UI side adds them to the TextModel (bumping its
 * version) as it drains them. An edit goes back the same way, as a telegram
 * from `set_on_change`, never by the model thread reading the buffer.
 *
 * Open for a derived editor (CodeEditor): it may take keys and typed text
 * first (vim's modes: in normal mode a typed `d` is a command) and edit
 * through the protected calls below.
 */
class TextArea : public Widget, private SelectionHost
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'41'52'45U; // "TARE"

        /// The text changed, by a key, a tap's edit, undo or redo.
        using Changed = void ( * )( void *context, TextArea &area ) noexcept;

        explicit TextArea( std::string_view text = {} );

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief Its own text anew (back to its own buffer if it showed a model). */
        void set_text( std::string_view text );
        /** @brief What it shows, lines joined by '\n'. */
        [[nodiscard]] std::string text() const;

        /** @brief Show `model` (the app keeps it alive), read-only; null: its own buffer again. */
        void set_model( const TextModel *model );
        [[nodiscard]] const TextModel &model() const noexcept;
        /** @brief Its own buffer; null while it shows a model. */
        [[nodiscard]] TextBuffer *buffer() noexcept;

        void set_read_only( bool read_only ) noexcept;
        /** @brief Read-only: set so, or showing a model. */
        [[nodiscard]] bool read_only() const noexcept;

        /** @brief Line numbers in a gutter at the left. */
        void set_line_numbers( bool on ) noexcept;

        [[nodiscard]] TextPosition caret() const noexcept { return caret_; }
        /** @brief The caret at `at` (kept inside the text), nothing selected. */
        void set_caret( TextPosition at ) noexcept;
        [[nodiscard]] bool has_selection() const noexcept { return anchor_ != caret_; }
        /** @brief From `from` to `to`, the caret at `to`. */
        void select( TextPosition from, TextPosition to ) noexcept;
        void select_all() noexcept;
        [[nodiscard]] std::string selected_text() const;
        /** @brief The clipboard Copy, Cut and Paste use instead of the Ui's; null: the Ui's. */
        void set_clipboard( app::ClipboardService *clipboard ) noexcept { clipboard_ = clipboard; }
        /** @brief The selection onto the clipboard; false when nothing is selected or there is no clipboard. */
        bool copy();
        /** @brief The selection onto the clipboard and out of the text (not when read-only). */
        bool cut();
        /** @brief The clipboard's text in at the caret, over the selection (not when read-only). */
        bool paste();

        /** @brief Typed or pasted: put in at the caret, over what is selected. */
        void insert( std::string_view text );

        bool undo();
        bool redo();

        /** @brief How far it is scrolled, in logical units. */
        [[nodiscard]] float scroll_x() const noexcept { return scroll_x_; }
        [[nodiscard]] float scroll_y() const noexcept { return scroll_y_; }
        void set_scroll( float x, float y ) noexcept;
        /** @brief A line's height, from the last layout. */
        [[nodiscard]] float line_height() const noexcept { return line_height_; }

        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }

        void set_style( std::string style );

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void act( double delta_seconds ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /// A drag on it moves its text: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        /** @brief The selection's handles, taps and menu (also for a test). */
        [[nodiscard]] TextSelection &selection() noexcept { return selection_; }
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        bool text_input( std::string_view text ) override;
        /** @brief Ctrl+A, C, X, V, Z and Y. */
        bool key_text( std::string_view text, app::KeyModifiers modifiers ) override;
        bool text_editing( std::string_view text, int, int ) override;
        void focus_changed( bool focused ) override;
        [[nodiscard]] bool focusable() const noexcept override;
        [[nodiscard]] bool wants_text_input() const noexcept override { return !read_only(); }
        /** @brief Tapped, focused, read-only too: its selection and keys are its own. */
        [[nodiscard]] bool focus_on_touch() const noexcept override { return true; }

    protected:
        [[nodiscard]] TextPosition clamp( TextPosition at ) const noexcept;
        /// The caret moved (by a key, a motion): `extend`, the selection grows; else it goes.
        void move_caret( TextPosition to, bool extend ) noexcept;
        /// What is selected, erased from its own buffer; the caret where it began.
        void erase_selection();
        /// The text changed: shown again, the caret in view, and told.
        void changed();

    private:
        void clamp_scroll() noexcept;
        [[nodiscard]] float text_left() const noexcept { return padding_ + gutter_; }
        /// Where (`x`, `y`) falls in the text, measured with `painter`.
        [[nodiscard]] TextPosition position_at( Painter &painter, const FontResource *font, float x,
                                                float y ) const;
        void scroll_to_caret( Painter &painter, const FontResource *font ) noexcept;
        [[nodiscard]] app::ClipboardService *clipboard() noexcept;

        // What the selection asks (SelectionHost).
        [[nodiscard]] TextPosition selection_place( Painter &painter, const Skin &skin, float x,
                                                    float y ) const override;
        [[nodiscard]] std::pair<float, float> selection_point( Painter &painter, const Skin &skin,
                                                               TextPosition at ) const override;
        [[nodiscard]] float selection_row_height() const noexcept override { return line_height_; }
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_word( TextPosition at ) const noexcept override;
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_line( TextPosition at ) const noexcept override;
        [[nodiscard]] TextPosition selection_end() const noexcept override;
        [[nodiscard]] bool selection_offers( SelectionCommand command ) const noexcept override;
        void selection_command( SelectionCommand command ) override;

        app::ClipboardService *clipboard_ = nullptr;

        TextBuffer own_;
        const TextModel *model_ = nullptr;
        std::uint64_t seen_version_ = 0;
        TextSelection selection_{ *this, *this };
        /// The selection's own: every edit and key moves them there.
        TextPosition &caret_ = selection_.caret_place();
        TextPosition &anchor_ = selection_.anchor_place();
        std::string style_{ "default" };
        std::string composition_;
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        /// From the last layout.
        float line_height_ = 16.0F;
        float padding_ = 8.0F;
        float gutter_ = 0.0F;
        float widest_ = 0.0F;
        float scroll_x_ = 0.0F;
        float scroll_y_ = 0.0F;
        bool read_only_ = false;
        bool line_numbers_ = false;
        bool focused_ = false;
        /// Measured at the next layout: the caret brought into view.
        bool reveal_ = false;
        /// The scroll when a finger went down: a drag scrolls from it.
        float down_scroll_x_ = 0.0F;
        float down_scroll_y_ = 0.0F;
};

} // namespace sq::gui
