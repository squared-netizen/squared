module;

#include <stdint.h>

export module sq.gui:layout_writer;

export import :layout;
export import :src.alignment;
import sq.messaging;
import std;

export namespace sq::gui
{

class Button;
class CheckBox;
class Image;
class Label;
class List;
class ProgressBar;
class ScrollPane;
class Separator;
class Space;
class Choice;
class NumberField;
class HelpMarker;
class Slider;
class Stack;
class Table;
class Flow;
class TabbedPane;
class Drawer;
class TextField;
class ToggleButton;
class RadioGroup;
class TextArea;
class SelectableText;
class SearchBar;
class Card;
class SwipeKey;
class Joystick;
class TrackPad;
class Tree;

/** @brief The node type a widget is written as: `add<CheckBox>` writes a `check_box`. */
template<typename W>
struct NodeTypeOf; // not a widget a layout can hold: does not compile

template<>
struct NodeTypeOf<Label>
{
        static constexpr NodeType type = NodeType::label;
};
template<>
struct NodeTypeOf<Button>
{
        static constexpr NodeType type = NodeType::button;
};
template<>
struct NodeTypeOf<CheckBox>
{
        static constexpr NodeType type = NodeType::check_box;
};
template<>
struct NodeTypeOf<TextField>
{
        static constexpr NodeType type = NodeType::text_field;
};
template<>
struct NodeTypeOf<Slider>
{
        static constexpr NodeType type = NodeType::slider;
};
template<>
struct NodeTypeOf<ProgressBar>
{
        static constexpr NodeType type = NodeType::progress_bar;
};
template<>
struct NodeTypeOf<Image>
{
        static constexpr NodeType type = NodeType::image;
};
template<>
struct NodeTypeOf<Separator>
{
        static constexpr NodeType type = NodeType::separator;
};
template<>
struct NodeTypeOf<Space>
{
        static constexpr NodeType type = NodeType::space;
};
template<>
struct NodeTypeOf<Choice>
{
        static constexpr NodeType type = NodeType::choice;
};
template<>
struct NodeTypeOf<NumberField>
{
        static constexpr NodeType type = NodeType::number_field;
};
template<>
struct NodeTypeOf<HelpMarker>
{
        static constexpr NodeType type = NodeType::help;
};
template<>
struct NodeTypeOf<Table>
{
        static constexpr NodeType type = NodeType::table;
};
template<>
struct NodeTypeOf<ScrollPane>
{
        static constexpr NodeType type = NodeType::scroll;
};
template<>
struct NodeTypeOf<Stack>
{
        static constexpr NodeType type = NodeType::stack;
};
template<>
struct NodeTypeOf<Flow>
{
        static constexpr NodeType type = NodeType::flow;
};
template<>
struct NodeTypeOf<TabbedPane>
{
        static constexpr NodeType type = NodeType::tabs;
};
template<>
struct NodeTypeOf<Drawer>
{
        static constexpr NodeType type = NodeType::drawer;
};
template<>
struct NodeTypeOf<ToggleButton>
{
        static constexpr NodeType type = NodeType::toggle;
};
template<>
struct NodeTypeOf<RadioGroup>
{
        static constexpr NodeType type = NodeType::radio;
};
template<>
struct NodeTypeOf<TextArea>
{
        static constexpr NodeType type = NodeType::text_area;
};
template<>
struct NodeTypeOf<SelectableText>
{
        static constexpr NodeType type = NodeType::selectable_text;
};
template<>
struct NodeTypeOf<SearchBar>
{
        static constexpr NodeType type = NodeType::search_bar;
};
template<>
struct NodeTypeOf<Card>
{
        static constexpr NodeType type = NodeType::card;
};
template<>
struct NodeTypeOf<SwipeKey>
{
        static constexpr NodeType type = NodeType::swipe_key;
};
template<>
struct NodeTypeOf<Joystick>
{
        static constexpr NodeType type = NodeType::joystick;
};
template<>
struct NodeTypeOf<TrackPad>
{
        static constexpr NodeType type = NodeType::track_pad;
};
template<>
struct NodeTypeOf<Tree>
{
        static constexpr NodeType type = NodeType::tree;
};

namespace detail
{

using messaging::Verb;

/// A key a node can show: it carries `state`. One that takes a uid is shown
/// in a list's row, with the row's.
template<typename K>
concept shown_key = messaging::is_key<K> && K::verbs.has( Verb::state );

/// A list's rows: an integer `state` taking a uid (the row), as names.json's
/// `"inventory": { "list": "item" }` declares `inventory`.
template<typename K>
concept integer_key = std::is_same_v<typename K::value_type, std::int64_t>;

template<typename K>
concept rows_key = shown_key<K> && K::takes_uid && integer_key<K>;

/// A key a tap sends with no value: `do <key>`.
template<typename K>
concept done_key = messaging::sendable<K, Verb::do_, void>;

template<typename K, typename V>
concept does = messaging::sendable<K, Verb::do_, V>;

template<typename K, typename V>
concept sets = messaging::sendable<K, Verb::set, V>;

/// A key and a value a tap sends: `do`, or `set` for a key without `do`.
template<typename K, typename V>
concept sent_value = does<K, V> || sets<K, V>;

/// Something with a name a navigation can name: a C++ screen (`S::name`).
template<typename S>
concept named = requires { std::string_view( S::name ); };

template<typename K>
[[nodiscard]] constexpr Verb tap_verb() noexcept
{
    return K::verbs.has( Verb::do_ ) ? Verb::do_ : Verb::set;
}

/// The layout-file reader's way in (`layout_file.hpp`): adding a node by its
/// type and binding by a name read at run time, which C++ code does through
/// widget types and keys instead.
struct FileWriting;

} // namespace detail

/** @brief Where a tap goes, when it navigates rather than sends. */
enum class Navigate : std::uint8_t { push, replace, back, open, close, quit };

class LayoutWriter;

/**
 * @brief One node being written: each call sets something about it and
 * returns it, so calls chain. A node that could not be written (the storage
 * is full, or it was added where it cannot go) takes the calls and keeps
 * nothing; `LayoutWriter::complete` says so.
 */
class NodeWriter final
{
    public:
        /** @brief Take the cell's spare room both ways, or one. */
        NodeWriter &grow() noexcept;
        NodeWriter &grow_x() noexcept;
        NodeWriter &grow_y() noexcept;
        /** @brief Fill the cell both ways, or one. */
        NodeWriter &fill() noexcept;
        NodeWriter &fill_x() noexcept;
        NodeWriter &fill_y() noexcept;
        /** @brief Space around it in its cell. */
        NodeWriter &pad( float space ) noexcept;
        NodeWriter &align( Alignment x, Alignment y = Alignment::center ) noexcept;
        /** @brief The columns its cell takes. */
        NodeWriter &span( std::uint8_t columns ) noexcept;
        /** @brief A style from the skin, in place of `default`. */
        NodeWriter &style( std::string_view name ) noexcept;
        /** @brief A button's icon, by name (sq.icons': "md-pencil"). */
        NodeWriter &icon( std::string_view name ) noexcept;
        /** @brief The words shown over it while a finger rests on it: one of the
         *  layout's extras (`NodeExtra`), so the writer needs room for them. */
        NodeWriter &tooltip( std::string_view words ) noexcept;
        /** @brief Its cell when the window is `width` wide: the keys in
         *  `rule.set` (`RuleKey`), the rest its own; a layout file's `"when"`.
         *  A node in a table's cell only; again for a class, its rule replaced. */
        NodeWriter &when( WidthClass width, ClassRule rule ) noexcept;
        /** @brief A separator that runs up and down; a flow that wraps in columns. */
        NodeWriter &vertical() noexcept;
        /** @brief A slider's or progress bar's range; `minimum` below `maximum`. */
        NodeWriter &range( float minimum, float maximum ) noexcept;
        /** @brief A slider's or number field's step; 0: none. */
        NodeWriter &step( float step ) noexcept;

