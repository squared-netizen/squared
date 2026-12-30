export module sq.gui:layout;

export import :src.alignment;
export import :layout_class;
import sq.messaging;
import std;

export namespace sq::gui
{

/**
 * @brief What a layout node builds. A layout file names it as `type`
 * (`"check_box"`); C++ names it through the widget (`add<CheckBox>`).
 */
enum class NodeType : std::uint8_t {
    label,
    button,
    check_box,
    text_field,
    slider,
    progress_bar,
    image,
    separator,
    table,
    scroll,
    stack,
    list,
    custom,
    space,        ///< an empty cell: nothing shown, a place kept (an editor drops widgets on it)
    choice,       ///< one of its items (its text, one a line): a Choice
    number_field, ///< a number stepped, dragged and typed: a NumberField
    help,         ///< a "?" whose tap shows its text: a HelpMarker
    flow,         ///< its nodes in a row that wraps (a column, vertical): a Flow
    tabs,         ///< its nodes as pages, their titles its items: a TabbedPane
    drawer,       ///< its node in a panel behind a tag at an edge: a Drawer
    toggle,       ///< a button that stays down: a ToggleButton
    radio,        ///< one of its items, each in sight: a RadioGroup
    text_area,    ///< lines of text to type in: a TextArea
    selectable_text, ///< text a finger can select and copy: a SelectableText
    search_bar,   ///< a line that narrows what is under it: a SearchBar
    card,         ///< a title, lines under it, a tap on all of it: a Card
    swipe_key,    ///< a tap and eight swipes: a SwipeKey
    joystick,     ///< a stick a thumb holds: a Joystick
    track_pad,    ///< a pad a finger moves on: a TrackPad
    tree,         ///< rows that open and shut, the app's own model's: a Tree
};

/** @brief How many node types there are. */
inline constexpr std::size_t node_type_count = 30;

/** @brief A type's name in a layout file: `check_box`. */
[[nodiscard]] std::string_view node_type_name( NodeType type ) noexcept;

/** @brief The type a layout file names; nothing for a name that is not one. */
[[nodiscard]] std::optional<NodeType> node_type_named( std::string_view name ) noexcept;

/** @brief What a layout is pushed as: a whole screen, or a pane over one. */
enum class LayoutKind : std::uint8_t { screen, pane };

/**
 * @brief Where a pane sits on its screen. `center` at the size it asks for;
 * `left` and `right` the screen's height, `top` and `bottom` its width.
 * Always inside the safe area.
 */
enum class PanePlace : std::uint8_t { center, left, right, top, bottom };

/** @brief How many places there are. */
inline constexpr std::size_t pane_place_count = 5;

/** @brief A place's name in a layout file: `left`. */
[[nodiscard]] std::string_view pane_place_name( PanePlace place ) noexcept;

/** @brief The place a layout file names; nothing for a name that is not one. */
[[nodiscard]] std::optional<PanePlace> pane_place_named( std::string_view name ) noexcept;

/**
 * @brief How a pane shows: where, and whether it is modal (the screen dims
 * and takes no taps until it closes). A screen's is ignored.
 */
struct PaneShape final
{
        PanePlace place = PanePlace::center;
        bool modal = false;
        /// Sized to what it holds (a small confirmation). Without: a size the
        /// screen gives it, whatever it holds, so it never grows as its
        /// content does; what may not fit belongs in a scroll or a list.
        bool fit = false;
        /// An "×" in a title bar across its top that closes it (1.15.0).
        bool close = false;
        /// The words in that bar, an offset into the layout's text; 0: none
        /// (with `close`, the bar is there, its words none).
        std::uint16_t title = 0;

