export module sq.gui:text_selection;

export import :text_model;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/** @brief The selection menu's items, as `SelectionHost::selection_command` is told them. */
enum class SelectionCommand : std::uint8_t {
    cut = 1,
    copy,
    paste,
    select_all,
};

/**
 * @brief What a text widget tells its TextSelection about its text: where
 * a point falls, where a place is drawn, and what a word and a line are.
 * TextField, TextArea and SelectableText each are one, so all three select
 * the same way (Jesse, 2026-12-22: "In a consistent manner across apps").
 *
 * Places are TextPositions: a one-line text (TextField, SelectableText)
 * keeps `line` 0 and counts bytes in `column`.
 */
class SelectionHost
{
    public:
        /** @brief The place nearest (`x`, `y`), the widget's own units, as it is laid out. */
        [[nodiscard]] virtual TextPosition selection_place( Painter &painter, const Skin &skin,
                                                            float x, float y ) const = 0;
        /** @brief The left edge of `at` and the top of its row, the widget's own units. */
        [[nodiscard]] virtual std::pair<float, float>
        selection_point( Painter &painter, const Skin &skin, TextPosition at ) const = 0;
        /** @brief The height of one row. */
        [[nodiscard]] virtual float selection_row_height() const noexcept = 0;
        /** @brief The word around `at` (letters, digits, `_`; else its one character). */
        [[nodiscard]] virtual std::pair<TextPosition, TextPosition>
        selection_word( TextPosition at ) const noexcept = 0;
        /** @brief The line around `at`, up to its line break (not a wrapped row). */
        [[nodiscard]] virtual std::pair<TextPosition, TextPosition>
        selection_line( TextPosition at ) const noexcept = 0;
        /** @brief Past the last character. */
        [[nodiscard]] virtual TextPosition selection_end() const noexcept = 0;
        /** @brief Whether the menu offers `command` (Cut and Paste where it is editable). */
        [[nodiscard]] virtual bool selection_offers( SelectionCommand command ) const noexcept = 0;
        /**
         * @brief Chosen from the menu: Cut, Copy and Paste are the widget's to
         * do; Select all is done already (a widget may take the focus back).
         */
        virtual void selection_command( SelectionCommand command ) = 0;

    protected:
        SelectionHost() = default;
        SelectionHost( const SelectionHost & ) = default;
        SelectionHost &operator=( const SelectionHost & ) = default;
        SelectionHost( SelectionHost && ) = default;
        SelectionHost &operator=( SelectionHost && ) = default;
        ~SelectionHost() = default;
};

/**
 * @brief How every squared text that is not a Label selects (2026-12-22):
 *
 * - A finger held still selects the word under it, shows a handle at each
 *   end and, once lifted, the menu. Nothing is copied until Copy is chosen.
 * - Dragging before the lift grows the selection a word at a time.
 * - A handle dragged moves its end a character at a time; the menu goes
 *   while it moves and comes back when it is let go.
 * - A tap inside the selection grows it: the word, then the line, then all
 *   of it; the menu shows again.
 * - The menu: Copy and Select all; Cut and Paste too where it is editable.
 * - A tap outside the selection clears it and is the widget's own (a caret,
 *   a link): `layout` hands it back.
 *
 * A text widget keeps one and calls it from its own `pointer_event`, `act`,
 * `layout` and `paint`. It allocates nothing but the menu, while it is open.
 */
class TextSelection final
{
    public:
        /** @brief How long a finger is held still before it selects, in seconds. */
        static constexpr double long_press = 0.5;

        TextSelection( Widget &owner, SelectionHost &host ) noexcept
            : owner_( &owner )
            , host_( &host )
        {}
        TextSelection( const TextSelection & ) = delete;
        TextSelection &operator=( const TextSelection & ) = delete;
        TextSelection( TextSelection && ) = delete;
        TextSelection &operator=( TextSelection && ) = delete;
        ~TextSelection() = default;

