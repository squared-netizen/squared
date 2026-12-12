module;

#include <stdint.h>

export module sq.gui:context_menu;

export import :popups;
export import :src.rectangle;
export import :src.size;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/** @brief What an item of a ContextMenu is, beside its words (1.67.0). */
struct MenuFlags
{
        /** @brief Shown, muted, and not chosen by a tap or a key. */
        bool disabled = false;
        /** @brief It destroys something (Delete, Close without saving): drawn in the danger colour. */
        bool danger = false;
};

/**
 * @brief The things to do with what was long-pressed (1.67.0): a short list
 * that opens beside the finger, or under a row, and closes when one is
 * chosen, when a tap lands outside it, or on Escape or Back. What sqIDE's
 * file rows and tabs offer: New file, Rename, Copy path, Delete.
 *
 * A menu is a popup: it exists only while it is open. Make one, fill it,
 * and open it; the Ui frees it when it closes, so a closed menu costs
 * nothing. Its items are 24 bytes each and their words, in one buffer.
 *
 * ```cpp
 * auto menu = std::make_unique<sq::gui::ContextMenu>();
 * menu->set_title( "main.cpp" );
 * menu->add( rename, "Rename", ":rename", {}, 'r' );
 * menu->add( copy_path, "Copy path" );
 * menu->add_separator();
 * menu->add( remove, "Delete", {}, { .danger = true }, 'd' );
 * menu->set_on_choose( &Files::chosen, this ); // chosen( this, id )
 * sq::gui::ContextMenu::open( std::move( menu ), tree, x, y );
 * ```
 *
 * Touch: a tap on an item chooses it; a drag scrolls a menu taller than the
 * room it has. Keys (the Ui gives them to the menu on top, wherever the
 * focus is): Up and Down (j, k) move through the items, Home and End (g, G)
 * to the ends; Enter, Space, Right (l) choose; Escape, Left (h), q close;
 * an item's own key (`add`'s `key`) chooses it at once.
 *
 * Drawn with the skin's menu style (`set_style`): "default" has touch-high
 * items, "dense" a keyboard's. A press or a key moving the highlight redraws
 * only the two items it moved between; an idle frame allocates nothing.
 */
