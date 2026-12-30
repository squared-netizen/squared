// sq::FilesView without a window: a tree of cards, folders first; a tap
// opens a folder in place and the card tapped stays where it was on the
// screen; the header follows the folder at the top of the view; the search
// bar finds in the folder and below (words, or sqedit's match); paths read
// from their place.

#include <stdio.h>

import sq.dialogs;
import sq.function;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "files_view_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );        \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character.
class Recording final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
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

void touch( const std::filesystem::path &file )
{
    std::ofstream( file ) << "x";
}

struct Told
{
        std::string chosen;
        bool folder = false;
        std::string opened;
};

void chose( void *context, sq::FilesView & /*view*/, std::string_view path, bool folder ) noexcept
{
    auto &told = *static_cast<Told *>( context );
    told.chosen = path;
    told.folder = folder;
}

void opened( void *context, sq::FilesView & /*view*/, std::string_view path ) noexcept
{
    static_cast<Told *>( context )->opened = path;
}

/// One frame: act (what a tap asked), then laid out.
void frame( sq::FilesView &view, Painter &painter, const Skin &skin )
{
    view.act( 0.0 );
    view.validate_layout( painter, skin );
    view.act( 0.0 ); // the header follows what was laid out
}

[[nodiscard]] float top_of( const sq::FilesView &view, const std::string &path )
{
    const Card *card = view.card_of( path );
    CHECK( card != nullptr );
    return root_bounds( *card ).y;
}

} // namespace

