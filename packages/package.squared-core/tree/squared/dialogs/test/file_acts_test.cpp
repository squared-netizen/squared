// What sq::FilesView does with files (`acts`), on a screen, by a finger: a
// card held shows its menu, and is not tapped; New folder, Rename and Delete
// change the folder and the cards; New file is the file dialog in create
// mode, over the screen, its file made, shown and told; Import copies a file
// in; a dialog's own cards rename and delete too, and the dialog follows.

#include <stdio.h>
#include <stdlib.h>

import sq.app;
import sq.dialogs;
import sq.gui;
import sq.stage;
import sq.walk;

import std;

/// The Stage's widgets, which only a test reaches.
struct sq::detail::StageProbe final
{
        static sq::gui::Ui *ui( sq::Stage &stage ) noexcept { return stage.ui(); }
};

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "file_acts_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

namespace fs = std::filesystem;

sq::App the_app;
fs::path home;
sq::FilesView *the_view = nullptr;

struct Told
{
        std::string opened;
        std::string made;
        std::string from;
        std::string to;
        int moves = 0;
};
Told told;

std::unique_ptr<sq::gui::Widget> make_files( sq::Stage &stage )
{
    sq::FilesViewOptions options;
    options.root = home.string();
    options.stage = &stage;
    options.acts = true;
    options.kinds = {
        { .name = "Note", .extension = ".md", .text = "# {name}\n" },
        { .name = "Script", .extension = ".lua", .text = "-- {id}\nlocal M = {}\nreturn M\n" }
    };
    auto view = std::make_unique<sq::FilesView>( std::move( options ) );
    view->set_on_open(
        []( void *, sq::FilesView &, std::string_view path ) noexcept { told.opened = path; },
        nullptr );
    view->set_on_made(
        []( void *, sq::FilesView &, std::string_view path ) noexcept { told.made = path; },
        nullptr );
    view->set_on_moved(
        []( void *, sq::FilesView &, std::string_view from, std::string_view to ) noexcept {
            told.from = from;
            told.to = to;
            ++told.moves;
        },
        nullptr );
    the_view = view.get();
    return view;
}

struct Files final
{
        static constexpr std::string_view name = "files";
        static void build( sq::gui::LayoutWriter &root ) { root.add_custom( "files" ).grow(); }
};

sq::walk::Headless *window = nullptr;
constexpr float window_width = 1080.0F;

sq::gui::Ui &ui()
{
    return *sq::detail::StageProbe::ui( the_app.stage );
}

void frames( int count = 4 )
{
    for( int i = 0; i < count; ++i ) {
        window->frame( the_app );
    }
}

/// A finger at (`x`, `y`) in the UI's units, as the platform reports it.
void touch( sq::app::Event::Type type, float x, float y )
{
    sq::app::Event event;
    event.type = type;
    // The root is the whole window, in the UI's units.
    const float scale = window_width / ui().content()->parent()->width();
    event.x = x * scale;
    event.y = y * scale;
    the_app.handle_event( event );
}

/// The widgets under `actor` that are `W`, in order.
template<typename W>
void collect( sq::gui::Actor &actor, std::vector<W *> &out )
{
    if( auto *found = dynamic_cast<W *>( &actor ); found != nullptr ) {
        out.push_back( found );
    }
    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ); group != nullptr ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            collect( *group->child_at( i ), out );
        }
    }
}

/// The one popup on top, as `W`.
template<typename W>
W *popup()
{
    return ui().top() != nullptr ? dynamic_cast<W *>( ui().top() ) : nullptr;
}

/// Everything the dialog's pane holds that is `W`.
template<typename W>
std::vector<W *> in_dialog()
{
    std::vector<W *> out;
    // The root holds the screen, then what is over it.
    auto *root = dynamic_cast<sq::gui::Group *>( ui().content()->parent() );
    CHECK( root != nullptr );
    for( std::size_t i = 0; i < root->child_count(); ++i ) {
        if( root->child_at( i ) != ui().content() ) {
            collect( *root->child_at( i ), out );
        }
    }
    return out;
}

