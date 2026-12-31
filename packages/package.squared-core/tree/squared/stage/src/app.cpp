module;

#include <stdio.h>

module sq.stage;

import sq.app;
import sq.files;
import sq.memory;
import sq.time;
import std;

namespace sq
{

namespace
{

/// The App's own directory in the app's private files, and what it keeps there.
constexpr std::string_view save_directory = "squared";
constexpr std::string_view model_file_name = "squared/model.state";
/// Where 7.6 and 7.7 kept the screens; removed at start, if one is left.
constexpr std::string_view old_screens_file = "squared/screens";

/// The first line of what the App gives the platform to keep: there even
/// with no screens to keep, so a kept activity is told from a new launch.
constexpr std::string_view state_header = "squared app 1\n";

/// The platform's paths, written and read with no roots: the activity's file
/// system may be gone (a save from the model's thread, after it).
[[nodiscard]] files::PosixFileSystem paths_only()
{
    return files::PosixFileSystem( files::PosixFileSystemRoots{} );
}

} // namespace

App::App() noexcept
    : stage( dispatcher_.ui() )
{}

App::~App()
{
    // The models first: they save, and their threads are joined while the
    // dispatcher they use still exists.
    end_models();
}

void App::end_models() noexcept
{
    // Each is asked before any is waited for, so they save at the same time.
    dispatcher_.ui().quit();
    while( !models_.empty() ) {
        models_.pop_back(); // the last launched first
    }
}

void App::set_text_input_service( app::TextInputService *service ) noexcept
{
    stage.set_text_input_service( service );
}

void App::set_system_gesture_service( app::SystemGestureService *service ) noexcept
{
    stage.set_system_gestures( service );
}

void App::set_clipboard_service( app::ClipboardService *service ) noexcept
{
    stage.set_clipboard( service );
}

void App::set_background_service( app::BackgroundService *service ) noexcept
{
    background_ = service;
}

bool App::keep_running( const RunningNotice &notice ) noexcept
{
    if( background_ == nullptr || !background_->available() ) {
        return false;
    }
    keeping_ = background_->keep_running( notice.title, notice.text );
    return keeping_;
}

void App::stop_running() noexcept
{
    if( keeping_ && background_ != nullptr ) {
        background_->stop_running();
    }
    keeping_ = false;
}

void App::set_report( app::Report report ) noexcept
{
    report_ = report;
    stage.set_report( report );
}

bool App::create( app::Runtime &runtime )
{
    const std::span<const std::byte> saved = saved_;
    saved_ = {};
    // A run held, and a new launch (Android kept nothing for this activity:
    // a swipe from the recent apps, with the process left alive): it starts
    // fresh, as after a quit. The model saved when the app left the screen.
    // Not while it keeps running in the background (12.6): that is what the
    // notification says, and the shell or the download is still at work.
    if( started_ && saved.empty() && !keeping_ ) {
        shut_down();
    }
    stage.attach( runtime );
    if( !started_ ) {
        // The first window of the process, or the first since a quit.
        started_ = true;
        quit_ = false;
        visible_ = true;
        to_background_ = false;
        find_saves( runtime.files );
        squared_main( *this );
        // Every C++ screen names.json lists should be added by now.
        stage.check_screens();
        const std::string_view text( reinterpret_cast<const char *>( saved.data() ), saved.size() );
        restore_screens( text );
    }
    // A skin that will not load is not a reason to refuse to start: the
    // Stage draws dark red and has said why.
    return true;
}

void App::set_saved_state( std::span<const std::byte> saved ) noexcept
{
    saved_ = saved;
}

std::size_t App::save_state( std::span<std::byte> out ) noexcept
{
    if( quit_requested() || out.size() < state_header.size() ) {
        return 0; // a quit starts the next launch fresh
    }
    auto *text = reinterpret_cast<char *>( out.data() );
    std::copy( state_header.begin(), state_header.end(), text );
    std::size_t length = state_header.size();
    if( stage.keeps_screens() ) {
        // Nothing to show again, or the Stage said why not: the header alone.
        length += stage.save( { text + length, out.size() - length } );
    }
    return length;
}

void App::find_saves( files::FileSystem &files )
{
    model_path_.clear();
    if( const files::FileResult made = files.local( save_directory ).make_directories();
        !made.has_value() ) {
        // No private files at all (a host test) is not worth a line; a failure is.
        if( made.error().code != files::FileErrorCode::NotSupported ) {
            report_( std::string( "app: nothing will be kept: " ) + made.error().what() + ": " +
                     std::string( save_directory ) );
        }
        return;
    }
    model_path_ = files.resolve_platform_path( files::FileType::Local, model_file_name );
    static_cast<void>( files.remove( files::FileType::Local, old_screens_file ) );
}

messaging::detail::Lane *App::place_for( const messaging::ModelNames &names,
                                         const messaging::HarnessSettings &settings )
{
    const auto lane = dispatcher_.open( names, settings );
    if( lane.has_value() ) {
        return *lane;
    }
    using Why = messaging::LaunchRefusal::Why;
    std::string line = "app: launch " + std::string( names.type ) + ": ";
    switch( lane.error().why ) {
        case Why::name_taken: {
            const messaging::NameTable *names_known = dispatcher_.ui().names();
            const std::string_view text = names_known != nullptr
                                              ? names_known->text( lane.error().name )
                                              : std::string_view{};
            line += "another model takes ";
            line += text.empty() ? "one of its names" : text;
            line += "; what is sent to it can go to one alone";
            break;
        }
        case Why::rest_taken:
            line += "it says no `takes`, and another model has what no other takes already";
            break;
        case Why::too_many_models:
            line += std::to_string( messaging::Dispatcher::most_models ) + " models run already";
            break;
        case Why::too_many_names:
            line += "the table of names is full: raise SQUARED_TELEGRAPH_ROUTES";
            break;
    }
    line += " (running:";
    for( std::size_t i = 0; i < dispatcher_.models(); ++i ) {
        line += ' ';
        line += dispatcher_.ui().model_stats( i ).type;
    }
    line += ')';
    report_( line );
    return nullptr;
}

namespace
{

/// squared/model.state for the type `sqide::Git`: squared/model.sqide_Git.state.
std::string file_of( const std::string &one, std::string_view type )
{
    std::string name; // what is not a letter or a digit is one `_`
    for( const char c : type ) {
        const bool word =
            ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' );
        if( word || ( !name.empty() && name.back() != '_' ) ) {
            name += word ? c : '_';
        }
    }
    constexpr std::size_t most = 120; // a file's name holds 255
    if( name.size() > most ) {
        // A template's: its start, and the whole text's hash.
        const std::uint64_t whole = messaging::name_hash( type );
        name = std::format( "{}_{:016x}", std::string_view( name ).substr( 0, most ), whole );
    }
    std::string path = one;
    path.insert( path.size() - std::string_view( "state" ).size(), name + "." );
    return path;
}

} // namespace

detail::ModelFile App::model_file( std::span<const std::string_view> types )
{
    detail::ModelFile file;
    file.failed = &save_failed_;
    if( model_path_.empty() ) {
        return file;
    }
    const auto read = [&]( const std::string &path ) {
        const files::FileReadResult got = paths_only().read( files::FileType::Absolute, path );
        if( got.has_value() ) {
            file.saved.insert( file.saved.end(), got->begin(), got->end() );
            return true;
        }
        if( got.error().code != files::FileErrorCode::NotFound ) {
            report_( "app: the model's save " + path +
                     " could not be read: " + got.error().what() );
        }
        return false;
    };
    if( types.empty() ) {
        file.paths.push_back( model_path_ );
        read( model_path_ );
        return file;
    }
    bool missed = false;
    for( const std::string_view type : types ) {
        file.paths.push_back( file_of( model_path_, type ) );
        missed = !read( file.paths.back() ) || missed;
    }
    if( missed ) {
        // The first launch since the app ran one model: what that one kept,
        // before the rest, so a part's own save has the last word.
        std::vector<std::byte> own = std::move( file.saved );
        file.saved.clear();
        read( model_path_ );
        file.saved.insert( file.saved.end(), own.begin(), own.end() );
    }
    return file;
}

void App::restore_screens( std::string_view saved )
{
    if( saved.empty() ) {
        return; // a new launch
    }
    if( !saved.starts_with( state_header ) ) {
        report_( "app: what Android kept is not this app's: the screens start fresh" );
        return;
    }
    const std::string_view screens = saved.substr( state_header.size() );
    if( screens.empty() || !stage.keeps_screens() ) {
        return;
    }
    static_cast<void>( stage.restore( screens ) );
}

void App::handle_event( const app::Event &event )
{
    using Type = app::Event::Type;
    if( stage.event( event ) ) {
        return;
    }
    // Nothing wanted it. Back at the root sends the app to the background,
    // as Home does (7.8: it quit); the platform asking to quit quits.
    if( event.type == Type::BackRequested ) {
        to_background_ = true;
    } else if( event.type == Type::QuitRequested ) {
        quit_ = true;
    }
}

void App::update( std::chrono::nanoseconds delta )
{
    // A frame starts: what the last one made in sq::scratch() is taken
    // back. A model on this thread shares it for its turn.
    reset_scratch();
    turn_models();
    stage.update( delta );
}

void App::turn_models() noexcept
{
    for( const detail::HeldModel &model : models_ ) {
        static_cast<void>( model->turn() );
    }
}

void App::render( graphics::Context &graphics )
{
    stage.render( graphics );
}

std::chrono::nanoseconds App::idle_wait() noexcept
{
    using std::chrono::nanoseconds;
    // A model on this thread runs in the frames: no frame, no turn.
    const auto here = []( const detail::HeldModel &model ) { return model->on_ui_thread(); };
    if( std::ranges::any_of( models_, here ) ) {
        return nanoseconds::zero();
    }
    const nanoseconds wait = stage.idle_wait();
    if( wait <= nanoseconds::zero() ) {
        return nanoseconds::zero();
    }
    // A model on its own thread wakes the UI when it sends; unless it has
    // sent already, then the next frame takes it.
    return dispatcher_.ui().ready_to_sleep() ? wait : nanoseconds::zero();
}

int App::wake_fd() const noexcept
{
    return dispatcher_.ui().wake_fd();
}

void App::woke() noexcept
{
    dispatcher_.ui().woke();
}

void App::foreground()
{
    if( visible_ ) {
        return;
    }
    visible_ = true;
    const time::TimePoint away = time::since_boot() - left_at_;
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>( away );
    dispatcher_.ui().foreground( static_cast<std::uint64_t>( milliseconds.count() ) );
    if( save_failed_.exchange( false, std::memory_order_relaxed ) ) {
        report_( "app: the model's save could not be written; the one before it stays" );
    }
}

void App::background()
{
    if( !visible_ ) {
        return;
    }
    visible_ = false;
    left_at_ = time::since_boot();
    // Off the screen: the scratch's pages go back at the next reset.
    trim_scratch();
    dispatcher_.ui().background();
    // A model on this thread takes its turn now, so it saves before the app
    // stops: it may not run again. On its own thread it wakes for it.
    turn_models();
}

void App::low_memory()
{
    // Screens beneath the top keep no widgets already; the Stage lets go of
    // what it keeps warm, and the model hears of it.
    stage.low_memory();
    trim_scratch(); // every thread's scratch, at its next reset
    dispatcher_.ui().low_memory();
}

void App::resize( int width, int height )
{
    stage.resize( width, height );
}

void App::safe_area_changed( const app::SafeArea &area )
{
    stage.set_safe_area( area );
}

void App::density_changed( int dots_per_inch )
{
    stage.set_density( dots_per_inch );
}

void App::surface_created( graphics::Context &graphics )
{
    stage.surface_created( graphics );
}

void App::dispose()
{
    // The activity is going. Quitting: the model saves and stops, and the
    // next launch starts afresh. Otherwise only the window's half goes; the
    // model runs on, and the next activity reattaches.
    if( quit_requested() ) {
        shut_down();
    }
    // What modules keep for this activity (its files, its window) goes
    // before the Stage lets go of them.
    tell_end( Ending::activity );
    stage.detach();
    // What the platform handed over lives as long as its activity: the next
    // one hands its own (reopened from the recent apps, the process lives on).
    stage.set_text_input_service( nullptr );
    stage.set_clipboard( nullptr );
    stage.set_system_gestures( nullptr );
    set_report( {} );
}

bool App::quit_requested() const noexcept
{
    return quit_ || stage.leave_requested();
}

bool App::take_background_request() noexcept
{
    const bool asked = stage.take_background_request(); // a `back` tap at the root
    return std::exchange( to_background_, false ) || asked;
}

bool App::at_end( EndHook hook, void *context ) noexcept
{
    if( hook == nullptr ) {
        return false;
    }
    for( std::size_t i = 0; i < end_count_; ++i ) {
        if( ends_[i].hook == hook && ends_[i].context == context ) {
            return true; // squared_main again, at a new launch
        }
    }
    if( end_count_ == max_end_hooks ) {
        report_( "app: at_end: " + std::to_string( max_end_hooks ) + " hooks are there already" );
        return false;
    }
    ends_[end_count_++] = { hook, context };
    return true;
}

void App::drop_at_end( EndHook hook, void *context ) noexcept
{
    for( std::size_t i = 0; i < end_count_; ++i ) {
        if( ends_[i].hook == hook && ends_[i].context == context ) {
            std::copy( ends_.begin() + static_cast<std::ptrdiff_t>( i ) + 1,
                       ends_.begin() + end_count_,
                       ends_.begin() + static_cast<std::ptrdiff_t>( i ) );
            ends_[--end_count_] = {};
            return;
        }
    }
}

void App::tell_end( Ending ending ) noexcept
{
    for( std::size_t i = 0; i < end_count_; ++i ) {
        ends_[i].hook( ends_[i].context, ending );
    }
}

void App::shut_down() noexcept
{
    // What modules keep for a launch goes first, while its screens are there.
    tell_end( Ending::launch );
    stop_running(); // the notification goes with the model
    end_models();
    // The screens before the dispatcher: their bindings are in its cache, and what
    // their widgets say as they go is this launch's, not the next one's.
    stage.clear();
    // The dispatcher keeps this launch's values and names. The next start gets
    // a new one, in the same storage, so the Stage's reference to its
    // telegraph stays good.
    std::destroy_at( &dispatcher_ );
    std::construct_at( &dispatcher_ );
    started_ = false;
    quit_ = false;
    to_background_ = false;
}

} // namespace sq
