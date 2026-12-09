// The token skin: art drawn on the CPU (white shapes, smooth edges), and a
// skin filled from tokens: every default style, the named drawables, the
// measures; and a drawable tinted and layered.

#include <stdio.h>

import sq.gui;
import sq.graphics;
import std;

using namespace sq::gui;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "tokens_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

[[nodiscard]] bool same( sq::graphics::Color a, sq::graphics::Color b )
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

[[nodiscard]] std::uint8_t alpha( const TokenArt &art, int x, int y )
{
    return art.pixels[( static_cast<std::size_t>( ( y * art.width ) + x ) * 4U ) + 3U];
}

void art_is_white_shapes()
{
    const Tokens t = dark_tokens();
    const TokenArt art = make_token_art( t );
    CHECK( art.width > 0 && art.height > 0 );
    CHECK( art.pixels.size() == static_cast<std::size_t>( art.width * art.height ) * 4U );
    CHECK( art.corner == 10 );
    // The white square: solid.
    CHECK( alpha( art, art.white.x + 1, art.white.y + 1 ) == 255 );
    // The rounded fill: its corner pixel out, its middle in, an edge between.
    const TokenArt::Piece &f = art.round_fill;
    CHECK( alpha( art, f.x, f.y ) == 0 );
    CHECK( alpha( art, f.x + ( f.width / 2 ), f.y + ( f.height / 2 ) ) == 255 );
    CHECK( alpha( art, f.x + ( f.width / 2 ), f.y ) > 128 );
    // The outline: its edge in, its middle out.
    const TokenArt::Piece &l = art.round_line;
    CHECK( alpha( art, l.x + ( l.width / 2 ), l.y ) > 128 );
    CHECK( alpha( art, l.x + ( l.width / 2 ), l.y + ( l.height / 2 ) ) == 0 );
    // The circle: round, its corner out even where the square's is not.
    const TokenArt::Piece &c = art.circle_fill;
    CHECK( alpha( art, c.x + 2, c.y + 2 ) == 0 );
    CHECK( alpha( art, c.x + ( c.width / 2 ), c.y + ( c.height / 2 ) ) == 255 );
    // Every piece's colour is white: tinted when drawn.
    for( std::size_t i = 0; i < art.pixels.size(); i += 4 ) {
        if( art.pixels[i + 3] != 0 ) {
            CHECK( art.pixels[i] == 255 && art.pixels[i + 1] == 255 && art.pixels[i + 2] == 255 );
        }
    }
    // Pieces do not touch: a pixel apart.
    CHECK( art.round_line.x >= art.round_fill.x + art.round_fill.width + 1 );
}

/// The colours a drawable was drawn with.
class Recording final : public Painter
{
    public:
        std::vector<sq::graphics::Color> colours;
        [[nodiscard]] Size measure_text( std::string_view ) override { return {}; }
        void fill_rectangle( const Rectangle &, sq::graphics::Color c ) override
        {
            colours.push_back( c );
        }
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color c ) override
        {
            colours.push_back( c );
        }
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

