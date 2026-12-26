module;

#include <stdint.h>

export module sq.gui:tree;

export import :src.drawable_ptr;
export import :src.rectangle;
export import :src.size;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
class Tree;
struct PointerEvent;

/**
 * @brief What a row of a Tree is, beside its id and its words: a branch or
 * a leaf, opened at once or not, and its icons (1.66.0).
 */
struct TreeItem
{
        /** @brief It has children, or may: a mark beside it, and a tap opens or shuts it. */
        bool branch = false;
        /** @brief Opened as soon as it is added: its children asked for at once. */
        bool open = false;
        /** @brief Its icon, as `Tree::add_icon` numbered it; 0: none. */
        std::uint16_t icon = 0;
        /** @brief Its icon while it is open; 0: `icon`. */
        std::uint16_t open_icon = 0;
};

/**
 * @brief Where a TreeModel writes a branch's children, in order: handed to
 * `TreeModel::children`, and good only during that call.
 */
class TreeChildren final
{
    public:
        /**
         * @brief Add a child: `id` is the model's own (what the tree hands
         * back), not 0 (the root's); `text` is copied, up to 65535 bytes.
         */
        void add( std::uint64_t id, std::string_view text, TreeItem item = {} );

        /**
         * @brief Add a child with a detail (1.67.0): `detail` is drawn on
         * the row's second line when the tree shows detail lines
         * (`Tree::set_detail_lines`), muted: a pocket's fill, a file's size.
         * Copied, up to 65535 bytes.
         */
        void add( std::uint64_t id, std::string_view text, TreeItem item, std::string_view detail );

        /** @brief How many were added. */
        [[nodiscard]] std::size_t count() const noexcept { return count_; }

    private:
        friend class Tree;
        TreeChildren( Tree &tree, std::uint16_t depth ) noexcept
            : tree_( &tree )
            , depth_( depth )
        {}
        Tree *tree_;
        std::size_t count_ = 0;
        std::uint16_t depth_;
};

/**
 * @brief What a Tree shows, and what it is told: the owner's, which may be
 * anything with children (folders, a file's outline, a model's list). It is
 * asked for a branch's children only when the branch opens, and keeps none
 * of them itself unless it wants to: the tree keeps the rows it shows.
 *
 * A model whose children come later (a folder read on a thread, a list sent
 * by the Telegraph) adds none, or what it has, and calls `Tree::reload(id)`
 * when the rest arrives. The tree calls back only from its own input and
 * layout, never from inside another call of the model's.
 */
class TreeModel
{
    public:
        /** @brief The root's id: its children are the tree's first level. */
        static constexpr std::uint64_t root = 0;

        virtual ~TreeModel() = default;
        TreeModel( const TreeModel & ) = delete;
        TreeModel &operator=( const TreeModel & ) = delete;
        TreeModel( TreeModel && ) = delete;
        TreeModel &operator=( TreeModel && ) = delete;

        /**
         * @brief Write `parent`'s children into `out`, in the order shown.
         * Change nothing of the tree's here: the rows are being made.
         */
        virtual void children( Tree &tree, std::uint64_t parent, TreeChildren &out ) = 0;

        /** @brief A leaf tapped, or Enter on it: open the file, jump to the symbol. */
        virtual void activated( Tree &tree, std::uint64_t id );

        /** @brief A branch opened (`open`) or shut, by a tap, a key or a call. */
        virtual void toggled( Tree &tree, std::uint64_t id, bool open );

        /** @brief Another row chosen, by a tap or a key (not by `Tree::select`). */
        virtual void selected( Tree &tree, std::uint64_t id );

        /**
         * @brief A row held still for `Tree::hold_seconds`: what to do with it
         * (rename, delete). (`x`, `y`) is where, in the tree's own units.
         */
        virtual void held( Tree &tree, std::uint64_t id, float x, float y );

    protected:
        TreeModel() = default;
};

