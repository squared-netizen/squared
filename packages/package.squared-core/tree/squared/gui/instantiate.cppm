export module sq.gui:instantiate;

export import :layout;
export import :src.size;
export import :src.drawable_ptr;
import std;

export namespace sq::gui
{

class List;
class Skin;
class Table;
class TreeModel;
class Widget;

/**
 * @brief What `instantiate` hands back to its caller (the Stage): taps, bound
 * nodes and custom types. Function pointers and one context, so nothing is
 * allocated to call them. Any can be left out.
 */
struct LayoutHooks final
{
        /** @brief A button was tapped: its line, as the layout wrote it (`read_tap` reads it). */
        void ( *tapped )( void *context, std::string_view line ) noexcept = nullptr;

        /**
         * @brief A node with a `bind` was built, as `widget`: once per such
         * node, while instantiating. `layout.text( node.bind_text )` is the
         * address's name.
         */
        void ( *bound )( void *context, const Layout &layout, const LayoutNode &node,
                         Widget &widget ) noexcept = nullptr;

        /** @brief Make the custom type `name`; nullptr when there is none. */
        std::unique_ptr<Widget> ( *custom )( void *context, std::string_view name ) = nullptr;

        void *context = nullptr;

        /**
         * @brief A button in a list's row was tapped, and its telegram's
         * address takes the row's uid (`do item.use`): its line, without the
         * uid. nullptr: `tapped` hears it, without one.
         */
        void ( *tapped_row )( void *context, std::string_view line ) noexcept = nullptr;

        /**
         * @brief A list was built. Its rows are built later, as it lays out,
         * with the hooks it is given now (`List::set_row_hooks`), or these.
         */
        void ( *listed )( void *context, const Layout &layout, const LayoutNode &node,
                          List &list ) noexcept = nullptr;

        /**
         * @brief Any node was built, as `widget`: once per node of `layout`,
         * bound or not, while instantiating (and once per node of a list's
         * row, as each row is built, with the row's layout). What an editor
         * needs to know which widget a node became (`LayoutView`).
         */
        void ( *made )( void *context, const Layout &layout, std::size_t node,
                        Widget &widget ) noexcept = nullptr;

        /**
         * @brief The size a `space` asks for: none in an app, where an empty
         * cell is only its cell's padding and growth. An editor gives spaces
         * room, to be seen and dropped on (`LayoutView` does).
         */
        Size space{};

        /**
         * @brief A button's icon (its `icon` key, "md-pencil"): the drawable
         * that draws it, or nullptr for a name the app has none of. None set:
         * icons are not shown, and not a problem (an app without sq.icons).
         */
        DrawablePtr ( *icon )( void *context, std::string_view name ) = nullptr;

        /**
         * @brief The model a `tree` node named `name` shows: the app's
         * (`Stage::tree`), which outlives the widget; nullptr when there is
         * none, and the tree is empty.
         */
        TreeModel *( *tree )( void *context, std::string_view name ) = nullptr;
};

/**
 * @brief Build a layout's widgets into `root`: the one function that makes
 * widgets from nodes, whichever avenue wrote them (a compiled layout file, or
 * a C++ screen's `LayoutWriter`).
 *
 * The layout is checked first (`check`): a layout that fails builds nothing.
 * Otherwise every node is built, and the result names the first thing that
 * built short (a custom type no hook makes, shown as a label saying so; an
 * image whose drawable the skin lacks). The layout need not outlive this
 * call: a tap's line is copied into its button.
 *
 * Allocates: each widget, its words, and each tap's line, once, here; nothing
 * while it runs. `root` should be empty.
 */
[[nodiscard]] LayoutCheck instantiate( const Layout &layout, Table &root, const Skin &skin,
                                       const LayoutHooks &hooks = {} );

} // namespace sq::gui