        friend bool operator==( const PaneShape &, const PaneShape & ) noexcept = default;
};

/**
 * @brief One node of a layout: the widget it builds, where that sits in its
 * cell, what it shows and what a tap sends. 32 bytes, read-only once made.
 *
 * Nodes are in document order: a table's, scroll's, stack's or list's nodes
 * follow it, and `inside` counts them, theirs included. Words are offsets into the
 * layout's text (`Layout::text`), 0 for none.
 */
struct LayoutNode final
{
        /// The address the node shows (and sets); a list's rows; none: 0.
        messaging::Name bind{};
        /// Its words; an image's drawable; a custom node's type.
        std::uint16_t text = 0;
        /// The line a tap sends (`read_tap`); buttons only.
        std::uint16_t tap = 0;
        /// `bind` as its dotted name, for the dev tools.
        std::uint16_t bind_text = 0;
        /// A style from the skin; none: `default`.
        std::uint16_t style = 0;
        /// How many nodes follow inside this one, at every depth.
        std::uint16_t inside = 0;
        /// Where its numbers start in `Layout::numbers` (`node_numbers` says how many).
        std::uint16_t numbers = 0;
        NodeType type = NodeType::label;
        Alignment align_x = Alignment::center;
        Alignment align_y = Alignment::center;
        /// The columns its cell takes.
        std::uint8_t span = 1;
        /// Space around it in its cell; below 0: none.
        float pad = -1.0F;
        bool grow_x : 1 = false;
        bool grow_y : 1 = false;
        bool fill_x : 1 = false;
        bool fill_y : 1 = false;
        /// Its cell starts the table's next row.
        bool new_row : 1 = false;
        /// A separator that runs up and down.
        bool vertical : 1 = false;
        /// It has its own numbers: a slider's minimum, maximum and step, a
        /// progress bar's minimum and maximum. Without: 0, 1 and no step.
        bool has_numbers : 1 = false;
        /// An edit sends `set` to `bind`: a check box, slider or text field
        /// whose address carries `set`.
        bool sends_set : 1 = false;
        /// The type of the value `bind` shows (its key's, or names.json's); none without one.
        messaging::ValueType value : 4 = messaging::ValueType::none;
        /// In a list's row: the address `bind` shows, or the telegram a
        /// button's tap sends, takes the row's uid (`item.name` of the item
        /// the row shows).
        bool row_uid : 1 = false;
        /// A button's icon, by name ("md-pencil": sq.icons'); none: 0. Drawn
        /// by what the app gives `LayoutHooks::icon`.
        std::uint16_t icon = 0;

