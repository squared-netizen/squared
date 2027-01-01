// sq::FileDialog without a window: a folder listed (folders first, by name in
// any case; hidden names and other endings left out), gone into and out of,
// and what each mode chooses; the app told the choice, or that it was
// cancelled.

#include <stdio.h>

import sq.app;
import sq.dialogs;
import sq.function;
import sq.gui;
import sq.messaging;
import sq.stage;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "file_dialog_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

sq::App the_app;

std::string told;
int tells = 0;
void chosen( void *context, std::string_view path ) noexcept
{
    told = path;
    tells += *static_cast<int *>( context );
}

void touch( const std::filesystem::path &file )
{
    std::ofstream( file ) << "x";
}

std::vector<std::string> names( const sq::FileDialog &dialog )
{
    std::vector<std::string> out;
    for( const sq::FileDialogEntry &e : dialog.entries() ) {
        out.push_back( e.folder ? e.name + "/" : e.name );
    }
    return out;
}

} // namespace

/// A screen for the dialog's pane to open over.
struct Under final
{
        static constexpr std::string_view name = "under";
        static void build( sq::gui::LayoutWriter & /*root*/ ) {}
};

/// Asks for a .sq file when told to, by the service alone.
inline constexpr sq::messaging::Key<void, sq::messaging::do_> ask_for{ "test.ask" };
struct Asks final
{
        static constexpr auto takes = sq::messaging::names_of( ask_for );
        explicit Asks( std::string folder )
            : folder_( std::move( folder ) )
        {}
        void receive( sq::messaging::Telegraph &t, const sq::messaging::Received &received )
        {
            if( received.answer ) {
                answers.emplace_back( received.as_text() );
                return;
            }
            CHECK( t.request( sq::messaging::service::file_open, ".sq", folder_ ).result ==
                   sq::messaging::SendResult::sent );
        }
        static inline std::vector<std::string> answers;

    private:
        std::string folder_;
};

void squared_main( sq::App & /*app*/ )
{}

