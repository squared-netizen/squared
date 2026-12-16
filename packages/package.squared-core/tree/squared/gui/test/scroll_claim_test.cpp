// A drag that scrolls never taps: a finger that goes down on a button in a
// scroll pane and moves along it more than the slop scrolls the pane, and
// the button lets go unclicked (Widget::intercept_pointer,
// InputEvent::claim). A tap, a drag across, a widget that drags itself and a
// pane inside a pane keep what they had.

#include <stdio.h>

import sq.app;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "scroll_claim_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );      \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

class Quiet final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

/// A widget a finger drags itself (a pad): it keeps its drags, and counts.
class Pad final : public Widget
{
    public:
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { 100.0F, 100.0F };
        }
        bool pointer_event( const PointerEvent &event ) override
        {
            if( event.action == PointerAction::move ) {
                ++moves;
            } else if( event.action == PointerAction::cancel ) {
                ++cancels;
            }
            return true;
        }
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        int moves = 0;
        int cancels = 0;
};

/// One widget, as big as the box: 200 high unless told (a pane in a pane
/// needs a height of its own), or wide (what a pane scrolls across).
class Box final : public Widget
{
    public:
        explicit Box( std::unique_ptr<Widget> child, Size size = { 0.0F, 200.0F } )
            : child_( child.get() )
            , size_( size )
        {
            static_cast<void>( add_actor( std::move( child ) ) );
        }
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return size_;
        }
        void layout( Painter &painter, const Skin &skin ) override
        {
            child_->set_bounds( 0.0F, 0.0F, width(), height() );
            child_->validate_layout( painter, skin );
        }

    private:
        Widget *child_;
        Size size_;
};

/// The middle of `widget`, in the Ui's coordinates.
struct Point
{
        float x = 0.0F;
        float y = 0.0F;
};

Point middle( const Widget &widget )
{
    const Rectangle box = root_bounds( widget );
    return { box.x + ( box.width * 0.5F ), box.y + ( box.height * 0.5F ) };
}

/// A column of `count` buttons, each counting its clicks in `clicks`.
std::unique_ptr<Table> buttons( int count, std::vector<int> &clicks, std::vector<Button *> &made )
{
    auto column = std::make_unique<Table>();
    column->set_padding( 0.0F );
    clicks.assign( static_cast<std::size_t>( count ), 0 );
    for( int i = 0; i < count; ++i ) {
        const auto at = static_cast<std::size_t>( i );
        auto button = std::make_unique<Button>( "Item", [&clicks, at] { ++clicks[at]; } );
        made.push_back( button.get() );
        column->add( std::move( button ) ).fill_x().grow_x();
        column->row();
    }
    return column;
}

} // namespace

