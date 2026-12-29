export module sq.code:code_view;

export import :code_glyphs;
export import :edit_text;
export import :lexer;
export import :lsp_client;
export import :snippet;
import sq.app;
import sq.gui;
import std;

export namespace sq::code
{

/**
 * @brief Keys, typed text and taps, for an editor that owns the text instead
 * of the view (Vim mode: nvim over its RPC channel, NvimMode; another, or the
 * app's own). It edits the text (EditText::replace_lines) and moves the caret
 * (CodeView::show_cursor); the view only shows them.
 */
class KeySink
{
    public:
        virtual ~KeySink() = default;
        virtual bool key( app::Key key, app::KeyModifiers modifiers ) = 0;
        virtual bool text( std::string_view text, app::KeyModifiers modifiers ) = 0;
        /** @brief A tap at `at`: where the editor's cursor goes. */
        virtual void tapped( gui::TextPosition at ) = 0;
        /**
         * @brief Whether a tap brings the soft keyboard up: true for text
         * that is typed into, false where taps follow links or open entries
         * (help, a list) and nothing is typed.
         */
        [[nodiscard]] virtual bool keyboard_on_tap() const noexcept { return true; }
        /**
         * @brief The selection out of the text, the editor's own delete (the
         * view's cut has put it on the clipboard first). False when it can't.
         */
        virtual bool cut() = 0;
        /**
         * @brief A selection made on the view by touch (a long press, a
         * handle dragged, Select all): `from` to `to`, `to` not in it, made
         * the editor's own (Vim's visual mode over it), so the editor's cut
         * and paste take it. `from == to`: nothing selected any more, the
         * cursor there (a tap after a touch selection).
         */
        virtual void selected( gui::TextPosition from, gui::TextPosition to ) = 0;
        /**
         * @brief A tap on the marker of the fold after line `head`, when the
         * editor tells the view its folds (CodeView::tell_folds): the editor
         * opens it, and tells the view its folds again. False: the view
         * opens it itself.
         */
        virtual bool fold_opened( std::size_t /*head*/ ) { return false; }
};

/** @brief How the caret is drawn: a bar (inserting), a block (Vim's normal mode), a line under. */
enum class CaretShape : std::uint8_t { bar, block, underline };

/**
 * @brief Code, shown: a TextModel's lines in a monospace font, with line
 * numbers in a gutter, a band behind the current line and a rule at each
 * indent level. Read-only for now (build step 1: docs/developer/code.md).
 *
 * Only the lines in view are looked at, so a model of any size (MappedText)
 * scrolls as fast as a short one. A drag scrolls it, pixel by pixel; let go
 * moving, it flings on and slows. The gutter stays put when it scrolls
 * across. A tap makes its line the current one; the arrows and Page keys
 * move it, the view following.
 *
 * Its text is drawn glyph by glyph from a CodeGlyphs (the app's font; the
 * view asks it for the size `font_size` makes at the window's density).
 * Every colour is the skin's code style (gui::CodeStyle, from the look).
 * Tabs go to the next multiple of `tab_width` columns. A model and glyphs
 * given are the app's, kept alive while the view shows them.
 */
class CodeView final : public gui::Widget
{
    public:
        CodeView() = default;

        /** @brief Show `model` (the app keeps it), read-only; null: nothing. Back to its top. */
        void set_model( const gui::TextModel *model ) noexcept;
        /** @brief Show and edit `text` (the app keeps it); null: nothing. Back to its top. */
        void set_text( EditText *text ) noexcept;
        [[nodiscard]] EditText *text() noexcept { return text_; }
        /** @brief Typing goes in: an EditText is shown, and it is ready. */
        [[nodiscard]] bool editable() const noexcept { return text_ != nullptr && text_->ready(); }

        /// The text changed (typed, erased, undone).
        using Changed = void ( * )( void *context, CodeView &view ) noexcept;
        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }
        /// Ctrl+S: the app saves.
        using Save = void ( * )( void *context, CodeView &view ) noexcept;
        void set_on_save( Save save, void *context ) noexcept
        {
            save_ = save;
            save_context_ = context;
        }

        /** @brief Where typing goes in. */
        [[nodiscard]] gui::TextPosition caret() const noexcept { return caret_; }
        /** @brief The caret at `at` (kept inside), its line current, in view; nothing selected. */
        void set_caret( gui::TextPosition at ) noexcept;

