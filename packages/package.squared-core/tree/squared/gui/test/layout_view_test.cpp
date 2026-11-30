// LayoutView: a layout shown as its widgets for an editor. Every node's
// widget known, a touch selecting the node under it instead of acting (a
// button's tap sends nothing), a list's rows selecting the list, the outline
// drawn over the selected node, custom types made by the caller's hook, and
// a layout that fails its check showing nothing.

#include <stdio.h>

import sq.gui;
import sq.messaging;

import std;

using namespace sq::gui;
using sq::messaging::do_;
using sq::messaging::Key;
using sq::messaging::state;
using sq::messaging::with_uid;

namespace
{

// A test fails loudly, with its line, in any build.
#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "layout_view_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

inline constexpr Key<void, do_> game_start{ "game.start" };
inline constexpr Key<std::string_view, state, with_uid> item_name{ "item.name" };
inline constexpr Key<std::int64_t, state, with_uid> inventory{ "inventory" };

/// Text 8 units a character, 16 high; the outlines drawn.
class Recording final : public Painter
{
    public:
        std::vector<Rectangle> strokes;

        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &rectangle, sq::graphics::Color, float ) override
        {
            strokes.push_back( rectangle );
        }
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

struct Scratch
{
        std::array<LayoutNode, 32> nodes{};
        std::array<char, 512> text{};
        std::array<float, 16> numbers{};
};

/// The middle of a rectangle.
struct Point
{
        float x;
        float y;
};
[[nodiscard]] Point middle( Rectangle at )
{
    return { at.x + ( at.width / 2.0F ), at.y + ( at.height / 2.0F ) };
}

[[nodiscard]] bool same( Rectangle a, Rectangle b )
{
    return std::fabs( a.x - b.x ) < 0.01F && std::fabs( a.y - b.y ) < 0.01F &&
           std::fabs( a.width - b.width ) < 0.01F && std::fabs( a.height - b.height ) < 0.01F;
}

struct Told
{
        int times = 0;
        std::size_t node = LayoutView::none;
};

void told( void *context, std::size_t node ) noexcept
{
    auto &seen = *static_cast<Told *>( context );
    ++seen.times;
    seen.node = node;
}

std::unique_ptr<Widget> make_dial( void *context, std::string_view name )
{
    ++*static_cast<int *>( context );
    if( name != "dial" ) {
        return nullptr;
    }
    return std::make_unique<Label>( "dial" );
}

} // namespace

int main()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );

    // Nodes: 0 Title, 1 Start (taps game.start), 2 table, 3 Inside,
    // 4 list, 5 its row's table, 6 the row's label, 7 dial.
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "Title" );
    writer.add<Button>( "Start" ).tap( game_start );
    writer.row();
    writer.add<Table>().add<Label>( "Inside" );
    writer.row();
    NodeWriter row = writer.add_list( inventory ).grow().span( 2 ).add<Table>();
    row.add<Label>( "-" ).bind( item_name );
    writer.row();
    writer.add_custom( "dial" );
    CHECK( writer.complete() );

    int customs = 0;
    LayoutHooks hooks;
    hooks.custom = make_dial;
    hooks.context = &customs;
    CHECK( view.show( writer.layout(), ui.skin(), hooks ).ok() );
    scratch = {}; // the layout need not outlive show
    CHECK( customs == 1 );
    CHECK( view.node_count() == 8 );
    // Every node has its widget, but a list's row: built for each row shown.
    CHECK( static_cast<Label *>( view.widget_of( 0 ) )->text() == "Title" );
    CHECK( static_cast<Button *>( view.widget_of( 1 ) )->text() == "Start" );
    CHECK( actor_cast<Table>( view.widget_of( 2 ) ) != nullptr );
    CHECK( static_cast<Label *>( view.widget_of( 3 ) )->text() == "Inside" );
    CHECK( actor_cast<List>( view.widget_of( 4 ) ) != nullptr );
    CHECK( view.widget_of( 5 ) == nullptr && view.widget_of( 6 ) == nullptr ); // a row's
    CHECK( static_cast<Label *>( view.widget_of( 7 ) )->text() == "dial" );
    CHECK( view.widget_of( 8 ) == nullptr );
    CHECK( view.selected() == LayoutView::none );

    ui.layout( painter );
    ui.paint( painter );
    CHECK( painter.strokes.empty() ); // nothing selected, nothing outlined
    auto &list = *actor_cast<List>( view.widget_of( 4 ) );
    CHECK( list.count() == LayoutView::list_rows && list.rows_built() > 0 );

    // A touch on the button selects it, and taps nothing.
    Told seen;
    view.set_on_select( told, &seen );
    const Rectangle start = view.bounds_of( 1 );
    CHECK( start.width > 0.0F && start.height > 0.0F );
    const Point on_start = middle( start );
    CHECK( view.node_at( on_start.x, on_start.y ) == 1 );
    CHECK( ui.pointer( PointerAction::down, on_start.x, on_start.y ) );
    CHECK( ui.pointer( PointerAction::up, on_start.x, on_start.y ) );
    CHECK( view.selected() == 1 && seen.times == 1 && seen.node == 1 );

    // Its outline, over everything.
    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.size() == 1 && same( painter.strokes.back(), start ) );

    // The deepest node: the label inside the table, not the table.
    const Point inside = middle( view.bounds_of( 3 ) );
    CHECK( view.node_at( inside.x, inside.y ) == 3 );
    // A row of the list is the list's: rows are no nodes.
    const Rectangle listed = view.bounds_of( 4 );
    CHECK( view.node_at( listed.x + 2.0F, listed.y + 2.0F ) == 4 );
    // Nothing there: none, and the selection goes.
    CHECK( view.node_at( 399.0F, 599.0F ) == LayoutView::none );
    CHECK( ui.pointer( PointerAction::down, 399.0F, 599.0F ) );
    CHECK( view.selected() == LayoutView::none && seen.times == 2 );
    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.empty() );

    // Selected from outside: the hook is not told.
    view.select( 7 );
    CHECK( view.selected() == 7 && seen.times == 2 );
    view.select( 99 );
    CHECK( view.selected() == LayoutView::none );

    // A layout that fails its check shows nothing.
    const LayoutNode bad[] = { { .inside = 1, .type = NodeType::label },
                               { .type = NodeType::label } };
    const LayoutCheck refused =
        view.show( Layout( "bad", LayoutKind::screen, bad, {} ), ui.skin() );
    CHECK( refused.problem == LayoutProblem::bad_text ||
           refused.problem == LayoutProblem::not_a_container );
    CHECK( view.node_count() == 0 && view.node_at( 10.0F, 10.0F ) == LayoutView::none );

    std::printf( "layout_view: all assertions passed\n" );
    return 0;
}
