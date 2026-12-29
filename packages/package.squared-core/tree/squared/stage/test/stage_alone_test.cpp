// An App with no layout files (7.1): nothing defines layouts::all(), so the
// framework's own, empty one links in its place. A C++ layout still shows, and
// a tap naming another layout says there is none. And each frame starts with
// the scratch taken back: sq::scratch() lasts one frame.

#include <stdio.h>

import sq.app;
import sq.assets;
import sq.files;
import sq.graphics;
import sq.gui;
import sq.memory;
import sq.stage;

import std;

/// The Stage's widgets, which only a test reaches (internal since 7.7).

struct sq::detail::StageProbe final
{
        static sq::gui::Ui *ui( sq::Stage &stage ) noexcept { return stage.ui(); }
};

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "stage_alone_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

std::array<sq::gui::LayoutNode, 4> nodes{};
std::array<char, 64> text{};
std::array<float, 1> numbers{};
sq::gui::Layout only;

std::string said;

void collect( void * /*context*/, std::string_view line ) noexcept
{
    said += line;
    said += '\n';
}

sq::App the_app;

} // namespace

void squared_main( sq::App &app )
{
    app.stage.push( only );
}

int main()
{
    sq::gui::LayoutWriter writer( nodes, text, numbers, "only" );
    writer.add<sq::gui::Button>( "Settings" ).tap( "push settings" );
    CHECK( writer.complete() );
    only = writer.layout();

    CHECK( sq::Stage::find( "only" ) == nullptr ); // no layout files: none to find

    sq::graphics::Context graphics;
    sq::graphics::ContextConfig config;
    config.logical_width = 720;
    config.logical_height = 1280;
    CHECK( graphics.create( config ) );
    sq::files::PosixFileSystemRoots roots;
    roots.internal_root = "no-such-directory"; // the skin is compiled in
    sq::files::PosixFileSystem files( roots );
    sq::assets::AssetManager cache( files );
    sq::app::Runtime runtime{ graphics, files, cache };

    sq::App &app = the_app;
    app.set_report( { .write = collect, .context = nullptr } );
    CHECK( app.create( runtime ) );
    app.resize( 720, 1280 );
    CHECK( app.stage.depth() == 1 && !app.stage.failed() );

    // Tap the button, which fills the screen's middle.
    sq::gui::Widget &root = *sq::detail::StageProbe::ui( app.stage )->content();
    const sq::gui::Actor &pressed = *root.child_at( 0 );
    sq::app::Event event;
    event.x = root.x() + pressed.x() + pressed.width() * 0.5F;
    event.y = root.y() + pressed.y() + pressed.height() * 0.5F;
    event.type = sq::app::Event::Type::PointerDown;
    app.handle_event( event );
    event.type = sq::app::Event::Type::PointerUp;
    app.handle_event( event );
    CHECK( said.find( "push settings: no layout or added screen is called that" ) !=
           std::string::npos );
    CHECK( app.stage.depth() == 1 );

    app.update( std::chrono::milliseconds( 16 ) );
    app.render( graphics );

    // What a frame (or the input before it) made in the scratch is gone
    // when the next frame starts; and low memory gives its pages back.
    sq::Arena &scratch = sq::scratch();
    static_cast<void>( scratch.push<std::byte>( 4 * sq::Arena::step ) );
    CHECK( scratch.used() >= 4 * sq::Arena::step );
    app.update( std::chrono::milliseconds( 16 ) );
    CHECK( scratch.used() < sq::Arena::step );
    CHECK( scratch.committed() >= 4 * sq::Arena::step );
    app.low_memory();
    app.update( std::chrono::milliseconds( 16 ) );
    CHECK( scratch.committed() <= 2 * sq::Arena::step );
    app.render( graphics );
    app.quit();
    app.dispose();
    std::printf( "stage_alone_test: ok\n" );
    return 0;
}
