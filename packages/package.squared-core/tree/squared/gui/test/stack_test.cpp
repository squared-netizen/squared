// Stack: a touch goes to the top layer's widget under it, and where a
// table layer has none, through to the layer below (a HUD table over a
// game's map leaves the map its taps).

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "stack_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

class Box final : public Widget
{
    public:
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { width(), height() };
        }
        void paint( Painter &, const Skin &, float, float ) const override {}
};

} // namespace

int main()
{
    Stack stack;
    stack.set_bounds( 0.0F, 0.0F, 200.0F, 100.0F );
    auto &map = static_cast<Box &>( stack.add( std::make_unique<Box>() ) );
    map.set_bounds( 0.0F, 0.0F, 200.0F, 100.0F );
    auto table = std::make_unique<Table>();
    Table &hud = *table;
    hud.add( std::make_unique<Box>() );
    stack.add( std::move( table ) );
    hud.set_bounds( 0.0F, 0.0F, 200.0F, 100.0F );
    Actor *part = hud.child_at( 0 );
    CHECK( part != nullptr );
    part->set_bounds( 150.0F, 0.0F, 50.0F, 30.0F ); // top right

    // On the HUD part: the part.
    CHECK( stack.hit( 170.0F, 10.0F ) == part );
    // Beside it, in the table's empty space: the map under it.
    CHECK( stack.hit( 20.0F, 60.0F ) == &map );

    // A table inside the layer (a group of keys in one cell): its parts
    // take their taps, and its empty space is the layer's, so the map's.
    {
        auto inner_table = std::make_unique<Table>();
        Table &inner = *inner_table;
        inner.add( std::make_unique<Box>() );
        hud.add( std::move( inner_table ) );
        inner.set_bounds( 0.0F, 40.0F, 100.0F, 60.0F );
        Actor *key = inner.child_at( 0 );
        CHECK( key != nullptr );
        key->set_bounds( 0.0F, 30.0F, 30.0F, 30.0F ); // the inner table's bottom left
        CHECK( stack.hit( 10.0F, 80.0F ) == key );
        CHECK( stack.hit( 60.0F, 50.0F ) == &map );
        CHECK( stack.hit( 170.0F, 10.0F ) == part );
    }

    // A table inside a widget of the layer (a panel's own lines) is that
    // widget's: a tap on its empty space is the widget's, not the map's.
    {
        class Panel final : public Widget
        {
            public:
                Panel() { lines = &static_cast<Table &>( add_actor( std::make_unique<Table>() ) ); }
                [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
                {
                    return { width(), height() };
                }
                void paint( Painter &, const Skin &, float, float ) const override {}
                Table *lines = nullptr;
        };
        auto panel_widget = std::make_unique<Panel>();
        Panel &panel = *panel_widget;
        hud.add( std::move( panel_widget ) );
        panel.set_bounds( 150.0F, 60.0F, 50.0F, 40.0F );
        panel.lines->set_bounds( 0.0F, 0.0F, 50.0F, 40.0F );
        CHECK( stack.hit( 170.0F, 80.0F ) == panel.lines );
    }

    // Any other top layer still takes its whole box.
    Stack covered;
    covered.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    auto &under = static_cast<Box &>( covered.add( std::make_unique<Box>() ) );
    under.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    auto &over = static_cast<Box &>( covered.add( std::make_unique<Box>() ) );
    over.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    CHECK( covered.hit( 50.0F, 50.0F ) == &over );

    // A mirrored table: its first column on the right, and so are the
    // tables inside it (a left-handed HUD).
    {
        struct Flat final : Painter
        {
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
        Flat painter;
        const Skin skin;
        Table row;
        row.set_bounds( 0.0F, 0.0F, 300.0F, 50.0F );
        auto &first = static_cast<Box &>( row.add( std::make_unique<Box>() ).widget() );
        first.set_size( 40.0F, 20.0F );
        row.add( std::make_unique<Box>() ).grow_x();
        auto inner = std::make_unique<Table>();
        Table &nested = *inner;
        auto &deep = static_cast<Box &>( nested.add( std::make_unique<Box>() ).widget() );
        deep.set_size( 10.0F, 10.0F );
        row.add( std::move( inner ) );
        row.validate_layout( painter, skin );
        const float left = first.x();
        CHECK( !row.mirrored() && left < 150.0F );
        row.set_mirrored( true );
        row.validate_layout( painter, skin );
        CHECK( first.x() > 150.0F );
        CHECK( nested.mirrored() );
    }

    // A cast finds the type asked for, not any widget: until 1.72.0 Button
    // and Stack only inherited Widget's interface, so a Table was a Button
    // (sqgame's player_test read past its end). One with no interface of its
    // own does not compile.
    {
        static_assert( PublishesInterface<Button> && PublishesInterface<Stack> );
        static_assert( !PublishesInterface<Label> );
        Table table;
        Button button( "Go" );
        CheckBox box;
        Stack stack;
        CHECK( actor_cast<Button>( static_cast<Actor *>( &table ) ) == nullptr );
        CHECK( actor_cast<Stack>( static_cast<Actor *>( &table ) ) == nullptr );
        CHECK( actor_cast<Button>( static_cast<Actor *>( &button ) ) == &button );
        CHECK( actor_cast<Button>( static_cast<Actor *>( &box ) ) == &box );
        CHECK( actor_cast<Stack>( static_cast<Actor *>( &stack ) ) == &stack );
        CHECK( actor_cast<Widget>( static_cast<Actor *>( &stack ) ) == &stack );
    }

    std::printf( "stack_test: ok\n" );
    return 0;
}