        /** @brief The platform's clipboard (the app's: Stage::clipboard), for Cut, Copy, Paste. */
        void set_clipboard( app::ClipboardService *clipboard ) noexcept { clipboard_ = clipboard; }
        /** @brief Where the selection began: the caret when nothing is selected. */
        [[nodiscard]] gui::TextPosition anchor() const noexcept { return anchor_; }
        [[nodiscard]] bool has_selection() const noexcept { return anchor_ != caret_; }
        /** @brief From `from` to `to` selected, the caret at `to`. */
        void select( gui::TextPosition from, gui::TextPosition to ) noexcept;
        void select_all() noexcept;
        /** @brief What is selected, lines joined by '\n'. */
        [[nodiscard]] std::string selected_text() const;
        /** @brief The selection to the clipboard (and, for cut, out of the text:
         * with a key sink, by the sink's own cut). */
        bool copy();
        bool cut();
        /** @brief The clipboard's text in at the caret, over what is selected. */
        bool paste();
        /**
         * @brief The bar over the selection (Cut, Copy, Paste, Select all) is
         * up. A long press selects the word there and brings it, with or
         * without a key sink (Vim keys) and with no keyboard (help, a list):
         * the handles then move either end. Cut and Paste are greyed where
         * nothing is typed (`KeySink::keyboard_on_tap` false).
         */
        [[nodiscard]] bool bar_shown() const noexcept;
        /** @brief Keys, text and taps to `sink` (null: the view edits again). With
         *  one, the view never edits the text itself: what is typed or pasted
         *  goes to the sink, and cut, undo and redo are the sink's to do. */
        void set_key_sink( KeySink *sink ) noexcept;
        [[nodiscard]] KeySink *key_sink() const noexcept { return sink_; }
        void set_caret_shape( CaretShape shape ) noexcept { shape_ = shape; }
        /**
         * @brief Text drawn faint after the caret, in no line of the text:
         * what a key would put in there (a completion's rest). Its owner sets
         * it where it fits (the caret at the end of its line) and clears it
         * as the text or the caret moves; empty: none.
         */
        void set_ghost( std::string text )
        {
            if( text != ghost_ ) {
                ghost_ = std::move( text );
                request_frame(); // set from another widget's act(): drawn again
            }
        }
        [[nodiscard]] const std::string &ghost() const noexcept { return ghost_; }
        /// Alt and the ghost's key typed while a ghost shows: the owner puts
        /// it in (taken before a key sink, which never sees that key).
        using GhostTaken = void ( * )( void *context, CodeView &view ) noexcept;
        void set_on_ghost_taken( GhostTaken taken, void *context ) noexcept
        {
            ghost_taken_ = taken;
            ghost_context_ = context;
        }
        /** @brief The letter typed with Alt that takes the ghost (`l`: Alt+l),
         *  and moves to a form's next stop; `back` (`h`) to its previous. */
        void set_ghost_key( char key, char back = 'h' ) noexcept
        {
            ghost_key_ = key;
            back_key_ = back;
        }
        [[nodiscard]] char ghost_key() const noexcept { return ghost_key_; }

        /**
         * @brief A form (a snippet) put in at the caret, its `typed` bytes
         * before the caret (the word typed so far) replaced: its text, each
         * line after the first at the caret line's indent, as one undo step,
         * and its first stop selected so typing replaces it. Alt and the
         * ghost's key then move to the next stop, Alt and the back key to the
         * one before; reaching the last (`$0`) ends it, as Escape does. Stops
         * are kept through every edit (EditText's marks). For a view with no
         * key sink (with one, its editor has its own: nvim's vim.snippet).
         */
        bool put_snippet( const Snippet &snippet, std::size_t typed );
        [[nodiscard]] bool snippet_active() const noexcept { return !stops_.empty(); }
        /** @brief To the next stop (true), or past the last: ended. */
        bool next_stop();
        bool previous_stop();
        void end_snippet() noexcept;
        [[nodiscard]] CaretShape caret_shape() const noexcept { return shape_; }
        /** @brief The caret where a sink's editor has it, and its selection (`anchor`: Vim's visual mode). */
        void show_cursor( gui::TextPosition caret,
                          std::optional<gui::TextPosition> anchor ) noexcept;

