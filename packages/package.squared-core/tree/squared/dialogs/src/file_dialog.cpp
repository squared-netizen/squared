// sq::FileDialog and its pane's view (file_dialog.cppm says what is here).

module sq.dialogs;

import std;
import sq.files;
import sq.gui;
import sq.stage;

namespace sq
{

namespace
{

/// The dialog showing: one at a time.
std::optional<FileDialog> the_dialog;

constexpr float padding = 14.0F;
constexpr float spacing = 8.0F;

/// `text`, lowercase (ASCII): names and endings compare in any case.
std::string lower( std::string_view text )
{
    std::string out( text );
    for( char &c : out ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return out;
}

/// Whether `name` ends in one of `extensions` (any case); true when there are none.
bool has_extension( std::string_view name, const std::vector<std::string> &extensions )
{
    if( extensions.empty() ) {
        return true;
    }
    const std::string low = lower( name );
    return std::ranges::any_of( extensions, [&low]( const std::string &e ) {
        const std::string ext = lower( e );
        return low.size() > ext.size() && low.ends_with( ext );
    } );
}

/// A path, with no `.`, `..` or doubled `/` (and no `/` at the end but the top's).
std::string normal( const std::filesystem::path &path )
{
    std::string out = path.lexically_normal().string();
    while( out.size() > 1 && out.ends_with( '/' ) ) {
        out.pop_back();
    }
    return out.empty() ? std::string( "/" ) : out;
}

/// Shown again: the pane closed and opened, built from the dialog as it is now.
/// The pane's parts a choice changes: one dialog at a time, so one set.
struct Parts final
{
        FilesView *files = nullptr;
        gui::Label *chosen = nullptr;
        gui::Label *replaces = nullptr;
        gui::TextField *name = nullptr;
};
Parts parts;

/// The quiet lines under the files: what would be chosen now, and whether
/// saving replaces a file there. Always there, one line each, so nothing
/// moves as they change.
void show_choice()
{
    FileDialog *dialog = FileDialog::current();
    if( dialog == nullptr || parts.files == nullptr ) {
        return;
    }
    const std::optional<std::string> choice = dialog->choice();
    std::string said = choice.has_value() ? "Chosen: " + parts.files->place_path( *choice )
                       : dialog->options().mode == FileDialogMode::open
                           ? std::string( "Choose a file" )
                           : std::string( "Type a name" );
    parts.chosen->set_text( said );
    if( parts.replaces != nullptr ) {
        parts.replaces->set_text( dialog->replaces() ? "Replaces the file there" : "" );
    }
}

/// A card chosen in the files: the dialog's folder and name follow it.
void card_chosen( void * /*context*/, FilesView &files, std::string_view path,
                  bool folder ) noexcept
{
    FileDialog *dialog = FileDialog::current();
    if( dialog == nullptr ) {
        return;
    }
    const std::filesystem::path at( path );
    if( folder ) {
        static_cast<void>( dialog->go( path ) );
    } else {
        static_cast<void>( dialog->go( at.parent_path().string() ) );
        dialog->set_name( at.filename().string() );
        if( parts.name != nullptr ) {
            parts.name->set_text( at.filename().string() );
        }
    }
    static_cast<void>( files );
    show_choice();
}

/// The tree's top moved, nothing chosen in it: the dialog's folder is the top.
void root_moved( void * /*context*/, FilesView &files, std::string_view path ) noexcept
{
    if( FileDialog *dialog = FileDialog::current(); dialog != nullptr && files.chosen().empty() ) {
        static_cast<void>( dialog->go( path ) );
        show_choice();
    }
}

/// The chosen file tapped again (open): chosen, as Open does.
void card_opened( void *context, FilesView & /*files*/, std::string_view /*path*/ ) noexcept
{
    FileDialog *dialog = FileDialog::current();
    if( dialog != nullptr && dialog->options().mode == FileDialogMode::open ) {
        static_cast<void>( dialog->finish( *static_cast<Stage *>( context ), true ) );
    }
}

/// A file name being typed (save): kept when the field's edit is finished.
void name_committed( void * /*context*/, gui::TextField &field )
{
    if( FileDialog *dialog = FileDialog::current(); dialog != nullptr ) {
        dialog->set_name( field.text() );
        show_choice();
    }
}

gui::DrawablePtr stage_icon( void *stage, std::string_view name )
{
    return static_cast<Stage *>( stage )->icon_named( name );
}

/// The pane's view: squared's file widget (FilesView), and the dialog's own
/// lines and buttons under it. Made once: a tap changes it in place.
std::unique_ptr<gui::Widget> make_view( Stage &stage )
{
    FileDialog *dialog = FileDialog::current();
    if( dialog == nullptr ) {
        return nullptr;
    }
    const FileDialogOptions &options = dialog->options();
    parts = {};
    auto column = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    column->set_padding( padding );
    column->set_spacing( spacing );

    if( !options.title.empty() ) {
        static_cast<void>( column->add( std::make_unique<gui::Label>( options.title ) ) );
    }

    FilesViewOptions view;
    view.root = dialog->folder();
    view.places = options.places;
    view.extensions = options.extensions;
    view.hidden = options.hidden;
    view.folders_only = options.mode == FileDialogMode::folder;
    view.icons = &stage_icon;
    view.icons_context = &stage;
    auto files = std::make_unique<FilesView>( std::move( view ) );
    parts.files = files.get();
    files->set_on_choose( &card_chosen, nullptr );
    files->set_on_root( &root_moved, nullptr );
    files->set_on_open( &card_opened, &stage );
    static_cast<void>( column->add( std::move( files ), 1.0F ) );

    auto chosen = std::make_unique<gui::Label>();
    chosen->set_muted( true );
    chosen->set_overflow( gui::TextOverflow::ellipsis );
    parts.chosen = chosen.get();
    static_cast<void>( column->add( std::move( chosen ) ) );

    // Save: the name, and whether it replaces a file.
    if( options.mode == FileDialogMode::save ) {
        auto row = std::make_unique<gui::LinearLayout>( gui::Direction::horizontal );
        row->set_padding( 0.0F );
        row->set_spacing( spacing );
        static_cast<void>( row->add( std::make_unique<gui::Label>( "Name" ) ) );
        auto name = std::make_unique<gui::TextField>( dialog->name() );
        parts.name = name.get();
        name->set_on_commit( &name_committed, nullptr );
        static_cast<void>( row->add( std::move( name ), 1.0F ) );
        static_cast<void>( column->add( std::move( row ) ) );
        auto replaces = std::make_unique<gui::Label>();
        replaces->set_muted( true );
        parts.replaces = replaces.get();
        static_cast<void>( column->add( std::move( replaces ) ) );
    }

    // Cancel, and the choice.
    auto buttons = std::make_unique<gui::LinearLayout>( gui::Direction::horizontal );
    buttons->set_padding( 0.0F );
    buttons->set_spacing( spacing );
    auto cancel = std::make_unique<gui::Button>( "Cancel" );
    cancel->set_on_click( [&stage] {
        if( FileDialog *d = FileDialog::current(); d != nullptr ) {
            static_cast<void>( d->finish( stage, false ) );
        }
    } );
    static_cast<void>( buttons->add( std::move( cancel ) ) );
    const char *act = options.mode == FileDialogMode::open   ? "Open"
                      : options.mode == FileDialogMode::save ? "Save"
                                                             : "Use this folder";
    auto choose = std::make_unique<gui::Button>( act );
    choose->set_on_click( [&stage] {
        FileDialog *d = FileDialog::current();
        if( d == nullptr ) {
            return;
        }
        if( parts.name != nullptr ) {
            d->set_name( parts.name->text() ); // what is typed, finished or not
        }
        if( !d->finish( stage, true ) ) {
            show_choice(); // nothing to choose: the line says what is missing
        }
    } );
    static_cast<void>( buttons->add( std::move( choose ), 1.0F ) );
    static_cast<void>( column->add( std::move( buttons ) ) );
    show_choice();
    return column;
}

} // namespace

FileDialog::FileDialog( FileDialogOptions options )
    : options_( std::move( options ) )
    , name_( options_.mode == FileDialogMode::save ? options_.name : std::string() )
{
    std::string start = options_.folder;
    if( start.empty() && !options_.places.empty() ) {
        start = options_.places.front().path;
    }
    if( start.empty() || !go( start ) ) {
        static_cast<void>( go( "/" ) );
    }
}

bool FileDialog::show( Stage &stage, FileDialogOptions options )
{
    // One at a time. A dialog whose pane went without an answer (Back, the
    // pane's close button, or its launch ended) is forgotten here: until
    // December 2026 it stayed, and every later show was refused.
    if( the_dialog.has_value() && stage.pane_open( FileDialogPane::name ) ) {
        return false;
    }
    the_dialog.reset();
    if( options.places.empty() ) {
        options.places = places_of( stage );
    }
    the_dialog.emplace( std::move( options ) );
    static_cast<void>( stage.custom( "file_dialog_view", &make_view ) );
    if( !stage.open<FileDialogPane>() ) {
        the_dialog.reset();
        return false;
    }
    return true;
}

FileDialog *FileDialog::current() noexcept
{
    return the_dialog.has_value() ? &*the_dialog : nullptr;
}

namespace
{

/// Whether `path` is a folder this app can list.
bool readable_folder( const std::string &path )
{
    std::error_code ec;
    if( path.empty() || !std::filesystem::is_directory( path, ec ) ) {
        return false;
    }
    std::filesystem::directory_iterator it( path, ec );
    return !ec;
}

/// Shared storage itself (Android's /storage/emulated/0): above the app's
/// own folder in it (…/Android/data/<app>/files), or $EXTERNAL_STORAGE. An
/// app that may read it (sqterm: READ_EXTERNAL_STORAGE) gets it; one that
/// may not, its own folder there.
std::string shared_storage( const std::string &app_external )
{
    const std::size_t at = app_external.find( "/Android/data/" );
    if( at != std::string::npos && at > 0 ) {
        std::string root = app_external.substr( 0, at );
        if( readable_folder( root ) ) {
            return root;
        }
    }
    if( const char *named = std::getenv( "EXTERNAL_STORAGE" ); named != nullptr ) {
        if( readable_folder( named ) ) {
            return named;
        }
    }
    return app_external;
}

} // namespace

std::string FileDialog::shared_folder( Stage &stage )
{
    files::FileSystem *fs = stage.files();
    if( fs == nullptr ) {
        return {};
    }
    const std::string external = fs->resolve_platform_path( files::FileType::External, "" );
    if( external.empty() ) {
        return {};
    }
    const std::string shared = shared_storage( external );
    return readable_folder( shared ) ? normal( shared ) : std::string();
}

std::vector<FilePlace> FileDialog::places_of( Stage &stage )
{
    std::vector<FilePlace> out;
    if( files::FileSystem *fs = stage.files(); fs != nullptr ) {
        const std::string local = fs->resolve_platform_path( files::FileType::Local, "" );
        if( readable_folder( local ) ) {
            out.push_back( { "App", normal( local ) } );
        }
        if( const std::string shared = shared_folder( stage ); !shared.empty() ) {
            out.push_back( { "Shared", shared } );
        }
        const std::string given = fs->resolve_platform_path( files::FileType::Internal, "" );
        if( readable_folder( given ) ) {
            out.push_back( { "Given", normal( given ) } );
        }
    }
    out.push_back( { "Top", "/" } );
    return out;
}

bool FileDialog::go( std::string_view path )
{
    std::error_code ec;
    const std::filesystem::path where( path );
    if( path.empty() || !where.is_absolute() || !std::filesystem::is_directory( where, ec ) ) {
        return false;
    }
    folder_ = normal( where );
    if( options_.mode == FileDialogMode::open ) {
        name_.clear(); // a file chosen was the other folder's
    }
    refresh();
    return true;
}

bool FileDialog::enter( std::string_view name )
{
    if( name.empty() || name == "." || name == ".." ||
        name.find( '/' ) != std::string_view::npos ) {
        return false;
    }
    return go( ( std::filesystem::path( folder_ ) / name ).string() );
}

bool FileDialog::up()
{
    if( folder_ == "/" ) {
        return false;
    }
    return go( std::filesystem::path( folder_ ).parent_path().string() );
}

void FileDialog::refresh()
{
    entries_.clear();
    problem_.clear();
    std::error_code ec;
    std::filesystem::directory_iterator it( folder_, ec );
    if( ec ) {
        problem_ = "Cannot read this folder: " + ec.message();
        return;
    }
    std::size_t left_out = 0;
    for( const std::filesystem::directory_iterator end; it != end; it.increment( ec ) ) {
        if( ec ) {
            problem_ = "Not all of this folder could be read: " + ec.message();
            break;
        }
        std::string name = it->path().filename().string();
        if( !options_.hidden && name.starts_with( '.' ) ) {
            continue;
        }
        std::error_code type_ec;
        const bool folder = it->is_directory( type_ec ); // a link to a folder is one
        if( !folder && ( options_.mode == FileDialogMode::folder ||
                         !has_extension( name, options_.extensions ) ) ) {
            continue;
        }
        if( entries_.size() == max_entries ) {
            ++left_out;
            continue;
        }
        entries_.push_back( { std::move( name ), folder } );
    }
    if( left_out > 0 ) {
        problem_ = std::format( "{} more not shown", left_out );
    }
    std::ranges::sort( entries_, []( const FileDialogEntry &a, const FileDialogEntry &b ) {
        if( a.folder != b.folder ) {
            return a.folder;
        }
        const std::string la = lower( a.name );
        const std::string lb = lower( b.name );
        return la != lb ? la < lb : a.name < b.name;
    } );
}

void FileDialog::set_name( std::string_view name )
{
    name_ = name;
}

std::optional<std::string> FileDialog::choice() const
{
    const std::filesystem::path here( folder_ );
    switch( options_.mode ) {
        case FileDialogMode::folder:
            return folder_;
        case FileDialogMode::open: {
            if( name_.empty() ) {
                return std::nullopt;
            }
            std::error_code ec;
            const std::filesystem::path file = here / name_;
            if( !std::filesystem::is_regular_file( file, ec ) ) {
                return std::nullopt;
            }
            return file.string();
        }
        case FileDialogMode::save: {
            if( name_.empty() || name_ == "." || name_ == ".." ||
                name_.find( '/' ) != std::string::npos ) {
                return std::nullopt;
            }
            std::string name = name_;
            if( !has_extension( name, options_.extensions ) ) {
                name += options_.extensions.front();
            }
            return ( here / name ).string();
        }
    }
    return std::nullopt;
}

bool FileDialog::replaces() const
{
    if( options_.mode != FileDialogMode::save ) {
        return false;
    }
    const std::optional<std::string> path = choice();
    std::error_code ec;
    return path.has_value() && std::filesystem::exists( *path, ec );
}

bool FileDialog::finish( Stage &stage, bool accept )
{
    const std::optional<std::string> chosen =
        accept ? choice() : std::optional<std::string>( std::string() );
    if( !chosen.has_value() ) {
        return false;
    }
    const FileChosen tell = options_.chosen;
    void *const context = options_.context;
    if( the_dialog.has_value() && &*the_dialog == this ) {
        static_cast<void>( stage.close() );
        the_dialog.reset(); // `this` is gone: only the copies above from here
    }
    if( tell != nullptr ) {
        tell( context, *chosen ); // after: the app may show another
    }
    return true;
}

void FileDialogPane::build( gui::LayoutWriter &root )
{
    root.add_custom( "file_dialog_view" ).grow();
}

} // namespace sq