int main()
{
    const char *tmp = std::getenv( "TMPDIR" );
    const std::filesystem::path base =
        std::filesystem::path( tmp != nullptr ? tmp : "/tmp" ) /
        ( "sq-file-dialog-test-" + std::to_string( std::random_device{}() ) );
    const std::filesystem::path dir = base / "exports";
    std::filesystem::create_directories( dir / "sub" );
    std::filesystem::create_directories( dir / "Zed" );
    std::filesystem::create_directories( dir / ".cache" );
    touch( dir / "b.sq" );
    touch( dir / "A.SQ" );
    touch( dir / "notes.txt" );
    touch( dir / ".hidden.sq" );
    touch( dir / "sq" ); // the ending alone is no name
    int one = 1;

    // Open: folders first, then the .sq files, any case; nothing chosen yet.
    {
        sq::FileDialogOptions options;
        options.folder = dir.string() + "/";
        options.extensions = { ".sq" };
        options.chosen = sq::bind_front<&chosen>( &one );
        sq::FileDialog dialog( std::move( options ) );
        CHECK( dialog.folder() == dir.string() );
        CHECK( names( dialog ) == std::vector<std::string>{ "sub/", "Zed/", "A.SQ", "b.sq" } );
        CHECK( dialog.problem().empty() && !dialog.choice().has_value() );
        dialog.set_name( "b.sq" );
        CHECK( dialog.choice() == ( dir / "b.sq" ).string() );
        dialog.set_name( "missing.sq" );
        CHECK( !dialog.choice().has_value() );

        // In and out; a folder left clears the file chosen in it.
        dialog.set_name( "b.sq" );
        CHECK( dialog.enter( "sub" ) && dialog.folder() == ( dir / "sub" ).string() );
        CHECK( dialog.entries().empty() && dialog.name().empty() );
        CHECK( dialog.up() && dialog.folder() == dir.string() );
        CHECK( !dialog.enter( ".." ) && !dialog.enter( "a/b" ) && !dialog.enter( "b.sq" ) );
        CHECK( !dialog.go( "relative/path" ) && !dialog.go( ( dir / "nothing" ).string() ) );
        CHECK( dialog.go( "/" ) && dialog.folder() == "/" && !dialog.up() );
        CHECK( dialog.go( dir.string() ) );

        // Hidden ones, when asked for.
        sq::FileDialogOptions all;
        all.folder = dir.string();
        all.extensions = { ".sq" };
        all.hidden = true;
        CHECK(
            names( sq::FileDialog( std::move( all ) ) ) ==
            std::vector<std::string>{ ".cache/", "sub/", "Zed/", ".hidden.sq", "A.SQ", "b.sq" } );

        // Chosen: told the path; cancelled: told nothing. Not shown, so no pane.
        dialog.set_name( "A.SQ" );
        CHECK( dialog.finish( the_app.stage, true ) && told == ( dir / "A.SQ" ).string() &&
               tells == 1 );
        CHECK( dialog.finish( the_app.stage, false ) && told.empty() && tells == 2 );
        dialog.set_name( "missing.sq" );
        CHECK( !dialog.finish( the_app.stage, true ) && tells == 2 );
        CHECK( sq::FileDialog::current() == nullptr );
    }

    // Save: the name gets the ending; what it would replace is said.
    {
        sq::FileDialogOptions options;
        options.mode = sq::FileDialogMode::save;
        options.folder = dir.string();
        options.name = "export";
        options.extensions = { ".sq" };
        sq::FileDialog dialog( std::move( options ) );
        CHECK( dialog.name() == "export" && dialog.choice() == ( dir / "export.sq" ).string() );
        CHECK( !dialog.replaces() );
        dialog.set_name( "b" );
        CHECK( dialog.choice() == ( dir / "b.sq" ).string() && dialog.replaces() );
        dialog.set_name( "Mine.SQ" );
        CHECK( dialog.choice() == ( dir / "Mine.SQ" ).string() );
        for( const char *bad : { "", ".", "..", "a/b" } ) {
            dialog.set_name( bad );
            CHECK( !dialog.choice().has_value() && !dialog.replaces() );
        }
    }

    // Folder: folders only; the folder shown is the choice.
    {
        sq::FileDialogOptions options;
        options.mode = sq::FileDialogMode::folder;
        options.folder = dir.string();
        sq::FileDialog dialog( std::move( options ) );
        CHECK( names( dialog ) == std::vector<std::string>{ "sub/", "Zed/" } );
        CHECK( dialog.choice() == dir.string() );
    }

    // Create: the app's kinds, then Any file and Folder; the name gets the
    // kind's ending and fills its first lines; made as it is accepted, and
    // never over what is there.
    {
        const std::filesystem::path games = base / "my-games";
        std::filesystem::create_directories( games );
        const auto read = []( const std::filesystem::path &file ) {
            std::ifstream in( file, std::ios::binary );
            return std::string( std::istreambuf_iterator<char>( in ), {} );
        };
        sq::FileDialogOptions options;
        options.mode = sq::FileDialogMode::create;
        options.folder = games.string();
        options.kinds = { { .name = "Module partition",
                            .extension = ".cppm",
                            .text = "export module {folder}:{id}; // {name} {other}\n" } };
        options.chosen = sq::bind_front<&chosen>( &one );
        told.clear();
        tells = 0;
        sq::FileDialog dialog( options );
        CHECK( dialog.kinds().size() == 3 && dialog.kind() == 0 );
        CHECK( dialog.kinds()[1].name == "Any file" && dialog.kinds()[2].folder );
        CHECK( !dialog.choice().has_value() && !dialog.finish( the_app.stage, true ) );
        CHECK( dialog.preview() == "export module my_games:name; // name {other}\n" );
        dialog.set_name( "2nd-map" );
        CHECK( dialog.choice() == ( games / "2nd-map.cppm" ).string() && !dialog.replaces() );
        const std::string lines = "export module my_games:_2nd_map; // 2nd-map {other}\n";
        CHECK( dialog.preview() == lines );
        CHECK( dialog.finish( the_app.stage, true ) && tells == 1 );
        CHECK( told == ( games / "2nd-map.cppm" ).string() && read( told ) == lines );

        // There already: not made, not told, its words kept, and why said.
        std::ofstream( games / "2nd-map.cppm", std::ios::trunc ) << "mine";
        dialog.set_name( "2nd-map.CPPM" );
        CHECK( dialog.choice() == ( games / "2nd-map.CPPM" ).string() ); // its own ending, kept
        dialog.set_name( "2nd-map.cppm" );
        CHECK( !dialog.finish( the_app.stage, true ) && tells == 1 );
        CHECK( dialog.problem() == "2nd-map.cppm is there already" );
        CHECK( read( games / "2nd-map.cppm" ) == "mine" );

        // Any file: any ending, and empty. A folder. One past the last: left out.
        dialog.set_kind( 1 );
        dialog.set_name( "notes.xyz" );
        CHECK( dialog.preview().empty() && dialog.finish( the_app.stage, true ) );
        CHECK( std::filesystem::is_regular_file( games / "notes.xyz" ) &&
               read( games / "notes.xyz" ).empty() );
        dialog.set_kind( 2 );
        dialog.set_kind( 3 );
        CHECK( dialog.kind() == 2 );
        dialog.set_name( "maps" );
        CHECK( dialog.finish( the_app.stage, true ) &&
               std::filesystem::is_directory( games / "maps" ) );
        CHECK( told == ( games / "maps" ).string() && tells == 3 );
        // Cancelled: nothing made.
        dialog.set_name( "none" );
        CHECK( dialog.finish( the_app.stage, false ) && told.empty() );
        CHECK( !std::filesystem::exists( games / "none" ) );
        // A folder that cannot be written in: said, and nothing told.
        CHECK( !sq::make_file( { .name = "Any file" }, base / "not-there" / "a" ).empty() );
    }

    // No folder given and no places: the top. A folder that cannot be: the top.
    {
        sq::FileDialog top( sq::FileDialogOptions{} );
        CHECK( top.folder() == "/" );
        sq::FileDialogOptions gone;
        gone.folder = ( base / "not-there" ).string();
        CHECK( sq::FileDialog( std::move( gone ) ).folder() == "/" );
    }

    // The app's places, with no window: the top alone.
    const std::vector<sq::FilePlace> places = sq::FileDialog::places_of( the_app.stage );
    CHECK( !places.empty() && places.back().path == "/" );

    // Shown, then closed by Back with no answer: the next show is not
    // refused (until December 2026 the dialog stayed, and every later
    // show was).
    {
        // With no screen, nothing to open over: refused, and said, at once.
        CHECK( !sq::FileDialog::show( the_app.stage, {} ) );
        CHECK( sq::FileDialog::current() == nullptr );
        CHECK( the_app.stage.add<Under>() );
        CHECK( the_app.stage.push<Under>() );
        sq::FileDialogOptions options;
        options.folder = dir.string() + "/";
        CHECK( sq::FileDialog::show( the_app.stage, options ) );
        CHECK( !sq::FileDialog::show( the_app.stage, options ) ); // one at a time
        CHECK( the_app.stage.back() );
        CHECK( sq::FileDialog::show( the_app.stage, options ) );
        CHECK( sq::FileDialog::current() != nullptr );
        CHECK( the_app.stage.back() );
    }

    // Back is an answer: cancelled, once. A choice is told once too.
    {
        std::vector<std::string> answers;
        sq::FileDialogOptions options;
        options.folder = dir.string() + "/";
        options.chosen = [&]( std::string_view path ) { answers.emplace_back( path ); };
        CHECK( sq::FileDialog::show( the_app.stage, options ) );
        CHECK( the_app.stage.back() );
        CHECK( ( answers == std::vector<std::string>{ "" } ) );
        CHECK( sq::FileDialog::current() == nullptr );
        CHECK( sq::FileDialog::show( the_app.stage, options ) );
        sq::FileDialog::current()->set_name( "b.sq" );
        CHECK( sq::FileDialog::current()->finish( the_app.stage, true ) );
        CHECK( answers.size() == 2 && answers.back().ends_with( "/b.sq" ) );
        CHECK( !the_app.stage.pane_open( sq::FileDialogPane::name ) );
    }

    // A model asks for a file and knows no dialog: provided for the app.
    {
        namespace service = sq::messaging::service;
        using sq::messaging::SendResult;
        CHECK( sq::FileDialog::provide( the_app.stage ) );
        CHECK( the_app.dispatcher().providers().size() == 3 );
        CHECK( the_app.launch<Asks>( sq::messaging::on_ui_thread, dir.string() ) );
        const auto frames = [] {
            for( int i = 0; i < 3; ++i ) {
                the_app.update( std::chrono::milliseconds( 16 ) );
            }
        };
        CHECK( the_app.telegraph().do_( ask_for ).result == SendResult::sent );
        frames();
        sq::FileDialog *dialog = sq::FileDialog::current();
        CHECK( dialog != nullptr &&
               dialog->options().extensions == std::vector<std::string>{ ".sq" } );
        CHECK( std::filesystem::equivalent( dialog->folder(), dir ) );
        // Asked again while it shows: cancelled at once, and no second one.
        CHECK( the_app.telegraph().do_( ask_for ).result == SendResult::sent );
        frames();
        CHECK( ( Asks::answers == std::vector<std::string>{ "" } ) );
        CHECK( sq::FileDialog::current() == dialog && the_app.stage.panes() == 1 );
        dialog->set_name( "b.sq" );
        CHECK( dialog->finish( the_app.stage, true ) );
        frames();
        CHECK( Asks::answers.size() == 2 && Asks::answers.back().ends_with( "/b.sq" ) );
        CHECK( the_app.stage.panes() == 0 );
    }

    std::filesystem::remove_all( base );
    std::puts( "file_dialog_test: ok" );
    return 0;
}
