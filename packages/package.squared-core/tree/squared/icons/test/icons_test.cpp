// sq.icons: the names (sorted, found, searched, in sets), and the font:
// glyphs rendered into the atlas as they are first drawn, a drawable that
// draws its icon in the middle of its box, tinted, and nothing for a name
// that is not one.

#include <stdio.h>

import sq.function;
import sq.icons;
import sq.gui;
import sq.files;
import sq.graphics;
import std;

using namespace sq::icons;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "icons_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

void names()
{
    const auto all = icon_names();
    CHECK( all.size() == 10764 && nerd_fonts_version() == "3.4.0" );
    for( std::size_t i = 1; i < all.size(); ++i ) {
        CHECK( all[i - 1].name < all[i].name );
    }
    CHECK( icon_code( "md-pencil" ) == U'\U000F03EB' );
    CHECK( icon_code( "cod-account" ) == U'' );
    CHECK( !icon_code( "md-no_such_icon" ) && !icon_code( "" ) );
    CHECK( icon_set( "md-pencil" ) == "md" && icon_set( "nodash" ).empty() );
    const auto sets = icon_sets();
    for( const std::string_view set : { "md", "fa", "cod", "dev", "oct", "weather" } ) {
        CHECK( std::ranges::find( sets, set ) != sets.end() );
    }
    // Every word, in order of name; within a set; at most so many.
    const auto arrows = find_icons( "Arrow Left", "md" );
    CHECK( !arrows.empty() );
    for( const IconName &icon : arrows ) {
        CHECK( icon_set( icon.name ) == "md" &&
               icon.name.find( "arrow" ) != std::string_view::npos &&
               icon.name.find( "left" ) != std::string_view::npos );
    }
    CHECK( find_icons( "", {}, 7 ).size() == 7 );
    CHECK( find_icons( "zzzz nothing" ).empty() );
    // sqedit's match, as every search bar reads it.
    CHECK( !find_icons( "match '\"md-arrow_left\" !.'" ).empty() );
}

[[nodiscard]] std::vector<std::byte> read_file( const char *path )
{
    std::ifstream in( path, std::ios::binary );
    std::vector<char> bytes( ( std::istreambuf_iterator<char>( in ) ), {} );
    std::vector<std::byte> out( bytes.size() );
    std::memcpy( out.data(), bytes.data(), bytes.size() );
    return out;
}

/// Where a drawable drew, and with what.
class Recording final : public sq::gui::Painter
{
    public:
        std::vector<sq::gui::Rectangle> drawn;
        std::vector<sq::graphics::Color> colours;
        [[nodiscard]] sq::gui::Size measure_text( std::string_view ) override { return {}; }
        void fill_rectangle( const sq::gui::Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const sq::gui::Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const sq::gui::Rectangle &r,
                          sq::graphics::Color c ) override
        {
            drawn.push_back( r );
            colours.push_back( c );
        }
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const sq::gui::Rectangle & ) override {}
        void pop_clip() override {}
};

void font()
{
    IconFont icons;
    CHECK( !icons.ready() && !icons.region( U'' ) );
    const std::vector<std::byte> ttf = read_file( ICON_FONT );
    CHECK( ttf.size() > 1000000 );
    CHECK( icons.open( ttf ).has_value() && icons.ready() );

    // A glyph: rendered, its region in the atlas texture, the size it was rendered at.
    const auto pencil = icons.region( *icon_code( "md-pencil" ) );
    CHECK( pencil && pencil->width() > 20 && pencil->height() > 20 );
    CHECK( pencil->width() <= IconFont::render_pixels + 8 );
    // Found again, the same place.
    const auto again = icons.region( *icon_code( "md-pencil" ) );
    CHECK( again && again->u1() == pencil->u1() && again->v1() == pencil->v1() );

    // A drawable: its box at least its size; drawn in the middle, its shape
    // kept, in the colour it is tinted.
    const sq::gui::DrawablePtr icon = icons.icon( "md-pencil", 32.0F );
    CHECK( icon && icon->minimum_size().width == 32.0F );
    Recording painter;
    const sq::graphics::Color cyan{ .red = 0.0F, .green = 0.85F, .blue = 0.9F, .alpha = 1.0F };
    icon->draw( painter, { 10.0F, 10.0F, 100.0F, 40.0F }, cyan );
    CHECK( painter.drawn.size() == 1 && painter.colours[0].green == 0.85F );
    const sq::gui::Rectangle r = painter.drawn[0];
    CHECK( r.height <= 40.0F && r.width <= 100.0F );
    CHECK( std::abs( ( r.x + ( r.width * 0.5F ) ) - 60.0F ) < 0.01F );
    CHECK( std::abs( ( r.y + ( r.height * 0.5F ) ) - 30.0F ) < 0.01F );

    // From the file itself, its bytes read in place, in a small atlas: the
    // same glyph, and more icons than fit start it again, each still drawn.
    IconFont small( 256 );
    CHECK( small
               .open( sq::files::MappedFile( std::span<const std::byte>( ttf ), true, nullptr,
                                             nullptr ) )
               .has_value() &&
           small.ready() );
    const auto same = small.region( *icon_code( "md-pencil" ) );
    CHECK( same && same->width() == pencil->width() && same->height() == pencil->height() );
    for( char32_t code = *icon_code( "md-pencil" ); code < *icon_code( "md-pencil" ) + 40;
         ++code ) {
        CHECK( small.region( code ).has_value() == icons.region( code ).has_value() );
    }

    // The next app of the process: its texture made again, the glyphs kept.
    small.forget_texture();
    CHECK( small.region( *icon_code( "md-pencil" ) ).has_value() );

    // Not a name: no drawable; a codepoint the font has not: nothing drawn.
    CHECK( icons.icon( "md-no_such_icon" ) == nullptr );
    painter.drawn.clear();
    icons.glyph( U'A' )->draw( painter, { 0.0F, 0.0F, 10.0F, 10.0F } );
    CHECK( painter.drawn.empty() );
}