        /**
         * @brief Show `key`'s `state` (a label, check box, text field, slider
         * or progress bar); a node that edits sends `set` when the key carries
         * it. A value type the node cannot show is refused. A key that takes
         * a uid is shown in a list's row, at the row's uid; outside a row it
         * is refused.
         */
        template<detail::shown_key K>
        NodeWriter &bind( const K &key ) noexcept
        {
            constexpr bool settable = K::verbs.has( messaging::Verb::set );
            return bind_name( key.name(), key.text(), K::type, settable, K::takes_uid );
        }

        /** @brief A button's tap: a line as a layout file writes it (`do file.open "a.txt"`, `push settings`). */
        NodeWriter &tap( std::string_view line ) noexcept;
        /** @brief A key kept beside the nodes, its words: a tooltip, a swipe
         *  key's ways (`extra( swipe_label( 0 ), "Attack" )`). The writer
         *  needs room for them, as for `tooltip`. */
        NodeWriter &extra( NodeKey key, std::string_view words ) noexcept;

        /** @brief A button's tap that navigates; `target` names the screen or pane. */
        NodeWriter &tap( Navigate how, std::string_view target = {} ) noexcept;

        /** @brief A navigation to the C++ screen `S`, by its name: `.tap<About>( Navigate::push )`. */
        template<detail::named S>
        NodeWriter &tap( Navigate how ) noexcept
        {
            return tap( how, std::string_view( S::name ) );
        }

