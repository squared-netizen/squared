module;

#include <stdint.h>

export module sq.gui:sheet;

export import :button;
export import :label;
export import :popups;
export import :src.size;
export import :table;
export import :text_field;
export import :widget;
import std;

export namespace sq::gui
{

class InputEvent;
class Painter;
class Skin;
struct PointerEvent;
class SheetSlot;

/** @brief What an action of a Sheet does, beside its words. */
struct SheetFlags
{
        /** @brief The sheet stays open when it is pressed (Find's Next, Pin). */
        bool stays = false;
};

/**
 * @brief A small task at the screen's foot: a title, a body the caller
 * fills (fields, a list, a note), and a row of actions under it. What an
 * app asks or shows in passing: Rename to, Go to line, a list of places, a
 * note. Every sheet is used the same way, so none surprises:
 *
 * - The first action is the main one. Enter in a one-line field of the
 *   sheet (a TextField, a NumberField), or Ctrl+Enter anywhere in it, runs
 *   it, as a press would.
 * - An action is told with the sheet still there, so its fields can be
 *   read; the sheet goes after (unless the action `stays`). A popup the
 *   action opens (the next step) stays open.
 * - It opens with its first one-line field focused, so the keyboard is up
 *   for it; Escape or Back, or a tap outside it, closes it, telling nothing.
 *
 * A sheet is a popup: it exists only while it is open. Make one, fill it,
 * and open it; the Ui frees it when it closes. Its actions are told to a
 * function with a context and the action's id (no `std::function`), as a
 * ContextMenu's items are.
 *
 * ```cpp
 * auto sheet = std::make_unique<sq::gui::Sheet>();
 * sheet->set_title( "Rename to" );
 * sheet->body().add( std::make_unique<sq::gui::TextField>( name ) ).fill_x().grow_x();
 * sheet->add_action( rename, "Rename" );           // the main one: Enter
 * sheet->add_close( "Cancel" );
 * sheet->set_on_run( &Files::ran, this );           // ran( this, sheet, id )
 * sheet_ = sq::gui::Sheet::open( std::move( sheet ), *this, &Files::forget, this );
 *
 * static void ran( void *self, sq::gui::Sheet &sheet, std::uint32_t id )
 * {
 *     static_cast<Files *>( self )->rename( sheet.field()->text() );
 * }
 * ```
 *
 * Drawn on the skin's "default" panel, `margin` inside it all round.
 */
class Sheet final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x53'48'45'54U; // "SHET"

        /** @brief The room around what it holds, and between its body and actions. */
        static constexpr float margin = 16.0F;
        /** @brief The room between its title and its body. */
        static constexpr float title_gap = 4.0F;

        /** @brief The id of the action `add_close` adds: it closes, telling nothing. */
        static constexpr std::uint32_t closes = UINT32_MAX;

        /**
         * @brief Told `context`, the sheet, and the id of the action pressed
         * (or run by Enter). The sheet is there still: read its fields. It
         * has been asked to close already (unless the action stays) and goes
         * once this returns; a popup opened here (the next step's sheet)
         * stays open.
         */
        using Ran = void ( * )( void *context, Sheet &sheet, std::uint32_t id );