        /** @brief Typed or pasted: put in at the caret. */
        void insert( std::string_view text );
        bool undo();
        bool redo();
        [[nodiscard]] const gui::TextModel *model() const noexcept { return model_; }

        /** @brief Draw with `glyphs` (the app keeps them), at `pixels_per_unit` (the window's density). */
        void set_glyphs( CodeGlyphs *glyphs, float pixels_per_unit ) noexcept;
        /** @brief The code's size, in logical units: a line about this tall. */
        void set_font_size( float units ) noexcept;
        [[nodiscard]] float font_size() const noexcept { return font_size_; }
        void set_tab_width( std::uint8_t columns ) noexcept;
        /** @brief Tab and new indents put in tabs (off by default: spaces, a tab width). */
        void set_indent_tabs( bool on ) noexcept { indent_tabs_ = on; }
        [[nodiscard]] bool indent_tabs() const noexcept { return indent_tabs_; }
        [[nodiscard]] std::uint8_t tab_width() const noexcept { return tab_width_; }
        /** @brief Long lines wrapped at the view's edge, a character at a time (off
         *  by default: they go on, and the view scrolls across, with a mark,
         *  `›` or `‹`, in the edge's cell of each line that goes on past it). A file of more
         *  than `most_wrapped_lines` lines is not wrapped: its rows would be
         *  counted again at every edit. */
        void set_wrap( bool on ) noexcept;
        [[nodiscard]] bool wrap() const noexcept { return wrap_; }
        static constexpr std::size_t most_wrapped_lines = 20'000;
        /** @brief Only the lines `depth` deep or less shown (line_depths: braces
         *  in C++ and JSON, the indent elsewhere); `all_depths` (the default)
         *  shows every line. Each run of deeper lines folds after the line
         *  above it, which ends with a muted "⋯ n" (n lines hidden); a tap
         *  there opens the run. The caret's line, and the current line, are
         *  never hidden: a run they move into opens. Opened runs fold again
         *  when the depth is set, the text gets or loses lines, or another
         *  model is shown. */
        void set_depth( std::size_t depth ) noexcept;
        [[nodiscard]] std::size_t depth() const noexcept { return depth_; }
        static constexpr std::size_t all_depths = static_cast<std::size_t>( -1 );
        /// A folded run: the line above it (shown, ending with the marker),
        /// and how many lines after it are hidden.
        struct Fold
        {
                std::uint32_t head = 0;
                std::uint32_t lines = 0;

                friend bool operator==( const Fold &, const Fold & ) = default;
        };
        /** @brief The runs `set_depth`'s depth hides, in order, opened or
         *  not: for a key sink's editor to make its own folds of (none at
         *  `all_depths`). */
        [[nodiscard]] std::vector<Fold> depth_folds() const;
        /**
         * @brief The folds a key sink's editor has closed (nvim's): from now
         * until the sink changes, the view hides these runs and no others,
         * its depth folding nothing itself. The caret is the editor's to
         * keep out of them (no run opens round it), and a tap on a marker
         * goes to the sink (KeySink::fold_opened). `closed` in order, none
         * inside another; runs past the last line are cut there.
         */
        void tell_folds( std::vector<Fold> closed ) noexcept;
        /** @brief The folds are the key sink's (`tell_folds`, since the sink was set). */
        [[nodiscard]] bool folds_told() const noexcept { return told_; }
        /** @brief The run folded after `head` shown (nothing when none is). */
        void open_fold( std::size_t head ) noexcept;
        /** @brief Line `line` is hidden in a folded run. */
        [[nodiscard]] bool hidden( std::size_t line ) const noexcept;
        /** @brief Typing an opening bracket or quote puts its closer after it (on by default). */
        void set_auto_close( bool on ) noexcept { auto_close_ = on; }
        [[nodiscard]] bool auto_close() const noexcept { return auto_close_; }
        /** @brief The language its colours are lexed as (language_for a file's path). */
        void set_language( Language language ) noexcept { language_ = language; }
        [[nodiscard]] Language language() const noexcept { return language_; }
        void set_style( std::string style );