        [[nodiscard]] TextPosition anchor() const noexcept { return anchor_; }
        [[nodiscard]] TextPosition caret() const noexcept { return caret_; }
        [[nodiscard]] TextPosition from() const noexcept { return std::min( anchor_, caret_ ); }
        [[nodiscard]] TextPosition to() const noexcept { return std::max( anchor_, caret_ ); }
        [[nodiscard]] bool has_selection() const noexcept { return anchor_ != caret_; }
        /**
         * @brief The anchor and caret themselves, for a widget whose edits
         * move them (TextArea keeps references); the handles go when nothing
         * is selected.
         */
        [[nodiscard]] TextPosition &anchor_place() noexcept { return anchor_; }
        [[nodiscard]] TextPosition &caret_place() noexcept { return caret_; }
        /** @brief Whether the handles show (a selection a finger made). */
        [[nodiscard]] bool handles_shown() const noexcept { return handles_ && has_selection(); }

        /** @brief `from` up to `to` selected, the caret at `to`; no handles. */
        void select( TextPosition from, TextPosition to ) noexcept;
        /** @brief The caret at `at`, nothing selected, no handles. */
        void set_caret( TextPosition at ) noexcept;
        /** @brief All of it selected; the handles stay as they were. */
        void select_all() noexcept;

        /**
         * @brief The owner's pointer events, first: true for a down on the
         * owner or on a handle, and for every move and lift of that finger.
         * A finger that moved without a hold is a scroll (`scrolling`): the
         * owner's to act on.
         */
        bool pointer_event( const PointerEvent &event );
        /** @brief The hold's clock, from the owner's `act`. */
        void act( double delta_seconds ) noexcept;
        /**
         * @brief From the owner's `layout`, where the painter is: places what
         * the fingers did. A tap outside the selection comes back, for the
         * owner (a caret, a link); the selection is cleared first.
         */
        [[nodiscard]] std::optional<TextPosition> layout( Painter &painter, const Skin &skin );
        /** @brief The handles, from the owner's `paint`, over its text (`x`, `y`: its corner). */
        void paint_handles( Painter &painter, const Skin &skin, float x, float y ) const;
        /** @brief After a hold, or on a handle, a drag is the selection's, not a scroll's. */
        [[nodiscard]] bool keeps_drag() const noexcept { return pressed_long_ || handle_ != 0; }
        /** @brief A finger down and moved, with no hold and no handle: a scroll (TextArea's). */
        [[nodiscard]] bool scrolling() const noexcept
        {
            return finger_.has_value() && moved_ && !pressed_long_ && handle_ == 0;
        }
        [[nodiscard]] float down_x() const noexcept { return down_x_; }
        [[nodiscard]] float down_y() const noexcept { return down_y_; }
        /** @brief The menu for what is selected, by the finger (also for a key, a test). */
        void show_menu();

        /** @brief A handle's knob: its radius, and how near a finger takes it. */
        static constexpr float handle_radius = 9.0F;
        static constexpr float handle_reach = 28.0F;

    private:
        /// What a tap inside the selection grows it to next.
        enum class Step : std::uint8_t { word, line, all };
        static void chosen( void *context, std::uint32_t id );
        /// Which handle (1 the start, 2 the end) is within reach of (`x`, `y`); 0 none.
        [[nodiscard]] int handle_at( float x, float y ) const noexcept;
        void hold_at( TextPosition at ) noexcept;
        void drag_to( TextPosition at ) noexcept;
        void grow() noexcept;

        Widget *owner_;
        SelectionHost *host_;
        TextPosition anchor_;
        TextPosition caret_;
        /// The word first held: a drag never shrinks past it.
        std::pair<TextPosition, TextPosition> held_word_{};
        std::optional<std::int64_t> finger_;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        double held_ = 0.0;
        bool moved_ = false;
        bool pressed_long_ = false;
        bool handles_ = false;
        /// The handle a finger holds: 1 the start's, 2 the end's, 0 none.
        int handle_ = 0;
        Step step_ = Step::word;
        /// What to place at the next layout, where the painter is.
        std::optional<std::pair<float, float>> hold_;
        std::optional<std::pair<float, float>> drag_;
        std::optional<std::pair<float, float>> tap_;
        bool menu_on_layout_ = false;
        /// Where the handles were drawn last (the widget's units): their tops' middles.
        mutable std::array<std::pair<float, float>, 2> knobs_{};
};

} // namespace sq::gui
