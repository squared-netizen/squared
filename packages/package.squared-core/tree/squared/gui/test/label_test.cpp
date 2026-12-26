// Label: one line, wrapped to its width, or ended with "…".

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "label_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Every character (not byte) 10 wide, every line 20 high; what it drew.
class Measuring final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            float characters = 0.0F;
            for( const char byte : text ) {
                characters += ( static_cast<unsigned char>( byte ) & 0xC0U ) == 0x80U ? 0.0F : 1.0F;
            }
            return { characters * 10.0F, 20.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float y, sq::graphics::Color ) override
        {
            drawn.emplace_back( text );
            last_y = y;
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
        std::vector<std::string> drawn;
        float last_y = 0.0F;
};

} // namespace

int main()
{
    Measuring painter;
    Skin skin;

    // One line: as wide as its text, nothing less needed, its height at any width.
    Label plain( "make a new workspace" );
    CHECK( plain.preferred_size( painter, skin ).width == 200.0F );
    CHECK( plain.minimum_size( painter, skin ).width == 0.0F );
    CHECK( plain.height_for_width( painter, skin, 50.0F ) == 20.0F );

    // Wrapped: 100 wide, three lines; one character the least.
    Label wrapped( "make a new workspace" );
    wrapped.set_overflow( TextOverflow::wrap );
    CHECK( wrapped.overflow() == TextOverflow::wrap );
    CHECK( wrapped.preferred_size( painter, skin ).width == 200.0F );
    CHECK( wrapped.height_for_width( painter, skin, 100.0F ) == 40.0F );
    CHECK( wrapped.height_for_width( painter, skin, 60.0F ) == 60.0F );
    CHECK( wrapped.minimum_size( painter, skin ).width == 10.0F );
    wrapped.set_bounds( 0.0F, 0.0F, 60.0F, 60.0F );
    wrapped.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == std::vector<std::string>{ "make a", "new", "workspace" } );
    CHECK( painter.last_y == 40.0F );

    // In a table 60 wide: its row is its wrapped height, in one layout.
    {
        Table table;
        table.set_padding( 0.0F );
        auto made = std::make_unique<Label>( "make a new workspace" );
        made->set_overflow( TextOverflow::wrap );
        Label &in =
            static_cast<Label &>( table.add( std::move( made ) ).fill_x().grow_x().widget() );
        table.set_bounds( 0.0F, 0.0F, 60.0F, 400.0F );
        table.validate_layout( painter, skin );
        CHECK( in.width() == 60.0F && in.height() == 60.0F );
    }

    // Two side by side, each preferring 200, in a table 120 wide: the columns
    // shrink toward their least, the room shared, and each row as tall as its
    // label is wrapped at its column's width. Nothing reaches past the table.
    {
        Table table;
        table.set_padding( 0.0F );
        std::array<Label *, 2> in{};
        for( Label *&label : in ) {
            auto made = std::make_unique<Label>( "make a new workspace" );
            made->set_overflow( TextOverflow::wrap );
            label = &static_cast<Label &>( table.add( std::move( made ) ).fill_x().widget() );
        }
        table.set_bounds( 0.0F, 0.0F, 120.0F, 400.0F );
        table.validate_layout( painter, skin );
        const float gap = in[1]->x() - in[0]->width();                     // the skin's spacing
        CHECK( table.minimum_size( painter, skin ).width == 20.0F + gap ); // a character each
        CHECK( in[0]->width() == in[1]->width() && in[0]->width() < 100.0F );
        CHECK( in[1]->x() + in[1]->width() == 120.0F );
        CHECK( in[0]->height() == 60.0F ); // "make a", "new", "workspace"
    }

    // Over a pane that grows (Home's output under its title): the pane's
    // content longer than the table, the pane gives the room back first, and
    // the title keeps its line (sqIDE squeezed it into the next one, zoomed,
    // while a build's output grew).
    {
        Table table;
        table.set_padding( 0.0F );
        Label &title = static_cast<Label &>(
            table.add( std::make_unique<Label>( "player" ) ).fill_x().grow_x().widget() );
        table.row();
        auto pane = std::make_unique<ScrollPane>();
        pane->set_content( std::make_unique<SelectableText>( "1\n2\n3\n4\n5\n6" ) ); // 120 high
        ScrollPane &in =
            static_cast<ScrollPane &>( table.add( std::move( pane ) ).fill().grow().widget() );
        table.set_bounds( 0.0F, 0.0F, 60.0F, 70.0F );
        table.validate_layout( painter, skin );
        const float gap = in.y() - title.height();
        CHECK( title.height() == 20.0F );
        CHECK( in.y() + in.height() == 70.0F && in.height() == 50.0F - gap );
    }

    // Ellipsis: whole characters off the end (a UTF-8 one whole) until "…" fits
    // (ellipsis_fit), drawn after the words that stay.
    Label cut( "café au lait" );
    cut.set_overflow( TextOverflow::ellipsis );
    CHECK( cut.minimum_size( painter, skin ).width == 10.0F );
    cut.set_bounds( 0.0F, 0.0F, 50.0F, 20.0F );
    painter.drawn.clear();
    cut.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == std::vector<std::string>{ "café", "…" } );
    cut.set_bounds( 0.0F, 0.0F, 40.0F, 20.0F );
    painter.drawn.clear();
    cut.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == std::vector<std::string>{ "caf", "…" } );
    cut.set_bounds( 0.0F, 0.0F, 200.0F, 20.0F ); // it fits: as it is
    painter.drawn.clear();
    cut.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == std::vector<std::string>{ "café au lait" } );

    // A cut by bytes for a list: never inside a character.
    static_assert( cut_text( "caf\xC3\xA9", 4 ) == "caf" );
    static_assert( cut_text( "caf\xC3\xA9", 5 ) == "caf\xC3\xA9" );
    static_assert( cut_text( "\xE2\x82\xAC", 2 ).empty() );
    CHECK( shortened( "caf\xC3\xA9 au lait", 4 ) == "caf..." );
    CHECK( shortened( "caf\xC3\xA9", 5 ) == "caf\xC3\xA9" );
    CHECK( shortened( "abcdef", 3, "\xE2\x80\xA6" ) == "abc\xE2\x80\xA6" );

    std::printf( "label_test: all passed  sizeof(Label)=%zu\n", sizeof( Label ) );
    return 0;
}
