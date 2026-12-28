// CellView and paint_cells: a grid of character cells (a tui Screen's, a
// terminal's) shown at a font size; how many columns and rows fit; the
// backgrounds, glyphs, underlines and cursor painted; a pinch that scales it
// and tells the new size (docs/design/cell-view.md at the repository's root).

#include <stdio.h>

import sq.code;
import sq.dev;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.term;
import std;

using namespace sq;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "cell_view_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

/// A font whose cell is 0.5 by 1 of its size (10 by 20 at 20 pixels): every
/// glyph a 6 x 10 box.
class Glyphs final : public code::CodeGlyphs
{
    public:
        std::uint16_t pixels = 0;
        int looked_up = 0;
        bool prepare( std::uint16_t size ) override
        {
            pixels = size;
            return true;
        }
        [[nodiscard]] font::FontMetrics metrics() const noexcept override
        {
            return { .cell_width = static_cast<std::uint16_t>( pixels / 2 ),
                     .cell_height = pixels,
                     .ascender = 14,
                     .descender = -4,
                     .underline_position = 2,
                     .underline_thickness = 1 };
        }
        [[nodiscard]] std::optional<font::AtlasGlyph> glyph( char32_t,
                                                             font::GlyphStyle ) noexcept override
        {
            ++looked_up;
            return font::AtlasGlyph{
                .width = 6, .height = 10, .left = 1, .top = 12, .advance = 10
            };
        }
        [[nodiscard]] std::uint32_t generation() const noexcept override { return 0; }
        void upload() noexcept override { ++uploads; }
        [[nodiscard]] const graphics::Texture &texture() const noexcept override
        {
            return texture_;
        }
        int uploads = 0;

    private:
        graphics::Texture texture_;
};

/// What was painted: fills with their colours, glyphs with where.
class Recording final : public gui::Painter
{
    public:
        struct Fill
        {
                gui::Rectangle at;
                graphics::Color colour;
        };
        std::vector<Fill> fills;
        std::vector<gui::Rectangle> glyphs;
        [[nodiscard]] gui::Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const gui::Rectangle &at, graphics::Color colour ) override
        {
            fills.push_back( { at, colour } );
        }
        void stroke_rectangle( const gui::Rectangle &, graphics::Color, float ) override {}
        void draw_region( const graphics::TextureRegion &, const gui::Rectangle &at,
                          graphics::Color ) override
        {
            glyphs.push_back( at );
        }
        void draw_text( std::string_view, float, float, graphics::Color ) override {}
        void push_clip( const gui::Rectangle & ) override {}
        void pop_clip() override {}
};

/// Three columns, two rows: "ab " on a red cell at (1,0), " c_" underlined.
struct Grid
{
        std::array<term::Cell, 6> cells{};
        Grid()
        {
            for( term::Cell &c : cells ) {
                c.code = U' ';
            }
            cells[0].code = U'a';
            cells[1].code = U'b';
            cells[1].flags.default_background = false;
            cells[1].background = { 255, 0, 0 };
            cells[4].code = U'c';
            cells[5].code = U'_';
            cells[5].attributes.underline = true;
        }
        static std::span<const term::Cell> row( const void *self, std::uint16_t r )
        {
            const auto &g = *static_cast<const Grid *>( self );
            return std::span<const term::Cell>( g.cells ).subspan( std::size_t{ r } * 3, 3 );
        }
        [[nodiscard]] code::CellRows rows() const { return { 3, 2, this, &Grid::row }; }
};

} // namespace