        /// The code's size changed by a pinch: the new `font_size`, to keep.
        using Zoomed = void ( * )( void *context, float font_size ) noexcept;
        void set_on_zoom( Zoomed zoomed, void *context ) noexcept
        {
            zoomed_ = zoomed;
            zoomed_context_ = context;
        }
        /** @brief The least and most a pinch makes `font_size`, in logical units. */
        static constexpr float least_font = 6.0F;
        static constexpr float most_font = 72.0F;
        /** @brief A pinch under way: how much bigger it draws the code than `font_size`. */
        [[nodiscard]] float zoom() const noexcept { return zoom_; }

        /** @brief A language server's problems in what it shows: marked in the gutter, underlined. */
        void set_diagnostics( std::span<const LspDiagnostic> diagnostics );
        /// A tap on a line's mark in the gutter: its line, for the app to say its problems.
        using DiagnosticTapped = void ( * )( void *context, CodeView &view,
                                             std::size_t line ) noexcept;
        void set_on_diagnostic( DiagnosticTapped tapped, void *context ) noexcept
        {
            diagnostic_tapped_ = tapped;
            diagnostic_context_ = context;
        }
        /** @brief A debugger's breakpoints (0-based lines): each line's number
         *  drawn on the style's breakpoint colour. The app keeps them where
         *  the code is: an edit above one does not move it. */
        void set_breakpoints( std::span<const std::uint32_t> lines );
        [[nodiscard]] std::span<const std::uint32_t> breakpoints() const noexcept
        {
            return breakpoints_;
        }
        /** @brief The line a debugger stopped at: a band behind it, over the
         *  current line's (`no_line`: none). It is not brought into view. */
        void set_execution_line( std::size_t line ) noexcept { execution_ = line; }
        [[nodiscard]] std::size_t execution_line() const noexcept { return execution_; }
        static constexpr std::size_t no_line = static_cast<std::size_t>( -1 );
        /// A tap in the gutter: its line (a breakpoint to toggle). A line
        /// with a problem goes to the diagnostic handler first, if there is one.
        using GutterTapped = void ( * )( void *context, CodeView &view, std::size_t line ) noexcept;
        void set_on_gutter( GutterTapped tapped, void *context ) noexcept
        {
            gutter_tapped_ = tapped;
            gutter_context_ = context;
        }
        /** @brief Where the caret is drawn, the view's own (a completion list goes under it). */
        [[nodiscard]] std::pair<float, float> caret_point() const noexcept;

        /** @brief The line the band is behind (0-based). */
        [[nodiscard]] std::size_t current_line() const noexcept { return current_; }
        /** @brief Make `line` the current one, and bring it into view. */
        void set_current_line( std::size_t line ) noexcept;

        /**
         * @brief `line` at the top of the view, from the next layout on (an
         * editor that keeps its own window, as Vim mode's nvim, scrolled).
         */
        void show_top_line( std::size_t line ) noexcept;
        /**
         * @brief The first line whose first row is wholly in view (the one
         * `show_top_line` asked for, until the layout makes it so).
         */
        [[nodiscard]] std::size_t top_line() const noexcept;
        /** @brief Whole rows the view shows, and whole columns of code beside the gutter; 0 before a layout. */
        [[nodiscard]] std::size_t rows_shown() const noexcept;
        [[nodiscard]] std::size_t columns_shown() const noexcept;
        /** @brief A finger is on the view (a drag or a press, not yet let go). */
        [[nodiscard]] bool held() const noexcept { return finger_.has_value(); }

        [[nodiscard]] float scroll_x() const noexcept { return scroll_x_; }
        [[nodiscard]] float scroll_y() const noexcept { return scroll_y_; }
        void set_scroll( float x, float y ) noexcept;
        /** @brief Moving on after a fling, in logical units a second. */
        [[nodiscard]] bool flinging() const noexcept
        {
            return velocity_x_ != 0.0F || velocity_y_ != 0.0F;
        }

        /** @brief A character's width and a line's height, from the last layout. */
        [[nodiscard]] float cell_width() const noexcept { return cell_w_; }
        [[nodiscard]] float line_height() const noexcept { return line_h_; }
        /** @brief The gutter's width, from the last layout. */
        [[nodiscard]] float gutter_width() const noexcept { return gutter_; }

