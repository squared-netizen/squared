// Card: a title over quieter lines, wrapped to its width, tapped as a whole;
// a picture at its left.

#include <stdio.h>

import sq.app;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "card_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Every character 10 wide, every line 20 high.
class Measuring final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { static_cast<float>( text.size() ) * 10.0F, 20.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override { ++drawn; }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
        int drawn = 0;
};

/// Where it was drawn.
class Square final : public Drawable
{
    public:
        [[nodiscard]] Size minimum_size() const noexcept override { return {}; }
        [[nodiscard]] Insets content_insets() const noexcept override { return {}; }
        void draw( Painter &, const Rectangle &rectangle, sq::graphics::Color ) const override
        {
            at = rectangle;
        }
        mutable Rectangle at{};
};

PointerEvent at( PointerAction action, float x, float y )
{
    PointerEvent event;
    event.action = action;
    event.x = x;
    event.y = y;
    return event;
}

} // namespace

int main()
{
    Measuring painter;
    Skin skin;
    CardStyle style;
    style.padding = 10.0F;
    style.spacing = 4.0F;
    skin.add_card_style( "default", style );
    skin.minimum_touch_size = 48.0F;

    int taps = 0;
    Card card( "Kit", [&taps] { ++taps; } );
    card.set_lines( { "template.kit 0.2.0", "a kit" } );

    // Not laid out: each on one line. 18 characters, the widest: 180 + 20.
    const Size one = card.preferred_size( painter, skin );
    CHECK( one.width == 200.0F );
    CHECK( one.height == 10.0F + 20.0F + ( 4.0F + 20.0F ) * 2.0F + 10.0F );

    // 120 wide: "template.kit 0.2.0" wraps to two lines (100 inside). Its
    // preferred stays unwrapped; its height at a width is height_for_width.
    const float wrapped = card.height_for_width( painter, skin, 120.0F );
    CHECK( wrapped == one.height + 20.0F );
    CHECK( card.preferred_size( painter, skin ).height == one.height );
    card.set_bounds( 0.0F, 0.0F, 120.0F, wrapped );
    card.validate_layout( painter, skin );
    card.act( 0.0 );
    CHECK( card.layout_valid() ); // nothing left for the next frame

    // In a table 120 wide (no padding): its row is what it wraps to, in one
    // layout, and the table asks for that at 120.
    {
        Table table;
        table.set_padding( 0.0F );
        Card &in = static_cast<Card &>(
            table.add( std::make_unique<Card>( "Kit" ) ).fill_x().grow_x().widget() );
        in.set_lines( { "template.kit 0.2.0", "a kit" } );
        CHECK( table.height_for_width( painter, skin, 120.0F ) == wrapped );
        table.set_bounds( 0.0F, 0.0F, 120.0F, 400.0F );
        table.validate_layout( painter, skin );
        CHECK( in.width() == 120.0F && in.height() == wrapped );
    }

    // In a scroll pane 120 wide: as wide as the pane, wrapped, not 200 wide.
    {
        ScrollPane pane;
        Table &column = static_cast<Table &>( pane.set_content( std::make_unique<Table>() ) );
        column.set_padding( 0.0F );
        Card &in = static_cast<Card &>(
            column.add( std::make_unique<Card>( "Kit" ) ).fill_x().grow_x().widget() );
        in.set_lines( { "template.kit 0.2.0", "a kit" } );
        CHECK( pane.minimum_size( painter, skin ).width < 120.0F );
        pane.set_bounds( 0.0F, 0.0F, 120.0F, 50.0F );
        pane.validate_layout( painter, skin );
        CHECK( column.width() == 120.0F && in.width() == 120.0F && in.height() == wrapped );
        CHECK( column.height() == wrapped ); // taller than the pane: it scrolls
    }

    // Laid out again when its size changes; not when it moves or is given
    // the size it has. invalidate_tree reaches the widgets inside.
    {
        Table table;
        table.set_padding( 0.0F );
        Card &in = static_cast<Card &>(
            table.add( std::make_unique<Card>( "Kit" ) ).fill_x().grow_x().widget() );
        in.set_lines( { "template.kit 0.2.0", "a kit" } );
        table.set_bounds( 0.0F, 0.0F, 120.0F, 400.0F );
        table.validate_layout( painter, skin );
        CHECK( table.layout_valid() && in.layout_valid() );
        table.set_bounds( 30.0F, 40.0F, 120.0F, 400.0F );
        CHECK( table.layout_valid() );
        table.set_size( 200.0F, 400.0F );
        CHECK( !table.layout_valid() && in.layout_valid() );
        table.validate_layout( painter, skin );
        CHECK( in.width() == 200.0F && in.height() == one.height && in.layout_valid() );
        table.invalidate_tree();
        CHECK( !table.layout_valid() && !in.layout_valid() );
    }

    card.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == 4 ); // the title, two lines of the first, the second

    // A tap on it: once; one that leaves it: none; held, pressed.
    CHECK( card.pointer_event( at( PointerAction::down, 5.0F, 5.0F ) ) && card.pressed() );
    CHECK( card.pointer_event( at( PointerAction::up, 6.0F, 6.0F ) ) && taps == 1 );
    CHECK( !card.pressed() );
    CHECK( card.pointer_event( at( PointerAction::down, 5.0F, 5.0F ) ) );
    CHECK( !card.pointer_event( at( PointerAction::up, 500.0F, 6.0F ) ) && taps == 1 );

    // Enter and Space, while focused, as a tap; other keys not.
    CHECK( card.focusable() );
    CHECK( card.key_down( sq::app::Key::enter ) && taps == 2 );
    CHECK( card.key_down( sq::app::Key::space ) && taps == 3 );
    CHECK( !card.key_down( sq::app::Key::left ) && taps == 3 );

    // Too short for the touch size: it asks for that at least.
    Card empty;
    CHECK( empty.preferred_size( painter, skin ).height == 48.0F );

    // A picture: 48 across at its left (the touch size), the text beside it
    // (inset by it and the padding), the card as tall as the picture.
    {
        Card thing( "Jar" );
        thing.set_lines( { "glass" } );
        const auto square = std::make_shared<Square>();
        thing.set_picture( square );
        CHECK( thing.picture() != nullptr );
        const Size with = thing.preferred_size( painter, skin );
        CHECK( with.width == 10.0F + 48.0F + 10.0F + 50.0F + 10.0F );
        CHECK( with.height == std::max( 10.0F + 20.0F + 4.0F + 20.0F + 10.0F, 48.0F + 20.0F ) );
        thing.set_bounds( 0.0F, 0.0F, with.width, with.height );
        thing.validate_layout( painter, skin );
        thing.paint( painter, skin, 0.0F, 0.0F );
        CHECK( square->at.x == 10.0F && square->at.y == 10.0F && square->at.width == 48.0F &&
               square->at.height == 48.0F );
        // Its own size, and gone again.
        thing.set_picture( square, 32.0F );
        thing.paint( painter, skin, 0.0F, 0.0F );
        CHECK( square->at.width == 32.0F );
        thing.set_picture( nullptr );
        CHECK( thing.preferred_size( painter, skin ).width == 10.0F + 50.0F + 10.0F );
    }

    std::printf( "card_test: all passed  sizeof(Card)=%zu\n", sizeof( Card ) );
    return 0;
}