int main()
{
    Glyphs glyphs;
    Recording painter;
    gui::Skin skin;
    gui::CodeStyle style;
    style.background = graphics::Color::from_rgba8( 0, 0, 0 );
    skin.add_code_style( "default", style );

    // 20 units at 2 pixels a unit: 40-pixel glyphs, a cell 10 by 20 units.
    code::CellView view;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 20.0F );
    view.set_bounds( 0.0F, 0.0F, 305.0F, 210.0F );
    view.validate_layout( painter, skin );
    CHECK( glyphs.pixels == 40 );
    CHECK( view.cell_width() == 10.0F && view.cell_height() == 20.0F );
    CHECK( view.columns_that_fit() == 30 && view.rows_that_fit() == 10 );

    // The grid: its glyphs put in the atlas in act, then painted.
    const Grid grid;
    view.set_rows( grid.rows() );
    view.act( 0.0 );
    CHECK( glyphs.looked_up == 4 && glyphs.uploads == 1 ); // a, b, c, _: not the blanks
    view.paint( painter, skin, 0.0F, 0.0F );
    // The ground, then b's red cell: one cell wide at column 1.
    CHECK( painter.fills.size() >= 2 );
    CHECK( painter.fills[1].at.x == 10.0F && painter.fills[1].at.width == 10.0F &&
           painter.fills[1].colour.red == 1.0F && painter.fills[1].colour.green == 0.0F );
    // Four glyphs, c in the second row at column 1.
    CHECK( painter.glyphs.size() == 4 );
    CHECK( painter.glyphs[2].x > 10.0F && painter.glyphs[2].x < 20.0F &&
           painter.glyphs[2].y >= 20.0F );
    // The underline under '_': a fill in the second row at column 2.
    bool underline = false;
    for( const auto &f : painter.fills ) {
        underline = underline || ( f.at.x == 20.0F && f.at.y > 20.0F && f.at.width == 10.0F &&
                                   f.at.height < 5.0F );
    }
    CHECK( underline );

    // A block cursor at (0,1): its cell in the caret colour.
    painter.fills.clear();
    view.set_cursor( { .shown = true, .column = 0, .row = 1 } );
    view.paint( painter, skin, 0.0F, 0.0F );
    bool cursor = false;
    for( const auto &f : painter.fills ) {
        cursor = cursor || ( f.at.x == 0.0F && f.at.y == 20.0F &&
                             f.colour.blue == style.caret.blue && f.colour.red == style.caret.red );
    }
    CHECK( cursor );

    // A frame allocates nothing once its glyphs are in the atlas: the view's
    // paint, and paint_cells with a selection that captures more than
    // std::function holds without the heap (sqterm's allocated 64 bytes a
    // frame that way; docs/plans/zii-and-warnings.md). The recording's own
    // vectors have room first, so only the painting is counted.
    painter.fills.clear();
    painter.glyphs.clear();
    painter.fills.reserve( 64 );
    painter.glyphs.reserve( 64 );
    sq::dev::frame_begin();
    view.paint( painter, skin, 0.0F, 0.0F );
    CHECK( sq::dev::frame_end().count == 0 );
    painter.fills.clear();
    painter.glyphs.clear();
    int selections = 0;
    const float left = 0.0F;
    const float top = 20.0F;
    const float width = 10.0F;
    const graphics::Color selected = graphics::Color::from_rgba8( 0, 0, 255 );
    const code::CellPlace place{ .cell_width = 10.0F, .cell_height = 20.0F, .scale = 2.0F };
    sq::dev::frame_begin();
    code::paint_cells( painter, glyphs, grid.rows(), place, {}, [&]() noexcept {
        ++selections;
        painter.fill_rectangle( { left, top, width, 20.0F }, selected );
    } );
    CHECK( sq::dev::frame_end().count == 0 );
    CHECK( selections == 1 );

    // A pinch: twice as big while the fingers move, from the same glyphs;
    // the font made at 40 units when they lift, and the app told.
    struct Told
    {
            float size = 0.0F;
    } told;
    view.set_on_zoom( []( void *t, float size ) noexcept { static_cast<Told *>( t )->size = size; },
                      &told );
    gui::PinchEvent pinch;
    pinch.phase = gui::PinchPhase::begin;
    CHECK( view.pinch( pinch ) );
    pinch.phase = gui::PinchPhase::change;
    pinch.scale = 2.0F;
    CHECK( view.pinch( pinch ) && view.zoom() == 2.0F && view.cell_width() == 20.0F );
    CHECK( glyphs.pixels == 40 );
    pinch.phase = gui::PinchPhase::end;
    CHECK( view.pinch( pinch ) );
    CHECK( told.size == 40.0F && view.font_size() == 40.0F && view.zoom() == 1.0F );
    view.validate_layout( painter, skin );
    CHECK( glyphs.pixels == 80 && view.cell_width() == 20.0F );
    CHECK( view.columns_that_fit() == 15 );
    // Never past the most.
    pinch.phase = gui::PinchPhase::begin;
    view.pinch( pinch );
    pinch.phase = gui::PinchPhase::change;
    pinch.scale = 10.0F;
    view.pinch( pinch );
    pinch.phase = gui::PinchPhase::end;
    view.pinch( pinch );
    CHECK( view.font_size() == code::CellView::most_font );

    // A drag: nothing without set_on_scroll; with it, whole rows as the
    // finger passes them (20 units a row at the 20-unit font), down
    // positive, and the rest kept for the next move.
    view.set_font_size( 20.0F );
    view.validate_layout( painter, skin );
    gui::PointerEvent drag;
    drag.action = gui::PointerAction::down;
    drag.y = 100.0F;
    CHECK( !view.pointer_event( drag ) && !view.keeps_drag( 0.0F, 30.0F ) );
    struct Scrolled
    {
            int rows = 0;
            int calls = 0;
    } scrolled;
    view.set_on_scroll(
        []( void *s, int rows ) noexcept {
            static_cast<Scrolled *>( s )->rows += rows;
            ++static_cast<Scrolled *>( s )->calls;
        },
        &scrolled );
    CHECK( view.keeps_drag( 2.0F, 30.0F ) && !view.keeps_drag( 30.0F, 2.0F ) );
    CHECK( view.pointer_event( drag ) );
    drag.action = gui::PointerAction::move;
    drag.y = 115.0F; // under a row: nothing yet
    CHECK( view.pointer_event( drag ) && scrolled.calls == 0 );
    drag.y = 165.0F; // 65 units: three rows, 5 kept
    view.pointer_event( drag );
    CHECK( scrolled.rows == 3 && scrolled.calls == 1 );
    drag.y = 180.0F; // 80 units in all: the fourth
    view.pointer_event( drag );
    CHECK( scrolled.rows == 4 );
    drag.y = 120.0F; // back up 60: three rows the other way
    view.pointer_event( drag );
    CHECK( scrolled.rows == 1 );
    drag.action = gui::PointerAction::up;
    CHECK( view.pointer_event( drag ) );
    drag.action = gui::PointerAction::move;
    drag.y = 400.0F; // lifted: no more
    CHECK( !view.pointer_event( drag ) && scrolled.rows == 1 );

    std::printf( "cell_view_test: all passed\n" );
    return 0;
}
