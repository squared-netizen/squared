// LayoutClass: Android's window size classes in dp; a Ui hands its classes to
// every widget in its tree; a change lays the content out again.

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "layout_class_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );      \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

} // namespace

int main()
{
    // The breakpoints: 600 and 840 across, 480 and 900 down.
    static_assert( layout_class_for( 599.0F, 479.0F ).width == WidthClass::compact );
    static_assert( layout_class_for( 600.0F, 480.0F ).width == WidthClass::medium );
    static_assert( layout_class_for( 839.9F, 899.0F ).width == WidthClass::medium );
    static_assert( layout_class_for( 840.0F, 900.0F ).width == WidthClass::expanded );
    static_assert( layout_class_for( 599.0F, 479.0F ).height == HeightClass::compact );
    static_assert( layout_class_for( 600.0F, 480.0F ).height == HeightClass::medium );
    static_assert( layout_class_for( 840.0F, 900.0F ).height == HeightClass::expanded );
    // A phone upright, on its side; a tablet.
    static_assert( layout_class_for( 411.0F, 891.0F ) ==
                   LayoutClass{ WidthClass::compact, HeightClass::medium } );
    static_assert( layout_class_for( 891.0F, 411.0F ) ==
                   LayoutClass{ WidthClass::expanded, HeightClass::compact } );
    static_assert( layout_class_for( 1280.0F, 800.0F ) ==
                   LayoutClass{ WidthClass::expanded, HeightClass::medium } );
    CHECK( width_class_name( WidthClass::medium ) == "medium" );

    // A widget outside any Ui reads the default; inside, its Ui's.
    Label alone( "alone" );
    CHECK( layout_class_of( alone ) == LayoutClass{} );
    Ui ui( 400.0F, 800.0F );
    auto content = std::make_unique<LinearLayout>();
    Label &label = static_cast<Label &>( content->add( std::make_unique<Label>( "in" ) ) );
    Widget &root = ui.set_content( std::move( content ) );
    CHECK( layout_class_of( label ) == LayoutClass{} );
    struct Measure final : Painter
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
    } painter;
    ui.layout( painter );
    CHECK( root.layout_valid() );
    const LayoutClass wide{ WidthClass::expanded, HeightClass::medium };
    ui.set_layout_class( wide );
    CHECK( ui.layout_class() == wide && layout_class_of( label ) == wide );
    // A change lays the content out again: the same widgets.
    CHECK( !root.layout_valid() );
    ui.layout( painter );
    ui.set_layout_class( wide ); // the same again: nothing to do
    CHECK( root.layout_valid() );

    std::printf( "layout_class_test: all passed\n" );
    return 0;
}
