// sq::walk::walk over a small app: every screen, pane and custom type shows
// in a first launch, an activity made again and a second launch; Settings
// (start_settings, kept for the process) shows in all three, as it did not
// after squared PR 297; and a custom type nothing made is caught.

#include <stdio.h>
#include <stdlib.h>

import sq.settings;
import sq.walk;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "walk_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

/// Whether the Gauge screen asks for a custom type nothing made.
bool forget = false;
int mains = 0;

std::unique_ptr<sq::gui::Widget> make_gauge( sq::Stage & /*stage*/ )
{
    return std::make_unique<sq::gui::Label>( "gauge" );
}

struct Landing final
{
        static constexpr std::string_view name = "landing";
        static void build( sq::gui::LayoutWriter &root ) { root.add<sq::gui::Label>( "Landing" ); }
};

struct Gauge final
{
        static constexpr std::string_view name = "gauge_screen";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add_custom( forget ? "unmade" : "gauge" );
        }
};

struct Ask final
{
        static constexpr std::string_view name = "ask";
        static constexpr sq::gui::PanePlace place = sq::gui::PanePlace::center;
        static void build( sq::gui::LayoutWriter &root ) { root.add<sq::gui::Label>( "Sure?" ); }
};

sq::App the_app;

} // namespace

void squared_main( sq::App &app )
{
    ++mains;
    CHECK( app.stage.add<Landing>() );
    CHECK( app.stage.add<Gauge>() );
    CHECK( app.stage.add<Ask>() );
    // Registered once, by something kept for the process: the case that
    // broke Settings. The Stage keeps it across launches.
    static bool once = false;
    if( !once ) {
        CHECK( app.stage.custom( "gauge", &make_gauge ) );
        once = true;
    }
    // Settings, kept for the process by start_settings.
    static_cast<void>( sq::start_settings( app.stage, "dev.squared.walk_test" ) );
    app.stage.push<Landing>();
}

int main()
{
    // Private files, so the preferences open and Settings is there.
    const char *tmp = std::getenv( "TMPDIR" );
    const std::filesystem::path local =
        std::filesystem::path( tmp != nullptr ? tmp : "/tmp" ) /
        ( "sq-walk-test-" + std::to_string( std::random_device{}() ) );
    std::filesystem::create_directories( local );
    sq::walk::Headless::Options options;
    options.local = local.string();

    const sq::walk::Report report = sq::walk::walk( the_app, options );
    for( const std::string &problem : report.problems ) {
        std::fprintf( stderr, "walk: %s\n", problem.c_str() );
    }
    CHECK( mains == 2 );
    CHECK( report.ok() );
    // Landing, the gauge screen, the pane and Settings, in three passes.
    CHECK( report.visited >= 12 );

    // A custom type nothing made is caught, in every pass.
    forget = true;
    const sq::walk::Report broken = sq::walk::walk( the_app, options );
    CHECK( !broken.ok() && broken.missing >= 3 );
    CHECK( std::ranges::any_of( broken.problems, []( const std::string &p ) {
        return p.find( "unmade" ) != std::string::npos;
    } ) );

    std::filesystem::remove_all( local );
    std::printf( "walk_test: ok (%zu visited)\n", report.visited );
    return 0;
}
