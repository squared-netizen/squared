// Flow: widgets in a row that wraps to the next (or a column that wraps),
// each at its preferred size.

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "flow_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// A widget of a fixed preferred size.
class Box final : public Widget
{
    public:
        explicit Box( Size size ) noexcept
            : size_( size )
        {}
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return size_;
        }

    private:
        Size size_;
};

class Quiet final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view ) override { return {}; }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

} // namespace

int main()
{
    Quiet painter;
    const Skin skin;

    // Five 100 by 40 boxes, 4 apart: on one line it asks for 516 by 40.
    Flow flow;
    std::vector<Widget *> boxes;
    for( int i = 0; i < 5; ++i ) {
        boxes.push_back( flow.add( std::make_unique<Box>( Size{ 100.0F, 40.0F } ) ) );
    }
    CHECK( flow.add( nullptr ) == nullptr );
    const Size wanted = flow.preferred_size( painter, skin );
    CHECK( wanted.width == 516.0F && wanted.height == 40.0F );
    CHECK( flow.minimum_size( painter, skin ).width == 100.0F );

    // 250 wide: two to a line, three lines.
    flow.set_bounds( 0.0F, 0.0F, 250.0F, 200.0F );
    flow.validate_layout( painter, skin );
    CHECK( flow.lines() == 3 );
    CHECK( boxes.at( 0 )->x() == 0.0F && boxes.at( 1 )->x() == 104.0F &&
           boxes.at( 1 )->y() == 0.0F );
    CHECK( boxes.at( 2 )->x() == 0.0F && boxes.at( 2 )->y() == 44.0F );
    CHECK( boxes.at( 4 )->y() == 88.0F );

    // Laid out, it asks for its three lines: 128 high, still 516 along.
    const Size wrapped = flow.preferred_size( painter, skin );
    CHECK( wrapped.width == 516.0F && wrapped.height == 128.0F );
    CHECK( flow.minimum_size( painter, skin ).height == 128.0F );
    // It asked for one line, it made three: laid out again next frame, once.
    flow.act( 0.0 );
    CHECK( !flow.layout_valid() );
    flow.validate_layout( painter, skin );
    flow.act( 0.0 );
    CHECK( flow.layout_valid() );

    // Wide enough: one line.
    flow.set_size( 600.0F, 200.0F );
    flow.invalidate_layout();
    flow.validate_layout( painter, skin );
    CHECK( flow.lines() == 1 && boxes.at( 4 )->x() == 416.0F );

    // A column, 100 high: two to a column, wrapping to the right.
    flow.set_direction( Flow::Direction::column );
    flow.set_size( 400.0F, 100.0F );
    flow.validate_layout( painter, skin );
    CHECK( flow.lines() == 3 && boxes.at( 1 )->y() == 44.0F && boxes.at( 2 )->x() == 104.0F );
    const Size column = flow.preferred_size( painter, skin );
    CHECK( column.width == 308.0F && column.height == 216.0F );

    // Narrower than one widget: each alone on its line, never an empty one.
    flow.set_direction( Flow::Direction::row );
    flow.set_spacing( 0.0F );
    flow.set_size( 50.0F, 400.0F );
    flow.validate_layout( painter, skin );
    CHECK( flow.lines() == 5 && boxes.at( 0 )->y() == 0.0F && boxes.at( 1 )->y() == 40.0F );

    std::printf( "flow_test: all passed  sizeof(Flow)=%zu\n", sizeof( Flow ) );
    return 0;
}
