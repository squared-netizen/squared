// Drawer: closed, only its tag shows and every other touch passes through; a
// tap or a pull on the tag opens it, its tag gone; a tap beside it or a swipe
// toward its edge closes it. Pinned: open beside the content. Taps move a
// little, as a finger does.

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "drawer_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; the words drawn are kept.
class Recording final : public Painter
{
    public:
        std::vector<std::string> texts;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float, sq::graphics::Color ) override
        {
            texts.emplace_back( text );
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

void tap( Ui &ui, float x, float y )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + 1.0F, y + 1.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + 1.0F, y + 1.0F ) );
}

void drag( Ui &ui, float x, float y, float dx )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + ( dx * 0.5F ), y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + dx, y ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + dx, y ) );
}

struct Spot
{
        float x;
        float y;
};

Spot centre( const Rectangle &r )
{
    return { r.x + ( r.width * 0.5F ), r.y + ( r.height * 0.5F ) };
}

std::vector<bool> changes;

} // namespace

int main()
{
    Recording painter;
    Ui ui( 400.0F, 800.0F );
    int behind = 0;
    int inside = 0;
    auto stack = std::make_unique<Stack>();
    stack->add( std::make_unique<Button>( "Behind", [&behind] { ++behind; } ) );
    auto made = std::make_unique<Drawer>( Drawer::Edge::left );
    Drawer &drawer = *made;
    auto panel = std::make_unique<Table>();
    panel->add( std::make_unique<Button>( "Inside", [&inside] { ++inside; } ) );
    drawer.set_content( std::move( panel ) );
    drawer.set_on_change( []( void *, Drawer &, bool open ) noexcept { changes.push_back( open ); },
                          nullptr );
    stack->add( std::move( made ) );
    ui.set_content( std::move( stack ) );
    ui.layout( painter );
    const auto settle = [&ui, &painter] {
        ui.update( 1.0 ); // the slide, done
        ui.layout( painter );
    };

    // Closed: a small tag at the left edge, touched at least the touch size;
    // no panel.
    const Rectangle tag = drawer.tag_bounds();
    const Rectangle touch = drawer.tag_touch_bounds();
    CHECK( tag.x == 0.0F && tag.width == 21.0F && tag.height == 60.0F );
    CHECK( touch.width >= ui.skin().minimum_touch_size &&
           touch.height >= ui.skin().minimum_touch_size );
    CHECK( drawer.panel_bounds().width == 0.0F && !drawer.is_open() );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::find( painter.texts, std::string( ">" ) ) != painter.texts.end() );

    // Every other touch passes through to what is beneath.
    tap( ui, 200.0F, 400.0F );
    CHECK( behind == 1 );

    // A tap on the tag opens it, and tells; its tag is gone.
    const Spot t = centre( touch );
    tap( ui, t.x, t.y );
    CHECK( drawer.is_open() && changes == std::vector<bool>{ true } );
    settle();
    CHECK( drawer.progress() == 1.0F && drawer.tag_bounds().width == 0.0F );
    const Rectangle panel_at = drawer.panel_bounds();
    CHECK( panel_at.x == 0.0F && panel_at.width > 0.0F && panel_at.width <= 400.0F * 0.85F + 0.5F );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::find( painter.texts, std::string( ">" ) ) == painter.texts.end() );

    // Its own widgets take their taps.
    const Rectangle button = root_bounds( *drawer.content()->child_at( 0 ) );
    const Spot b = centre( button );
    tap( ui, b.x, b.y );
    CHECK( inside == 1 );

    // A tap beside it closes it, and reaches nothing beneath.
    tap( ui, 395.0F, 400.0F );
    CHECK( !drawer.is_open() && behind == 1 && changes.back() == false );
    settle();
    CHECK( drawer.progress() == 0.0F && drawer.tag_bounds().width > 0.0F );

    // A pull on the tag opens it too.
    drag( ui, t.x, t.y, 60.0F );
    CHECK( drawer.is_open() );
    settle();

    // A swipe toward its edge on its own background closes it.
    drag( ui, panel_at.x + panel_at.width - 10.0F, 780.0F, -80.0F );
    CHECK( !drawer.is_open() );
    settle();

    // Pinned: open beside the content at once, no tag; beside it, the content
    // takes taps; close() does nothing.
    drawer.set_pinned( true );
    ui.layout( painter );
    CHECK( drawer.is_open() && drawer.progress() == 1.0F && drawer.tag_bounds().width == 0.0F );
    tap( ui, 395.0F, 400.0F );
    CHECK( behind == 2 );
    drawer.close();
    CHECK( drawer.is_open() );
    drawer.set_pinned( false );
    drawer.close();
    settle();
    CHECK( !drawer.is_open() && drawer.progress() == 0.0F );

    // Pinned from a width class: beside the work when the window is that
    // wide, back behind its tag, closed, when it is not.
    drawer.set_pin_from( WidthClass::expanded );
    ui.set_layout_class( { WidthClass::medium, HeightClass::medium } );
    ui.layout( painter );
    CHECK( !drawer.pinned() && !drawer.is_open() && drawer.tag_bounds().width > 0.0F );
    ui.set_layout_class( { WidthClass::expanded, HeightClass::medium } );
    ui.layout( painter );
    CHECK( drawer.pinned() && drawer.is_open() && drawer.progress() == 1.0F );
    ui.set_layout_class( { WidthClass::compact, HeightClass::medium } );
    ui.layout( painter );
    CHECK( !drawer.pinned() && !drawer.is_open() && drawer.progress() == 0.0F &&
           drawer.tag_bounds().width > 0.0F );
    drawer.set_pin_from( std::nullopt );

    // Motion reduced: it opens and closes at once, not over a slide.
    ui.skin().reduce_motion = true;
    ui.content()->invalidate_tree(); // as the Stage does
    ui.layout( painter );
    drawer.open();
    ui.update( 0.001 ); // a frame, not a second
    CHECK( drawer.is_open() && drawer.progress() == 1.0F );
    drawer.close();
    ui.update( 0.001 );
    CHECK( !drawer.is_open() && drawer.progress() == 0.0F );
    ui.skin().reduce_motion = false;
    ui.content()->invalidate_tree(); // as the Stage does
    ui.layout( painter );
    drawer.open();
    ui.update( 0.001 );
    CHECK( drawer.progress() > 0.0F && drawer.progress() < 1.0F ); // sliding again
    drawer.close();
    settle();

    // On the right edge: the tag there, its arrow pointing in.
    Drawer right( Drawer::Edge::right );
    right.set_size( 400.0F, 800.0F );
    right.layout( painter, ui.skin() );
    const Rectangle r = right.tag_bounds();
    CHECK( r.x + r.width == 400.0F &&
           right.tag_touch_bounds().x + right.tag_touch_bounds().width == 400.0F );
    right.set_tag_position( 0.0F );
    CHECK( right.tag_bounds().y == 0.0F );

    std::printf( "drawer_test: all passed  sizeof(Drawer)=%zu\n", sizeof( Drawer ) );
    return 0;
}
