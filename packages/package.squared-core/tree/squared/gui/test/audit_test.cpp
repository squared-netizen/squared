// gui::audit: contrast as WCAG counts it, the skin's text on its grounds, a
// button smaller than a touch, and an exit in a phone's top third (a
// screen's only: a pane's and a tablet's are not), from a written layout
// built and laid out the way sqgui check does.

#include <stdio.h>

import sq.graphics;
import sq.gui;
import std;

using namespace sq::gui;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "audit_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

class Quiet final : public Painter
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
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

struct Scratch
{
        std::array<LayoutNode, 16> nodes{};
        std::array<char, 256> text{};
        std::array<float, 16> numbers{};
};

constexpr sq::graphics::Color black{ 0.0F, 0.0F, 0.0F, 1.0F };
constexpr sq::graphics::Color white{ 1.0F, 1.0F, 1.0F, 1.0F };

[[nodiscard]] std::size_t count( const std::vector<AuditFinding> &found, AuditKind kind )
{
    return static_cast<std::size_t>( std::ranges::count_if(
        found, [kind]( const AuditFinding &f ) { return f.kind == kind; } ) );
}

void contrast()
{
    CHECK( std::abs( contrast_ratio( black, white ) - 21.0F ) < 0.01F );
    CHECK( std::abs( contrast_ratio( white, black ) - 21.0F ) < 0.01F );
    CHECK( std::abs( contrast_ratio( white, white ) - 1.0F ) < 0.001F );
    // Mid grey on white: about 4.0, under AA.
    CHECK( contrast_ratio( { 0.5F, 0.5F, 0.5F, 1.0F }, white ) < minimum_contrast );
}

void skins()
{
    // squared's own skin passes.
    const Skin skin;
    CHECK( audit_skin( skin ).empty() );
    // Muted text close to the surface does not.
    Skin dim;
    dim.muted_text = sq::graphics::Color{ 0.15F, 0.16F, 0.19F, 1.0F };
    const auto found = audit_skin( dim );
    CHECK( found.size() == 1 && found[0].kind == AuditKind::low_contrast );
    CHECK( found[0].what.starts_with( "muted text on the surface" ) );
}