void skin_from_tokens()
{
    Tokens t = dark_tokens();
    t.touch = 50.0F;
    const TokenArt art = make_token_art( t );
    const auto region = [&]( const TokenArt::Piece &p ) {
        return sq::graphics::TextureRegion( p.width, p.height );
    };
    const TokenRegions regions{ region( art.white ),       region( art.round_fill ),
                                region( art.round_line ),  region( art.circle_fill ),
                                region( art.circle_line ), art.corner };
    Skin skin;
    apply_tokens( skin, t, regions );
    CHECK( same( skin.accent, t.accent ) && skin.minimum_touch_size == 50.0F );
    const ButtonStyle &b = skin.button_style( "default" );
    CHECK( b.normal && b.pressed && b.disabled );
    CHECK( b.minimum_height == 50.0F && same( b.text, t.text ) );
    CHECK( same( skin.button_style( "accent" ).text, t.accent_text ) );
    CHECK( skin.text_field_style( "default" ).focused != nullptr );
    CHECK( skin.check_box_style( "default" ).checked != nullptr );
    CHECK( skin.slider_style( "default" ).knob != nullptr );
    CHECK( skin.window_style( "default" ).title_height == 50.0F );

    // The accent button's face is drawn in the accent: a white shape, tinted.
    Recording painter;
    skin.button_style( "accent" ).normal->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( !painter.colours.empty() );
    for( const sq::graphics::Color &c : painter.colours ) {
        CHECK( same( c, t.accent ) );
    }
    // A field: its inside, then its edge (layered), each its colour.
    painter.colours.clear();
    skin.text_field_style( "default" ).focused->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.front(), t.background ) &&
           same( painter.colours.back(), t.accent ) );
    // A drawer's tag, closed: see-through, so text under it shows; held, solid.
    painter.colours.clear();
    skin.drawer_style( "default" ).tag->draw( painter, { 0.0F, 0.0F, 21.0F, 60.0F } );
    CHECK( !painter.colours.empty() && painter.colours.back().alpha < 0.5F &&
           painter.colours.back().red == t.raised.red );
    painter.colours.clear();
    skin.drawer_style( "default" ).tag_pressed->draw( painter, { 0.0F, 0.0F, 21.0F, 60.0F } );
    CHECK( !painter.colours.empty() && painter.colours.back().alpha == 1.0F );
    // A tint given when drawn multiplies the drawable's own.
    painter.colours.clear();
    const TintedDrawable half(
        std::make_shared<ColorDrawable>( sq::graphics::Color::white() ),
        sq::graphics::Color{ .red = 1.0F, .green = 0.5F, .blue = 1.0F, .alpha = 1.0F } );
    half.draw( painter, { 0.0F, 0.0F, 1.0F, 1.0F },
               sq::graphics::Color{ .red = 0.5F, .green = 1.0F, .blue = 1.0F, .alpha = 1.0F } );
    CHECK( !painter.colours.empty() && painter.colours.back().red == 0.5F &&
           painter.colours.back().green == 0.5F );
}

} // namespace

void looks()
{
    // A look.json: the tokens it names, the rest the base's.
    std::string why;
    const auto read = parse_look(
        R"({"colors": {"accent": "#112233", "shade": "#00000080"}, "measures": {"radius": 0, "padding": 9.5}})",
        why );
    CHECK( read.has_value() );
    CHECK( read->accent.blue > 0.19F && read->accent.blue < 0.21F && read->accent.alpha == 1.0F );
    CHECK( read->shade.alpha > 0.49F && read->shade.alpha < 0.51F );
    CHECK( read->radius == 0.0F && read->padding == 9.5F &&
           read->text.red == dark_tokens().text.red );
    // What is not such a file says why.
    CHECK( !parse_look( "{", why ) && why == "not JSON" );
    CHECK( !parse_look( R"({"colors": {"text": "white"}})", why ) &&
           why.starts_with( "colors.text" ) );
    CHECK( !parse_look( R"({"measures": {"touch": -1}})", why ) &&
           why.starts_with( "measures.touch" ) );

    // Motif: square, grey, its text readable on every ground it is on.
    const Tokens motif = motif_tokens();
    CHECK( motif.radius == 0.0F );
    CHECK( contrast_ratio( motif.text, motif.surface ) >= minimum_contrast );
    CHECK( contrast_ratio( motif.text, motif.raised ) >= minimum_contrast );
    CHECK( contrast_ratio( motif.text, motif.background ) >= minimum_contrast );
    CHECK( contrast_ratio( motif.accent_text, motif.accent ) >= minimum_contrast );
    CHECK( contrast_ratio( motif.muted_text, motif.surface ) >= 3.0F );
    // Code's colours readable where code is drawn (the surface), in both looks.
    for( const Tokens &look : { motif, dark_tokens() } ) {
        for( const sq::graphics::Color c :
             { look.code_keyword, look.code_type, look.code_string, look.code_number,
               look.code_comment, look.code_preprocessor, look.code_function } ) {
            CHECK( contrast_ratio( c, look.surface ) >= minimum_contrast );
        }
    }
    // A look.json's code colours.
    const auto coded = parse_look( R"({"code": {"comment": "#808080"}})", why );
    CHECK( coded && coded->code_comment.red > 0.5F && coded->code_comment.red < 0.51F );
    CHECK( !parse_look( R"({"code": {"string": 3}})", why ) && why.starts_with( "code.string" ) );
}

int main()
{
    art_is_white_shapes();
    skin_from_tokens();
    looks();
    std::puts( "tokens: all assertions passed" );
    return 0;
}