        friend bool operator==( const LayoutNode &, const LayoutNode & ) noexcept = default;
};

static_assert( sizeof( LayoutNode ) == 32, "LayoutNode: see docs/developer/layouts.md" );

/**
 * @brief Whether nodes go inside a node of this type: a table, a scroll (one),
 * a stack, or a list (one: its row).
 */
[[nodiscard]] constexpr bool holds_nodes( NodeType type ) noexcept
{
    switch( type ) {
        case NodeType::table:
        case NodeType::scroll:
        case NodeType::stack:
        case NodeType::list:
        case NodeType::flow:
        case NodeType::tabs:
        case NodeType::drawer:
            return true;
        default:
            return false;
    }
}

/** @brief Whether a node of this type shows a value an address gives it (`bind`). */
[[nodiscard]] constexpr bool shows_value( NodeType type ) noexcept
{
    switch( type ) {
        case NodeType::label:
        case NodeType::check_box:
        case NodeType::text_field:
        case NodeType::slider:
        case NodeType::progress_bar:
        case NodeType::choice:
        case NodeType::number_field:
        case NodeType::toggle:
        case NodeType::radio:
        case NodeType::text_area:
        case NodeType::selectable_text:
        case NodeType::search_bar:
        case NodeType::joystick:
        case NodeType::track_pad:
            return true;
        default:
            return false;
    }
}

/** @brief Whether a node of this type edits the value it shows: a check box, slider or text field. */
[[nodiscard]] constexpr bool edits_value( NodeType type ) noexcept
{
    return shows_value( type ) && type != NodeType::label && type != NodeType::progress_bar &&
           type != NodeType::selectable_text;
}

/** @brief Whether a tap on a node of this type may send a line (`tap`). */
[[nodiscard]] constexpr bool takes_tap( NodeType type ) noexcept
{
    return type == NodeType::button || type == NodeType::card || type == NodeType::swipe_key ||
           type == NodeType::joystick || type == NodeType::track_pad;
}

/**
 * @brief Whether a node of this type can show a value of this type: a label
 * any but uids, a check box a bool, a text field text, a slider or progress
 * bar a number or an integer.
 */
[[nodiscard]] constexpr bool shows_type( NodeType type, messaging::ValueType value ) noexcept
{
    using messaging::ValueType;
    switch( type ) {
        case NodeType::label:
            return value != ValueType::none && value != ValueType::uids;
        case NodeType::check_box:
        case NodeType::toggle:
            return value == ValueType::boolean;
        case NodeType::text_field:
        case NodeType::text_area:
        case NodeType::selectable_text:
        case NodeType::search_bar:
            return value == ValueType::text;
        case NodeType::joystick: // where it is held: -1 to 1 across, then down
        case NodeType::track_pad: // how far a finger has moved it, in all
            return value == ValueType::vec2;
        case NodeType::slider:
        case NodeType::progress_bar:
        case NodeType::number_field:
            return value == ValueType::integer || value == ValueType::number;
        case NodeType::choice: // the item's index, or the item
        case NodeType::radio:
            return value == ValueType::integer || value == ValueType::text;
        default:
            return false;
    }
}

/**
 * @brief How many numbers a node of this type takes: a slider or number
 * field 3 (minimum, maximum, step), a progress bar 2.
 */
[[nodiscard]] constexpr std::size_t node_numbers( NodeType type ) noexcept
{
    switch( type ) {
        case NodeType::slider:
        case NodeType::number_field:
            return 3;
        case NodeType::progress_bar:
            return 2;
        default:
            return 0;
    }
}

/** @brief A node's key kept beside the nodes (`NodeExtra`): what a full LayoutNode has no room for. */
enum class NodeKey : std::uint8_t {
    tooltip, ///< the words shown over the widget while a finger or the pointer rests on it
    /// A swipe key's words for each way (`"n": "Attack"`), north first and on
    /// clockwise, then the line each swipe sends (`"tap_n": "do act.attack"`).
    label_n,
    label_ne,
    label_e,
    label_se,
    label_s,
    label_sw,
    label_w,
    label_nw,
    tap_n,
    tap_ne,
    tap_e,
    tap_se,
    tap_s,
    tap_sw,
    tap_w,
    tap_nw,
};
/** @brief The words a swipe key shows for direction `d` (0 north, clockwise), or its line. */
[[nodiscard]] constexpr NodeKey swipe_label( int d ) noexcept
{
    return static_cast<NodeKey>( static_cast<int>( NodeKey::label_n ) + ( d & 7 ) );
}
[[nodiscard]] constexpr NodeKey swipe_tap( int d ) noexcept
{
    return static_cast<NodeKey>( static_cast<int>( NodeKey::tap_n ) + ( d & 7 ) );
}
/** @brief The directions' names in a layout file, north first and on clockwise. */
inline constexpr std::array<std::string_view, 8> swipe_names{ "n", "ne", "e", "se",
                                                              "s", "sw", "w", "nw" };

/**
 * @brief One of a layout's extras: a node's key and its words, an offset into
 * the layout's text. A layout's extras are in node order, then key order,
 * each (node, key) once (`check`). Most nodes have none, so LayoutNode stays
 * 32 bytes and a layout without extras costs nothing (1.35.0).
 */
struct NodeExtra final
{
        std::uint16_t node = 0;
        std::uint16_t text = 0;
        NodeKey key = NodeKey::tooltip;

        friend bool operator==( const NodeExtra &, const NodeExtra & ) noexcept = default;
};

/** @brief Which of a cell's keys a `ClassRule` sets (a bit each). */
enum class RuleKey : std::uint8_t {
    grow_x = 1U << 0U,
    grow_y = 1U << 1U,
    fill_x = 1U << 2U,
    fill_y = 1U << 3U,
    pad = 1U << 4U,
    align = 1U << 5U,
    hidden = 1U << 6U,
};

/**
 * @brief A node's cell in one width class: a layout file's `"when"`
 * (`{"type": "label", "when": {"expanded": {"grow_x": true}}}`). Only the
 * keys in `set` change; the rest are the node's own. A node in a table's
 * cell only (`check`: `bad_rules`); in node, then class, order (1.36.0).
 */
struct ClassRule final
{
        std::uint16_t node = 0;
        WidthClass width = WidthClass::compact;
        std::uint8_t set = 0; ///< `RuleKey` bits
        float pad = 0.0F;
        Alignment align_x = Alignment::center;
        Alignment align_y = Alignment::center;
        bool grow_x : 1 = false;
        bool grow_y : 1 = false;
        bool fill_x : 1 = false;
        bool fill_y : 1 = false;
        bool hidden : 1 = false;

