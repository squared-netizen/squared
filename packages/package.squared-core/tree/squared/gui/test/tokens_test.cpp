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
    CHECK( art.bevel_top.x >= art.circle_line.x + art.circle_line.width + 1 );
    CHECK( art.bevel_bottom.x >= art.bevel_top.x + art.bevel_top.width + 1 );

    // A bevel's two sides (1.68.0): the top's top and left edges, the
    // bottom's bottom and right, meeting on the diagonal; their middles empty.
    const TokenArt motif = make_token_art( motif_light_tokens() );
    CHECK( motif.bevel == 2 && motif.bevel_top.width == 6 && motif.bevel_top.height == 6 );
    const TokenArt::Piece &top = motif.bevel_top;
    const TokenArt::Piece &bottom = motif.bevel_bottom;
    CHECK( alpha( motif, top.x, top.y ) == 255 );               // top left: lit
    CHECK( alpha( motif, top.x + 1, top.y + 3 ) == 255 );       // the left edge
    CHECK( alpha( motif, top.x + 3, top.y + 1 ) == 255 );       // the top edge
    CHECK( alpha( motif, top.x + 5, top.y + 5 ) == 0 );         // bottom right: the other side's
    CHECK( alpha( motif, top.x + 2, top.y + 2 ) == 0 );         // the middle: empty
    CHECK( alpha( motif, bottom.x + 5, bottom.y + 5 ) == 255 ); // bottom right: lit
    CHECK( alpha( motif, bottom.x + 4, bottom.y + 2 ) == 255 ); // the right edge
    CHECK( alpha( motif, bottom.x, bottom.y ) == 0 );           // top left: the other side's
    CHECK( alpha( motif, bottom.x + 3, bottom.y + 3 ) == 0 );   // the middle: empty
    // Each edge pixel is one side's or the other's, never both.
    for( int y = 0; y < top.height; ++y ) {
        for( int x = 0; x < top.width; ++x ) {
            const int lit = ( alpha( motif, top.x + x, top.y + y ) == 255 ? 1 : 0 ) +
                            ( alpha( motif, bottom.x + x, bottom.y + y ) == 255 ? 1 : 0 );
            const bool edge = x < 2 || y < 2 || x >= 4 || y >= 4;
            CHECK( lit == ( edge ? 1 : 0 ) );
        }
    }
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
    const TokenRegions regions{
        region( art.white ),       region( art.round_fill ),   region( art.round_line ),
        region( art.circle_fill ), region( art.circle_line ),  art.corner,
        region( art.bevel_top ),   region( art.bevel_bottom ), art.bevel
    };
    Skin skin;
    apply_tokens( skin, t, regions );
    CHECK( same( skin.accent, t.accent ) && skin.minimum_touch_size == 50.0F );
    const ButtonStyle &b = skin.button_style( "default" );
    CHECK( b.normal && b.pressed && b.disabled );
    CHECK( b.minimum_height == 50.0F && same( b.text, t.text ) );
    CHECK( same( skin.button_style( "accent" ).text, t.accent_text ) );
    // Words that warn, in the look's own danger and warning colours.
    CHECK( skin.label_style( "danger" ).text &&
           same( *skin.label_style( "danger" ).text, t.danger ) );
    CHECK( skin.label_style( "warning" ).text &&
           same( *skin.label_style( "warning" ).text, t.warning ) );
    CHECK( skin.text_field_style( "default" ).focused != nullptr );
    CHECK( skin.check_box_style( "default" ).checked != nullptr );
    CHECK( skin.slider_style( "default" ).knob != nullptr );
    CHECK( skin.window_style( "default" ).title_height == 50.0F );
    // A tooltip's words are in the look's text, so its ground is the look's
    // surface: Motif's black words were on the default skin's near black.
    {
        Recording tooltip;
        skin.panel_style( "tooltip" ).background->draw( tooltip, { 0.0F, 0.0F, 100.0F, 50.0F } );
        CHECK( !tooltip.colours.empty() && same( tooltip.colours.front(), t.surface ) );
    }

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
    // Flat (no bevel): a button's face is one colour, as before 1.68.0.
    painter.colours.clear();
    skin.button_style( "default" ).normal->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    for( const sq::graphics::Color &c : painter.colours ) {
        CHECK( same( c, t.raised ) );
    }

    // Bevelled (Motif): a control raised, its face then its lit top and left
    // then its shaded bottom and right; held, and a field, sunken, the other way.
    const Tokens m = motif_light_tokens();
    const TokenArt motif_art = make_token_art( m );
    const TokenRegions motif_regions{ region( motif_art.white ),
                                      region( motif_art.round_fill ),
                                      region( motif_art.round_line ),
                                      region( motif_art.circle_fill ),
                                      region( motif_art.circle_line ),
                                      motif_art.corner,
                                      region( motif_art.bevel_top ),
                                      region( motif_art.bevel_bottom ),
                                      motif_art.bevel };
    Skin motif;
    apply_tokens( motif, m, motif_regions );
    const auto has = [&]( sq::graphics::Color wanted ) {
        return std::ranges::any_of( painter.colours,
                                    [&]( sq::graphics::Color c ) { return same( c, wanted ); } );
    };
    painter.colours.clear();
    motif.button_style( "default" ).normal->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.front(), m.raised ) && has( m.top_shadow ) &&
           same( painter.colours.back(), m.bottom_shadow ) );
    painter.colours.clear();
    motif.button_style( "default" ).pressed->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.front(), m.pressed ) && has( m.bottom_shadow ) &&
           same( painter.colours.back(), m.top_shadow ) );
    painter.colours.clear();
    motif.text_field_style( "default" ).normal->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.front(), m.background ) &&
           same( painter.colours.back(), m.top_shadow ) && !has( m.border ) );
    // A field with the focus: sunken, and ringed in the accent.
    painter.colours.clear();
    motif.text_field_style( "default" ).focused->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.front(), m.background ) &&
           same( painter.colours.back(), m.accent ) );
    // A menu: raised, not outlined.
    painter.colours.clear();
    motif.menu_style( "default" ).background->draw( painter, { 0.0F, 0.0F, 100.0F, 50.0F } );
    CHECK( same( painter.colours.back(), m.bottom_shadow ) && !has( m.border ) );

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

    // A bevel and its shadows, read; a bevel past reason refused.
    const auto bevelled = parse_look(
        R"({"colors": {"top_shadow": "#ffffff", "bottom_shadow": "#000000"}, "measures": {"bevel": 3}})",
        why );
    CHECK( bevelled && bevelled->bevel == 3.0F && bevelled->top_shadow.red == 1.0F &&
           bevelled->bottom_shadow.red == 0.0F );
    CHECK( !parse_look( R"({"measures": {"bevel": 9}})", why ) &&
           why.starts_with( "measures.bevel" ) );

    // Motif, light and dark: square, bevelled, the text readable on every
    // ground it is on. motif_tokens is Motif light's older name.
    const Tokens light = motif_light_tokens();
    const Tokens dark = motif_dark_tokens();
    CHECK( same( motif_tokens().background, light.background ) );
    for( const Tokens &motif : { light, dark } ) {
        CHECK( motif.radius == 0.0F && motif.bevel == 2.0F );
        CHECK( contrast_ratio( motif.text, motif.surface ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.text, motif.raised ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.text, motif.pressed ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.text, motif.background ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.accent_text, motif.accent ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.muted_text, motif.surface ) >= 3.0F );
        // Behind a screen of rows (Settings'): the surface, not the slate,
        // so its text and its unchecked boxes read as on a panel.
        CHECK( same( motif.screen, motif.surface ) );
        CHECK( contrast_ratio( motif.text, motif.screen ) >= minimum_contrast );
        CHECK( contrast_ratio( motif.muted_text, motif.screen ) >= 3.0F );
        // The bevel's lit edge lighter than a control, its shade darker.
        CHECK( contrast_ratio( motif.top_shadow, motif.bottom_shadow ) >= 3.0F );
    }
    // Motif dark's ground is the gray Jesse chose; an edge is seen on it by
    // its lit side alone, since the shade beside so dark a ground is not.
    CHECK( same( dark.surface, sq::graphics::Color::from_rgba8( 0x1D, 0x1B, 0x1F ) ) );
    CHECK( contrast_ratio( dark.top_shadow, dark.surface ) >= 3.0F );
    CHECK( contrast_ratio( dark.muted_text, dark.raised ) >= minimum_contrast );
    CHECK( dark_tokens().bevel == 0.0F ); // the default look stays flat
    // Bunker (docs/design/looks/bunker): flat, square, hard black, its text
    // readable on every ground, white on its red.
    {
        const Tokens bunker = bunker_tokens();
        CHECK( bunker.radius == 0.0F && bunker.bevel == 0.0F );
        CHECK( same( bunker.background, sq::graphics::Color::from_rgba8( 0, 0, 0 ) ) &&
               same( bunker.border, sq::graphics::Color::from_rgba8( 0, 0, 0 ) ) );
        for( const sq::graphics::Color ground :
             { bunker.surface, bunker.raised, bunker.pressed, bunker.background, bunker.screen } ) {
            CHECK( contrast_ratio( bunker.text, ground ) >= minimum_contrast );
        }
        CHECK( contrast_ratio( bunker.accent_text, bunker.accent ) >= minimum_contrast );
        CHECK( contrast_ratio( bunker.muted_text, bunker.surface ) >= 3.0F );
        CHECK( contrast_ratio( bunker.muted_text, bunker.raised ) >= 3.0F );
        CHECK( contrast_ratio( bunker.danger, bunker.surface ) >= minimum_contrast );
        CHECK( contrast_ratio( bunker.warning, bunker.surface ) >= minimum_contrast );
        CHECK( same( bunker.screen, bunker.surface ) );
    }
    // The default look's screen is the slate squared always cleared to.
    CHECK( dark_tokens().screen.red == 0.25F && dark_tokens().screen.green == 0.25F &&
           dark_tokens().screen.blue == 0.28F && dark_tokens().screen.alpha == 1.0F );
    const auto screened = parse_look( R"({"colors": {"screen": "#ffffff"}})", why );
    CHECK( screened && same( screened->screen, sq::graphics::Color::white() ) );
    // Code's colours readable where code is drawn (its ground: the surface
    // unless the look gives its own), in every look; a ghost readable on it
    // too, and fainter than a comment.
    for( const Tokens &look : { light, dark, dark_tokens(), bunker_tokens() } ) {
        const sq::graphics::Color ground = look.code_background.value_or( look.surface );
        for( const sq::graphics::Color c :
             { look.code_keyword, look.code_type, look.code_string, look.code_number,
               look.code_comment, look.code_preprocessor, look.code_function } ) {
            CHECK( contrast_ratio( c, ground ) >= minimum_contrast );
        }
        if( look.code_ghost ) {
            CHECK( contrast_ratio( *look.code_ghost, ground ) >= 3.0F );
            CHECK( contrast_ratio( *look.code_ghost, ground ) <
                   contrast_ratio( look.code_comment, ground ) );
        }
    }
    // Motif dark's code on black, and its CodeStyle so once applied.
    CHECK( dark.code_background &&
           same( *dark.code_background, sq::graphics::Color::from_rgba8( 0, 0, 0 ) ) );
    {
        const auto applied = []( Skin &skin, const Tokens &tokens ) {
            const TokenArt art = make_token_art( tokens );
            const auto region = [&]( const TokenArt::Piece &p ) {
                return sq::graphics::TextureRegion( p.width, p.height );
            };
            const TokenRegions regions{
                region( art.white ),       region( art.round_fill ),   region( art.round_line ),
                region( art.circle_fill ), region( art.circle_line ),  art.corner,
                region( art.bevel_top ),   region( art.bevel_bottom ), art.bevel
            };
            apply_tokens( skin, tokens, regions );
        };
        Skin skin;
        applied( skin, dark );
        CHECK( same( skin.code_style( "default" ).background, *dark.code_background ) );
        CHECK( same( skin.code_style( "default" ).ghost, *dark.code_ghost ) );
        applied( skin, dark_tokens() ); // none given: the surface, a faded comment
        CHECK( same( skin.code_style( "default" ).background, dark_tokens().surface ) );
        CHECK( skin.code_style( "default" ).ghost.alpha < dark_tokens().code_comment.alpha );
    }
    // A look.json's code colours.
    const auto coded = parse_look( R"({"code": {"comment": "#808080"}})", why );
    CHECK( coded && coded->code_comment.red > 0.5F && coded->code_comment.red < 0.51F );
    CHECK( !parse_look( R"({"code": {"string": 3}})", why ) && why.starts_with( "code.string" ) );
    const auto grounded =
        parse_look( R"({"code": {"background": "#000000", "ghost": "#6e747c"}})", why );
    CHECK( grounded && grounded->code_background && grounded->code_background->red == 0.0F &&
           grounded->code_ghost && !parse_look( R"({"code": {"ghost": "grey"}})", why ) &&
           why.starts_with( "code.ghost" ) );
}

[[nodiscard]] std::string read_text( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    return { std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() };
}

void built_in_looks_and_their_cartridges()
{
    // Squared's built-in looks, the default first, each found by its id.
    const std::span<const BuiltInLook> looks = built_in_looks();
    CHECK( looks.size() == 4 && looks[0].id == "look.dark" );
    CHECK( find_built_in_look( "look.bunker" ) != nullptr &&
           find_built_in_look( "look.bunker" )->title == "Bunker" );
    CHECK( find_built_in_look( "look.motif-light" ) != nullptr &&
           find_built_in_look( "look.motif-dark" )->title == "Motif dark" );
    CHECK( find_built_in_look( "Motif" ) == nullptr );

    // Each is a cartridge in the SDK's assets too, its look.json the same
    // tokens, read over the default's (as a look cartridge is read).
    for( const BuiltInLook &look : looks ) {
        const std::string folder = std::string( LOOKS ) + "/" + std::string( look.id );
        const std::string manifest = read_text( folder + "/SQ-INF/manifest.json" );
        CHECK( manifest.find( "\"kind\": \"look\"" ) != std::string::npos );
        CHECK( manifest.find( "\"id\": \"" + std::string( look.id ) + "\"" ) != std::string::npos );
        std::string why;
        const auto read = parse_look( read_text( folder + "/tree/look.json" ), why );
        CHECK( read.has_value() );
        const Tokens built = look.tokens();
        for( const auto &[a, b] :
             std::initializer_list<std::pair<sq::graphics::Color, sq::graphics::Color>>{
                 { read->background, built.background },
                 { read->screen, built.screen },
                 { read->surface, built.surface },
                 { read->raised, built.raised },
                 { read->pressed, built.pressed },
                 { read->accent, built.accent },
                 { read->accent_text, built.accent_text },
                 { read->text, built.text },
                 { read->muted_text, built.muted_text },
                 { read->border, built.border },
                 { read->danger, built.danger },
                 { read->warning, built.warning },
                 { read->shade, built.shade },
                 { read->top_shadow, built.top_shadow },
                 { read->bottom_shadow, built.bottom_shadow },
                 { read->code_keyword, built.code_keyword },
                 { read->code_type, built.code_type },
                 { read->code_string, built.code_string },
                 { read->code_number, built.code_number },
                 { read->code_comment, built.code_comment },
                 { read->code_preprocessor, built.code_preprocessor },
                 { read->code_function, built.code_function } } ) {
            CHECK( same( a, b ) );
        }
        CHECK( read->code_background.has_value() == built.code_background.has_value() &&
               read->code_ghost.has_value() == built.code_ghost.has_value() );
        if( read->code_background && built.code_background ) {
            CHECK( same( *read->code_background, *built.code_background ) );
        }
        if( read->code_ghost && built.code_ghost ) {
            CHECK( same( *read->code_ghost, *built.code_ghost ) );
        }
        CHECK( read->radius == built.radius && read->stroke == built.stroke &&
               read->padding == built.padding && read->spacing == built.spacing &&
               read->touch == built.touch && read->bevel == built.bevel );
    }
}

int main()
{
    art_is_white_shapes();
    skin_from_tokens();
    looks();
    built_in_looks_and_their_cartridges();
    std::puts( "tokens: all assertions passed" );
    return 0;
}
