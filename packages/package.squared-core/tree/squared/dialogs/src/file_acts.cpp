// What sq::FilesView does with files (`FilesViewOptions::acts`): New file,
// New folder, Import, Copy path, Rename and Delete, on a menu where a card
// is held. sqIDE's Files had them alone until December 2026.

module sq.dialogs;

import std;
import sq.app;
import sq.gui;
import sq.stage;

namespace sq
{

namespace
{

/// What the menu offers.
enum Act : std::uint32_t {
    new_file,
    new_folder,
    import_file,
    copy_path,
    rename_it,
    delete_it,  ///< asks first: another menu, Delete alone
    delete_now, ///< Delete, as that menu asks
};

/// A finger held this long, moved less than Widget::touch_slop, is a hold.
constexpr double hold_seconds = 0.5;

/// What a dialog a view opened (New, Import) came to. It answers when the
/// pane has closed, the view perhaps made again since, so it is the
/// process's: every view with `acts` reads its folders again, and the first
/// that holds the path shows it. UI thread only.
struct Answer final
{
        std::uint64_t serial = 0;
        std::string said;
        std::string path; ///< to show and choose; taken by the first view
        bool made = false;
};
Answer answer;

/// The folder a file chosen in Import goes in.
std::string import_into;

void answered( std::string said, std::string path, bool made )
{
    answer = { .serial = answer.serial + 1,
               .said = std::move( said ),
               .path = std::move( path ),
               .made = made };
}

/// Made by the dialog (FileDialogMode::create), or cancelled.
void file_made( void * /*context*/, std::string_view path ) noexcept
{
    if( !path.empty() ) {
        std::error_code error;
        answered( {}, std::string( path ), !std::filesystem::is_directory( path, error ) );
    }
}

void file_imported( void * /*context*/, std::string_view path ) noexcept
{
    if( path.empty() || import_into.empty() ) {
        return; // cancelled
    }
    const std::filesystem::path from( path );
    const std::filesystem::path to = std::filesystem::path( import_into ) / from.filename();
    const std::string name = to.filename().string();
    std::error_code error;
    if( std::filesystem::exists( to, error ) ) {
        answered( name + " is there already", {}, false );
        return;
    }
    std::filesystem::copy_file( from, to, error );
    answered( error ? name + ": " + error.message() : std::string(),
              error ? std::string() : to.string(), false );
}

[[nodiscard]] std::string name_of( std::string_view path )
{
    return std::filesystem::path( path ).filename().string();
}

} // namespace

struct FilesView::Acts final
{
        gui::SheetSlot sheets;                            ///< the name sheet, while open
        std::uint32_t named_for = gui::ContextMenu::none; ///< what its name is for
        gui::ContextMenu *menu = nullptr;                 ///< while open
        std::string path;                                 ///< what the menu is for
        bool folder = false;
        float x = 0.0F; ///< where it opened, in the view's units
        float y = 0.0F;
        /// Chosen, and done in act: what it opens (a sheet, another menu)
        /// would close with the menu if it opened during the tap.
        std::uint32_t chosen = gui::ContextMenu::none;
        std::uint64_t seen = answer.serial;