        [[nodiscard]] gui::Size preferred_size( gui::Painter &painter,
                                                const gui::Skin &skin ) const override;
        void layout( gui::Painter &painter, const gui::Skin &skin ) override;
        void act( double delta_seconds ) override;
        void paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const override;
        bool pointer_event( const gui::PointerEvent &event ) override;
        /// A drag on it moves its code: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        /// A pinch scales the code, smoothly, about the fingers' middle; at
        /// its end the font is made again at the new size, sharp.
        bool pinch( const gui::PinchEvent &event ) override;
        /**
         * @brief A navigation swallowed while it takes keys (editable, or
         * nvim's): Android sends Enter and the arrows as a key and again as
         * a navigation, and the second would be a second Enter, or move the
         * focus away. A view that only shows leaves it to the Ui.
         */
        void input_event( gui::InputEvent &event ) override;
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        /// Ctrl+Z undoes, Ctrl+Shift+Z and Ctrl+Y redo, Ctrl+S saves (the app's).
        bool key_text( std::string_view text, app::KeyModifiers modifiers ) override;
        bool text_input( std::string_view text ) override;
        bool text_editing( std::string_view text, int, int ) override;
        void focus_changed( bool focused ) override;
        [[nodiscard]] bool focusable() const noexcept override { return enabled(); }
        [[nodiscard]] bool wants_text_input() const noexcept override { return editable(); }
        [[nodiscard]] bool focus_on_touch() const noexcept override { return true; }
        /**
         * @brief False: a finger down (a scroll, a fling, a long press) brings
         * no keyboard; a tap on the text does (`KeySink::keyboard_on_tap`),
         * not one on the gutter.
         */
        [[nodiscard]] bool keyboard_on_focus() const noexcept override { return false; }

    private:
        /// Where (`x`, `y`), the view's own, falls in the text.
        [[nodiscard]] gui::TextPosition position_at( float x, float y ) const noexcept;
        /// The word at `at` selected.
        void select_word( gui::TextPosition at ) noexcept;
        /// What is selected, taken out; the caret where it began. False when nothing is.
        bool erase_selection();
        /// `text` put in over the selection (one undo step), else at the caret; where it ends.
        gui::TextPosition type_over( std::string_view text );
        /// The caret moved by a key: with Shift the selection grows, else it goes.
        void move_to( gui::TextPosition at, bool extend ) noexcept;
        /// Tab over lines (Shift: back out): the selection's lines, else the caret's.
        void indent_lines( bool out );
        /// One piece of typing (not a paste or a line break): an opener's
        /// closer put in with it, the selection wrapped, a closer stepped over.
        void typed( std::string_view text );
        /// The selection's ends' handles, the view's own: where each is drawn.
        [[nodiscard]] std::pair<float, float> handle_at( gui::TextPosition at ) const noexcept;
        void make_bar();
        /// Enter: a new line, indented as this one (one more after an opening bracket).
        void new_line();
        /// The text changed: the caret in view, and told.
        void changed( gui::TextPosition caret );
        /// Up or Down by `lines`, to the column it was moved from.
        void move_lines( std::ptrdiff_t lines, bool extend );
        /// The cell from the prepared glyphs, times the pinch's zoom.
        void size_cells() noexcept;
        /// The scroll that puts the code's (`column`, `row`) under (`x`, `y`).
        void anchor( float column, float row, float x, float y ) noexcept;
        /// The scroll kept inside what there is to see.
        void clamp_scroll() noexcept;
        /// The current line brought into view.
        void reveal() noexcept;
        /// One glyph, its cell's left at `left` and top at `top`.
        void paint_glyph( gui::Painter &painter, char32_t code, float left, float top,
                          graphics::Color color ) const;
        [[nodiscard]] std::size_t lines() const noexcept;
        /// The lines in view: the first, and one past the last.
        [[nodiscard]] std::pair<std::size_t, std::size_t> in_view() const noexcept;
        /// The rows in view (a line is a row, or with wrap one or more).
        [[nodiscard]] std::pair<std::size_t, std::size_t> rows_in_view() const noexcept;
        /// Wrapped now: wrap on, and the file not too long for it.
        [[nodiscard]] bool wrapping() const noexcept;
        /// Folded now: a depth set, and a model.
        [[nodiscard]] bool folding() const noexcept;
        /// Rows counted (`row_starts_`): wrapped or folded.
        [[nodiscard]] bool mapped() const noexcept { return wrapping() || folding(); }
        /// The run folded after `head`, or none.
        [[nodiscard]] const Fold *fold_after( std::size_t head ) const noexcept;
        /// The run that hides `line` opened.
        void open_around( std::size_t line ) noexcept;
        /// A tap at (`x`, `y`) on a fold's marker: the run opened.
        bool tap_fold( float x, float y ) noexcept;
        /// With wrap, the columns a row holds (one left free for the caret).
        [[nodiscard]] std::size_t wrap_columns() const noexcept;
        /// `row_starts_` counted again when the text, the width or the tab has changed.
        void count_rows() const;
        /// All the rows; the first row of `line`; the line row `row` is in.
        [[nodiscard]] std::size_t rows() const noexcept;
        [[nodiscard]] std::size_t row_of( std::size_t line ) const noexcept;
        [[nodiscard]] std::size_t line_of_row( std::size_t row ) const noexcept;
        /// The row byte `at` is drawn in, and its column in that row.
        [[nodiscard]] std::pair<std::size_t, std::size_t>
        place( gui::TextPosition at ) const noexcept;

