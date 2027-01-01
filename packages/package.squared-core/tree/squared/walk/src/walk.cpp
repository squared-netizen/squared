module;

#include <signal.h>

module sq.walk;

import sq.app;
import sq.assets;
import sq.files;
import sq.graphics;
import sq.stage;
import std;

namespace sq::walk
{

struct Headless::Parts final
{
        explicit Parts( const Options &options )
            : files( roots( options ) )
            , cache( files )
            , runtime{ graphics, files, cache }
        {}

        static files::PosixFileSystemRoots roots( const Options &options )
        {
            files::PosixFileSystemRoots out;
            out.internal_root = options.assets;
            out.local_root = options.local;
            return out;
        }

        graphics::Context graphics;
        files::PosixFileSystem files;
        assets::AssetManager cache;
        app::Runtime runtime;
        int width = 0;
        int height = 0;
};

Headless::Headless( const Options &options )
    : parts_( std::make_unique<Parts>( options ) )
{
    // As Android's runtime has it in every app: writing to a program that has
    // gone is an error to read, not the app's end.
    static_cast<void>( ::signal( SIGPIPE, SIG_IGN ) );
    graphics::ContextConfig config;
    config.logical_width = options.pixel_width;
    config.logical_height = options.pixel_height;
    static_cast<void>( parts_->graphics.create( config ) );
    parts_->width = options.pixel_width;
    parts_->height = options.pixel_height;
}

Headless::~Headless() = default;

void Headless::hear( void *context, std::string_view line ) noexcept
{
    // A test's log: out of memory here ends the test, as it should.
    static_cast<Headless *>( context )->said_.emplace_back( line );
}

bool Headless::open( App &app, std::span<const std::byte> kept )
{
    app.set_report( { .write = &Headless::hear, .context = this } );
    app.set_saved_state( kept );
    if( !app.create( parts_->runtime ) ) {
        return false;
    }
    app.surface_created( parts_->graphics );
    app.resize( parts_->width, parts_->height );
    return true;
}

void Headless::frame( App &app )
{
    app.update( std::chrono::milliseconds( 16 ) );
    app.render( parts_->graphics );
}

namespace
{

/// What the App keeps for Android, as its saved instance state asks it.
std::vector<std::byte> kept_for_android( App &app )
{
    std::vector<std::byte> out( App::saved_state_bytes );
    out.resize( app.save_state( out ) );
    return out;
}

/// The lines a pass said that tell of a custom type or screen nothing made.
void problems_said( const Headless &window, std::string_view pass, Report &report )
{
    for( const std::string &line : window.said() ) {
        if( line.find( "no custom type" ) != std::string::npos ||
            line.find( "not found by its name" ) != std::string::npos ||
            line.find( "is called that" ) != std::string::npos ) {
            report.problems.push_back( std::string( pass ) + ": " + line );
        }
    }
}

void pass( App &app, Headless &window, std::string_view which, Report &report )
{
    window.frame( app );
    const std::size_t root = app.stage.depth();
    std::array<std::string_view, 256> names{};
    const std::size_t count = std::min( app.stage.names( names ), names.size() );
    for( std::size_t i = 0; i < count; ++i ) {
        const std::string_view name = names[i];
        const std::size_t depth = app.stage.depth();
        const std::size_t panes = app.stage.panes();
        if( !app.stage.visit( name ) ) {
            report.problems.push_back( std::string( which ) + ": " + std::string( name ) +
                                       " would not show" );
            continue;
        }
        ++report.visited;
        window.frame( app );
        // Back to where it was: a pane closes, a screen is left.
        while( app.stage.panes() > panes || app.stage.depth() > depth ) {
            if( !app.stage.back() ) {
                break;
            }
            window.frame( app );
        }
    }
    if( app.stage.depth() != root ) {
        report.problems.push_back( std::string( which ) + ": the walk ended " +
                                   std::to_string( app.stage.depth() ) + " screens deep, not " +
                                   std::to_string( root ) );
    }
    problems_said( window, which, report );
}

} // namespace

Report walk( App &app, const Headless::Options &options )
{
    Report report;
    const std::size_t missing = app.stage.missing_names();
    {
        Headless first( options );
        if( !first.open( app ) ) {
            report.problems.emplace_back( "the first launch: create failed" );
            return report;
        }
        pass( app, first, "the first launch", report );
        // A rotation: the activity goes and comes back; the launch stays.
        const std::vector<std::byte> kept = kept_for_android( app );
        app.dispose();
        Headless again( options );
        if( !again.open( app, kept ) ) {
            report.problems.emplace_back( "an activity made again: create failed" );
            return report;
        }
        pass( app, again, "an activity made again", report );
        // A quit: the next launch in this process runs squared_main again.
        app.quit();
        app.dispose();
    }
    Headless second( options );
    if( !second.open( app ) ) {
        report.problems.emplace_back( "the second launch: create failed" );
        return report;
    }
    pass( app, second, "the second launch", report );
    app.quit();
    app.dispose();
    report.missing = app.stage.missing_names() - missing;
    return report;
}

} // namespace sq::walk