void click( std::string_view label )
{
    for( sq::gui::Button *button : in_dialog<sq::gui::Button>() ) {
        if( button->text() == label ) {
            const sq::gui::Rectangle at = sq::gui::root_bounds( *button );
            const float x = at.x + ( at.width / 2.0F );
            const float y = at.y + ( at.height / 2.0F );
            touch( sq::app::Event::Type::PointerDown, x, y );
            touch( sq::app::Event::Type::PointerUp, x, y );
            return;
        }
    }
    std::fprintf( stderr, "no button %s\n", std::string( label ).c_str() );
    std::abort();
}

/// `path`'s card held still under a finger until its menu shows.
sq::gui::ContextMenu *hold( sq::FilesView &view, const fs::path &path )
{
    const sq::gui::Card *card = view.card_of( path.string() );
    CHECK( card != nullptr );
    const sq::gui::Rectangle at = sq::gui::root_bounds( *card );
    const float x = at.x + 30.0F;
    const float y = at.y + 12.0F;
    touch( sq::app::Event::Type::PointerDown, x, y );
    for( int i = 0; i < 100 && popup<sq::gui::ContextMenu>() == nullptr; ++i ) {
        std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
        frames( 1 );
    }
    CHECK( popup<sq::gui::ContextMenu>() != nullptr );
    touch( sq::app::Event::Type::PointerUp, x, y );
    frames();
    return popup<sq::gui::ContextMenu>();
}

void choose( std::string_view label )
{
    auto *menu = popup<sq::gui::ContextMenu>();
    CHECK( menu != nullptr );
    for( std::uint32_t i = 0; i < 16; ++i ) {
        if( menu->label_at( i ) == label ) {
            const sq::gui::Rectangle at = sq::gui::root_bounds( *menu );
            const sq::gui::Rectangle item = menu->item_bounds( i );
            const float x = at.x + ( item.width / 2.0F );
            const float y = at.y + item.y + ( item.height / 2.0F );
            touch( sq::app::Event::Type::PointerDown, x, y );
            touch( sq::app::Event::Type::PointerUp, x, y );
            frames();
            return;
        }
    }
    std::fprintf( stderr, "no item %s\n", std::string( label ).c_str() );
    std::abort();
}

void name_it( std::string_view name )
{
    auto *sheet = popup<sq::gui::Sheet>();
    CHECK( sheet != nullptr && sheet->field() != nullptr );
    sheet->field()->set_text( name );
    CHECK( sheet->run( 0 ) );
    frames();
}

std::string read( const fs::path &file )
{
    std::ifstream in( file, std::ios::binary );
    return { std::istreambuf_iterator<char>( in ), {} };
}

} // namespace

void squared_main( sq::App &app )
{
    CHECK( app.stage.custom( "files", &make_files ) );
    CHECK( app.stage.add<Files>() );
    app.stage.push<Files>();
}

