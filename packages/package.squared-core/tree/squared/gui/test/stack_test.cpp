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

    // Any other top layer still takes its whole box.
    Stack covered;
    covered.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    auto &under = static_cast<Box &>( covered.add( std::make_unique<Box>() ) );
    under.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    auto &over = static_cast<Box &>( covered.add( std::make_unique<Box>() ) );
    over.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
    CHECK( covered.hit( 50.0F, 50.0F ) == &over );

    std::printf( "stack_test: ok\n" );
    return 0;
}