class ContextMenu final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x4D'45'4E'55U; // "MENU"

        /** @brief No item: what `highlighted` says when none is. */
        static constexpr std::uint32_t none = UINT32_MAX;

        /** @brief An item's words are kept to this many bytes, and its hint's too. */
        static constexpr std::size_t max_text = 255;

        /**
         * @brief Told `context` and the id of the item chosen. The menu has
         * been asked to close already: during a tap it is still on the screen
         * until the tap is done, but it is the Ui's, so do not touch it.
         */
        using Chosen = void ( * )( void *context, std::uint32_t id );

        ContextMenu() = default;
        ~ContextMenu() override = default;
        ContextMenu( const ContextMenu & ) = delete;
        ContextMenu &operator=( const ContextMenu & ) = delete;
        ContextMenu( ContextMenu && ) = delete;
        ContextMenu &operator=( ContextMenu && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief Open `menu` for `owner`, its top left corner at (`x`, `y`) in
         * the owner's units (where the finger is): under that point, over it
         * when there is no room beneath, a sheet at the screen's foot when
         * there is room neither side.
         * @param closed Told `context` when it closes, chosen or not (after
         * the menu is gone): where an owner forgets it.
         * @return The menu, now open; null (and `menu` freed) when `owner` is
         * in no Ui or the menu has no items.
         */
        static ContextMenu *open( std::unique_ptr<ContextMenu> menu, Widget &owner, float x,
                                  float y, Popups::Closed closed = nullptr,
                                  void *context = nullptr );

        /**
         * @brief Open `menu` for `owner`, placed by `anchor` in the owner's
         * units (a row, a button): `PopupPlace::below` under it (over it, else
         * a sheet), `PopupPlace::sheet` at the screen's foot, a thumb's reach.
         */
        static ContextMenu *open( std::unique_ptr<ContextMenu> menu, Widget &owner,
                                  Rectangle anchor, PopupPlace place,
                                  Popups::Closed closed = nullptr, void *context = nullptr );

        /**
         * @brief Add an item: `id` is the caller's, told when it is chosen;
         * `label` and `hint` (shown at the right end, muted: a key, an ex
         * command) are copied, up to `max_text` bytes each; `key`, an ASCII
         * letter or digit, chooses it from the keyboard (0: none).
         */
        void add( std::uint32_t id, std::string_view label, std::string_view hint = {},
                  MenuFlags flags = {}, char key = 0 );

        /** @brief A line between this group of items and the next. */
        void add_separator();

        /** @brief Words over the items, muted (what was pressed: a file's name); empty: none. */
        void set_title( std::string_view title );

        /** @brief Enable or disable item `id` (Paste with nothing to paste); false if there is none. */
        bool set_enabled( std::uint32_t id, bool enabled );

        /** @brief Tell `chosen` with `context` the item chosen; null tells nothing. */
        void set_on_choose( Chosen chosen, void *context ) noexcept;

        /** @brief The skin's menu style it is drawn with ("default"). */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief How many items it has (separators not counted). */
        [[nodiscard]] std::uint32_t item_count() const noexcept;
        /** @brief The index of item `id`, among items and separators; `none` if it has none. */
        [[nodiscard]] std::uint32_t index_of( std::uint32_t id ) const noexcept;
        /** @brief Item or separator `index`'s words (a separator's: empty). */
        [[nodiscard]] std::string_view label_at( std::uint32_t index ) const noexcept;
        /** @brief Item `index`'s hint. */
        [[nodiscard]] std::string_view hint_at( std::uint32_t index ) const noexcept;
        /** @brief The title. */
        [[nodiscard]] std::string_view title() const noexcept;

        /** @brief The index of the item lit: the one a press holds, else the one the keys reached; `none` when neither. */
        [[nodiscard]] std::uint32_t highlighted() const noexcept;

        /**
         * @brief Move the highlight to the next item that can be chosen,
         * `by` items down (or up, less than 0), stopping at the ends: what
         * the keys do. False when it could not move.
         */
        bool move_highlight( std::int32_t by );

        /** @brief Choose the highlighted item, as Enter does; false when none is. */
        bool choose_highlighted();

        /**
         * @brief Choose the item with `id`, if it can be chosen: the menu is
         * closed, then the callback told. False (and nothing done) if not.
         */
        bool choose( std::uint32_t id );

        /** @brief Close it, choosing nothing. */
        void close();

        /** @brief The item at `y` in the menu's own units, scrolled; `none` over the title or a gap. */
        [[nodiscard]] std::uint32_t item_at( float y ) const noexcept;

        /** @brief Item `index`'s band in the menu's own units, as scrolled now. */
        [[nodiscard]] Rectangle item_bounds( std::uint32_t index ) const noexcept;

        /** @brief Scroll to `offset`, in logical units from the top: kept inside the items. */
        void set_scroll_y( float offset ) noexcept;
        [[nodiscard]] float scroll_y() const noexcept { return scroll_; }

        /** @brief The bytes its items and their words hold: what a menu weighs. */
        [[nodiscard]] std::size_t memory_used() const noexcept;

        /** @brief Its widest item's words and hint, every item high (the Ui keeps it on the screen). */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /** @brief Keeps a drag up or down while it has items to scroll. */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        /** @brief j, k, g, G, h, l, q, and the items' own keys. */
        bool text_input( std::string_view text ) override;
        /** @brief True: the Ui gives the menu on top the keys. */
        [[nodiscard]] bool focusable() const noexcept override;
        /** @brief The items whose drawing changed: the two the highlight moved between. */
        [[nodiscard]] std::optional<Rectangle> changed_part() override;

    private:
        /// One item or separator: 24 bytes.
        struct Item
        {
                std::uint32_t id = 0;
                std::uint32_t text = 0;   ///< its label's first byte in text_; its hint follows
                float top = 0.0F;         ///< from the menu's top, unscrolled (refresh)
                float hint_width = 0.0F;  ///< measured (refresh)
                std::uint16_t length = 0; ///< its label's bytes
                std::uint16_t hint = 0;   ///< its hint's bytes
                std::uint8_t flags = 0;
                char key = 0;
        };
        static_assert( sizeof( Item ) == 24 );
        static constexpr std::uint8_t disabled_flag = 1U;
        static constexpr std::uint8_t danger_flag = 2U;
        static constexpr std::uint8_t separator_flag = 4U;

        /// Measure what depends on the skin and the items, once for each
        /// change of either: the size, each item's top, each hint's width.
        void refresh( Painter &painter, const Skin &skin ) const;
        [[nodiscard]] std::uint64_t measure_key( const Painter &painter, const Skin &skin ) const;
        /// What every item's drawing depends on but the highlight.
        [[nodiscard]] std::uint64_t frame_key( const Skin &skin ) const;
        [[nodiscard]] bool choosable( std::uint32_t index ) const noexcept;
        [[nodiscard]] float view_height() const noexcept;
        [[nodiscard]] float most_scroll() const noexcept;
        void reveal( std::uint32_t index ) noexcept;
        /// The item drawn lit: the one pressed, else the one the keys reached.
        [[nodiscard]] std::uint32_t lit() const noexcept;

        mutable std::vector<Item> items_; ///< its measures (top, hint_width) cached by refresh
        std::string text_;                ///< the title, then each item's label and hint
        std::uint16_t title_ = 0;
        std::string style_{ "default" };
        Chosen chosen_ = nullptr;
        void *context_ = nullptr;
        std::uint32_t version_ = 0; ///< bumped by every change to the items

        // What refresh measured, and for what.
        mutable std::uint64_t measured_ = 0;
        mutable Size size_{};
        mutable float item_height_ = 0.0F;
        mutable float title_height_ = 0.0F;
        mutable float line_height_ = 0.0F;
        mutable float left_inset_ = 0.0F;
        mutable float right_inset_ = 0.0F;
        mutable float top_inset_ = 0.0F;
        mutable float bottom_inset_ = 0.0F;
        mutable float content_height_ = 0.0F;

        const Skin *skin_ = nullptr; ///< what layout measured with, for changed_part
        std::uint64_t frame_key_ = 0;
        std::uint32_t drawn_lit_ = none;
        std::uint32_t highlighted_ = none;
        std::uint32_t pressed_ = none;
        std::optional<std::int64_t> pointer_;
        float scroll_ = 0.0F;
        float down_y_ = 0.0F;
        float last_y_ = 0.0F;
        bool dragging_ = false;
        bool reveal_ = false; ///< bring the highlight into view at the next layout
};

} // namespace sq::gui
