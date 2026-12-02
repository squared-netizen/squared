// TabbedPane: pages, one shown, chosen by tabs along the bottom; a tab's "x"
// tells its owner; taps as a finger makes them (moving a little).

#include <stdio.h>

import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "tabbed_pane_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; the words drawn are kept.
class Recording final : public Painter
{
    public:
        std::vector<std::string> texts;
        std::vector<std::pair<Rectangle, sq::graphics::Color>> fills;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &r, sq::graphics::Color c ) override
        {
            fills.emplace_back( r, c );
        }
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

void tap_middle( Ui &ui, const TabbedPane &pane, Rectangle r )
{
    const Rectangle at = root_bounds( pane );
    tap( ui, at.x + r.x + ( r.width * 0.5F ) - 1.0F, at.y + r.y + ( r.height * 0.5F ) - 1.0F );
}

std::vector<std::size_t> changes;
std::vector<std::size_t> closes;

} // namespace

int main()
{
    Recording painter;
    Ui ui( 400.0F, 800.0F );
    std::array<int, 3> pressed{};
    auto made = std::make_unique<TabbedPane>();
    TabbedPane &pane = *made;
    for( std::size_t i = 0; i < 3; ++i ) {
        static constexpr std::array<std::string_view, 3> names{ "Frames", "Layers", "Colors" };
        pane.add_tab( std::string( names[i] ),
                      std::make_unique<Button>( "Page", [&pressed, i] { ++pressed[i]; } ) );
    }
    pane.set_on_change(
        []( void *, TabbedPane &, std::size_t index ) noexcept { changes.push_back( index ); },
        nullptr );
    ui.set_content( std::move( made ) );
    ui.layout( painter );

    // The first is shown; the others are hidden, so neither drawn nor touched.
    CHECK( pane.tab_count() == 3 && pane.selected() == 0 && pane.title( 1 ) == "Layers" );
    CHECK( pane.page( 0 )->visible() && !pane.page( 1 )->visible() && !pane.page( 2 )->visible() );
    CHECK( pane.page( 3 ) == nullptr && pane.title( 3 ).empty() );

    // The tabs share the bottom, at least a finger high; the pages have the rest.
    const Rectangle first = pane.tab_bounds( 0 );
    const Rectangle last = pane.tab_bounds( 2 );
    CHECK( first.height >= ui.skin().minimum_touch_size );
    CHECK( std::fabs( first.y + first.height - pane.height() ) < 0.01F );
    CHECK( first.x == 0.0F && std::fabs( last.x + last.width - pane.width() ) < 0.01F );
    CHECK( std::fabs( pane.page( 0 )->height() - ( pane.height() - first.height ) ) < 0.01F );
    CHECK( pane.close_bounds( 0 ).width == 0.0F ); // not closable

    // A tap on the page shown reaches it.
    const Rectangle page = root_bounds( *pane.page( 0 ) );
    tap( ui, page.x + 10.0F, page.y + 10.0F );
    CHECK( pressed[0] == 1 );

    // A tap on a tab shows its page, and tells; the same tap again, nothing.
    tap_middle( ui, pane, pane.tab_bounds( 1 ) );
    CHECK( pane.selected() == 1 && changes == std::vector<std::size_t>{ 1 } );
    CHECK( !pane.page( 0 )->visible() && pane.page( 1 )->visible() );
    tap_middle( ui, pane, pane.tab_bounds( 1 ) );
    CHECK( changes.size() == 1 );
    ui.layout( painter );
    tap( ui, page.x + 10.0F, page.y + 10.0F ); // the same place: now the second page
    CHECK( pressed[0] == 1 && pressed[1] == 1 );

    // Down on one tab and up on another: nothing.
    const Rectangle at = root_bounds( pane );
    const Rectangle t0 = pane.tab_bounds( 0 );
    const Rectangle t2 = pane.tab_bounds( 2 );
    static_cast<void>( ui.pointer( PointerAction::down, at.x + t0.x + 5.0F, at.y + t0.y + 5.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, at.x + t2.x + 5.0F, at.y + t2.y + 5.0F ) );
    CHECK( pane.selected() == 1 );

    // select() as a tap does.
    pane.select( 2 );
    CHECK( pane.selected() == 2 && changes.back() == 2 );
    pane.select( 9 ); // past the end: nothing
    CHECK( pane.selected() == 2 );

    // Painted: each title, and the pages' own words.
    ui.layout( painter );
    painter.texts.clear();
    ui.paint( painter );
    for( const std::string_view name : { "Frames", "Layers", "Colors" } ) {
        CHECK( std::ranges::find( painter.texts, name ) != painter.texts.end() );
    }

    // Closable: an "x" at each tab's end tells the owner, who removes it.
    pane.set_closable( true );
    pane.set_on_close(
        []( void *context, TabbedPane &owner, std::size_t index ) noexcept {
            closes.push_back( index );
            static_cast<void>( owner.remove_tab( index ) );
            static_cast<void>( context );
        },
        nullptr );
    ui.layout( painter );
    const Rectangle x0 = pane.close_bounds( 0 );
    CHECK( x0.width > 0.0F && std::fabs( x0.x + x0.width - pane.tab_bounds( 0 ).width ) < 0.01F );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::count( painter.texts, std::string( "x" ) ) == 3 );
    // The title still selects; the "x" closes. Removing one before the shown
    // keeps the same page shown, one place along.
    tap_middle( ui, pane, x0 );
    CHECK( closes == std::vector<std::size_t>{ 0 } && pane.tab_count() == 2 );
    CHECK( pane.selected() == 1 && pane.title( 1 ) == "Colors" );
    // Removing the shown one shows its neighbour, and tells.
    changes.clear();
    ui.layout( painter );
    tap_middle( ui, pane, pane.close_bounds( 1 ) );
    CHECK( pane.tab_count() == 1 && pane.selected() == 0 && pane.title( 0 ) == "Layers" );
    CHECK( changes == std::vector<std::size_t>{ 0 } && pane.page( 0 )->visible() );
    // The last one: none shown, and told.
    std::unique_ptr<Widget> back = pane.remove_tab( 0 );
    CHECK( back != nullptr && back->visible() && pane.selected() == TabbedPane::none );
    CHECK( changes.back() == TabbedPane::none && pane.remove_tab( 0 ) == nullptr );

    // A null page: nothing added.
    TabbedPane empty;
    CHECK( empty.add_tab( "None", nullptr ) == nullptr && empty.tab_count() == 0 );
    CHECK( empty.selected() == TabbedPane::none );

    // Its size: the pages' and the strip's.
    TabbedPane sized;
    sized.add_tab( "One", std::make_unique<Button>( "A page", [] {} ) );
    const Size preferred = sized.preferred_size( painter, ui.skin() );
    const Size page_size = sized.page( 0 )->preferred_size( painter, ui.skin() );
    CHECK( preferred.height >= page_size.height + ui.skin().minimum_touch_size );

    // The quiet style: one tab, no strip at all; two, the words in a thin band
    // at the foot, the whole strip still touched, the shown one lined.
    {
        Ui quiet_ui( 400.0F, 800.0F );
        auto made_quiet = std::make_unique<TabbedPane>();
        TabbedPane &quiet = *made_quiet;
        quiet.set_style( "quiet" );
        quiet.add_tab( "main.cpp", std::make_unique<Button>( "Code", [] {} ) );
        quiet_ui.set_content( std::move( made_quiet ) );
        quiet_ui.layout( painter );
        CHECK( std::fabs( quiet.page( 0 )->height() - quiet.height() ) < 0.01F );
        CHECK( quiet.tab_bounds( 0 ).height == 0.0F );
        quiet.add_tab( "app.lua", std::make_unique<Button>( "More", [] {} ) );
        quiet_ui.layout( painter );
        const Rectangle strip = quiet.tab_bounds( 1 );
        const TabbedPaneStyle &style = quiet_ui.skin().tabbed_pane_style( "quiet" );
        CHECK( strip.height >= quiet_ui.skin().minimum_touch_size );
        CHECK( style.drawn_height > 0.0F && style.drawn_height < strip.height );
        // Above the drawn band, still the tab's to touch.
        const Rectangle at = root_bounds( quiet );
        tap( quiet_ui, at.x + strip.x + ( strip.width * 0.5F ), at.y + strip.y + 2.0F );
        CHECK( quiet.selected() == 1 );
        painter.fills.clear();
        quiet_ui.paint( painter );
        const bool lined = std::ranges::any_of( painter.fills, [&]( const auto &f ) {
            const sq::graphics::Color &c = f.second;
            const bool same = c.red == style.indicator.red && c.green == style.indicator.green &&
                              c.blue == style.indicator.blue && c.alpha == style.indicator.alpha;
            return same && f.first.height == style.indicator_thickness &&
                   f.first.y >= at.y + at.height - style.drawn_height - 0.01F;
        } );
        CHECK( lined );
    }

    std::printf( "tabbed_pane_test: all passed  sizeof(TabbedPane)=%zu\n", sizeof( TabbedPane ) );
    return 0;
}