int main()
{
    const char *tmp = std::getenv( "TMPDIR" );
    const std::filesystem::path base =
        std::filesystem::path( tmp != nullptr ? tmp : "/tmp" ) /
        ( "sq-files-view-test-" + std::to_string( std::random_device{}() ) );
    const std::filesystem::path app = base / "files";
    // Enough cards that the view scrolls: twenty folders, files in some.
    for( int i = 0; i < 20; ++i ) {
        std::filesystem::create_directories( app / std::format( "f{:02}", i ) );
    }
    std::filesystem::create_directories( app / "f05" / "deep" );
    for( int i = 0; i < 12; ++i ) {
        touch( app / "f05" / std::format( "save{:02}.sq", i ) );
    }
    touch( app / "f05" / "deep" / "notes.txt" );
    touch( app / "Zed.sq" );
    touch( app / "a.txt" );
    std::filesystem::create_directories( app / ".cache" );

    sq::FilesViewOptions options;
    options.places = { { "App", app.string() }, { "Top", "/" } };
    options.root = app.string() + "/";
    Told told;
    sq::FilesView view( std::move( options ) );
    view.set_on_choose( sq::bind_front<&chose>( &told ) );
    view.set_on_open( sq::bind_front<&opened>( &told ) );
    Recording painter;
    Skin skin;
    view.set_bounds( 0.0F, 0.0F, 480.0F, 400.0F );
    frame( view, painter, skin );

    // The root, from its place; folders first, then files, by name in any
    // case; hidden ones left out.
    CHECK( view.root() == app.string() );
    CHECK( view.place_path( app.string() ) == "App/" );
    CHECK( view.place_path( ( app / "f05" / "deep" ).string() ) == "App/f05/deep/" );
    CHECK( view.place_path( ( app / "a.txt" ).string() ) == "App/a.txt" );
    CHECK( view.header_folder() == app.string() && view.header_text() == "App/" );
    CHECK( view.card_count() == 22 ); // 20 folders and 2 files: only the root's
    CHECK( view.card_of( ( app / ".cache" ).string() ) == nullptr );
    CHECK( top_of( view, ( app / "f19" ).string() ) < top_of( view, ( app / "a.txt" ).string() ) );
    CHECK( top_of( view, ( app / "a.txt" ).string() ) <
           top_of( view, ( app / "Zed.sq" ).string() ) );

    // Scrolled down a little, f05 tapped: it opens under itself, it is
    // chosen, and it stays where it was on the screen.
    const std::string f05 = ( app / "f05" ).string();
    auto *pane = static_cast<ScrollPane *>( [&]() -> Actor * {
        // The cards' pane: the scroll pane holding the tree (the last child of the column).
        auto *screen = static_cast<Group *>( view.child_at( 0 ) );
        return screen->child_at( screen->child_count() - 1 );
    }() );
    pane->set_scroll_y( 120.0F );
    frame( view, painter, skin );
    const float before = top_of( view, f05 );
    view.card_of( f05 )->key_down( sq::app::Key::enter ); // a tap, as the keyboard gives it
    frame( view, painter, skin );
    CHECK( view.is_open( f05 ) && told.chosen == f05 && told.folder );
    CHECK( std::abs( top_of( view, f05 ) - before ) < 0.5F );
    CHECK( view.card_count() == 22 + 13 ); // its folder and twelve saves; nothing else made
    // Its files under it, in from it.
    const std::string save = ( app / "f05" / "save03.sq" ).string();
    CHECK( top_of( view, save ) > top_of( view, f05 ) );
    CHECK( root_bounds( *view.card_of( save ) ).x > root_bounds( *view.card_of( f05 ) ).x );

    // A file tapped: chosen, its card grows its lines under its title; it does not move.
    const float save_at = top_of( view, save );
    view.card_of( save )->key_down( sq::app::Key::enter );
    frame( view, painter, skin );
    CHECK( told.chosen == save && !told.folder && view.chosen() == save );
    CHECK( std::abs( top_of( view, save ) - save_at ) < 0.5F );
    CHECK( view.card_of( save )->lines().size() == 3 ); // ls -l, the path, the type
    CHECK( view.card_of( save )->lines()[1] == "App/f05/save03.sq" );
    // Tapped again: opened.
    view.card_of( save )->key_down( sq::app::Key::enter );
    frame( view, painter, skin );
    CHECK( told.opened == save );

    // The header follows the scroll: inside f05's files, it says App/f05/.
    pane->set_scroll_y( pane->scroll_y() + ( top_of( view, save ) - root_bounds( *pane ).y ) );
    frame( view, painter, skin );
    CHECK( view.header_folder() == f05 && view.header_text() == "App/f05/" );
    // Back at the top: App/.
    pane->set_scroll_y( 0.0F );
    frame( view, painter, skin );
    CHECK( view.header_text() == "App/" );

    // Shut again: its cards go; f05 stays where it was.
    const float shut_at = top_of( view, f05 );
    view.card_of( f05 )->key_down( sq::app::Key::enter );
    frame( view, painter, skin );
    CHECK( !view.is_open( f05 ) && view.card_count() == 22 );
    CHECK( std::abs( top_of( view, f05 ) - shut_at ) < 0.5F );

    // A search: in the root and below, shut folders too; words, then match.
    view.search().field().set_text( "notes" );
    frame( view, painter, skin );
    const std::string notes = ( app / "f05" / "deep" / "notes.txt" ).string();
    CHECK( view.card_count() == 1 && view.card_of( notes ) != nullptr );
    CHECK( view.card_of( notes )->lines().front() == "App/f05/deep/" );
    CHECK( view.search().said() == "1 found in App/" );
    view.search().field().set_text( "match '\"save\" %d+ \".sq\" !.'" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 12 );
    view.search().field().set_text( "sqedit match -v '\"f\"'" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 2 ); // a.txt and Zed.sq: every other path has an f in it
    // A folder found and tapped: shown in the tree, its folders opened down to it.
    view.search().field().set_text( "deep" );
    frame( view, painter, skin );
    const std::string deep = ( app / "f05" / "deep" ).string();
    CHECK( view.card_of( deep ) != nullptr );
    view.card_of( deep )->key_down( sq::app::Key::enter );
    frame( view, painter, skin );
    frame( view, painter, skin );
    CHECK( view.search().text().empty() && view.is_open( f05 ) && view.chosen() == deep );
    CHECK( view.header_folder() == f05 );

    // Up: the root's folder; a place: back.
    CHECK( view.up() && view.root() == base.string() && view.header_text() == base.string() + "/" );
    CHECK( view.set_root( app.string() ) && view.root() == app.string() );
    CHECK( !view.set_root( ( app / "nothing" ).string() ) && view.root() == app.string() );

    // Back: where it was before each of those, the last first; then none.
    CHECK( view.back() && view.root() == base.string() );
    CHECK( view.back() && view.root() == app.string() && !view.back() );

    // What a file is, with words or alone; one that is none says how it reads.
    view.search().field().set_text( "ext:sq,txt type:file" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 15 ); // twelve saves, notes, a.txt and Zed.sq
    CHECK( view.search().said() == "15 found in App/" );
    view.search().field().set_text( "ext:sq zed" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 1 && view.card_of( ( app / "Zed.sq" ).string() ) != nullptr );
    view.search().field().set_text( "ext:sq match '\"save0\" [1-3] \".sq\"'" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 3 );
    view.search().field().set_text( "size:big" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 0 && view.search().said().starts_with( "size: takes" ) );

    // A path typed: what it leads to, from a place or the top; a folder
    // there tapped is gone to.
    view.search().field().set_text( "App/f1" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 10 );
    view.search().field().set_text( "App/f05/deep/" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 1 && view.card_of( notes ) != nullptr );
    view.search().field().set_text( base.string().substr( 0, base.string().size() - 1 ) );
    frame( view, painter, skin );
    CHECK( view.card_of( base.string() ) != nullptr );
    view.card_of( base.string() )->key_down( sq::app::Key::enter );
    frame( view, painter, skin );
    frame( view, painter, skin );
    CHECK( view.root() == base.string() && view.search().text().empty() );
    CHECK( view.back() && view.root() == app.string() );
    view.search().field().set_text( "/no/such/pl" );
    frame( view, painter, skin );
    CHECK( view.card_count() == 0 && view.search().said() == "/no/such is no folder here" );
    view.search().field().set_text( "" );
    frame( view, painter, skin );
    CHECK( view.card_count() >= 22 && view.is_open( f05 ) ); // the tree, as it was

    // Folders only.
    sq::FilesViewOptions folders;
    folders.root = app.string();
    folders.folders_only = true;
    sq::FilesView only( std::move( folders ) );
    CHECK( only.card_count() == 20 && only.card_of( ( app / "a.txt" ).string() ) == nullptr );
    CHECK( only.place_path( ( app / "f01" ).string() ) ==
           "files/f01/" ); // no places: the root's name

    // Compact, and folders open from the start (an app's, kept across views).
    sq::FilesViewOptions kept;
    kept.root = app.string();
    kept.compact = true;
    kept.open = { f05 };
    sq::FilesView again( std::move( kept ) );
    CHECK( again.is_open( f05 ) && again.open_folders().contains( f05 ) );
    CHECK( again.card_of( f05 )->lines().empty() );

    std::filesystem::remove_all( base );
    std::puts( "files_view_test: ok" );
    return 0;
}