void layouts()
{
    Quiet painter;
    const Skin skin;
    const Size phone{ 720.0F, 1280.0F };
    const LayoutClass compact{ .width = WidthClass::compact, .height = HeightClass::medium };
    const LayoutClass expanded{ .width = WidthClass::expanded, .height = HeightClass::expanded };

    // Back at the top, Save at the foot: Back is out of a thumb's reach.
    Scratch top;
    LayoutWriter root( top.nodes, top.text, top.numbers, "top" );
    root.add<Button>( "Back" ).tap( Navigate::back );
    root.row();
    root.add<Space>().grow();
    root.row();
    root.add<Button>( "Save" ).tap( "do file.save" );
    CHECK( root.complete() );
    const Layout layout = root.layout();
    auto found = audit_layout( layout, skin, painter, phone, compact );
    CHECK( count( found, AuditKind::exit_out_of_reach ) == 1 && found[0].node == 0 );
    CHECK( found[0].what.find( "\"Back\"" ) != std::string::npos );
    CHECK( count( found, AuditKind::small_target ) == 0 );
    // On a tablet, or on its side, a thumb is not the measure.
    CHECK( audit_layout( layout, skin, painter, { 1280.0F, 720.0F }, compact ).empty() );
    CHECK( audit_layout( layout, skin, painter, phone, expanded ).empty() );

    // At the foot, it is fine.
    Scratch foot;
    LayoutWriter bottom( foot.nodes, foot.text, foot.numbers, "foot" );
    bottom.add<Space>().grow();
    bottom.row();
    bottom.add<Button>( "Back" ).tap( Navigate::back );
    CHECK( bottom.complete() );
    CHECK( audit_layout( bottom.layout(), skin, painter, phone, compact ).empty() );

    // A slider at its own size is a touch tall (squared's own widgets pass).
    Scratch slide;
    LayoutWriter sliding( slide.nodes, slide.text, slide.numbers, "slide" );
    sliding.add<Slider>().grow_x();
    CHECK( sliding.complete() );
    CHECK( audit_layout( sliding.layout(), skin, painter, phone, compact ).empty() );

    // A custom node (the app's own widget) is an empty place: the rest is audited.
    Scratch custom;
    LayoutWriter with_custom( custom.nodes, custom.text, custom.numbers, "custom" );
    with_custom.add_custom( "chart" ).grow();
    with_custom.row();
    with_custom.add<Button>( "Back" ).tap( Navigate::back );
    CHECK( with_custom.complete() );
    CHECK( audit_layout( with_custom.layout(), skin, painter, phone, compact ).empty() );
    Scratch custom_top;
    LayoutWriter custom_first( custom_top.nodes, custom_top.text, custom_top.numbers, "ctop" );
    custom_first.add<Button>( "Back" ).tap( Navigate::back );
    custom_first.row();
    custom_first.add_custom( "chart" ).grow();
    CHECK( custom_first.complete() );
    CHECK( count( audit_layout( custom_first.layout(), skin, painter, phone, compact ),
                  AuditKind::exit_out_of_reach ) == 1 );

    // Three buttons in a row wider than the phone: the row is cut at the side.
    // Reported once each, the widgets reaching past, not the table around them.
    Scratch wide;
    LayoutWriter across( wide.nodes, wide.text, wide.numbers, "wide" );
    across.add<Button>( "Make a new workspace here" ).tap( "do a" );
    across.add<Button>( "Open the last workspace again" ).tap( "do b" );
    across.add<Button>( "Settings for every workspace" ).tap( "do c" );
    across.row();
    across.add<Space>().grow();
    CHECK( across.complete() );
    found = audit_layout( across.layout(), skin, painter, phone, compact );
    CHECK( count( found, AuditKind::off_screen ) >= 1 );
    for( const AuditFinding &finding : found ) {
        if( finding.kind == AuditKind::off_screen ) {
            CHECK( finding.at.x + finding.at.width > phone.width );
            CHECK( finding.what.find( "side" ) != std::string::npos );
        }
    }
    // On a wider screen they fit.
    CHECK( count( audit_layout( across.layout(), skin, painter, { 2400.0F, 1280.0F }, expanded ),
                  AuditKind::off_screen ) == 0 );

    // Taller than the screen, with nothing to scroll: past its foot. A button
    // inside a widget already past it is not reported again.
    Button tall( "tall" );
    tall.set_bounds( 10.0F, 1200.0F, 100.0F, 200.0F );
    Scratch low;
    LayoutWriter under( low.nodes, low.text, low.numbers, "low" );
    under.add<Button>( "tall" ).tap( "do t" );
    CHECK( under.complete() );
    std::array<Widget *, 1> below{ &tall };
    found = audit( under.layout(), below, skin, phone, compact );
    CHECK( count( found, AuditKind::off_screen ) == 1 &&
           found[0].what.find( "top or foot" ) != std::string::npos );
    {
        ScrollPane pane;
        pane.set_bounds( 0.0F, 0.0F, 720.0F, 1280.0F );
        Button &in =
            static_cast<Button &>( pane.set_content( std::make_unique<Button>( "tall" ) ) );
        in.set_bounds( 10.0F, 1200.0F, 100.0F, 200.0F );
        std::array<Widget *, 1> scrolled{ &in };
        CHECK( count( audit( under.layout(), scrolled, skin, phone, compact ),
                      AuditKind::off_screen ) == 0 ); // it scrolls into view
    }

    // A button laid out smaller than a touch.
    Button small( "x" );
    small.set_bounds( 10.0F, 900.0F, 30.0F, 30.0F );
    Scratch one;
    LayoutWriter single( one.nodes, one.text, one.numbers, "small" );
    single.add<Button>( "x" ).tap( "do x.close" );
    CHECK( single.complete() );
    std::array<Widget *, 1> widgets{ &small };
    found = audit( single.layout(), widgets, skin, phone, compact );
    CHECK( found.size() == 1 && found[0].kind == AuditKind::small_target );
    CHECK( found[0].at.width == 30.0F && found[0].what.find( "30 by 30" ) != std::string::npos );
    // Hidden, it is not there to tap.
    small.set_visible( false );
    CHECK( audit( single.layout(), widgets, skin, phone, compact ).empty() );
}

} // namespace

int main()
{
    contrast();
    skins();
    layouts();
    std::puts( "audit_test: ok" );
    return 0;
}
