export module sq.gui:text_field;

export import :src.size;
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
 * @brief Single-line editable text input with cursor and composition support.
 *
 * A tap puts the caret where it lands. A finger held still selects the word
 * under it, dragging then grows the selection, and lifting shows the menu:
 * Cut, Copy, Paste and Select all (a long press on text selects first, then
 * shows the menu; Jesse, 2026-12-18). Shift with the arrows, Home and End
 * selects; Ctrl+A, Ctrl+C, Ctrl+X and Ctrl+V do the same as the menu. Typing,
 * pasting and deleting replace what is selected. The clipboard is the Ui's
 * (`clipboard_of`, the Stage's), unless `set_clipboard` gives another.
 */
class TextField final : public Widget, private SelectionHost
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'58'54'46U;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
     * @brief Construct a text field.
     * @param text Initial text content.
     */
        explicit TextField( std::string text = {} );

        /**
     * @brief Replace the field text and reset the cursor; copied into the
     * field's own, with no allocation when it is no longer than a text it held.
     * @param text New text content.
     */
        void set_text( std::string_view text );

        /**
     * @brief Read the current text.
     * @return Reference to the stored text.
     */
        [[nodiscard]] const std::string &text() const noexcept { return text_; }

        /**
     * @brief Read the cursor position.
     * @return Byte offset into the UTF-8 text, or text length at the end.
     */
        [[nodiscard]] std::size_t cursor() const noexcept { return selection_.caret().column; }

        /** @brief The caret at byte `at` (kept inside the text, on a character), nothing selected. */
        void set_cursor( std::size_t at ) noexcept;

        /** @brief Whether some text is selected (between the anchor and the cursor). */
        [[nodiscard]] bool has_selection() const noexcept { return selection_.has_selection(); }

        /** @brief Bytes `from` to `to` selected, the cursor at `to` (both kept inside the text). */
        void select( std::size_t from, std::size_t to ) noexcept;

        /** @brief All of the text selected. */
        void select_all() noexcept { selection_.select_all(); }

        /** @brief What is selected; empty when nothing is. */
        [[nodiscard]] std::string_view selected_text() const noexcept;

        /** @brief The clipboard Copy, Cut and Paste use instead of the Ui's; null: the Ui's. */
        void set_clipboard( app::ClipboardService *clipboard ) noexcept { clipboard_ = clipboard; }

        /**
         * @brief Read-only: a line that shows another's text (nvim's command
         * line in sqIDE). It takes no typing, and a touch leaves the focus
         * (and the keyboard) where it was, but it selects and copies; its
         * menu offers Paste only when `set_on_paste` is set.
         */
        void set_read_only( bool read_only ) noexcept { read_only_ = read_only; }
        [[nodiscard]] bool read_only() const noexcept { return read_only_; }

        /**
         * @brief The first tap chooses all the field has, as a browser's
         * address bar does: typing replaces it. The next tap puts the caret
         * where it lands. For a field whose text is replaced more often than
         * it is mended: a property of an editor, a name (1.78.0).
         */
        void set_select_on_focus( bool on ) noexcept { select_on_focus_ = on; }
        [[nodiscard]] bool select_on_focus() const noexcept { return select_on_focus_; }

        /** @brief The caret drawn though the field has no focus: where another's cursor is. */
        void set_caret_shown( bool shown ) noexcept { caret_shown_ = shown; }

        /** @brief What `set_on_paste` takes: `context`, the field, and the clipboard's text. */
        using PasteCallback = void ( * )( void *context, TextField &field, std::string_view text );

        /**
         * @brief Paste hands the clipboard's text to `callback` instead of
         * putting it in: for a read-only field whose text is another's
         * (sqIDE sends it to nvim). Null: Paste puts it in, as usual.
         */
        void set_on_paste( PasteCallback callback, void *context ) noexcept
        {
            pasted_ = callback;
            pasted_context_ = context;
        }

        /** @brief The selection onto the clipboard; false when nothing is selected or there is no clipboard. */
        bool copy();

        /** @brief The selection onto the clipboard and out of the text; false as `copy`. */
        bool cut();

        /** @brief The clipboard's text in at the caret, over the selection; false when it holds none. */
        bool paste();

        /** @brief What `set_on_commit` takes: `context`, and the field, whose `text()` is the edit. */
        using CommitCallback = void ( * )( void *context, TextField &field );

        /**
     * @brief What is told when an edit is finished: Enter (the keyboard's
     * Done), or the field losing focus after its text changed.
     * @param callback Called with `context` and this field; nullptr for none.
     * @param context Passed back as it is.
     */
        void set_on_commit( CommitCallback callback, void *context ) noexcept;

        /**
     * @brief Whether the field has focus: it is being edited.
     * @return true while focused.
     */
        [[nodiscard]] bool focused() const noexcept { return focused_; }

        /**
     * @brief Whether the text was changed and the change not finished yet
     * (no Enter, no leaving): the edit `set_on_commit` has still to be told.
     */
        [[nodiscard]] bool edited() const noexcept { return edited_; }

        /**
     * @brief Put back an edit that was not finished, as `set_text` and
     * `edited()` true: the Stage's, when a screen comes back. Told to
     * `set_on_commit` once it is finished.
     */
        void restore_edit( std::string_view text );

        /**
     * @brief Change the applied text-field style.
     * @param style Named text-field style to apply.
     */
        void set_style( std::string style );

        /**
     * @brief Report the style-driven minimum size.
     * @note Parameters match Widget::minimum_size: an active painter and the
     * skin providing the text-field style.
     * @return Minimum extent in logical units.
     */
        [[nodiscard]] Size minimum_size( Painter &, const Skin & ) const override;

        /**
     * @brief Report the text-plus-padding size.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing the selected text-field style and font.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        /**
     * @brief Paint the field background, text, cursor, and composition.
     * @note Parameters match the Widget::paint signature: the active painter,
     * the skin providing the text-field style, and the stage-space origin.
     */
        void paint( Painter &, const Skin &, float, float ) const override;

        /**
     * @brief Place the cursor from a pointer event.
     * @note The parameter matches Widget::pointer_event: a pointer payload in
     * widget-local coordinates.
     * @return true when the field handled the event.
     */
        bool pointer_event( const PointerEvent & ) override;

        /**
     * @brief Move the cursor and edit the text with keys.
     * @note Parameters match the Widget::key_down signature: a portable key
     * name and the modifier state at the time of the event.
     * @return true when the key was handled.
     */
        bool key_down( app::Key, app::KeyModifiers = {} ) override;

        /**
     * @brief Insert committed UTF-8 text at the cursor.
     * @note The parameter matches Widget::text_input: committed text to insert.
     * @return true when the text was inserted.
     */
        bool text_input( std::string_view ) override;

        /** @brief Ctrl+A, Ctrl+C, Ctrl+X and Ctrl+V: select all, copy, cut, paste. */
        bool key_text( std::string_view text, app::KeyModifiers modifiers ) override;

        /**
     * @brief Update the in-progress composition span.
     * @note Parameters match the Widget::text_editing signature: the current
     * composition text, its start offset, and its length.
     * @return true when the composition was handled.
     */
        bool text_editing( std::string_view, int, int ) override;

        /**
     * @brief Track focus to drive the focused style and underline state.
     * @note The parameter matches Widget::focus_changed: true when the widget
     * gained focus.
     */
        void focus_changed( bool ) override;

        /**
     * @brief Report focusability.
     * @return true; text fields take keyboard focus.
     */
        [[nodiscard]] bool focusable() const noexcept override;

        /**
     * @brief Request the platform text-input service while focused.
     * @return true; a focused text field always wants text input.
     */
        [[nodiscard]] bool wants_text_input() const noexcept override { return !read_only_; }

        /** @brief Where a tap, a hold or a drag landed, as bytes: they need the font to place. */
        void layout( Painter &painter, const Skin &skin ) override;

        /** @brief Counts a held finger toward a long press. */
        void act( double delta_seconds ) override;

        /** @brief A drag after a long press grows the selection: it is the field's, not a scroll. */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;

        /** @brief How long a finger is held still before it selects (seconds). */
        static constexpr double long_press = TextSelection::long_press;

        /** @brief The selection's handles, taps and menu (also for a test). */
        [[nodiscard]] TextSelection &selection() noexcept { return selection_; }

    private:
        /// The byte nearest `x` (the field's own units).
        [[nodiscard]] std::size_t offset_at( Painter &painter, const Skin &skin, float x ) const;
        /// What is selected out of the text; the cursor where it began. False when nothing was.
        bool erase_selection();
        /// The caret moved by a key: with Shift the selection grows, else it goes.
        void move_cursor( std::size_t to, bool extend ) noexcept;
        [[nodiscard]] app::ClipboardService *clipboard() noexcept;

        // What the selection asks (SelectionHost).
        [[nodiscard]] TextPosition selection_place( Painter &painter, const Skin &skin, float x,
                                                    float y ) const override;
        [[nodiscard]] std::pair<float, float> selection_point( Painter &painter, const Skin &skin,
                                                               TextPosition at ) const override;
        [[nodiscard]] float selection_row_height() const noexcept override
        {
            return std::max( 1.0F, height() - ( 2.0F * text_top_ ) );
        }
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_word( TextPosition at ) const noexcept override;
        [[nodiscard]] std::pair<TextPosition, TextPosition>
        selection_line( TextPosition /*at*/ ) const noexcept override
        {
            return { {}, selection_end() };
        }
        [[nodiscard]] TextPosition selection_end() const noexcept override
        {
            return { 0, text_.size() };
        }
        [[nodiscard]] bool selection_offers( SelectionCommand command ) const noexcept override;
        void selection_command( SelectionCommand command ) override;

        std::string text_;
        std::string style_{ "default" };
        void commit();

        app::ClipboardService *clipboard_{ nullptr };
        PasteCallback pasted_{ nullptr };
        void *pasted_context_{ nullptr };
        bool read_only_{ false };
        bool caret_shown_{ false };
        bool select_on_focus_{ false };
        /// Focused, and not tapped or typed in since: a tap chooses all of it.
        bool fresh_{ false };
        /// The text's top within the field, as the last layout centred it.
        float text_top_{ 0.0F };
        TextSelection selection_{ *this, *this };
        CommitCallback commit_{ nullptr };
        void *commit_context_{ nullptr };
        bool focused_{ false };
        bool edited_{ false };
        std::string composition_;
};

} // namespace sq::gui