int main()
{
    Quiet painter;

    // A pane taller in content than it is: 40 buttons in 800.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> clicks;
        std::vector<Button *> made;
        auto pane = std::make_unique<ScrollPane>();
        ScrollPane &scroll = *pane;
        static_cast<void>( scroll.set_content( buttons( 40, clicks, made ) ) );
        ui.set_content( std::move( pane ) );
        ui.layout( painter );
        CHECK( scroll.height() == 800.0F && scroll.keeps_drag( 0.0F, -20.0F ) );
        Button &sixth = *made[5];
        const Point at = middle( sixth );

        // A tap, as a finger makes it (it moves a little): one click, no scroll.
        // Held while the finger is down (Ui::held), and not after.
        CHECK( !ui.held() );
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && sixth.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x + 2.0F, at.y + 3.0F ) );
        CHECK( sixth.pressed() && scroll.scroll_y() == 0.0F && ui.held() );
        static_cast<void>( ui.pointer( PointerAction::up, at.x + 2.0F, at.y + 3.0F ) );
        CHECK( clicks[5] == 1 && !sixth.pressed() && scroll.scroll_y() == 0.0F && !ui.held() );

        // A drag up from it: inside the slop, still the button's; past it,
        // the pane's, scrolled as far as the finger went from where it went
        // down, and the button let go. Lifted on another button: no click.
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && sixth.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - ScrollPane::drag_slop ) );
        CHECK( sixth.pressed() && scroll.scroll_y() == 0.0F );
        CHECK( ui.pointer( PointerAction::move, at.x, at.y - 20.0F ) );
        CHECK( !sixth.pressed() && scroll.scroll_y() == 20.0F );
        for( int step = 2; step <= 5; ++step ) {
            CHECK( ui.pointer( PointerAction::move, at.x,
                               at.y - ( 20.0F * static_cast<float>( step ) ) ) );
        }
        CHECK( scroll.scroll_y() == 100.0F );
        CHECK( ui.pointer( PointerAction::up, at.x, at.y - 100.0F ) );
        CHECK( std::ranges::all_of( made, []( const Button *b ) { return !b->pressed(); } ) );
        CHECK( std::accumulate( clicks.begin(), clicks.end(), 0 ) == 1 );

        // A drag that comes back and is lifted where it went down, over the
        // same button: scrolled there and back, and still no click.
        const Point again = middle( sixth );
        CHECK( ui.pointer( PointerAction::down, again.x, again.y ) && sixth.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, again.x, again.y + 30.0F ) );
        CHECK( !sixth.pressed() && scroll.scroll_y() == 70.0F );
        static_cast<void>( ui.pointer( PointerAction::move, again.x, again.y ) );
        CHECK( scroll.scroll_y() == 100.0F && middle( sixth ).y == again.y );
        static_cast<void>( ui.pointer( PointerAction::up, again.x, again.y ) );
        CHECK( clicks[5] == 1 && !sixth.pressed() );

        // A drag across goes on being the button's: no scroll; lifted on it,
        // it clicks, as a button does.
        CHECK( ui.pointer( PointerAction::down, again.x, again.y ) );
        static_cast<void>( ui.pointer( PointerAction::move, again.x + 40.0F, again.y + 6.0F ) );
        static_cast<void>( ui.pointer( PointerAction::move, again.x + 40.0F, again.y + 30.0F ) );
        CHECK( sixth.pressed() && scroll.scroll_y() == 100.0F );
        static_cast<void>( ui.pointer( PointerAction::up, again.x, again.y ) );
        CHECK( clicks[5] == 2 );

        // Two fingers: the one that went down last is watched, and drags;
        // the other is still a tap, lifted where its button went.
        Button &fifth = *made[4];
        const Point other = middle( fifth );
        CHECK( ui.pointer( PointerAction::down, again.x, again.y, 0, 1 ) && sixth.pressed() );
        CHECK( ui.pointer( PointerAction::down, other.x, other.y, 0, 2 ) && fifth.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, other.x, other.y - 50.0F, 0, 2 ) );
        CHECK( !fifth.pressed() && sixth.pressed() && scroll.scroll_y() == 150.0F );
        static_cast<void>( ui.pointer( PointerAction::up, other.x, other.y - 50.0F, 0, 2 ) );
        static_cast<void>(
            ui.pointer( PointerAction::up, middle( sixth ).x, middle( sixth ).y, 0, 1 ) );
        CHECK( clicks[5] == 3 && clicks[4] == 0 );
    }

    // Nothing to scroll (the content fits): a drag stays the button's.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> clicks;
        std::vector<Button *> made;
        auto pane = std::make_unique<ScrollPane>();
        ScrollPane &scroll = *pane;
        static_cast<void>( scroll.set_content( buttons( 2, clicks, made ) ) );
        ui.set_content( std::move( pane ) );
        ui.layout( painter );
        CHECK( !scroll.keeps_drag( 0.0F, 20.0F ) );
        const Point at = middle( *made[0] );
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y + 20.0F ) );
        CHECK( made[0]->pressed() && scroll.scroll_y() == 0.0F );
        static_cast<void>( ui.pointer( PointerAction::up, at.x, at.y ) );
        CHECK( clicks[0] == 1 );
    }

    // A widget that drags itself keeps its drags: the pane leaves them.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> clicks;
        std::vector<Button *> made;
        auto pane = std::make_unique<ScrollPane>();
        ScrollPane &scroll = *pane;
        auto column = buttons( 40, clicks, made );
        Pad &pad = static_cast<Pad &>( column->add( std::make_unique<Pad>() ).widget() );
        column->row();
        // The pad is last: scrolled to the end, it shows.
        static_cast<void>( scroll.set_content( std::move( column ) ) );
        ui.set_content( std::move( pane ) );
        ui.layout( painter );
        scroll.set_scroll_y( 1.0e9F );
        ui.layout( painter );
        const Point at = middle( pad );
        CHECK( at.y > 0.0F && at.y < 800.0F );
        const float scrolled = scroll.scroll_y();
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 60.0F ) );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 120.0F ) );
        static_cast<void>( ui.pointer( PointerAction::up, at.x, at.y - 120.0F ) );
        CHECK( pad.moves == 2 && pad.cancels == 0 && scroll.scroll_y() == scrolled );
    }

    // A pane in a pane, both scrolling: the inner one takes the drag.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> outer_clicks;
        std::vector<Button *> outer_made;
        std::vector<int> inner_clicks;
        std::vector<Button *> inner_made;
        auto outer = std::make_unique<ScrollPane>();
        ScrollPane &outer_pane = *outer;
        auto column = buttons( 30, outer_clicks, outer_made );
        auto inner = std::make_unique<ScrollPane>();
        ScrollPane &inner_pane = *inner;
        static_cast<void>( inner_pane.set_content( buttons( 30, inner_clicks, inner_made ) ) );
        column->add( std::make_unique<Box>( std::move( inner ) ) ).fill_x().grow_x();
        column->row();
        static_cast<void>( outer_pane.set_content( std::move( column ) ) );
        ui.set_content( std::move( outer ) );
        ui.layout( painter );
        outer_pane.set_scroll_y( 1.0e9F );
        ui.layout( painter );
        CHECK( inner_pane.height() == 200.0F && inner_pane.keeps_drag( 0.0F, -30.0F ) );
        const float outer_scrolled = outer_pane.scroll_y();
        Button &first = *inner_made[0];
        const Point at = middle( first );
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && first.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 30.0F ) );
        CHECK( !first.pressed() && inner_pane.scroll_y() == 30.0F );
        CHECK( outer_pane.scroll_y() == outer_scrolled );
        static_cast<void>( ui.pointer( PointerAction::up, at.x, at.y - 30.0F ) );
        CHECK( inner_clicks[0] == 0 );
    }

    // A pane in a pane, mid-drag: what the inner one cannot scroll, at its
    // end, the outer one scrolls; back the other way, the inner one first.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> outer_clicks;
        std::vector<Button *> outer_made;
        std::vector<int> inner_clicks;
        std::vector<Button *> inner_made;
        auto outer = std::make_unique<ScrollPane>();
        ScrollPane &outer_pane = *outer;
        auto column = buttons( 4, outer_clicks, outer_made );
        auto inner = std::make_unique<ScrollPane>();
        ScrollPane &inner_pane = *inner;
        // 6 buttons in 200: 88 to scroll, with 48-high buttons.
        Widget &inner_column = inner_pane.set_content( buttons( 6, inner_clicks, inner_made ) );
        column->add( std::make_unique<Box>( std::move( inner ) ) ).fill_x().grow_x();
        column->row();
        for( int i = 0; i < 30; ++i ) {
            column->add( std::make_unique<Pad>() ).fill_x().grow_x();
            column->row();
        }
        static_cast<void>( outer_pane.set_content( std::move( column ) ) );
        ui.set_content( std::move( outer ) );
        ui.layout( painter );
        Button &first = *inner_made[0];
        const Point at = middle( first );
        const float most = inner_column.height() - inner_pane.height();
        CHECK( most > 30.0F && most < 130.0F && at.y > 150.0F );
        CHECK( inner_pane.scroll_y() == 0.0F && outer_pane.scroll_y() == 0.0F );
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && first.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 30.0F ) );
        CHECK( !first.pressed() && inner_pane.scroll_y() == 30.0F &&
               outer_pane.scroll_y() == 0.0F );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 130.0F ) );
        CHECK( inner_pane.scroll_y() == most && outer_pane.scroll_y() == 130.0F - most );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 150.0F ) );
        CHECK( inner_pane.scroll_y() == most && outer_pane.scroll_y() == 150.0F - most );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 140.0F ) );
        CHECK( inner_pane.scroll_y() == most - 10.0F && outer_pane.scroll_y() == 150.0F - most );
        static_cast<void>( ui.pointer( PointerAction::up, at.x, at.y - 140.0F ) );
        CHECK( inner_clicks[0] == 0 );

        // From the start: the inner one at its top, dragged down, and the
        // outer one scrolls back. The button lets go all the same.
        inner_pane.set_scroll_y( 0.0F );
        ui.layout( painter );
        const Point top = middle( first );
        CHECK( top.y == at.y - ( 150.0F - most ) );
        CHECK( ui.pointer( PointerAction::down, top.x, top.y ) && first.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, top.x, top.y + 30.0F ) );
        CHECK( !first.pressed() && inner_pane.scroll_y() == 0.0F &&
               outer_pane.scroll_y() == 120.0F - most );
        static_cast<void>( ui.pointer( PointerAction::up, top.x, top.y + 30.0F ) );
        CHECK( inner_clicks[0] == 0 );
    }

    // A pane that scrolls across: a drag across scrolls it, a drag up or
    // down stays the button's, a tap taps.
    {
        Ui ui( 400.0F, 800.0F );
        int clicks = 0;
        auto pane = std::make_unique<ScrollPane>();
        ScrollPane &scroll = *pane;
        scroll.set_axes( ScrollAxes::horizontal );
        auto made = std::make_unique<Button>( "Wide", [&clicks] { ++clicks; } );
        Button &wide = *made;
        static_cast<void>( scroll.set_content(
            std::make_unique<Box>( std::move( made ), Size{ 1000.0F, 100.0F } ) ) );
        ui.set_content( std::move( pane ) );
        ui.layout( painter );
        CHECK( wide.width() == 1000.0F && wide.height() == 800.0F );
        CHECK( scroll.keeps_drag( -20.0F, 0.0F ) && !scroll.keeps_drag( 0.0F, -20.0F ) );
        CHECK( ui.pointer( PointerAction::down, 200.0F, 400.0F ) );
        static_cast<void>( ui.pointer( PointerAction::up, 200.0F, 400.0F ) );
        CHECK( clicks == 1 && scroll.scroll_x() == 0.0F );

        CHECK( ui.pointer( PointerAction::down, 200.0F, 400.0F ) );
        static_cast<void>( ui.pointer( PointerAction::move, 180.0F, 400.0F ) );
        CHECK( !wide.pressed() && scroll.scroll_x() == 20.0F && scroll.scroll_y() == 0.0F );
        static_cast<void>( ui.pointer( PointerAction::move, 100.0F, 400.0F ) );
        CHECK( scroll.scroll_x() == 100.0F );
        static_cast<void>( ui.pointer( PointerAction::up, 100.0F, 400.0F ) );
        CHECK( clicks == 1 );

        CHECK( ui.pointer( PointerAction::down, 200.0F, 400.0F ) );
        static_cast<void>( ui.pointer( PointerAction::move, 200.0F, 430.0F ) );
        CHECK( wide.pressed() && scroll.scroll_x() == 100.0F );
        static_cast<void>( ui.pointer( PointerAction::up, 200.0F, 430.0F ) );
        CHECK( clicks == 2 );
    }

    // A pane across in a pane up and down: each takes the drags its way.
    {
        Ui ui( 400.0F, 800.0F );
        std::vector<int> outer_clicks;
        std::vector<Button *> outer_made;
        int clicks = 0;
        auto outer = std::make_unique<ScrollPane>();
        ScrollPane &outer_pane = *outer;
        auto inner = std::make_unique<ScrollPane>();
        ScrollPane &inner_pane = *inner;
        inner_pane.set_axes( ScrollAxes::horizontal );
        auto made = std::make_unique<Button>( "Wide", [&clicks] { ++clicks; } );
        Button &wide = *made;
        static_cast<void>( inner_pane.set_content(
            std::make_unique<Box>( std::move( made ), Size{ 1000.0F, 100.0F } ) ) );
        auto column = std::make_unique<Table>();
        column->set_padding( 0.0F );
        column->add( std::make_unique<Box>( std::move( inner ) ) ).fill_x().grow_x();
        column->row();
        column->add( buttons( 30, outer_clicks, outer_made ) ).fill_x().grow_x();
        static_cast<void>( outer_pane.set_content( std::move( column ) ) );
        ui.set_content( std::move( outer ) );
        ui.layout( painter );
        // The button is wider than the Ui: a finger at its middle's height.
        const Point at{ 200.0F, middle( wide ).y };
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && wide.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x, at.y - 30.0F ) );
        CHECK( !wide.pressed() && outer_pane.scroll_y() == 30.0F && inner_pane.scroll_x() == 0.0F );
        static_cast<void>( ui.pointer( PointerAction::up, at.x, at.y - 30.0F ) );

        const Point now{ 200.0F, middle( wide ).y };
        CHECK( now.y == at.y - 30.0F );
        CHECK( ui.pointer( PointerAction::down, now.x, now.y ) && wide.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, now.x - 40.0F, now.y ) );
        CHECK( !wide.pressed() && inner_pane.scroll_x() == 40.0F &&
               outer_pane.scroll_y() == 30.0F );
        static_cast<void>( ui.pointer( PointerAction::up, now.x - 40.0F, now.y ) );
        CHECK( clicks == 0 );
    }

    std::printf( "scroll_claim_test: all passed  sizeof(ScrollPane)=%zu\n", sizeof( ScrollPane ) );
    return 0;
}