        Sheet();
        ~Sheet() override;
        Sheet( const Sheet & ) = delete;
        Sheet &operator=( const Sheet & ) = delete;
        Sheet( Sheet && ) = delete;
        Sheet &operator=( Sheet && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief Open `sheet` for `owner` at the screen's foot, its whole
         * width, its first one-line field focused.
         * @param closed Told `context` when it closes, by an action or not
         * (after it is gone): where an owner forgets it.
         * @return The sheet, now open; null (and `sheet` freed) when `owner`
         * is in no Ui.
         */
        static Sheet *open( std::unique_ptr<Sheet> sheet, Widget &owner,
                            Popups::Closed closed = nullptr, void *context = nullptr );

        /** @brief The words over its body; empty: none. */
        void set_title( std::string_view title );
        /** @brief The title, empty when it has none. */
        [[nodiscard]] std::string_view title() const noexcept;

        /** @brief What it holds between the title and the actions: the caller's to fill. */
        [[nodiscard]] Table &body() noexcept { return *body_; }

        /**
         * @brief Add an action, a button in the row at its foot, left to
         * right: `id` is the caller's, told when it is pressed. The first is
         * the main one (Enter). Disable it with the button returned (a Go
         * with nothing to go to): Enter then runs nothing.
         */
        Button &add_action( std::uint32_t id, std::string_view label, SheetFlags flags = {} );

        /** @brief Add an action that only closes the sheet (Close, Cancel), id `closes`. */
        Button &add_close( std::string_view label = "Close" );

        /** @brief Tell `acted` with `context` the action pressed; null tells nothing. */
        void set_on_run( Ran acted, void *context ) noexcept;

        /**
         * @brief Run action `id`, as a press does: told, then gone unless it
         * stays (do not touch the sheet after). False (and nothing done)
         * when it has none such, or it is disabled.
         */
        bool run( std::uint32_t id );

        /** @brief Close it, telling nothing. */
        void close();

        /** @brief Its first TextField, the one focused when it opens; null when it has none. */
        [[nodiscard]] TextField *field() noexcept;

        /** @brief How many actions it has. */
        [[nodiscard]] std::size_t action_count() const noexcept { return actions_.size(); }
        /** @brief Action `index`'s button, left to right; null past the last. */
        [[nodiscard]] Button *action_at( std::size_t index ) noexcept;

        /** @brief Its body's and actions' preferred sizes, the title and margins around them. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Its height at `width`: wrapped text in its title and body counted line by line. */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;
        /** @brief The title and actions their height; the body what is left. */
        void layout( Painter &painter, const Skin &skin ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        /** @brief A tap between its widgets stays on it. */
        bool pointer_event( const PointerEvent &event ) override;

    protected:
        /** @brief Enter in a one-line field, or Ctrl+Enter, runs the main action. */
        void input_capture( InputEvent &event ) override;

    private:
        struct Action
        {
                std::uint32_t id = 0;
                Button *button = nullptr;
                bool stays = false;
        };

        Button &add_button( std::uint32_t id, std::string_view label, bool stays );

        Label *title_ = nullptr; ///< made by the first set_title
        Table *body_ = nullptr;
        Table *actions_row_ = nullptr;
        std::vector<Action> actions_;
        Ran ran_ = nullptr;
        void *context_ = nullptr;
        SheetSlot *slot_ = nullptr; ///< the slot that holds it, told when it is freed

        friend class SheetSlot;
};

/**
 * @brief Where an owner keeps the one sheet it has open. Opening another
 * closes the last; the slot forgets a sheet when the Ui frees it, so a
 * sheet asked to close in a tap is held until it is gone, and the next one,
 * opened by its action, is the one held after. Closing the owner closes it:
 * keep the slot as a member of the widget the sheets open for.
 *
 * ```cpp
 * sheets_.open( std::move( sheet ), *this );   // the last one closes
 * if( sq::gui::Sheet *open = sheets_.get() ) { ... }
 * ```
 */
class SheetSlot
{
    public:
        SheetSlot() = default;
        /** @brief Closes the sheet it holds, if its owner is still in a Ui. */
        ~SheetSlot();
        SheetSlot( const SheetSlot & ) = delete;
        SheetSlot &operator=( const SheetSlot & ) = delete;
        SheetSlot( SheetSlot && ) = delete;
        SheetSlot &operator=( SheetSlot && ) = delete;

        /**
         * @brief Close the sheet held, then open `sheet` for `owner`
         * (Sheet::open) and hold it.
         * @return The sheet, now open; null when `owner` is in no Ui.
         */
        Sheet *open( std::unique_ptr<Sheet> sheet, Widget &owner );
        /** @brief Close the sheet held, if any, telling nothing. */
        void close();
        /** @brief The sheet held: open, or asked to close and not yet freed; null: none. */
        [[nodiscard]] Sheet *get() const noexcept { return sheet_; }

    private:
        friend class Sheet;

        Sheet *sheet_ = nullptr;
        Widget *owner_ = nullptr;
};

} // namespace sq::gui
