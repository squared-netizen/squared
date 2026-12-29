// HelpMarker: a "?" whose tap opens a card of its text (a popup), closed by a
// tap anywhere; the card's text wrapped to its width. And wrap_text.

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "help_marker_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; the lines drawn are kept.
class Recording final : public Painter
{
    public:
        std::vector<std::string> texts;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float, sq::graphics::Color ) override
        {
            texts.emplace_back( text );
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

/// A tap as a finger makes it: never still, it moves a little between down and up.
void tap( Ui &ui, float x, float y )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + 1.0F, y + 1.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + 1.0F, y + 1.0F ) );
}

} // namespace

int main()
{
    Recording painter;

    // wrap_text: at spaces, within the width; a long word alone; paragraphs.
    CHECK( wrap_text( painter, "one two three", 64.0F, nullptr ) ==
           std::vector<std::string>{ "one two", "three" } );
    CHECK( wrap_text( painter, "abcdefghijkl xy", 40.0F, nullptr ) ==
           std::vector<std::string>{ "abcdefghijkl", "xy" } );
    CHECK( wrap_text( painter, "a\nb c", 400.0F, nullptr ) ==
           std::vector<std::string>{ "a", "b c" } );
    CHECK( wrap_text( painter, "", 100.0F, nullptr ) == std::vector<std::string>{ "" } );

    // WrappedText: the same lines, kept one after another; added to, then
    // cleared and wrapped again in the memory it held.
    WrappedText kept;
    kept.add( painter, "one two three", 64.0F, nullptr );
    CHECK( kept.size() == 2 && kept.line( 0 ) == "one two" && kept.line( 1 ) == "three" );
    kept.add( painter, "a\nb c", 400.0F, nullptr );
    CHECK( kept.size() == 4 && kept.line( 2 ) == "a" && kept.line( 3 ) == "b c" );
    const char *held = kept.line( 0 ).data();
    kept.clear();
    CHECK( kept.empty() );
    kept.add( painter, "one two three", 64.0F, nullptr );
    CHECK( kept.size() == 2 && kept.line( 1 ) == "three" && kept.line( 0 ).data() == held );

    Ui ui( 400.0F, 800.0F );
    int taps = 0;
    auto content = std::make_unique<LinearLayout>();
    auto made = std::make_unique<HelpMarker>(
        "Onion skin shows the frames before and after this one, faintly, under it." );
    HelpMarker &marker = *made;
    content->add( std::move( made ) );
    content->add( std::make_unique<Button>( "Behind", [&taps] { ++taps; } ) );
    ui.set_content( std::move( content ) );
    ui.layout( painter );

    // At least the touch size, though the "?" is drawn smaller.
    const Rectangle box = root_bounds( marker );
    CHECK( box.width >= ui.skin().minimum_touch_size &&
           box.height >= ui.skin().minimum_touch_size );

    // A tap opens its card under it, no wider than the style's card width,
    // its text wrapped.
    tap( ui, box.x + 4.0F, box.y + 4.0F );
    CHECK( marker.is_open() && ui.count() == 1 );
    ui.layout( painter );
    const Actor *card = ui.top();
    const HelpMarkerStyle &style = ui.skin().help_marker_style( "default" );
    CHECK( card->width() <= style.card_width + 0.001F );
    CHECK( std::abs( card->y() - ( box.y + box.height ) ) < 0.001F );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::count( painter.texts, std::string( "?" ) ) == 1 );
    CHECK( painter.texts.size() > 3 ); // the "?" and the text's lines
    for( const std::string &line : painter.texts ) {
        CHECK( 8.0F * static_cast<float>( line.size() ) <= style.card_width );
    }

    // A tap on the card leaves it open; one anywhere else closes it, and does nothing else.
    tap( ui, card->x() + 4.0F, card->y() + 4.0F );
    CHECK( marker.is_open() );
    tap( ui, 399.0F, 799.0F );
    CHECK( !marker.is_open() && taps == 0 );

    // A tap on the "?" while it is open closes it (the press is outside the card).
    tap( ui, box.x + 4.0F, box.y + 4.0F );
    CHECK( marker.is_open() );
    tap( ui, box.x + 4.0F, box.y + 4.0F );
    CHECK( !marker.is_open() );

    // No text: nothing opens. Its owner going closes its card.
    marker.set_text( "" );
    marker.open();
    CHECK( !marker.is_open() );
    marker.set_text( "back" );
    marker.open();
    CHECK( marker.is_open() );
    ui.set_content( std::make_unique<LinearLayout>() );
    CHECK( ui.count() == 0 );

    std::puts( "help_marker_test: all passed" );
    return 0;
}
