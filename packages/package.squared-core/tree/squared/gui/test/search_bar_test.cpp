// SearchBar: what is typed read as a Query once it changes, the app told; a
// cross and Back empty it; the quiet line says what was found or what is
// wrong, and is always one line, so nothing under it moves.

#include <stdio.h>

import sq.function;
import sq.gui;
import sq.text;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "search_bar_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );        \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

class Recording final : public Painter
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

struct Told
{
        int times = 0;
        std::vector<std::string_view> names{ "Tab width", "Zoom", "Wrap long lines" };
};

void changed( void *context, SearchBar &bar )
{
    auto &told = *static_cast<Told *>( context );
    ++told.times;
    std::size_t kept = 0;
    for( const std::string_view name : told.names ) {
        kept += bar.query().matches( name ) ? 1 : 0;
    }
    bar.set_found( kept );
}

} // namespace

int main()
{
    Told told;
    SearchBar bar;
    bar.set_on_change( sq::bind_front<&changed>( &told ) );
    CHECK( bar.query().empty() && bar.said() == SearchBar::default_hint );
    CHECK( !bar.read() && told.times == 0 ); // nothing typed: nothing told

    bar.field().set_text( "wrap" );
    CHECK( bar.read() && told.times == 1 && bar.said() == "1 found" );
    CHECK( !bar.read() && told.times == 1 ); // told once

    bar.field().set_text( "match '\"Z\" / \"T\"'" );
    CHECK( bar.read() && bar.query().kind() == sq::text::Query::Kind::pattern );
    CHECK( bar.said() == "2 found" );

    bar.field().set_text( "sqedit match nope" );
    CHECK( bar.read() && bar.said().starts_with( "pattern:1:1: no rule" ) );

    bar.field().set_text( "font" );
    CHECK( bar.read() && bar.said() == "nothing matches" );
    bar.set_scope( "in player/ and below" );
    CHECK( bar.said() == "nothing matches in player/ and below" );

    // The cross, as Back: empty, then nothing more to empty.
    CHECK( bar.clear_search() && bar.text().empty() && !bar.clear_search() );
    CHECK( bar.read() && bar.query().empty() && bar.said() == SearchBar::default_hint );

    // A leading widget (a screen's Back) goes before the field.
    auto back = std::make_unique<Button>( "Back" );
    Button *back_at = back.get();
    bar.set_leading( std::move( back ) );
    Recording painter;
    Skin skin;
    bar.set_bounds( 0.0F, 0.0F, 400.0F, bar.preferred_size( painter, skin ).height );
    bar.validate_layout( painter, skin );
    const float tall = bar.height();
    CHECK( back_at->x() < bar.field().x() );
    // The line under it keeps its height whatever it says.
    bar.field().set_text( "sqedit match '\"unclosed" );
    CHECK( bar.read() && bar.said() == "a quote is not closed" );
    CHECK( bar.preferred_size( painter, skin ).height == tall );
    std::puts( "search_bar_test: ok" );
    return 0;
}