        [[nodiscard]] constexpr bool sets( RuleKey key ) noexcept
        {
            return ( set & static_cast<std::uint8_t>( key ) ) != 0;
        }
        [[nodiscard]] constexpr bool sets( RuleKey key ) const noexcept
        {
            return ( set & static_cast<std::uint8_t>( key ) ) != 0;
        }

        friend bool operator==( const ClassRule &, const ClassRule & ) noexcept = default;
};

/**
 * @brief A screen or pane as data: its nodes, their words and numbers. A
 * view: it owns nothing, so what it points at outlives it. A compiled layout
 * points into the binary's read-only data; a C++ screen's points into
 * scratch memory (`LayoutWriter`).
 *
 * The text is every word one after another, each ended by '\0', and starts
 * with a '\0' of its own, so offset 0 is "none".
 */
class Layout final
{
    public:
        using Nodes = std::span<const LayoutNode>;

        constexpr Layout() noexcept = default;
        constexpr Layout( std::string_view name, LayoutKind kind, std::span<const LayoutNode> nodes,
                          std::string_view text, std::span<const float> numbers = {},
                          PaneShape pane = {}, std::span<const NodeExtra> extras = {},
                          std::span<const ClassRule> rules = {} ) noexcept
            : name_( name )
            , nodes_( nodes )
            , text_( text )
            , numbers_( numbers )
            , extras_( extras )
            , rules_( rules )
            , kind_( kind )
            , pane_( pane )
        {}

        /** @brief Its name: what `push` and a saved screen stack call it. */
        [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }
        [[nodiscard]] constexpr LayoutKind kind() const noexcept { return kind_; }
        /** @brief How it shows when it is a pane: its file's `place` and `modal`. */
        [[nodiscard]] constexpr PaneShape pane() const noexcept { return pane_; }
        [[nodiscard]] constexpr Nodes nodes() const noexcept { return nodes_; }
        [[nodiscard]] constexpr std::span<const float> numbers() const noexcept { return numbers_; }
        /** @brief Its nodes' keys kept beside them (`NodeExtra`), in node order. */
        [[nodiscard]] constexpr std::span<const NodeExtra> extras() const noexcept
        {
            return extras_;
        }
        /** @brief Its nodes' cells per width class (`ClassRule`, `"when"`), in node order. */
        [[nodiscard]] constexpr std::span<const ClassRule> rules() const noexcept { return rules_; }

        /** @brief Node `node`'s `key`, its words; empty when it has none. */
        [[nodiscard]] constexpr std::string_view extra( std::size_t node,
                                                        NodeKey key ) const noexcept
        {
            const auto found = std::ranges::lower_bound(
                extras_, std::pair{ node, key }, std::less<>{},
                []( const NodeExtra &e ) { return std::pair{ std::size_t{ e.node }, e.key }; } );
            return found != extras_.end() && found->node == node && found->key == key
                       ? text( found->text )
                       : std::string_view{};
        }

        /** @brief All of its text, as stored. */
        [[nodiscard]] constexpr std::string_view text() const noexcept { return text_; }

        /** @brief The words at `offset`; empty for 0, or outside the text. */
        [[nodiscard]] constexpr std::string_view text( std::uint16_t offset ) const noexcept
        {
            if( offset == 0 || offset >= text_.size() ) {
                return {};
            }
            const std::string_view rest = text_.substr( offset );
            return rest.substr( 0, rest.find( '\0' ) );
        }