int main()
{
    const char *tmp = std::getenv( "TMPDIR" );
    const fs::path base = fs::path( tmp != nullptr ? tmp : "/tmp" ) /
                          ( "sq-file-acts-test-" + std::to_string( std::random_device{}() ) );
    home = base / "home";
    fs::create_directories( home / "docs" / "deep" );
    fs::create_directories( base / "local" );
    std::ofstream( home / "docs" / "a.txt" ) << "a";
    std::ofstream( home / "b.txt" ) << "b";
    std::ofstream( base / "local" / "far.txt" ) << "far";

    sq::walk::Headless::Options options;
    options.local = ( base / "local" ).string();
    sq::walk::Headless headless( options );
    window = &headless;
    CHECK( headless.open( the_app ) );
    frames();
    CHECK( the_view != nullptr && the_view->card_of( ( home / "docs" ).string() ) != nullptr );

    // Held: its menu, and it is not tapped (the folder stays shut, nothing chosen).
    sq::gui::ContextMenu *menu = hold( *the_view, home / "docs" );
    CHECK( menu != nullptr && menu->title() == "home/docs/" );
    CHECK( !the_view->is_open( ( home / "docs" ).string() ) && the_view->chosen().empty() );
    // New folder in it: made, and shown and chosen, its folder opened down to it.
    choose( "New folder\u2026" );
    name_it( "maps" );
    CHECK( fs::is_directory( home / "docs" / "maps" ) );
    CHECK( the_view->chosen() == ( home / "docs" / "maps" ).string() );
    // There already, and no name: said, nothing made.
    static_cast<void>( hold( *the_view, home / "docs" ) );
    choose( "New folder\u2026" );
    name_it( "a.txt" );
    CHECK( read( home / "docs" / "a.txt" ) == "a" );

    // A finger that moves, or lifts at once, is no hold: a tap taps.
    {
        const sq::gui::Card *card = the_view->card_of( ( home / "b.txt" ).string() );
        const sq::gui::Rectangle at = sq::gui::root_bounds( *card );
        touch( sq::app::Event::Type::PointerDown, at.x + 30.0F, at.y + 12.0F );
        frames( 2 );
        touch( sq::app::Event::Type::PointerUp, at.x + 30.0F, at.y + 12.0F );
        frames();
        CHECK( popup<sq::gui::ContextMenu>() == nullptr );
        CHECK( the_view->chosen() == ( home / "b.txt" ).string() );
    }
    // The chosen card's own buttons: Open, Copy path, Rename, More….
    CHECK( the_view->card_of( ( home / "b.txt" ).string() )->actions().size() == 4 );
    the_view->tap_action( 0 );
    CHECK( told.opened == ( home / "b.txt" ).string() );

    // Renamed: an open folder stays open, what was open in it too, and the app told.
    the_view->toggle( ( home / "docs" / "deep" ).string() );
    static_cast<void>( hold( *the_view, home / "docs" ) );
    choose( "Rename\u2026" );
    CHECK( popup<sq::gui::Sheet>()->field()->text() == "docs" );
    name_it( "papers" );
    CHECK( fs::exists( home / "papers" / "a.txt" ) && !fs::exists( home / "docs" ) );
    CHECK( told.moves == 1 && told.from == ( home / "docs" ).string() &&
           told.to == ( home / "papers" ).string() );
    CHECK( the_view->is_open( ( home / "papers" ).string() ) &&
           the_view->is_open( ( home / "papers" / "deep" ).string() ) );
    CHECK( the_view->chosen() == ( home / "papers" ).string() );
    // Onto a name that is there: refused.
    static_cast<void>( hold( *the_view, home / "b.txt" ) );
    choose( "Rename\u2026" );
    name_it( "papers" );
    CHECK( fs::is_regular_file( home / "b.txt" ) && told.moves == 1 );

    // Deleted: asked once more; a tap away keeps it.
    static_cast<void>( hold( *the_view, home / "papers" / "maps" ) );
    choose( "Delete\u2026" );
    CHECK( popup<sq::gui::ContextMenu>()->title() == "Delete maps/ and everything in it?" );
    popup<sq::gui::ContextMenu>()->close();
    frames();
    CHECK( fs::exists( home / "papers" / "maps" ) );
    static_cast<void>( hold( *the_view, home / "papers" / "maps" ) );
    choose( "Delete\u2026" );
    choose( "Delete" );
    CHECK( !fs::exists( home / "papers" / "maps" ) && told.moves == 2 && told.to.empty() );
    CHECK( the_view->card_of( ( home / "papers" / "maps" ).string() ) == nullptr );

    // The top folder has a menu too (the header's More…), with no Rename or Delete.
    the_view->open_menu( home.string(), 40.0F, 200.0F );
    frames();
    CHECK( popup<sq::gui::ContextMenu>()->item_count() == 4 );
    choose( "New file\u2026" );
    // New: the dialog over the screen, the app's kinds, the name followed as
    // it is typed.
    CHECK( sq::FileDialog::current() != nullptr );
    CHECK( sq::FileDialog::current()->folder() == home.string() );
    CHECK( in_dialog<sq::gui::Choice>().size() == 1 &&
           in_dialog<sq::gui::Choice>()[0]->items().size() == 4 );
    in_dialog<sq::gui::Choice>()[0]->set_selected( 1 );
    in_dialog<sq::gui::TextField>().back()->set_text( "my-mod" );
    frames();
    const auto says = []( std::string_view part ) {
        return std::ranges::any_of( in_dialog<sq::gui::Label>(), [part]( const auto *label ) {
            return label->text().contains( part );
        } );
    };
    CHECK( says( "my-mod.lua" ) && says( "-- my_mod\nlocal M = {}\nreturn M" ) );
    click( "Create" );
    frames();
    CHECK( sq::FileDialog::current() == nullptr );
    CHECK( read( home / "my-mod.lua" ) == "-- my_mod\nlocal M = {}\nreturn M\n" );
    CHECK( told.made == ( home / "my-mod.lua" ).string() && the_view->chosen() == told.made );

    // One there already: the dialog says so, and stays.
    the_view->ask_new( home.string() );
    frames();
    in_dialog<sq::gui::Choice>()[0]->set_selected( 1 );
    in_dialog<sq::gui::TextField>().back()->set_text( "my-mod" );
    frames();
    CHECK( says( "my-mod.lua is there already" ) );
    click( "Create" );
    frames();
    CHECK( sq::FileDialog::current() != nullptr && says( "my-mod.lua is there already" ) );

    // In a dialog a card has the menu too, without what opens another dialog;
    // the folder the dialog is in renamed: it follows.
    {
        std::vector<sq::FilesView *> views = in_dialog<sq::FilesView>();
        CHECK( views.size() == 1 );
        views[0]->tap( ( home / "papers" ).string() );
        frames();
        CHECK( sq::FileDialog::current()->folder() == ( home / "papers" ).string() );
        views[0]->open_menu( ( home / "papers" ).string(), 60.0F, 300.0F );
        frames();
        CHECK( popup<sq::gui::ContextMenu>()->item_count() == 4 );
        choose( "Rename\u2026" );
        name_it( "sheets" );
        CHECK( fs::exists( home / "sheets" ) );
        CHECK( sq::FileDialog::current()->folder() == ( home / "sheets" ).string() );
    }
    click( "Cancel" );
    frames();
    CHECK( sq::FileDialog::current() == nullptr );

    // Import: a file from elsewhere copied in, shown and chosen.
    the_view->refresh();
    frames();
    static_cast<void>( hold( *the_view, home / "sheets" ) );
    choose( "Import\u2026" );
    CHECK( sq::FileDialog::current() != nullptr );
    CHECK( sq::FileDialog::current()->go( ( base / "local" ).string() ) );
    sq::FileDialog::current()->set_name( "far.txt" );
    click( "Open" );
    frames();
    CHECK( read( home / "sheets" / "far.txt" ) == "far" );
    CHECK( the_view->chosen() == ( home / "sheets" / "far.txt" ).string() );
    CHECK( told.made == ( home / "my-mod.lua" ).string() ); // imported, not made

    // A dialog for the same purpose starts where the last one ended.
    {
        sq::FileDialogOptions first;
        first.purpose = "export";
        CHECK( sq::FileDialog::show( the_app.stage, first ) );
        CHECK( sq::FileDialog::current()->folder() == ( base / "local" ).string() ); // App
        CHECK( sq::FileDialog::current()->go( home.string() ) );
        sq::FileDialog::current()->set_name( "b.txt" );
        CHECK( sq::FileDialog::current()->finish( the_app.stage, true ) );
        frames();
        CHECK( sq::FileDialog::show( the_app.stage, first ) );
        CHECK( sq::FileDialog::current()->folder() == home.string() );
        CHECK( sq::FileDialog::current()->finish( the_app.stage, false ) );
        frames();
        first.purpose = "import";
        CHECK( sq::FileDialog::show( the_app.stage, first ) );
        CHECK( sq::FileDialog::current()->folder() == ( base / "local" ).string() );
        CHECK( sq::FileDialog::current()->finish( the_app.stage, false ) );
        frames();
    }

    the_app.dispose();
    fs::remove_all( base );
    std::puts( "file_acts_test: ok" );
    return 0;
}
