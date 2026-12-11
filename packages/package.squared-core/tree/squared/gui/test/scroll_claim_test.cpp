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
        [[nodiscard]] bool keeps_drag() const noexcept override { return true; }
        int moves = 0;
        int cancels = 0;
};

/// One widget, 200 high: a pane in a pane needs a height of its own.
class Box final : public Widget
{
    public:
        explicit Box( std::unique_ptr<Widget> child )
            : child_( child.get() )
        {
            static_cast<void>( add_actor( std::move( child ) ) );
        }
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { 0.0F, 200.0F };
        }
        void layout( Painter &painter, const Skin &skin ) override
        {
            child_->set_bounds( 0.0F, 0.0F, width(), height() );
            child_->validate_layout( painter, skin );
        }

    private:
        Widget *child_;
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
        CHECK( scroll.height() == 800.0F && scroll.keeps_drag() );
        Button &sixth = *made[5];
        const Point at = middle( sixth );

        // A tap, as a finger makes it (it moves a little): one click, no scroll.
        CHECK( ui.pointer( PointerAction::down, at.x, at.y ) && sixth.pressed() );
        static_cast<void>( ui.pointer( PointerAction::move, at.x + 2.0F, at.y + 3.0F ) );
        CHECK( sixth.pressed() && scroll.scroll_y() == 0.0F );
        static_cast<void>( ui.pointer( PointerAction::up, at.x + 2.0F, at.y + 3.0F ) );
        CHECK( clicks[5] == 1 && !sixth.pressed() && scroll.scroll_y() == 0.0F );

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
        CHECK( !scroll.keeps_drag() );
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
        CHECK( inner_pane.height() == 200.0F && inner_pane.keeps_drag() );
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

    std::printf( "scroll_claim_test: all passed  sizeof(ScrollPane)=%zu\n", sizeof( ScrollPane ) );
    return 0;
}