    private:
        std::string_view name_;
        std::span<const LayoutNode> nodes_;
        std::string_view text_;
        std::span<const float> numbers_;
        std::span<const NodeExtra> extras_;
        std::span<const ClassRule> rules_;
        LayoutKind kind_ = LayoutKind::screen;
        PaneShape pane_{}; // in the padding: 104 bytes with rules_ (88 in 1.35.0, 72 before)
};

/** @brief What a tap's line does. */
enum class TapKind : std::uint8_t {
    none,     ///< no line
    telegram, ///< `set ...` or `do ...`: sent to the model as it reads
    push,     ///< `push <name>`: that screen over this one
    replace,  ///< `replace <name>`: that screen instead of this one
    back,     ///< `back`: what the back button does
    open,     ///< `open <name>`: that pane over this screen
    close,    ///< `close`: the pane the tap is in
    quit,     ///< `quit`: the app
    invalid,  ///< none of these
};

/** @brief A tap's line, read: what it does, and to what. */
struct Tap final
{
        TapKind kind = TapKind::none;
        /** @brief The layout `push`, `replace` and `open` name; a telegram's whole line. */
        std::string_view target{};
};

/**
 * @brief Read a tap's line. A telegram is checked here only for its verb,
 * `set` or `do`; the build checks the rest against `names.json`, and
 * `messaging::read_telegram` reads it when it is tapped.
 */
[[nodiscard]] Tap read_tap( std::string_view line ) noexcept;

/** @brief The word a navigation starts with (`push`); empty for `none`, `telegram`, `invalid`. */
[[nodiscard]] std::string_view tap_word( TapKind kind ) noexcept;

/** @brief Containers nest at most this deep. */
inline constexpr std::size_t layout_depth = 16;

/** @brief What is wrong with a layout, if anything. */
enum class LayoutProblem : std::uint8_t {
    none,
    /// The text does not start and end with '\0', or an offset is outside it.
    bad_text,
    /// A node's `inside` runs past its container's end, or the layout's.
    bad_tree,
    /// Containers nested deeper than `layout_depth`.
    too_deep,
    /// Nodes inside one that is not a table, scroll, stack or list.
    not_a_container,
    /// A scroll with more than one node directly inside it.
    scroll_holds_one,
    /// A list with more than one node inside it (its row), without the list
    /// it shows (an integer address), or inside another list's row; or
    /// `row_uid` on a node outside a row, or with no bind or telegram.
    bad_list,
    /// `new_row` on a node that is not in a table.
    misplaced_row,
    /// A type that is not a `NodeType`.
    bad_type,
    /// A bind on a node that shows no value, a name its text does not hash
    /// to, a value type the node cannot show, or `sends_set` on a node that
    /// does not edit what it is bound to.
    bad_bind,
    /// A tap on a node that is not a button, or a line `read_tap` refuses.
    bad_tap,
    /// Numbers outside the layout's, on a node that takes none, or a minimum
    /// not below its maximum.
    bad_numbers,
    /// A custom node without the name of its type.
    no_custom_name,
    /// Extras out of node order, given twice, on a node the layout does not
    /// have, or with no words (1.35.0).
    bad_extras,
    /// Class rules out of node and class order, given twice, on a node the
    /// layout does not have or one not in a table's cell, or setting nothing
    /// (1.36.0).
    bad_rules,
    // Found while building; everything else is still built:
    /// No custom type of that name: a label says so in its place.
    unknown_custom,
    /// An image's drawable is not in the skin: it shows nothing.
    unknown_drawable,
    /// A button's icon is not one the app's icons have: the button has none.
    unknown_icon,
    /// A tree whose model no hook has: it is empty.
    unknown_tree,
};

/** @brief What `check` or `instantiate` found: the first problem, and its node. */
struct LayoutCheck final
{
        LayoutProblem problem = LayoutProblem::none;
        std::uint16_t node = 0;

        [[nodiscard]] constexpr bool ok() const noexcept { return problem == LayoutProblem::none; }

        friend bool operator==( const LayoutCheck &, const LayoutCheck & ) noexcept = default;
};

/**
 * @brief Whether a layout can be built: its tree, text and numbers hold
 * together, and every node takes what it is given. `instantiate` checks first,
 * so a bad layout builds nothing.
 */
[[nodiscard]] LayoutCheck check( const Layout &layout ) noexcept;

/** @brief A problem in words, for a log line. */
[[nodiscard]] std::string_view problem_text( LayoutProblem problem ) noexcept;

} // namespace sq::gui