        /**
         * @brief A button's tap that sends `do <key>`. A key that takes a uid
         * is sent from a list's row, with the row's; outside a row it is refused.
         */
        template<detail::done_key K>
        NodeWriter &tap( const K &key ) noexcept
        {
            const messaging::Address to{ key.name(), 0 };
            const auto telegram = messaging::Telegram::empty( messaging::Verb::do_, to );
            return tap_telegram( telegram, {}, key.text(), K::takes_uid );
        }

        /**
         * @brief A button's tap that sends `do <key> <value>`, or `set` for a
         * key without `do`; a key that takes a uid, as `tap( key )`.
         */
        template<typename K, typename V>
            requires detail::sent_value<K, V>
        NodeWriter &tap( const K &key, const V &value ) noexcept
        {
            using T = typename K::value_type;
            const messaging::Address to{ key.name(), 0 };
            const auto packed = messaging::detail::pack<T>( detail::tap_verb<K>(), to, value );
            return tap_telegram( packed.telegram, packed.data, key.text(), K::takes_uid );
        }

        /** @brief Add a node inside this table, scroll (one only), stack, or list (one: its row). */
        template<typename W>
        NodeWriter add( std::string_view text = {} ) noexcept;

        /** @brief Add a list inside this one, showing `rows`; as `LayoutWriter::add_list`. */
        template<detail::rows_key K>
        NodeWriter add_list( const K &rows ) noexcept
        {
            return list_of( index_, rows.name(), rows.text() );
        }

        /** @brief Add a custom node inside this one: a type the app registers by `name`. */
        NodeWriter add_custom( std::string_view name ) noexcept;

        /** @brief In a table: the next node added to it starts a new row. */
        NodeWriter &row() noexcept;

        /** @brief Whether this node was written. */
        [[nodiscard]] bool written() const noexcept;

    private:
        friend class LayoutWriter;
        friend struct detail::FileWriting;
        static constexpr std::uint16_t none = UINT16_MAX; ///< not written
        NodeWriter( LayoutWriter *writer, std::uint16_t index ) noexcept
            : writer_( writer )
            , index_( index )
        {}
        [[nodiscard]] LayoutNode *node() noexcept;
        /// Whether this node is in a list's row.
        [[nodiscard]] bool in_row() const noexcept;
        NodeWriter &bind_name( messaging::Name name, std::string_view text,
                               messaging::ValueType value, bool settable, bool row_uid ) noexcept;
        NodeWriter &tap_telegram( const messaging::Telegram &telegram,
                                  std::span<const std::byte> data, std::string_view name,
                                  bool row_uid ) noexcept;
        NodeWriter list_of( std::uint16_t parent, messaging::Name rows,
                            std::string_view text ) noexcept;
        [[nodiscard]] float *numbers() noexcept;

        LayoutWriter *writer_;
        std::uint16_t index_;
};

/**
 * @brief Writes a layout from C++, into storage the caller gives: what a C++
 * screen's `build()` does. The result is the same `Layout` a layout file
 * compiles to, so one instantiator builds both.
 *
 * ```cpp
 * root.add<sq::gui::CheckBox>( "Sound" ).bind( names::settings_sound );
 * root.row();
 * root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
 * ```
 *
 * Nodes go in document order, so a container takes nodes until a node is
 * added to one outside it; adding to it after that is a mistake (the node is
 * not written). Allocates nothing: words are copied into the text storage.
 */
class LayoutWriter final
{
    public:
        LayoutWriter( std::span<LayoutNode> nodes, std::span<char> text, std::span<float> numbers,
                      std::string_view name = {}, LayoutKind kind = LayoutKind::screen ) noexcept;
        /** @brief With room for the nodes' extras (a tooltip): without it, a
         *  node's extra is refused (`complete` false). */
        LayoutWriter( std::span<LayoutNode> nodes, std::span<char> text, std::span<float> numbers,
                      std::span<NodeExtra> extras, std::string_view name = {},
                      LayoutKind kind = LayoutKind::screen ) noexcept;
        /** @brief With room for extras and the nodes' class rules (`"when"`, 1.36.0):
         *  without it, a node's rule is refused (`complete` false). */
        LayoutWriter( std::span<LayoutNode> nodes, std::span<char> text, std::span<float> numbers,
                      std::span<NodeExtra> extras, std::span<ClassRule> rules,
                      std::string_view name = {}, LayoutKind kind = LayoutKind::screen ) noexcept;
        LayoutWriter( const LayoutWriter & ) = delete;
        LayoutWriter &operator=( const LayoutWriter & ) = delete;
        LayoutWriter( LayoutWriter && ) = delete;
        LayoutWriter &operator=( LayoutWriter && ) = delete;
        ~LayoutWriter() = default;