        /// A finger down on a card, until it lifts, moves or is held.
        std::string held_path;
        std::int64_t pointer = 0;
        double held_for = 0.0;
        float down_x = 0.0F;
        float down_y = 0.0F;
        bool held = false; ///< the menu opened under it: its lift is no tap
};

FilesView::~FilesView()
{
    if( acts_ != nullptr && acts_->menu != nullptr ) {
        if( gui::Popups *popups = gui::popups_of( *this ); popups != nullptr ) {
            popups->close( *acts_->menu );
        }
    }
}

void FilesView::make_acts()
{
    acts_ = std::make_shared<Acts>();
}

std::vector<std::string> FilesView::card_buttons( bool folder ) const
{
    std::vector<std::string> buttons = folder ? options_.folder_actions : options_.file_actions;
    if( acts_ == nullptr ) {
        return buttons;
    }
    if( !options_.in_dialog ) {
        if( folder ) {
            buttons.insert( buttons.end(), { "New file", "New folder", "Import\u2026" } );
        } else {
            buttons.insert( buttons.end(), { "Open", "Copy path", "Rename" } );
        }
    }
    buttons.emplace_back( "More\u2026" );
    return buttons;
}

void FilesView::tap_action( std::size_t index )
{
    if( chosen_.empty() ) {
        return;
    }
    const std::string path = chosen_; // the app may change what is chosen
    const std::size_t own =
        ( chosen_folder_ ? options_.folder_actions : options_.file_actions ).size();
    if( index < own || acts_ == nullptr ) {
        if( on_action_ != nullptr ) {
            on_action_( action_context_, *this, path, index );
        }
        return;
    }
    index -= own;
    if( options_.in_dialog || index >= 3 ) {
        if( const gui::Card *card = card_of( path ); card != nullptr ) {
            const gui::Rectangle at = gui::root_bounds( *card );
            open_menu( path, at.x + ( at.width / 2.0F ), at.y + ( at.height / 2.0F ) );
        }
        return;
    }
    if( !chosen_folder_ && index == 0 ) {
        if( on_open_ != nullptr ) {
            on_open_( open_context_, *this, path );
        }
        return;
    }
    static constexpr std::array<Act, 3> files{ new_file, copy_path, rename_it }; // the first: Open
    static constexpr std::array<Act, 3> folders{ new_file, new_folder, import_file };
    acts_->path = path;
    acts_->folder = chosen_folder_;
    acts_->chosen = ( chosen_folder_ ? folders : files ).at( index );
    request_frame();
}

bool FilesView::may_change( std::string_view path ) const
{
    return path != root_ && path != "/" &&
           std::ranges::none_of( options_.places, [path]( const FilePlace &place ) {
               return std::filesystem::path( place.path ).lexically_normal() ==
                      std::filesystem::path( path ).lexically_normal();
           } );
}

void FilesView::open_menu( std::string_view path, float root_x, float root_y )
{
    if( acts_ == nullptr || path.empty() ) {
        return;
    }
    std::error_code error;
    acts_->path = path;
    acts_->folder = std::filesystem::is_directory( path, error );
    const gui::Rectangle at = gui::root_bounds( *this );
    acts_->x = root_x - at.x;
    acts_->y = root_y - at.y;
    auto menu = std::make_unique<gui::ContextMenu>();
    menu->set_title( place_path( path ) );
    // New things go in the folder, or beside the file.
    if( !options_.in_dialog ) {
        menu->add( new_file, "New file\u2026", {}, {}, 'n' );
    }
    menu->add( new_folder, "New folder\u2026", {}, {}, 'f' );
    if( !options_.in_dialog ) {
        menu->add( import_file, "Import\u2026", {}, {}, 'i' );
    }
    menu->add_separator();
    menu->add( copy_path, "Copy path", {}, {}, 'c' );
    if( may_change( path ) ) {
        menu->add( rename_it, "Rename\u2026", {}, {}, 'r' );
        menu->add_separator();
        menu->add( delete_it, "Delete\u2026", {}, { .danger = true }, 'd' );
    }
    show_menu( std::move( menu ) );
}

void FilesView::show_menu( std::unique_ptr<gui::ContextMenu> menu )
{
    if( acts_->menu != nullptr ) {
        acts_->menu->close();
    }
    menu->set_on_choose( &FilesView::menu_chosen, this );
    acts_->menu = gui::ContextMenu::open(
        std::move( menu ), *this, acts_->x, acts_->y,
        []( void *context ) noexcept { static_cast<Acts *>( context )->menu = nullptr; },
        acts_.get() );
}

void FilesView::menu_chosen( void *context, std::uint32_t id )
{
    auto &self = *static_cast<FilesView *>( context );
    self.acts_->chosen = id;
    self.request_frame();
}

bool FilesView::intercept_pointer( const gui::PointerEvent &event )
{
    if( acts_ == nullptr ) {
        return false;
    }
    Acts &acts = *acts_;
    switch( event.action ) {
        case gui::PointerAction::down: {
            acts.held_path.clear();
            acts.held = false;
            acts.held_for = 0.0;
            acts.pointer = event.pointer_id;
            acts.down_x = event.x;
            acts.down_y = event.y;
            const gui::Rectangle self = gui::root_bounds( *this );
            const gui::Rectangle pane = gui::root_bounds( *pane_ );
            const float x = self.x + event.x;
            const float y = self.y + event.y;
            const auto inside = [x, y]( const gui::Rectangle &at ) {
                return x >= at.x && x < at.x + at.width && y >= at.y && y < at.y + at.height;
            };
            if( inside( pane ) ) {
                for( const auto &[path, node] : nodes_ ) {
                    if( inside( gui::root_bounds( *node.card ) ) ) {
                        acts.held_path = path;
                        request_frame_in( hold_seconds );
                        break;
                    }
                }
            }
            return false;
        }
        case gui::PointerAction::move:
            if( std::abs( event.x - acts.down_x ) > touch_slop ||
                std::abs( event.y - acts.down_y ) > touch_slop ) {
                acts.held_path.clear(); // a drag
            }
            break;
        case gui::PointerAction::up:
        case gui::PointerAction::cancel:
            acts.held_path.clear();
            break;
    }
    // The menu is open under the finger: the card lets go, untapped.
    return std::exchange( acts.held, false ) && event.pointer_id == acts.pointer;
}

void FilesView::act_acts( double delta_seconds )
{
    if( acts_ == nullptr ) {
        return;
    }
    Acts &acts = *acts_;
    if( !acts.held_path.empty() ) {
        acts.held_for += delta_seconds;
        if( acts.held_for >= hold_seconds ) {
            const gui::Rectangle at = gui::root_bounds( *this );
            acts.held = true;
            const std::string path = std::exchange( acts.held_path, {} );
            open_menu( path, at.x + acts.down_x, at.y + acts.down_y );
        } else {
            // Held still, nothing moves: a frame when it is a hold.
            request_frame_in( hold_seconds - acts.held_for );
        }
    }
    if( acts.seen != answer.serial ) {
        acts.seen = answer.serial;
        say( answer.said );
        refresh();
        if( !answer.path.empty() && std::filesystem::path( answer.path )
                                            .lexically_relative( root_ )
                                            .string()
                                            .starts_with( ".." ) == false ) {
            const std::string path = std::exchange( answer.path, {} );
            reveal( path );
            if( answer.made && on_made_ != nullptr ) {
                on_made_( made_context_, *this, path );
            }
        }
    }
    if( acts.chosen != gui::ContextMenu::none ) {
        do_act( std::exchange( acts.chosen, gui::ContextMenu::none ) );
    }
}

void FilesView::tell_moved( const std::string &from, const std::string &to )
{
    // An open folder renamed stays open, and what was open in it.
    const std::string inside = from + "/";
    std::vector<std::string> kept;
    std::erase_if( opened_, [&]( const std::string &open ) {
        const bool moved = open == from || open.starts_with( inside );
        if( moved && !to.empty() ) {
            kept.push_back( to + open.substr( from.size() ) );
        }
        return moved;
    } );
    opened_.insert( kept.begin(), kept.end() );
    if( chosen_ == from || chosen_.starts_with( inside ) ) {
        chosen_.clear();
    }
    if( on_moved_ != nullptr ) {
        on_moved_( moved_context_, *this, from, to );
    }
    refresh();
}

void FilesView::ask_new( std::string_view folder )
{
    if( acts_ == nullptr || options_.in_dialog ) {
        return;
    }
    FileDialogOptions options;
    options.mode = FileDialogMode::create;
    options.title = "New";
    options.folder = folder;
    options.kinds = options_.kinds;
    options.places = options_.places;
    options.hidden = options_.hidden;
    options.chosen = &file_made;
    if( !FileDialog::show( *options_.stage, std::move( options ) ) ) {
        say( "A dialog is open already" );
    }
}

void FilesView::do_act( std::uint32_t id )
{
    const std::string path = acts_->path;
    const bool folder = acts_->folder;
    const std::string where = folder ? path : std::filesystem::path( path ).parent_path().string();
    switch( id ) {
        case new_file:
            ask_new( where );
            break;
        case new_folder:
            ask_name( new_folder, "New folder in " + place_path( where ), {} );
            break;
        case import_file: {
            // A file from anywhere the app may read (Downloads, shared storage).
            import_into = where;
            FileDialogOptions options;
            options.mode = FileDialogMode::open;
            options.title = "Import into " + place_path( where );
            options.folder = FileDialog::shared_folder( *options_.stage );
            options.chosen = &file_imported;
            if( !FileDialog::show( *options_.stage, std::move( options ) ) ) {
                say( "A dialog is open already" );
            }
            break;
        }
        case copy_path:
            if( app::ClipboardService *clip = options_.stage->clipboard(); clip != nullptr ) {
                clip->set_text( path );
            }
            break;
        case rename_it:
            ask_name( rename_it, "Rename " + name_of( path ), name_of( path ) );
            break;
        case delete_it: {
            // Asked once more, where it was held: Delete alone, a tap away keeps it.
            auto confirm = std::make_unique<gui::ContextMenu>();
            confirm->set_title( "Delete " + name_of( path ) +
                                ( folder ? "/ and everything in it?" : "?" ) );
            confirm->add( delete_now, "Delete", {}, { .danger = true }, 'd' );
            show_menu( std::move( confirm ) );
            break;
        }
        case delete_now: {
            if( !may_change( path ) ) {
                break;
            }
            std::error_code error;
            std::filesystem::remove_all( path, error );
            say( error ? name_of( path ) + ": " + error.message() : std::string() );
            if( !error ) {
                tell_moved( path, {} );
            } else {
                refresh(); // some of a folder may have gone
            }
            break;
        }
        default:
            break;
    }
}

void FilesView::ask_name( std::uint32_t id, std::string_view title, std::string start )
{
    auto sheet = std::make_unique<gui::Sheet>();
    sheet->set_title( title );
    sheet->body()
        .add( std::make_unique<gui::TextField>( std::move( start ) ) )
        .fill_x()
        .grow_x()
        .pad( 4.0F );
    sheet->add_action( 0, "OK" );
    sheet->add_close( "Cancel" );
    sheet->set_on_run( &FilesView::name_given, this );
    acts_->named_for = id;
    static_cast<void>( acts_->sheets.open( std::move( sheet ), *this ) ); // the last one closes
}

void FilesView::name_given( void *context, gui::Sheet &sheet, std::uint32_t /*id*/ )
{
    auto &self = *static_cast<FilesView *>( context );
    const std::string name = sheet.field() != nullptr ? sheet.field()->text() : std::string();
    if( !is_file_name( name ) ) {
        self.say( name.empty() ? "" : "\"" + name + "\" is no name for a file" );
    } else if( self.acts_->named_for == rename_it ) {
        self.rename( name );
    } else {
        self.make_folder( name );
    }
}

void FilesView::make_folder( const std::string &name )
{
    const std::filesystem::path path( acts_->path );
    const std::filesystem::path made = ( acts_->folder ? path : path.parent_path() ) / name;
    const std::string why = make_file( { .name = "Folder", .folder = true }, made );
    say( why );
    refresh();
    if( why.empty() ) {
        reveal( made.string() );
    }
}

void FilesView::rename( const std::string &name )
{
    const std::string from = acts_->path;
    const std::filesystem::path to = std::filesystem::path( from ).parent_path() / name;
    std::error_code error;
    if( to.string() == from ) {
        return;
    }
    if( std::filesystem::exists( to, error ) ) {
        say( name + " is there already" );
        return;
    }
    std::filesystem::rename( from, to, error );
    say( error ? name + ": " + error.message() : std::string() );
    if( !error ) {
        tell_moved( from, to.string() );
        reveal( to.string() );
    }
}

} // namespace sq
