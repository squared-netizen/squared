// sq::FilesView (files_view.cppm says what it is).

module sq.dialogs;

import std;
import sq.files;
import sq.gui;
import sq.stage;
import sq.text;

namespace sq
{

namespace
{

constexpr float spacing = 6.0F;
/// How far a folder's cards sit in from its own, in logical units.
constexpr float indent = 16.0F;

/// The search bar's quiet line, until an act has something to say.
constexpr std::string_view search_hint = "search here and below: words, or match 'PEG'";

[[nodiscard]] std::string lower( std::string_view text )
{
    std::string out( text );
    for( char &c : out ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return out;
}

[[nodiscard]] bool ends_with_any( std::string_view name, const std::vector<std::string> &endings )
{
    if( endings.empty() ) {
        return true;
    }
    const std::string low = lower( name );
    return std::ranges::any_of( endings, [&low]( const std::string &ending ) {
        const std::string e = lower( ending );
        return low.size() > e.size() && low.ends_with( e );
    } );
}

/// ls -l's permissions: the type ('d', 'l' or '-'), then rwx for owner, group and others.
[[nodiscard]] std::string mode_text( const std::filesystem::path &path )
{
    std::error_code error;
    const std::filesystem::file_status link = std::filesystem::symlink_status( path, error );
    const std::filesystem::perms perms = link.permissions();
    std::string text;
    text += std::filesystem::is_symlink( link )     ? 'l'
            : std::filesystem::is_directory( link ) ? 'd'
                                                    : '-';
    using P = std::filesystem::perms;
    constexpr std::array<std::pair<P, char>, 9> bits{ { { P::owner_read, 'r' },
                                                        { P::owner_write, 'w' },
                                                        { P::owner_exec, 'x' },
                                                        { P::group_read, 'r' },
                                                        { P::group_write, 'w' },
                                                        { P::group_exec, 'x' },
                                                        { P::others_read, 'r' },
                                                        { P::others_write, 'w' },
                                                        { P::others_exec, 'x' } } };
    for( const auto &[bit, letter] : bits ) {
        text += ( perms & bit ) != P::none ? letter : '-';
    }
    return text;
}

/// A size as people read it: "512 B", "1.2 KB", "34 MB".
[[nodiscard]] std::string size_text( std::uintmax_t bytes )
{
    if( bytes < 1024 ) {
        return std::format( "{} B", bytes );
    }
    constexpr std::array units{ "KB", "MB", "GB", "TB" };
    double size = static_cast<double>( bytes ) / 1024.0;
    std::size_t unit = 0;
    while( size >= 1024.0 && unit + 1 < units.size() ) {
        size /= 1024.0;
        ++unit;
    }
    return size < 10.0 ? std::format( "{:.1f} {}", size, units[unit] )
                       : std::format( "{:.0f} {}", size, units[unit] );
}

/// When `path` last changed, in local time: "Dec 16 10:04" this year, "Dec 16 2025" before.
[[nodiscard]] std::string changed_text( const std::filesystem::path &path )
{
    std::error_code error;
    const std::filesystem::file_time_type changed = std::filesystem::last_write_time( path, error );
    if( error ) {
        return {};
    }
    const std::time_t at = std::chrono::system_clock::to_time_t(
        std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            std::chrono::file_clock::to_sys( changed ) ) );
    const std::time_t now = std::time( nullptr );
    // The UI thread alone reads the time here: localtime's one buffer, copied at once.
    const std::tm *local = std::localtime( &now ); // NOLINT(concurrency-mt-unsafe)
    if( local == nullptr ) {
        return {};
    }
    const std::tm today = *local;
    local = std::localtime( &at ); // NOLINT(concurrency-mt-unsafe)
    if( local == nullptr ) {
        return {};
    }
    const std::tm when = *local;
    std::array<char, 32> text{};
    const std::size_t length =
        std::strftime( text.data(), text.size(),
                       when.tm_year == today.tm_year ? "%b %e %H:%M" : "%b %e %Y", &when );
    return { text.data(), length };
}

/// What a chosen file's card adds: its type from its first bytes (read now, and only these).
[[nodiscard]] std::string type_line( const std::filesystem::path &path )
{
    std::array<std::byte, files::sniff_length> head{};
    std::size_t read = 0;
    if( std::ifstream in( path, std::ios::binary ); in ) {
        in.read( reinterpret_cast<char *>(
                     head.data() ), // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                 static_cast<std::streamsize>( head.size() ) );
        read = static_cast<std::size_t>( in.gcount() );
    } else {
        return "cannot be read";
    }
    const files::Sniffed found = files::sniff( std::span<const std::byte>( head.data(), read ) );
    return std::format( "{} ({})", found.kind, found.mime );
}

/// The folder `path` is in ("/" at the top).
[[nodiscard]] std::string parent_of( std::string_view path )
{
    const std::filesystem::path p( path );
    std::string parent = p.parent_path().string();
    return parent.empty() ? std::string( "/" ) : parent;
}

[[nodiscard]] std::string joined( std::string_view folder, std::string_view name )
{
    return ( std::filesystem::path( folder ) / name ).string();
}

/// Whether `path` is `folder` or under it.
[[nodiscard]] bool under( std::string_view path, std::string_view folder )
{
    if( folder == "/" ) {
        return path.starts_with( '/' );
    }
    return path == folder || ( path.starts_with( folder ) && path.size() > folder.size() &&
                               path[folder.size()] == '/' );
}

[[nodiscard]] std::string normal( std::string_view path )
{
    std::string out = std::filesystem::path( path ).lexically_normal().string();
    while( out.size() > 1 && out.ends_with( '/' ) ) {
        out.pop_back();
    }
    return out;
}

void action_tapped( void *context, std::size_t index ) noexcept;

} // namespace

std::string file_listing( const std::filesystem::directory_entry &entry, bool folder )
{
    std::error_code error;
    std::string text = mode_text( entry.path() ) + "  ";
    if( folder ) {
        std::size_t count = 0;
        for( auto it = std::filesystem::directory_iterator( entry.path(), error );
             !error && it != std::filesystem::directory_iterator(); it.increment( error ) ) {
            ++count;
        }
        text += std::format( "{} item{}", count, count == 1 ? "" : "s" );
    } else {
        text += size_text( entry.file_size( error ) );
    }
    if( const std::string changed = changed_text( entry.path() ); !changed.empty() ) {
        text += "  " + changed;
    }
    return text;
}

std::string_view file_icon_name( const std::filesystem::path &path, bool folder, bool open )
{
    if( folder ) {
        return open ? "md-folder_open" : "md-folder";
    }
    const std::string ext = lower( path.extension().string() );
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 22> by_ending{ {
        { ".cpp", "md-language_cpp" },
        { ".cppm", "md-language_cpp" },
        { ".hpp", "md-language_cpp" },
        { ".cc", "md-language_cpp" },
        { ".h", "md-language_cpp" },
        { ".c", "md-language_c" },
        { ".json", "md-code_json" },
        { ".lua", "md-language_lua" },
        { ".md", "md-language_markdown" },
        { ".py", "md-language_python" },
        { ".java", "md-language_java" },
        { ".kt", "md-language_java" },
        { ".xml", "md-xml" },
        { ".png", "md-file_image" },
        { ".jpg", "md-file_image" },
        { ".webp", "md-file_image" },
        { ".svg", "md-file_image" },
        { ".toml", "md-cog" },
        { ".yml", "md-cog" },
        { ".yaml", "md-cog" },
        { ".ini", "md-cog" },
        { ".sq", "md-package_variant" },
    } };
    for( const auto &[ending, icon] : by_ending ) {
        if( ext == ending ) {
            return icon;
        }
    }
    return "md-file_document_outline";
}

namespace
{

/// A chosen card's button: the view's (one card at a time has them).
void action_tapped( void *context, std::size_t index ) noexcept
{
    auto *view = static_cast<FilesView *>( context );
    view->tap_action( index );
}

} // namespace

FilesView::FilesView( FilesViewOptions options )
    : options_( std::move( options ) )
{
    auto screen = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    screen->set_padding( 0.0F );
    screen->set_spacing( spacing );
    screen_ = screen.get();

    // The places, when there are any.
    if( !options_.places.empty() ) {
        auto places = std::make_unique<gui::LinearLayout>( gui::Direction::horizontal );
        places->set_padding( 0.0F );
        places->set_spacing( spacing );
        for( const FilePlace &place : options_.places ) {
            auto button = std::make_unique<gui::Button>( place.label );
            button->set_on_click(
                [this, path = place.path] { static_cast<void>( set_root( path ) ); } );
            static_cast<void>( places->add( std::move( button ) ) );
        }
        auto row = std::make_unique<gui::ScrollPane>();
        row->set_axes( gui::ScrollAxes::horizontal );
        row->set_content( std::move( places ) );
        static_cast<void>( screen->add( std::move( row ) ) );
    }

    // Up, and the path of the folder the top card is in: one line, never
    // wrapped (it scrolls sideways), so the cards under it never move.
    auto where = std::make_unique<gui::LinearLayout>( gui::Direction::horizontal );
    where->set_padding( 0.0F );
    where->set_spacing( spacing );
    auto back_button = std::make_unique<gui::Button>( "\u2039" ); // where it was before
    back_button->set_enabled( false );
    back_button->set_on_click( [this] { static_cast<void>( back() ); } );
    back_ = back_button.get();
    static_cast<void>( where->add( std::move( back_button ) ) );
    auto up_button = std::make_unique<gui::Button>( "Up" );
    up_button->set_on_click( [this] { static_cast<void>( up() ); } );
    static_cast<void>( where->add( std::move( up_button ) ) );
    auto crumbs = std::make_unique<gui::LinearLayout>( gui::Direction::horizontal );
    crumbs->set_padding( 0.0F );
    crumbs->set_spacing( 2.0F );
    crumbs_ = crumbs.get();
    auto crumb_row = std::make_unique<gui::ScrollPane>();
    crumb_row->set_axes( gui::ScrollAxes::horizontal );
    crumb_row->set_content( std::move( crumbs ) );
    static_cast<void>( where->add( std::move( crumb_row ), 1.0F ) );
    if( options_.acts && options_.stage != nullptr ) {
        // The folder shown: what can be done in it, where a card's menu is.
        auto more = std::make_unique<gui::Button>( "More\u2026" );
        gui::Button *at = more.get();
        more->set_on_click( [this, at] {
            const gui::Rectangle b = gui::root_bounds( *at );
            open_menu( header_folder_, b.x + ( b.width / 2.0F ), b.y + ( b.height / 2.0F ) );
        } );
        static_cast<void>( where->add( std::move( more ) ) );
        make_acts();
    }
    static_cast<void>( screen->add( std::move( where ) ) );

    auto search = std::make_unique<gui::SearchBar>();
    search_ = search.get();
    search->set_hint( std::string( search_hint ) );
    static_cast<void>( screen->add( std::move( search ) ) );

    auto column = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    column->set_padding( 0.0F );
    column->set_spacing( 0.0F );
    column_ = column.get();
    auto pane = std::make_unique<gui::ScrollPane>();
    pane->set_axes( gui::ScrollAxes::vertical );
    pane->set_content( std::move( column ) );
    pane_ = pane.get();
    static_cast<void>( screen->add( std::move( pane ), 1.0F ) );
    static_cast<void>( add_actor( std::move( screen ) ) );

    for( const std::string &open : options_.open ) {
        opened_.insert( normal( open ) );
    }
    std::string start = options_.root;
    if( start.empty() && !options_.places.empty() ) {
        start = options_.places.front().path;
    }
    if( start.empty() || !set_root( start ) ) {
        static_cast<void>( set_root( "/" ) );
    }
}

void FilesView::say( std::string said )
{
    search_->set_hint( said.empty() ? std::string( search_hint ) : std::move( said ) );
}

bool FilesView::shown( const std::filesystem::directory_entry &entry ) const
{
    const std::string name = entry.path().filename().string();
    if( name.empty() || ( !options_.hidden && name.front() == '.' ) ||
        std::ranges::contains( options_.skipped, name ) ) {
        return false;
    }
    std::error_code error;
    if( entry.is_directory( error ) ) {
        return true;
    }
    return !options_.folders_only && ends_with_any( name, options_.extensions );
}

std::vector<FilesView::Entry> FilesView::read_folder( const std::string &folder )
{
    std::vector<Entry> entries;
    std::error_code error;
    std::filesystem::directory_iterator it( folder, error );
    if( error ) {
        problem_ = std::format( "{}: {}", place_path( folder ), error.message() );
        return entries;
    }
    std::size_t left_out = 0;
    for( ; !error && it != std::filesystem::directory_iterator(); it.increment( error ) ) {
        if( !shown( *it ) ) {
            continue;
        }
        if( entries.size() >= max_entries ) {
            ++left_out;
            continue;
        }
        std::error_code e;
        entries.push_back(
            { .name = it->path().filename().string(), .folder = it->is_directory( e ) } );
    }
    if( left_out > 0 ) {
        problem_ = std::format( "{}: {} more not shown", place_path( folder ), left_out );
    }
    std::ranges::sort( entries, []( const Entry &a, const Entry &b ) {
        if( a.folder != b.folder ) {
            return a.folder;
        }
        return lower( a.name ) < lower( b.name );
    } );
    return entries;
}

std::unique_ptr<gui::Widget> FilesView::make_slot( const std::string &path, bool folder, bool tree )
{
    auto slot = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    slot->set_padding( 0.0F );
    slot->set_spacing( 0.0F );
    auto card = std::make_unique<gui::Card>( std::string(), [this, path] {
        pending_tap_ = path;
        request_frame(); // done at the next act, never inside the press
    } );
    Node &node = nodes_[path];
    node = Node{ .slot = slot.get(), .card = card.get(), .inside = nullptr, .folder = folder };
    auto margin = std::make_unique<gui::MarginContainer>(
        gui::Insets{ .left = 0.0F, .top = 2.0F, .right = 0.0F, .bottom = 2.0F } );
    margin->set_content( std::move( card ) );
    static_cast<void>( slot->add( std::move( margin ) ) );
    show_card( path );
    if( tree && folder && opened_.contains( path ) ) {
        open_folder( path, node );
    }
    return slot;
}

void FilesView::fill( const std::string &folder, gui::LinearLayout &into )
{
    for( const Entry &entry : read_folder( folder ) ) {
        static_cast<void>( into.add( make_slot( joined( folder, entry.name ), entry.folder ) ) );
    }
}

void FilesView::show_card( const std::string &path )
{
    const auto found = nodes_.find( path );
    if( found == nodes_.end() ) {
        return;
    }
    const Node &node = found->second;
    const std::filesystem::directory_entry entry( path );
    const std::string name = std::filesystem::path( path ).filename().string();
    const bool open = node.inside != nullptr;
    const bool is_chosen = path == chosen_;
    node.card->set_title( node.folder ? name + "/" : name );
    std::vector<std::string> lines;
    if( !options_.compact || is_chosen ) {
        lines.push_back( file_listing( entry, node.folder ) );
    }
    if( is_chosen ) {
        lines.push_back( place_path( path ) );
        if( !node.folder ) {
            lines.push_back( type_line( entry.path() ) );
        }
    }
    node.card->set_lines( std::move( lines ) );
    node.card->set_style( is_chosen ? "chosen" : "default" );
    node.card->set_actions( is_chosen ? card_buttons( node.folder ) : std::vector<std::string>{} );
    node.card->set_on_action( &action_tapped, this );
    const std::string_view icon = file_icon_name( entry.path(), node.folder, open );
    if( options_.icons != nullptr ) {
        node.card->set_picture( options_.icons( options_.icons_context, icon ) );
    } else if( options_.stage != nullptr ) {
        node.card->set_picture( options_.stage->icon_named( icon ) );
    }
}

void FilesView::open_folder( const std::string &path, Node &node )
{
    opened_.insert( path );
    if( node.inside != nullptr ) {
        return;
    }
    auto inside = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    inside->set_padding( 0.0F );
    inside->set_spacing( 0.0F );
    gui::LinearLayout *made = inside.get();
    fill( path, *inside );
    auto margin = std::make_unique<gui::MarginContainer>(
        gui::Insets{ .left = indent, .top = 0.0F, .right = 0.0F, .bottom = 0.0F } );
    margin->set_content( std::move( inside ) );
    static_cast<void>( node.slot->add( std::move( margin ) ) );
    // `nodes_` may have grown (a rehash never moves a map's nodes): `node` is still good.
    node.inside = made;
    show_card( path );
}

void FilesView::shut_folder( const std::string &path, Node &node )
{
    opened_.erase( path );
    if( node.inside == nullptr ) {
        return;
    }
    // Every card under it goes, and the folders under it are forgotten as open.
    const std::string inside = path == "/" ? path : path + "/";
    for( auto it = nodes_.lower_bound( inside );
         it != nodes_.end() && it->first.starts_with( inside ); ) {
        opened_.erase( it->first );
        if( chosen_ == it->first ) {
            chosen_.clear();
        }
        it = nodes_.erase( it );
    }
    // The slot's second child is the margin around `inside`.
    if( node.slot->child_count() > 1 ) {
        static_cast<void>( node.slot->remove_actor( *node.slot->child_at( 1 ) ) );
    }
    node.inside = nullptr;
    show_card( path );
}

void FilesView::rebuild()
{
    nodes_.clear();
    problem_.clear();
    if( tree_ != nullptr && parked_ == nullptr ) {
        static_cast<void>( column_->remove_actor( *tree_ ) );
    }
    parked_.reset();
    auto tree = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    tree->set_padding( 0.0F );
    tree->set_spacing( 0.0F );
    tree_ = tree.get();
    fill( root_, *tree );
    if( !searching_ ) {
        static_cast<void>( column_->add( std::move( tree ) ) );
    } else {
        parked_ = std::move( tree );
    }
    pane_->set_scroll_y( 0.0F );
    show_header();
    invalidate_layout();
}

bool FilesView::set_root( std::string_view path )
{
    const std::string folder = normal( path );
    std::error_code error;
    if( folder.empty() || !std::filesystem::is_directory( folder, error ) ) {
        return false;
    }
    if( !root_.empty() && root_ != folder ) {
        constexpr std::size_t most_past = 32;
        if( past_.size() == most_past ) {
            past_.erase( past_.begin() );
        }
        past_.push_back( root_ );
        back_->set_enabled( true );
    }
    root_ = folder;
    std::erase_if( opened_, [this]( const std::string &open ) { return !under( open, root_ ); } );
    if( !under( chosen_, root_ ) ) {
        chosen_.clear();
    }
    rebuild();
    if( searching_ ) {
        run_search();
    }
    if( on_root_ != nullptr ) {
        on_root_( root_context_, *this, root_ );
    }
    return true;
}

bool FilesView::back()
{
    while( !past_.empty() ) {
        const std::string to = std::move( past_.back() );
        past_.pop_back();
        const std::size_t kept = past_.size();
        const bool went = set_root( to ); // a folder gone since is passed over
        past_.resize( std::min( past_.size(), kept ) );
        back_->set_enabled( !past_.empty() );
        if( went ) {
            return true;
        }
    }
    return false;
}

bool FilesView::up()
{
    if( root_ == "/" ) {
        return false;
    }
    return set_root( parent_of( root_ ) );
}

void FilesView::toggle( std::string_view path )
{
    const auto found = nodes_.find( path );
    if( found == nodes_.end() || !found->second.folder ) {
        return;
    }
    const std::string at( path );
    anchor( at );
    if( found->second.inside != nullptr ) {
        shut_folder( at, found->second );
    } else {
        open_folder( at, found->second );
    }
    invalidate_layout();
}

bool FilesView::is_open( std::string_view path ) const
{
    const auto found = nodes_.find( path );
    return found != nodes_.end() && found->second.inside != nullptr;
}

void FilesView::reveal( std::string_view path )
{
    pending_reveal_ = normal( path );
    request_frame();
}

void FilesView::choose( const std::string &path, bool folder )
{
    if( path == chosen_ ) {
        return;
    }
    const std::string before = std::exchange( chosen_, path );
    chosen_folder_ = folder;
    show_card( before );
    show_card( path );
    if( on_choose_ != nullptr ) {
        on_choose_( choose_context_, *this, chosen_, chosen_folder_ );
    }
}

void FilesView::tap( std::string_view path )
{
    const std::string at( path );
    const auto found = nodes_.find( at );
    if( found == nodes_.end() ) {
        return;
    }
    anchor( at );
    if( found->second.folder ) {
        toggle( at );
        choose( at, true );
        return;
    }
    if( chosen_ == at ) {
        if( on_open_ != nullptr ) {
            on_open_( open_context_, *this, at );
        }
        return;
    }
    choose( at, false );
    invalidate_layout();
}

void FilesView::refresh()
{
    pending_refresh_ = true;
    request_frame();
}

gui::Card *FilesView::card_of( std::string_view path ) const
{
    const auto found = nodes_.find( path );
    return found != nodes_.end() ? found->second.card : nullptr;
}

std::string FilesView::place_path( std::string_view path ) const
{
    const std::string p = normal( path );
    std::error_code error;
    const bool folder = std::filesystem::is_directory( p, error );
    const FilePlace *best = nullptr;
    for( const FilePlace &place : options_.places ) {
        const std::string at = normal( place.path );
        if( at != "/" && under( p, at ) &&
            ( best == nullptr || at.size() > normal( best->path ).size() ) ) {
            best = &place;
        }
    }
    std::string base;
    std::string rest;
    if( best != nullptr ) {
        base = best->label;
        rest = p.substr( std::min( p.size(), normal( best->path ).size() ) );
    } else if( options_.places.empty() && under( p, root_ ) && root_ != "/" ) {
        base = std::filesystem::path( root_ ).filename().string();
        rest = p.substr( root_.size() );
    } else {
        return folder && p != "/" ? p + "/" : p;
    }
    std::string out = base + rest;
    if( folder ) {
        out += '/';
    }
    return out;
}

std::string FilesView::header_text() const
{
    return place_path( header_folder_ );
}

void FilesView::anchor( const std::string &path )
{
    const auto found = nodes_.find( path );
    if( found == nodes_.end() ) {
        return;
    }
    anchor_path_ = path;
    anchor_y_ = gui::root_bounds( *found->second.card ).y;
    invalidate_layout(); // laid out at the next frame, which puts it back and forgets it
}

void FilesView::show_header()
{
    // The deepest open folder whose cards hold the top of the view.
    std::string_view folder = root_;
    if( !searching_ && pane_->height() > 0.0F ) {
        const float top = gui::root_bounds( *pane_ ).y + 1.0F;
        for( const auto &[path, node] : nodes_ ) {
            if( node.inside == nullptr || path.size() <= folder.size() ) {
                continue;
            }
            const gui::Rectangle inside = gui::root_bounds( *node.inside );
            const gui::Rectangle card = gui::root_bounds( *node.card );
            if( card.y < top && inside.y + inside.height > top ) {
                folder = path;
            }
        }
    }
    if( folder == header_folder_ && crumbs_->child_count() > 0 ) {
        return;
    }
    header_folder_ = std::string( folder );
    crumbs_->clear();
    // Each part a button that goes to that folder's card.
    const std::string text = header_text();
    std::string sofar;
    std::size_t start = 0;
    std::string place_root = root_;
    for( const FilePlace &place : options_.places ) {
        if( under( root_, normal( place.path ) ) && normal( place.path ) != "/" &&
            text.starts_with( place.label ) ) {
            place_root = normal( place.path );
        }
    }
    std::vector<std::string> parts;
    for( std::size_t at = 0; at <= text.size(); ++at ) {
        if( at == text.size() || text[at] == '/' ) {
            if( at > start ) {
                parts.push_back( text.substr( start, at - start ) );
            }
            start = at + 1;
        }
    }
    // Which folder each part is: the header's folder, then its parents.
    std::vector<std::string> folders( parts.size() );
    std::string path = header_folder_;
    for( std::size_t i = parts.size(); i-- > 0; ) {
        folders[i] = path;
        path = parent_of( path );
    }
    if( text.starts_with( '/' ) ) {
        auto top = std::make_unique<gui::Button>( "/" );
        top->set_style( "plain" );
        top->set_on_click( [this] {
            pending_scroll_to_ = "/";
            request_frame();
        } );
        static_cast<void>( crumbs_->add( std::move( top ) ) );
    }
    for( std::size_t i = 0; i < parts.size(); ++i ) {
        auto button = std::make_unique<gui::Button>( parts[i] + "/" );
        button->set_style( "plain" );
        button->set_on_click( [this, to = folders[i]] {
            pending_scroll_to_ = to;
            request_frame();
        } );
        static_cast<void>( crumbs_->add( std::move( button ) ) );
    }
}

std::optional<std::string> FilesView::typed_path() const
{
    if( line_.starts_with( '/' ) ) {
        return line_;
    }
    for( const FilePlace &place : options_.places ) {
        if( line_.starts_with( place.label ) && line_.size() > place.label.size() &&
            line_[place.label.size()] == '/' ) {
            return normal( place.path ) + line_.substr( place.label.size() );
        }
    }
    return std::nullopt;
}

void FilesView::find_all()
{
    std::error_code error;
    if( const std::optional<std::string> path = typed_path(); path.has_value() ) {
        // What the last part begins, in the folder before it: the path as it is typed.
        const std::size_t slash = path->rfind( '/' );
        const std::string folder = slash == 0 ? "/" : path->substr( 0, slash );
        const std::string part = lower( std::string_view( *path ).substr( slash + 1 ) );
        if( !std::filesystem::is_directory( folder, error ) ) {
            search_->set_scope( folder + " is no folder here" );
            return;
        }
        for( const Entry &entry : read_folder( folder ) ) {
            if( lower( entry.name ).starts_with( part ) ) {
                found_paths_.push_back( joined( folder, entry.name ) );
            }
        }
        search_->set_found( found_paths_.size() );
        search_->set_scope( "in " + place_path( folder ) );
        return;
    }
    if( !filter_.problem.empty() ) {
        search_->set_scope( filter_.problem );
        return;
    }
    // The root and every folder under it: names and paths from the root.
    std::size_t read = 0;
    const std::filesystem::directory_options how =
        std::filesystem::directory_options::skip_permission_denied;
    std::filesystem::recursive_directory_iterator it( root_, how, error );
    for( ; !error && it != std::filesystem::recursive_directory_iterator();
         it.increment( error ) ) {
        if( !shown( *it ) ) {
            std::error_code e;
            if( it->is_directory( e ) ) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if( ++read > max_entries ) {
            break;
        }
        const std::string path = it->path().string();
        const std::string name = it->path().filename().string();
        const std::string relative = path.substr( std::min( path.size(), root_.size() + 1 ) );
        const std::array<std::string_view, 2> texts{ name, relative };
        if( query_.matches( texts ) && filter_.matches( *it ) ) {
            found_paths_.push_back( path );
        }
    }
    search_->set_found( found_paths_.size() );
    std::string scope = std::format(
        "in {}{}", place_path( root_ ),
        read > max_entries ? std::format( " (the first {} names)", max_entries ) : "" );
    if( !query_.problem().empty() && query_.line() != line_ ) {
        scope += "; " + query_.problem(); // the bar read the filters with it
    }
    search_->set_scope( std::move( scope ) );
}

void FilesView::run_search()
{
    found_paths_.clear();
    if( found_ != nullptr ) {
        static_cast<void>( column_->remove_actor( *found_ ) );
        found_ = nullptr;
    }
    if( !searching_ ) {
        if( parked_ != nullptr ) {
            static_cast<void>( column_->add(
                std::unique_ptr<gui::Widget>( static_cast<gui::Widget *>( parked_.release() ) ) ) );
        }
        search_->set_scope( {} );
        // The tree's cards again (a search's cards were made in their place).
        rebuild();
        return;
    }
    if( parked_ == nullptr && tree_ != nullptr ) {
        parked_ = column_->remove_actor( *tree_ );
    }
    find_all();
    // Their cards, each with its folder: made in place of the tree's.
    nodes_.clear();
    auto found = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    found->set_padding( 0.0F );
    found->set_spacing( 0.0F );
    for( const std::string &path : found_paths_ ) {
        std::error_code e;
        const bool folder = std::filesystem::is_directory( path, e );
        static_cast<void>( found->add( make_slot( path, folder, false ) ) );
        // Where it is, over its ls -l line.
        nodes_[path].card->set_lines(
            { place_path( parent_of( path ) ),
              file_listing( std::filesystem::directory_entry( path ), folder ) } );
    }
    found_ = found.get();
    static_cast<void>( column_->add( std::move( found ) ) );
    pane_->set_scroll_y( 0.0F );
    invalidate_layout();
}

gui::Size FilesView::preferred_size( gui::Painter &painter, const gui::Skin &skin ) const
{
    return screen_->preferred_size( painter, skin );
}

gui::Size FilesView::minimum_size( gui::Painter &painter, const gui::Skin &skin ) const
{
    return screen_->minimum_size( painter, skin );
}

void FilesView::layout( gui::Painter &painter, const gui::Skin &skin )
{
    screen_->set_bounds( 0.0F, 0.0F, width(), height() );
    screen_->validate_layout( painter, skin );
    // The card tapped back where it was: the scroll takes up what changed above it.
    if( !anchor_path_.empty() ) {
        if( const gui::Card *card = card_of( anchor_path_ ); card != nullptr ) {
            const float moved = gui::root_bounds( *card ).y - anchor_y_;
            if( moved != 0.0F ) {
                pane_->set_scroll_y( pane_->scroll_y() + moved );
            }
        }
        anchor_path_.clear();
    }
}

void FilesView::act( double delta_seconds )
{
    gui::Widget::act( delta_seconds );
    act_acts( delta_seconds );
    if( search_->query().line() != line_ ) {
        line_ = search_->query().line();
        std::string rest;
        std::tie( filter_, rest ) = file_filter( line_ );
        query_ = text::Query::parse( rest );
        searching_ = !query_.empty() || !filter_.empty();
        run_search();
    }
    if( pending_refresh_ ) {
        pending_refresh_ = false;
        const float scroll = pane_->scroll_y();
        if( !searching_ ) {
            rebuild();
            pane_->set_scroll_y( scroll );
        } else {
            run_search();
        }
    }
    if( !pending_tap_.empty() ) {
        const std::string path = std::exchange( pending_tap_, {} );
        if( searching_ ) {
            // A find tapped: a folder shown in the tree; a file chosen (tapped again, opened).
            std::error_code e;
            if( std::filesystem::is_directory( path, e ) ) {
                static_cast<void>( search_->clear_search() );
                if( under( path, root_ ) ) {
                    pending_reveal_ = path;
                } else {
                    static_cast<void>( set_root( path ) ); // a path typed
                }
            } else if( chosen_ == path ) {
                if( on_open_ != nullptr ) {
                    on_open_( open_context_, *this, path );
                }
            } else {
                anchor( path );
                choose( path, false );
                invalidate_layout();
            }
        } else {
            tap( path );
        }
    }
    if( !pending_reveal_.empty() && !searching_ ) {
        const std::string path = std::exchange( pending_reveal_, {} );
        if( under( path, root_ ) ) {
            // Every folder down to it opened, then it chosen and brought to the top.
            std::vector<std::string> folders;
            for( std::string at = parent_of( path ); under( at, root_ ) && at != root_;
                 at = parent_of( at ) ) {
                folders.push_back( at );
            }
            for( auto folder = folders.rbegin(); folder != folders.rend(); ++folder ) {
                if( auto found = nodes_.find( *folder ); found != nodes_.end() ) {
                    open_folder( *folder, found->second );
                }
            }
            if( auto found = nodes_.find( path ); found != nodes_.end() ) {
                choose( path, found->second.folder );
                pending_scroll_to_ = path;
            }
            invalidate_layout();
        }
    }
    if( !pending_scroll_to_.empty() && layout_valid() ) {
        const std::string path = std::exchange( pending_scroll_to_, {} );
        if( path == root_ || path == "/" || !under( path, root_ ) ) {
            pane_->set_scroll_y( 0.0F );
        } else if( const gui::Card *card = card_of( path ); card != nullptr ) {
            pane_->set_scroll_y( pane_->scroll_y() + gui::root_bounds( *card ).y -
                                 gui::root_bounds( *pane_ ).y );
        }
    } else if( !pending_scroll_to_.empty() ) {
        request_frame(); // laid out first, then scrolled
    }
    show_header();
}

} // namespace sq