        /** @brief Add a node to the layout's own table. */
        template<typename W>
        NodeWriter add( std::string_view text = {} ) noexcept
        {
            return add_to( root, NodeTypeOf<W>::type, text );
        }

        /** @brief Add a custom node: a type the app registers by `name`. */
        NodeWriter add_custom( std::string_view name ) noexcept;

        /**
         * @brief Add a list showing `rows`, a model's list (names.json's
         * `"inventory": { "list": "item" }`): then add its row to it, one
         * node, built once for each row on screen.
         *
         * ```cpp
         * auto row = root.add_list( names::inventory ).grow().add<sq::gui::Table>();
         * row.add<sq::gui::Label>().bind( names::item_name );   // the row's item's name
         * row.add<sq::gui::Button>( "Use" ).tap( names::item_use );
         * ```
         *
         * In a row, keys that take a uid get the row's. A list in a row is refused.
         */
        template<detail::rows_key K>
        NodeWriter add_list( const K &rows ) noexcept
        {
            return NodeWriter( this, NodeWriter::none ).list_of( root, rows.name(), rows.text() );
        }

        /** @brief The next node added to the layout's own table starts a new row. */
        LayoutWriter &row() noexcept;

        /** @brief How the layout shows when it is a pane (`Layout::pane`). */
        void set_pane( PaneShape shape ) noexcept { pane_ = shape; }

        /** @brief The pane's title bar's words (`PaneShape::title`), into its text. */
        void set_pane_title( std::string_view title ) noexcept { pane_.title = put_text( title ); }

        /** @brief What was written, as a layout. Points into the storage. */
        [[nodiscard]] Layout layout() const noexcept;

        /** @brief Everything asked for was written: nothing ran out of room or went where it cannot. */
        [[nodiscard]] bool complete() const noexcept { return complete_; }

        /** @brief Start again, with the same storage. */
        void clear() noexcept;

    private:
        friend class NodeWriter;
        friend struct detail::FileWriting;

        /// The layout's own table, as a parent; a layout holds fewer nodes.
        static constexpr std::uint16_t root = UINT16_MAX - 1;

        /// A container still taking nodes.
        struct Open
        {
                std::uint16_t node;
                std::uint16_t children;
                bool row_next;
        };

        NodeWriter add_to( std::uint16_t parent, NodeType type, std::string_view text ) noexcept;
        [[nodiscard]] std::uint16_t put_text( std::string_view text ) noexcept;
        [[nodiscard]] Open *open_entry( std::uint16_t node ) noexcept;
        void refuse() noexcept { complete_ = false; }
        void put_extra( std::uint16_t node, NodeKey key, std::string_view words ) noexcept;
        void put_rule( ClassRule rule ) noexcept;

        std::span<LayoutNode> nodes_;
        std::span<char> text_;
        std::span<float> numbers_;
        std::span<NodeExtra> extras_;
        std::size_t extras_used_ = 0;
        std::span<ClassRule> rules_;
        std::size_t rules_used_ = 0;
        std::string_view name_;
        std::array<Open, layout_depth> open_{};
        std::size_t text_used_ = 0;
        std::size_t numbers_used_ = 0;
        std::uint16_t count_ = 0;
        std::uint16_t depth_ = 0;
        std::uint16_t root_children_ = 0;
        LayoutKind kind_;
        PaneShape pane_{};
        bool root_row_next_ = false;
        bool complete_ = true;
};

template<typename W>
NodeWriter NodeWriter::add( std::string_view text ) noexcept
{
    return writer_->add_to( index_, NodeTypeOf<W>::type, text );
}

} // namespace sq::gui