/**
 * @brief A tree of rows that open and close (1.66.0): files, a file's
 * outline, a scene, the settings. One widget draws every row itself; it
 * keeps only the rows it shows (a shut branch's children are not kept), each
 * 24 bytes and its words, and draws only the rows on the screen, so a tree
 * of a large repository costs what its open folders hold.
 *
 * Its rows come from a `TreeModel`, a branch's when it opens. A tap chooses
 * a row and opens or shuts a branch, or activates a leaf; held still, a row
 * is the model's to offer things for (`held`); a drag scrolls it, and at its
 * ends the panes around it. Keys: up and down (j, k), Home and End (g, G),
 * Page Up and Down, left (h) shuts a branch or goes to its parent, right (l)
 * opens one or goes in, Enter activates, Space opens or shuts. The calls
 * the keys make are public, for a mode's commands (`:expand`, `:reveal`).
 *
 * Drawn with the skin's tree style (`set_style`): "default" is a phone's,
 * touch-high rows; "dense" is a keyboard's, smaller. A change redraws only
 * the rows that changed (`changed_part`): a choice, two rows; a branch
 * opened, it and what is below it. An idle frame allocates nothing.
 */
class Tree final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'52'45'45U; // "TREE"

        /** @brief Not a row: what `row_of` says of an id not shown. */
        static constexpr std::uint32_t no_row = UINT32_MAX;

        /** @brief Branches open at most this deep: deeper ones stay shut (a link's loop). */
        static constexpr std::uint16_t max_depth = 64;

        /** @brief How long a row is held still before it is the model's (`held`). */
        static constexpr double hold_seconds = 0.5;

        /** @brief What it asks for until it has rows: 8 rows at most. */
        static constexpr std::uint32_t preferred_rows = 8;

        /** @brief A tree of `model`'s rows; none: empty until `set_model`. */
        explicit Tree( TreeModel *model = nullptr );
        ~Tree() override;
        Tree( const Tree & ) = delete;
        Tree &operator=( const Tree & ) = delete;
        Tree( Tree && ) = delete;
        Tree &operator=( Tree && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief Show `model`'s rows, its first level asked for now; nullptr: none. Not owned. */
        void set_model( TreeModel *model );
        [[nodiscard]] TreeModel *model() const noexcept { return model_; }

        /** @brief The skin's tree style it is drawn with ("default"). */
        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /**
         * @brief Keep `icon` for rows to name (`TreeItem::icon`): its number,
         * from 1. An app adds its few (folder, folder open, a file's types) once.
         */
        std::uint16_t add_icon( DrawablePtr icon );

        /** @brief Every row asked for again: the branches open stay open, the row chosen stays chosen. */
        void reload();

        /**
         * @brief Branch `id`'s children asked for again, if it is shown and
         * open: what changed in a folder, or a model's list that arrived.
         * Its open children stay open, and the row chosen chosen, if they are
         * still there. 0: the whole tree.
         */
        void reload( std::uint64_t id );

        /** @brief Open branch `id`, if shown: its children asked for. False if it can't. */
        bool expand( std::uint64_t id );
        /** @brief Shut branch `id`, if shown and open: its rows let go. */
        bool collapse( std::uint64_t id );
        /** @brief Open it if shut, shut it if open. */
        bool toggle( std::uint64_t id );

        /**
         * @brief Open each of `path`'s branches, from the first level down,
         * and choose its last: what a file opened elsewhere shows (`:reveal`).
         * False when one of them is not there; those before it stay open.
         */
        bool reveal( std::span<const std::uint64_t> path );

        /**
         * @brief Choose row `id`, if shown, and scroll to it. The model is not
         * told (`TreeModel::selected` is for a person's choice).
         */
        bool select( std::uint64_t id );
        /** @brief Choose none. */
        void clear_selection() noexcept;
        [[nodiscard]] bool has_selection() const noexcept { return selected_row_ != no_row; }
        /** @brief The row chosen's id; 0 when none is. */
        [[nodiscard]] std::uint64_t selected() const noexcept;

        /**
         * @brief Move the choice `by` rows (down, or up when less than 0),
         * kept inside the rows, and tell the model: the up and down keys.
         * False when the choice stayed where it was (at the first or last row).
         */
        bool move_selection( std::int64_t by );

        /** @brief Whether branch `id` is shown and open. */
        [[nodiscard]] bool is_open( std::uint64_t id ) const noexcept;

        /** @brief How many rows are shown (open branches' children counted), on the screen or not. */
        [[nodiscard]] std::uint32_t row_count() const noexcept
        {
            return static_cast<std::uint32_t>( rows_.size() );
        }
        /** @brief Where `id` is among the rows, from 0; `no_row` when it is not shown. */
        [[nodiscard]] std::uint32_t row_of( std::uint64_t id ) const noexcept;
        /** @brief Row `row`'s id. */
        [[nodiscard]] std::uint64_t id_at( std::uint32_t row ) const noexcept;
        /** @brief Row `row`'s words. */
        [[nodiscard]] std::string_view text_at( std::uint32_t row ) const noexcept;
        /** @brief Row `row`'s detail; empty when it has none. */
        [[nodiscard]] std::string_view detail_at( std::uint32_t row ) const noexcept;

        /**
         * @brief Rows two lines high, a row's detail on the second, muted
         * (1.67.0): the numbers beside a row's name (a pocket's fill) on a
         * phone too narrow for both on one line. Off by default.
         */
        void set_detail_lines( bool on );
        [[nodiscard]] bool detail_lines() const noexcept { return detail_lines_; }
        /** @brief How deep row `row` is: 0 on the first level. */
        [[nodiscard]] std::uint16_t depth_at( std::uint32_t row ) const noexcept;
        /** @brief Whether row `row` is a branch. */
        [[nodiscard]] bool branch_at( std::uint32_t row ) const noexcept;
        /** @brief The row at `y` in the tree's own units; `no_row` past the last. */
        [[nodiscard]] std::uint32_t row_at( float y ) const noexcept;

        /** @brief A row's height, from the style and its words' line: 0 before its first layout. */
        [[nodiscard]] float row_height() const noexcept { return row_height_; }

        /** @brief Scroll to `offset`, in logical units from the top: kept inside the rows. */
        void set_scroll_y( float offset ) noexcept;
        [[nodiscard]] float scroll_y() const noexcept { return scroll_; }
        /** @brief Scroll as little as shows row `row` whole. */
        void scroll_to_row( std::uint32_t row ) noexcept;

        /**
         * @brief The bytes its rows hold (their capacity, words included,
         * and its icons' and its record of what it drew): what an app weighs
         * a tree by.
         */
        [[nodiscard]] std::size_t memory_used() const noexcept;

        /**
         * @brief How many rows high it asks to be at most: `preferred_rows`
         * by default. A list that grows down to fill what its parent gives
         * and then scrolls (a drawer's pins) asks for all of them:
         * `std::numeric_limits<std::uint32_t>::max()`. It still shrinks to one row.
         */
        void set_preferred_rows( std::uint32_t most ) noexcept;
        [[nodiscard]] std::uint32_t most_preferred_rows() const noexcept { return most_rows_; }

        /** @brief Its widest row's words, of the first 64, and `set_preferred_rows` rows high at most. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief The touch size wide, one row high. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Measure its row, mark and icon from its style: nothing is measured as it draws. */
        void layout( Painter &painter, const Skin &skin ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /** @brief Keeps a drag up or down while it has rows to scroll. */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        /** @brief j, k, h, l, g, G: as the keys, for a keyboard without arrows (vim's). */
        bool text_input( std::string_view text ) override;
        [[nodiscard]] bool focusable() const noexcept override;
        void focus_changed( bool focused ) override;
        /** @brief Counts a row held down toward `hold_seconds`. */
        void act( double delta_seconds ) override;
        /** @brief The rows whose drawing changed; all of it when what is around them did. */
        [[nodiscard]] std::optional<Rectangle> changed_part() override;

    private:
        friend class TreeChildren;

        /// One shown row: 24 bytes.
        struct Row
        {
                std::uint64_t id = 0;
                std::uint32_t text = 0;   ///< its words' first byte in text_
                std::uint16_t length = 0; ///< their bytes
                std::uint16_t depth = 0;
                std::uint16_t icon = 0;
                std::uint16_t open_icon = 0;
                std::uint16_t detail = 0; ///< its detail's bytes, right after its words
                std::uint8_t flags = 0;
        };
        static_assert( sizeof( Row ) == 24 );
        static constexpr std::uint8_t branch_flag = 1U;
        static constexpr std::uint8_t open_flag = 2U;

        /// A row as TreeChildren adds it: at the end, moved into place after.
        void append( std::uint64_t id, std::string_view text, const TreeItem &item,
                     std::uint16_t depth, std::string_view detail = {} );
        /// Ask the model for `parent`'s children, put them at `at`, and open
        /// those that open at once. How many rows it added, theirs included.
        std::size_t load( std::size_t at, std::uint64_t parent, std::uint16_t depth );
        /// Open row `row` (a shut branch): its children asked for and put
        /// after it, and theirs that open at once. How many rows it added.
        std::size_t open_at( std::size_t row );
        /// Shut row `row`: the rows under it let go.
        void close_at( std::size_t row );
        /// The row after the last of `row`'s descendants.
        [[nodiscard]] std::size_t end_of( std::size_t row ) const noexcept;
        /// Let go of rows [first, last), and their words.
        void erase_rows( std::size_t first, std::size_t last );
        /// The words of rows let go are kept until they are half the words: then copied out.
        void compact_text();
        /// Where the chosen row is now, by its id, after rows moved.
        void find_selected() noexcept;
        /// After rows came or went: the chosen row found, the pressed one let go, laid out again.
        void changed_rows();
        void choose( std::uint32_t row, bool tell );
        /// A tap on row `row`: chosen, and opened, shut or activated.
        void tap( std::uint32_t row );
        void activate( std::uint32_t row );
        bool go_left();
        bool go_right();
        void scroll_by( float delta ) noexcept;
        [[nodiscard]] float most_scroll() const noexcept;
        [[nodiscard]] std::uint32_t first_row() const noexcept;
        [[nodiscard]] std::uint32_t rows_on_screen() const noexcept;
        /// What every row's drawing depends on (style, size, scroll, focus).
        [[nodiscard]] std::uint64_t frame_key( const Skin &skin ) const;
        /// What on-screen row `row`'s drawing depends on, at screen place `slot`.
        [[nodiscard]] std::uint64_t row_key( std::uint32_t row, std::uint32_t slot ) const noexcept;

        TreeModel *model_ = nullptr;
        std::string style_{ "default" };
        std::vector<Row> rows_;
        std::string text_;
        std::size_t garbage_ = 0; ///< bytes of text_ no row uses
        std::vector<DrawablePtr> icons_;
        std::vector<std::uint64_t> reopen_; ///< reload: the ids to open again, sorted
        std::vector<std::uint64_t> keys_;   ///< row_key of each on-screen row, last asked
        std::uint64_t frame_key_ = 0;
        const Skin *skin_ = nullptr; ///< what layout measured with, for changed_part
        std::uint64_t selected_id_ = 0;
        std::uint32_t selected_row_ = no_row;
        std::uint32_t pressed_row_ = no_row;
        std::uint32_t most_rows_ = preferred_rows;
        std::optional<std::int64_t> pointer_;
        float row_height_ = 0.0F;
        float line_height_ = 0.0F;
        float mark_width_ = 0.0F;
        float icon_side_ = 0.0F;
        float scroll_ = 0.0F;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        float last_y_ = 0.0F;
        double held_for_ = 0.0;
        bool dragging_ = false;
        bool held_ = false; ///< the press was held: the model was told, no tap
        bool focused_ = false;
        bool reveal_ = false;  ///< scroll to the chosen row at the next layout
        bool loading_ = false; ///< inside the model's children(): no other change
        bool detail_lines_ = false;
};

} // namespace sq::gui
