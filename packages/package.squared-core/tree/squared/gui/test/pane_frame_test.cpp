// The Ui's panes (7.7): a PaneFrame shown over the content, drawn with its
// window style's background inside which its table sits at the style's
// insets; a modal one dims what is beneath and takes every tap; a tap on the
// frame between its widgets stays there; closing one gives the focus back.
// And a pinch (12.6b): offered to the widget under it, then its parents; a
// closed pane's widget is told no more of it.

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "pane_frame_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );        \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; every fill is kept.
class Recording final : public Painter
{
    public:
        struct Fill
        {
                Rectangle where;
                sq::graphics::Color color;
        };
        std::vector<Fill> fills;

        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &rectangle, sq::graphics::Color color ) override
        {
            fills.push_back( { rectangle, color } );
        }
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

[[nodiscard]] bool near( float a, float b )
{
    return std::fabs( a - b ) < 0.001F;
}

[[nodiscard]] bool same( sq::graphics::Color a, sq::graphics::Color b )
{
    return near( a.red, b.red ) && near( a.green, b.green ) && near( a.blue, b.blue ) &&
           near( a.alpha, b.alpha );
}

constexpr sq::graphics::Color pane_colour{ .red = 0.2F, .green = 0.4F, .blue = 0.6F };
constexpr sq::graphics::Color dim{ .red = 0.0F, .green = 0.0F, .blue = 0.0F, .alpha = 0.5F };

/// A skin with a `pane` window style: a flat background, 10 units of insets.
[[nodiscard]] Skin pane_skin()
{
    Skin skin;
    WindowStyle style = skin.window_style( "default" );
    style.background = std::make_shared<ColorDrawable>( pane_colour );
    style.content_insets = Insets{ 10.0F, 10.0F, 10.0F, 10.0F };
    style.modal_overlay = dim;
    skin.add_window_style( "pane", style );
    return skin;
}

[[nodiscard]] bool filled( const Recording &painter, sq::graphics::Color color, Rectangle where )
{
    for( const Recording::Fill &fill : painter.fills ) {
        const bool at = near( fill.where.x, where.x ) && near( fill.where.y, where.y ) &&
                        near( fill.where.width, where.width ) &&
                        near( fill.where.height, where.height );
        if( at && same( fill.color, color ) ) {
            return true;
        }
    }
    return false;
}

/// A widget that takes a pinch, and how many of its parts it was told.
class Pinched final : public Widget
{
    public:
        Pinched()
        {
            // A label over all of it, which leaves the pinch to this.
            Actor &label = add_actor( std::make_unique<Label>( "pinch here" ) );
            label.set_bounds( 0.0F, 0.0F, 200.0F, 100.0F );
        }
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { 200.0F, 100.0F };
        }
        int told = 0;
        float x = 0.0F;
        bool pinch( const PinchEvent &event ) override
        {
            ++told;
            x = event.x;
            return true;
        }
};

} // namespace