        const gui::TextModel *model_ = nullptr;
        EditText *text_ = nullptr;
        gui::TextPosition caret_{};
        gui::TextPosition anchor_{};
        app::ClipboardService *clipboard_ = nullptr;
        KeySink *sink_ = nullptr;
        CaretShape shape_ = CaretShape::bar;
        /// The bar's buttons (a child), and whether it is wanted.
        gui::Widget *bar_ = nullptr;
        bool bar_wanted_ = false;
        /// A finger held still: how long, and whether it made a selection.
        double held_ = 0.0;
        bool pressed_long_ = false;
        /// The selection was made by touch, with a key sink: the sink's
        /// cursor told back keeps the bar, and a tap ends it.
        bool touch_selected_ = false;
        /// The bar's Cut and Paste: greyed where nothing is typed.
        gui::Widget *bar_cut_ = nullptr;
        gui::Widget *bar_paste_ = nullptr;
        /// What is selected made the sink's too (a touch selection).
        void tell_sink_selected();
        /// A handle being dragged: 1 the anchor's, 2 the caret's.
        int dragging_ = 0;
        /// The column Up and Down keep to (tabs expanded); none after other moves.
        std::optional<std::size_t> goal_;
        std::string composition_;
        std::string ghost_;
        bool focused_ = false;
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        Save save_ = nullptr;
        void *save_context_ = nullptr;
        CodeGlyphs *glyphs_ = nullptr;
        float pixels_per_unit_ = 1.0F;
        float font_size_ = 14.0F;
        /// The size the glyphs were prepared at, in pixels; 0 before.
        std::uint16_t prepared_ = 0;
        std::uint8_t tab_width_ = 4;
        bool auto_close_ = true;
        bool wrap_ = false;
        bool reduce_motion_ = false; // the skin's, at layout
        /// Wrapped or folded: the rows before each line (none for a hidden
        /// line), and one more (all of them); and what they were counted for.
        mutable std::vector<std::uint32_t> row_starts_;
        struct Counted
        {
                const gui::TextModel *model = nullptr;
                std::uint64_t version = 0;
                std::size_t lines = 0;
                std::size_t columns = 0;
                std::size_t tab = 0;
                std::size_t depth = all_depths;
                std::uint64_t opened = 0;
                Language language = Language::plain;
        };
        mutable Counted counted_;
        /// Folded: the depth shown, each line's depth (and what it was found
        /// for), the runs folded in order, the runs opened (their heads,
        /// sorted) and how many times they changed.
        std::size_t depth_ = all_depths;
        mutable std::vector<std::uint16_t> depths_;
        struct Depthed
        {
                const gui::TextModel *model = nullptr;
                std::uint64_t version = 0;
                std::size_t tab = 0;
                Language language = Language::plain;
        };
        mutable Depthed depthed_;
        mutable std::vector<Fold> folds_;
        mutable std::vector<std::uint32_t> opened_;
        /// The key sink's folds (`tell_folds`): shown in place of the depth's.
        std::vector<Fold> told_folds_;
        bool told_ = false;
        /// Each line's depth found for the model as it is now (`depths_`).
        void find_depths() const;
        std::uint64_t opened_changes_ = 0;
        bool indent_tabs_ = false;
        /// A closer this view put in after an opener: typing it there steps
        /// over it, Backspace between the two takes both. Innermost last;
        /// all on the caret's line, gone when the caret moves any other way.
        struct Closer
        {
                gui::TextPosition at;
                char closer = '\0';
        };
        std::vector<Closer> closers_;
        Language language_ = Language::plain;
        std::vector<LspDiagnostic> diagnostics_;
        DiagnosticTapped diagnostic_tapped_ = nullptr;
        GhostTaken ghost_taken_ = nullptr;
        void *ghost_context_ = nullptr;
        char ghost_key_ = 'l';
        char back_key_ = 'h';
        /// A form's stops being visited: each one's start and end, as
        /// EditText marks, and the one at.
        struct StopMarks
        {
                std::size_t begin;
                std::size_t end;
        };
        std::vector<StopMarks> stops_;
        std::size_t stop_at_ = 0;
        void select_stop();
        void *diagnostic_context_ = nullptr;
        std::vector<std::uint32_t> breakpoints_; ///< sorted, no repeats
        std::size_t execution_ = no_line;
        GutterTapped gutter_tapped_ = nullptr;
        void *gutter_context_ = nullptr;
        std::string style_{ "default" };
        std::size_t current_ = 0;
        bool reveal_ = false;
        /// The prepared glyphs' cell, in logical units.
        float base_w_ = 8.0F;
        float base_h_ = 16.0F;
        /// A pinch: the zoom, the code's place under the fingers, and that
        /// place kept for the layout after the font is made again.
        float zoom_ = 1.0F;
        float pinch_column_ = 0.0F;
        float pinch_row_ = 0.0F;
        float pinch_x_ = 0.0F;
        float pinch_y_ = 0.0F;
        bool reanchor_ = false;
        Zoomed zoomed_ = nullptr;
        void *zoomed_context_ = nullptr;
        /// From the last layout, in logical units.
        float cell_w_ = 8.0F;
        float line_h_ = 16.0F;
        float gutter_ = 0.0F;
        float scroll_x_ = 0.0F;
        float scroll_y_ = 0.0F;
        /// The widest line drawn yet, in columns: how far across it scrolls.
        mutable std::size_t widest_ = 0;
        /// The lines in view lexed, kept until the text, its language or the
        /// lines in view change: a paint with nothing new (the caret's blink,
        /// a frame of a progress bar) lexes nothing, and a line a long way
        /// across is lexed once, not once a paint.
        struct Lexed
        {
                const gui::TextModel *model = nullptr;
                std::uint64_t version = 0;
                Language language = Language::plain;
                std::size_t first = 0;
                std::size_t last = 0;
                /// Line `first + k`'s spans: `spans[starts[k]]` up to `spans[starts[k + 1]]`.
                std::vector<std::uint32_t> starts;
                std::vector<TokenSpan> spans;
                /// What line `first + k` starts inside (a comment, a string
                /// run on); one more, for after the last.
                std::vector<LexState> states;
        };
        mutable Lexed lexed_;
        /// What every `mark_every`th line starts inside, from the first:
        /// where the lines above the view are lexed from, so a comment or a
        /// string opened far above is known. An edit keeps those above it.
        struct Marks
        {
                const gui::TextModel *model = nullptr;
                std::uint64_t version = 0;
                Language language = Language::plain;
                std::vector<LexState> states;
        };
        mutable Marks marks_;
        /// What line `line` starts inside.
        [[nodiscard]] LexState state_at( std::size_t line ) const;
        /// Lines [`first`, `last`) in `lexed_`: what of them was lexed kept,
        /// so a view scrolled down lexes only the lines come into it.
        void lex_view( std::size_t first, std::size_t last ) const;
        /// A finger down: which, where, the scroll then, and where it was
        /// lately (for the fling), on the view's clock.
        std::optional<std::int64_t> finger_;
        /// `show_top_line`'s, until the layout puts it at the top.
        std::optional<std::size_t> top_wanted_;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        float down_scroll_x_ = 0.0F;
        float down_scroll_y_ = 0.0F;
        bool moved_ = false;
        struct Sample
        {
                double at = 0.0;
                float x = 0.0F;
                float y = 0.0F;
        };
        std::array<Sample, 4> samples_{};
        std::size_t sampled_ = 0;
        double clock_ = 0.0;
        float velocity_x_ = 0.0F;
        float velocity_y_ = 0.0F;
};

} // namespace sq::code
