export module sq.gui:popups;

export import :src.rectangle;
export import :widget;
import std;

export namespace sq::gui
{

class Actor;

/** @brief Where a popup goes, by its anchor (the widget that opened it). */
enum class PopupPlace : std::uint8_t {
    /// Under the anchor, as wide as it at least; over it when there is no
    /// room beneath; at the bottom of the screen, its whole width, when there
    /// is room neither side (a phone's sheet).
    below,
    /// At the bottom of the screen, its whole width, always.
    sheet,
};

/**
 * @brief What opens over everything: a Choice's list, a help marker's card,
 * a context menu. Not a pane: it has no frame of its own, belongs to the
 * widget that opened it (its owner), and closes when a tap lands outside it
 * (that tap does nothing else), on Escape or Back, or when its owner closes
 * it. The Ui keeps them, above its panes; a widget finds them with
 * `popups_of` (scene2d's `actor.getStage()`).
 */
class Popups
{
    public:
        /** @brief Told once, with its context, when the popup is closed (and gone). */
        using Closed = void ( * )( void *context ) noexcept;

        Popups() = default;
        Popups( const Popups & ) = delete;
        Popups &operator=( const Popups & ) = delete;
        Popups( Popups && ) = delete;
        Popups &operator=( Popups && ) = delete;

        /**
         * @brief Open `popup` for `owner`, placed by `anchor` (in the root's
         * coordinates: `root_bounds(owner)`), above every other popup.
         * @param owner The widget it belongs to; a popup is closed with the
         * pane or content its owner is in.
         * @param popup What is shown, sized to its preferred size (at most
         * the screen); ownership transfers.
         * @param closed Told `context` when it is closed, by whatever closes it.
         * @return The popup, now shown; null when `popup` is (nothing opens).
         */
        virtual Widget *open( Widget &owner, std::unique_ptr<Widget> popup, Rectangle anchor,
                              PopupPlace place = PopupPlace::below, Closed closed = nullptr,
                              void *context = nullptr ) = 0;

        /**
         * @brief Close `popup` (and those opened above it), freeing them;
         * each one's `closed` is told. One not open is ignored. Asked while
         * a tap or a key is delivered, the close waits until it has been:
         * a popup the same handler opens after asking stays open (a menu's
         * choice opening the next step), unless it belongs to one that goes.
         */
        virtual void close( Widget &popup ) = 0;

        /** @brief Whether `popup` is open. */
        [[nodiscard]] virtual bool is_open( const Widget &popup ) const noexcept = 0;

        /** @brief How many are open. */
        [[nodiscard]] virtual std::size_t count() const noexcept = 0;

        /** @brief The one on top, or null when none is open. */
        [[nodiscard]] virtual Widget *top() noexcept = 0;

        /**
         * @brief Give `widget` (in a popup, or anywhere Tab could reach) the
         * focus, as a tap would: what a Sheet does with its first field when
         * it opens, so the keyboard comes up for it.
         * @return false, and the focus left where it is, when Tab could not
         * reach it (not shown, not focusable, outside a modal pane).
         */
        virtual bool focus( Widget &widget ) = 0;

        /**
         * @brief Hold the closes asked from now until `release_closes`, as
         * they are held while a tap or a key is delivered: what a Sheet does
         * around its action, so the action can read the sheet it closed and
         * a popup it opens stays. Pairs nest; the last release closes them.
         */
        virtual void hold_closes() noexcept = 0;
        /** @brief End a `hold_closes`: the last one closes what was asked meanwhile. */
        virtual void release_closes() = 0;

    protected:
        ~Popups() = default;
};

/**
 * @brief The popups of the Ui `actor` is in, or null while it is in none
 * (not yet added, or in a tree of its own).
 */
[[nodiscard]] Popups *popups_of( Actor &actor ) noexcept;

/** @brief `actor`'s bounds in its root's coordinates (the screen's). */
[[nodiscard]] Rectangle root_bounds( const Actor &actor ) noexcept;

} // namespace sq::gui