int main()
{
    Ui ui( 720.0F, 1280.0F, pane_skin() );
    Recording painter;
    int screen_taps = 0;
    auto content = std::make_unique<LinearLayout>();
    auto &behind = static_cast<Button &>(
        content->add( std::make_unique<Button>( "Behind", [&screen_taps] { ++screen_taps; } ) ) );
    ui.set_content( std::move( content ) );

    // A pane: the style's background, the table inside its insets.
    auto made = std::make_unique<PaneFrame>( "pane" );
    made->content_table().add( std::make_unique<Label>( "Sure?" ) );
    made->content_table().row();
    int pane_taps = 0;
    made->content_table().add( std::make_unique<Button>( "Yes", [&pane_taps] { ++pane_taps; } ) );
    PaneFrame &pane = ui.show_pane( std::move( made ) );
    CHECK( ui.pane_count() == 1 && pane.style() == "pane" && !pane.modal() );
    ui.layout( painter );
    // No size given: its preferred one, the table's and the insets.
    const Size table = pane.content_table().preferred_size( painter, ui.skin() );
    CHECK( near( pane.width(), table.width + 20.0F ) );
    CHECK( near( pane.height(), table.height + 20.0F ) );
    const Size wanted = pane.preferred_size( painter, ui.skin() );
    CHECK( near( wanted.width, table.width + 20.0F ) );
    CHECK( near( wanted.height, table.height + 20.0F ) );
    pane.set_bounds( 100.0F, 600.0F, 400.0F, 200.0F );
    pane.invalidate_layout();
    ui.layout( painter );
    const Table &inside = pane.content_table();
    CHECK( near( inside.x(), 10.0F ) && near( inside.y(), 10.0F ) );
    CHECK( near( inside.width(), 380.0F ) && near( inside.height(), 180.0F ) );
    painter.fills.clear();
    ui.paint( painter );
    CHECK( filled( painter, pane_colour, { 100.0F, 600.0F, 400.0F, 200.0F } ) );
    CHECK( !filled( painter, dim, { 0.0F, 0.0F, 720.0F, 1280.0F } ) ); // not modal: no dim

    // A tap on the frame, between its widgets, stays in the pane.
    CHECK( ui.pointer( PointerAction::down, 105.0F, 795.0F ) );
    CHECK( ui.pointer( PointerAction::up, 105.0F, 795.0F ) );
    CHECK( screen_taps == 0 );
    // Not modal: a tap outside it reaches the screen.
    const float bx = behind.x() + behind.width() * 0.5F;
    const float by = behind.y() + behind.height() * 0.5F;
    CHECK( by < 600.0F ); // the button is above the pane
    static_cast<void>( ui.pointer( PointerAction::down, bx, by ) );
    static_cast<void>( ui.pointer( PointerAction::up, bx, by ) );
    CHECK( screen_taps == 1 );

    // Modal: the screen dims, and a tap outside goes nowhere.
    pane.set_modal( true );
    painter.fills.clear();
    ui.paint( painter );
    CHECK( filled( painter, dim, { 0.0F, 0.0F, 720.0F, 1280.0F } ) );
    CHECK( ui.pointer( PointerAction::down, bx, by ) );
    CHECK( ui.pointer( PointerAction::up, bx, by ) );
    CHECK( screen_taps == 1 );

    // A style the skin does not have is its default.
    PaneFrame plain( "nowhere" );
    CHECK( plain.minimum_size( painter, ui.skin() ).width >= 0.0F );
    CHECK( ui.skin().window_style( plain.style() ).background ==
           ui.skin().window_style( "default" ).background );

    // Closed: freed, and the screen takes taps again.
    ui.close_pane( pane );
    CHECK( ui.pane_count() == 0 );
    static_cast<void>( ui.pointer( PointerAction::down, bx, by ) );
    static_cast<void>( ui.pointer( PointerAction::up, bx, by ) );
    CHECK( screen_taps == 2 && pane_taps == 0 );

    // A pinch over a label in a pane: the label leaves it, its table takes
    // it, told where the middle is in its own units.
    auto pinchable = std::make_unique<PaneFrame>( "pane" );
    auto inner = std::make_unique<Pinched>();
    Pinched &taker = *inner;
    pinchable->content_table().add( std::move( inner ) );
    PaneFrame &zoomed = ui.show_pane( std::move( pinchable ) );
    zoomed.set_bounds( 100.0F, 300.0F, 400.0F, 200.0F );
    zoomed.invalidate_layout();
    ui.layout( painter );
    float tx = 0.0F;
    float ty = 0.0F;
    for( const Actor *at = static_cast<const Widget *>( &taker ); at != nullptr;
         at = at->parent() ) {
        tx += at->x();
        ty += at->y();
    }
    const float px = tx + 4.0F;
    const float py = ty + 4.0F;
    CHECK( ui.pinch( { PinchPhase::begin, 1.0F, px, py } ) );
    CHECK( taker.told == 1 && near( taker.x, 4.0F ) );
    CHECK( ui.pinch( { PinchPhase::change, 1.5F, px + 10.0F, py } ) );
    CHECK( taker.told == 2 && near( taker.x, 14.0F ) );
    // Closed mid-pinch: the rest goes nowhere.
    ui.close_pane( zoomed );
    CHECK( !ui.pinch( { PinchPhase::change, 2.0F, px, py } ) );
    CHECK( !ui.pinch( { PinchPhase::end, 2.0F, px, py } ) );
    // Over the screen's button, which leaves it, and its parents do too.
    CHECK( !ui.pinch( { PinchPhase::begin, 1.0F, bx, by } ) );
    CHECK( !ui.pinch( { PinchPhase::end, 1.0F, bx, by } ) );

    std::printf( "pane_frame_test: ok  sizeof(PaneFrame)=%zu\n", sizeof( PaneFrame ) );
    // A title bar (1.15.0) at the bottom, as every exit is: the title at its
    // start, an "x" at its end that tells its owner; the content above it.
    {
        Ui titled( 720.0F, 1280.0F, pane_skin() );
        titled.set_content( std::make_unique<LinearLayout>() );
        auto made_titled = std::make_unique<PaneFrame>( "pane" );
        made_titled->content_table().add( std::make_unique<Label>( "Frame 1" ) );
        made_titled->set_title( "Animation" );
        int closed = 0;
        made_titled->set_on_close(
            []( void *context ) noexcept { ++*static_cast<int *>( context ); }, &closed );
        CHECK( made_titled->has_title_bar() );
        PaneFrame &bar = titled.show_pane( std::move( made_titled ) );
        bar.set_bounds( 100.0F, 100.0F, 400.0F, 300.0F );
        bar.invalidate_layout();
        titled.layout( painter );
        const WindowStyle &style = titled.skin().window_style( "pane" );
        const Table &content = bar.content_table();
        CHECK( near( content.y(), 10.0F ) ); // the bar is not above it
        CHECK( content.y() + content.height() <= 300.0F - style.title_height + 0.5F ); // but below
        const Rectangle close = bar.close_button( titled.skin() );
        CHECK( close.width >= style.close_size && near( close.x + close.width, 400.0F ) );
        CHECK( near( close.y + close.height, 300.0F ) ); // in the bottom corner
        // A tap on the title stays in the pane; one on the "x" tells.
        const float title_y = 100.0F + 300.0F - ( style.title_height * 0.5F );
        CHECK( titled.pointer( PointerAction::down, 120.0F, title_y ) );
        CHECK( titled.pointer( PointerAction::up, 120.0F, title_y ) );
        CHECK( closed == 0 );
        const float cx = 100.0F + close.x + ( close.width * 0.5F );
        const float cy = 100.0F + close.y + ( close.height * 0.5F );
        CHECK( titled.pointer( PointerAction::down, cx, cy ) );
        CHECK( titled.pointer( PointerAction::up, cx, cy ) );
        CHECK( closed == 1 );
        // Down on it and up elsewhere: not told.
        CHECK( titled.pointer( PointerAction::down, cx, cy ) );
        CHECK( titled.pointer( PointerAction::up, 120.0F, title_y ) );
        CHECK( closed == 1 );
        // No title and no close: no bar.
        PaneFrame plain_frame( "pane" );
        CHECK( !plain_frame.has_title_bar() );
    }

    return 0;
}