struct Told
{
        std::string name;
        int times = 0;
};

void told( void *context, std::string_view name ) noexcept
{
    auto &t = *static_cast<Told *>( context );
    t.name = name;
    ++t.times;
}

void tap( IconPicker &picker, float x, float y )
{
    using sq::gui::PointerAction;
    CHECK( picker.pointer_event( { .action = PointerAction::down, .x = x, .y = y } ) );
    CHECK( picker.pointer_event( { .action = PointerAction::up, .x = x, .y = y } ) );
}

void picker()
{
    IconFont icons;
    const std::vector<std::byte> ttf = read_file( ICON_FONT );
    CHECK( icons.open( ttf ).has_value() );
    IconPicker picker( icons );
    picker.set_bounds( 0.0F, 0.0F, 400.0F, 640.0F );
    Told seen;
    picker.set_on_chosen( sq::bind_front<&told>( &seen ) );

    // At first: every set, as many as are shown at most.
    CHECK( picker.shown().size() == IconPicker::most_shown );
    // Typed: what holds every word.
    CHECK( picker.text_input( "pencil" ) && picker.query() == "pencil" );
    CHECK( !picker.shown().empty() && picker.shown().size() < IconPicker::most_shown );
    for( const IconName &icon : picker.shown() ) {
        CHECK( icon.name.find( "pencil" ) != std::string_view::npos );
    }
    // A chip: one set (chip 0 is All; then icon_sets()' order).
    const auto sets = icon_sets();
    const auto md = static_cast<std::size_t>( std::ranges::find( sets, std::string_view( "md" ) ) -
                                              sets.begin() ) +
                    1;
    const sq::gui::Rectangle chip = picker.chip_of( md );
    tap( picker, chip.x + 2.0F, chip.y + 2.0F );
    CHECK( picker.set() == "md" );
    for( const IconName &icon : picker.shown() ) {
        CHECK( icon_set( icon.name ) == "md" );
    }
    // A tap on an icon: chosen, and said.
    const sq::gui::Rectangle first = picker.cell_of( 0 );
    tap( picker, first.x + 5.0F, first.y + 5.0F );
    CHECK( seen.times == 1 && seen.name == picker.shown()[0].name && picker.chosen() == seen.name );
    // A drag scrolls and chooses nothing.
    picker.set_query( "" );
    const float before = picker.cell_of( 0 ).y;
    using sq::gui::PointerAction;
    CHECK( picker.pointer_event( { .action = PointerAction::down, .x = 100.0F, .y = 400.0F } ) );
    CHECK( picker.pointer_event( { .action = PointerAction::move, .x = 100.0F, .y = 250.0F } ) );
    CHECK( picker.pointer_event( { .action = PointerAction::up, .x = 100.0F, .y = 250.0F } ) );
    CHECK( picker.cell_of( 0 ).y < before && seen.times == 1 );
    // Backspace: a character back.
    CHECK( picker.text_input( "ab" ) && picker.key_down( sq::app::Key::backspace, {} ) &&
           picker.query() == "a" );
}

sq::gui::DrawablePtr from_font( void *context, std::string_view name )
{
    return static_cast<IconFont *>( context )->icon( name );
}

/// A layout's "icon": the button's, from the app's icons; an unknown one said.
void layout_icons()
{
    IconFont icons;
    const std::vector<std::byte> ttf = read_file( ICON_FONT );
    CHECK( icons.open( ttf ).has_value() );
    std::array<sq::gui::LayoutNode, 8> nodes{};
    std::array<char, 256> text{};
    std::array<float, 8> numbers{};
    sq::gui::LayoutWriter writer( nodes, text, numbers );
    writer.add<sq::gui::Button>( "Edit" ).icon( "md-pencil" );
    writer.add<sq::gui::Button>( "Odd" ).icon( "md-no_such_icon" );
    writer.add<sq::gui::Label>( "L" ).icon( "md-pencil" ); // a label takes none
    CHECK( !writer.complete() );

    sq::gui::LayoutWriter good( nodes, text, numbers );
    good.add<sq::gui::Button>( "Edit" ).icon( "md-pencil" );
    good.add<sq::gui::Button>( "Odd" ).icon( "md-no_such_icon" );
    CHECK( good.complete() );
    std::array<sq::gui::Button *, 2> made{};
    sq::gui::LayoutHooks hooks;
    hooks.icon = from_font;
    hooks.context = &icons;
    struct Made
    {
            std::array<sq::gui::Button *, 2> *buttons;
            IconFont *icons;
    } m{ &made, &icons };
    hooks.made = []( void *, const sq::gui::Layout &, std::size_t, sq::gui::Widget & ) noexcept {};
    sq::gui::Table root;
    sq::gui::Skin skin;
    const sq::gui::LayoutCheck built = sq::gui::instantiate( good.layout(), root, skin, hooks );
    static_cast<void>( m );
    CHECK( built.problem == sq::gui::LayoutProblem::unknown_icon && built.node == 1 );
    CHECK( root.child_count() == 2 );
    for( std::size_t i = 0; i < 2; ++i ) {
        made[i] = sq::gui::actor_cast<sq::gui::Button>( root.child_at( i ) );
    }
    CHECK( made[0] != nullptr && made[0]->icon() != nullptr );
    CHECK( made[1] != nullptr && made[1]->icon() == nullptr );
}

} // namespace

int main()
{
    names();
    font();
    picker();
    layout_icons();
    std::puts( "icons: all assertions passed" );
    return 0;
}
