// sq.android's tool API (tool_api.cppm): the server, moved from sqterm's
// sq_android/api.cpp (its install fix and sqterm-open, 2026-12-24) so sqterm
// and sqIDE serve one copy.
//
// Each connection is served on a thread of its own, attached to the VM, so a
// status or a launch never waits behind an install; every Java call opens a
// local frame and closes it. Android is reached through the application's
// context, which lives as long as the process.
//
// install and uninstall go through PackageInstaller, which answers through an
// IntentSender: a PendingIntent to squared's shim receiver,
// dev.squared.ResultReceiver, whose onReceive is native (on_receive, on the
// main thread). Android's confirmation screen arrives that way first
// (STATUS_PENDING_USER_ACTION). Android lets the app start it only while the
// app is on screen, and blocks it in silence otherwise; so it is started at
// once when the app is in front, and kept for the moment it comes back
// (on_resume) when it is not. The final status then wakes the request waiting
// on its thread. A request whose command has gone (Ctrl+C, the shell closed)
// is abandoned, so its prompt never turns up later; a new install replaces one
// still waiting.
//
// open hands a file or a link to Android (as termux-open): a file as a
// content:// URI from squared's shim provider, dev.squared.FileProvider, whose
// methods are native here and serve only the files open named.
//
// A host tool's rules do not apply: this is resident code, but idle until a
// command connects, and its tables hold a handful of entries (std::map is
// kept for them; nothing here runs per frame).

module;

#include <android/log.h>
#include <android/native_activity.h>
#include <jni.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

module sq.android;

import sq.data;
import std;

namespace sq::android
{

namespace
{

constexpr jint kFrame = 32;
constexpr jint kFlagActivityNewTask = 0x10000000;   // Intent.FLAG_ACTIVITY_NEW_TASK
constexpr jint kFlagActivityClearTask = 0x00008000; // Intent.FLAG_ACTIVITY_CLEAR_TASK
constexpr std::size_t kRequestLimit = 64 * 1024;
constexpr int kRequestTimeoutMs = 5000;
constexpr int kFlagUpdateCurrent = 0x08000000; // PendingIntent.FLAG_UPDATE_CURRENT
constexpr int kFlagMutable =
    0x02000000; // PendingIntent.FLAG_MUTABLE (API 31): Android fills in the status
constexpr int kStatusPendingUserAction = -1; // PackageInstaller.STATUS_PENDING_USER_ACTION
constexpr int kStatusSuccess = 0;            // PackageInstaller.STATUS_SUCCESS
constexpr const char *kReceiver = "dev.squared.ResultReceiver";
constexpr auto kAnswerTimeout = std::chrono::minutes( 10 ); // a person is deciding
constexpr auto kSlowAnswer = std::chrono::seconds( 20 );    // no prompt yet: say why it may be
constexpr int kMaxConnections = 8;                          // served at once, each on its thread
constexpr std::size_t kSharedFiles = 64;                    // files open remembers, newest kept
constexpr jint kFlagGrantRead = 0x00000001;                 // Intent.FLAG_GRANT_READ_URI_PERMISSION
constexpr jint kModeReadOnly = 0x10000000;                  // ParcelFileDescriptor.MODE_READ_ONLY
constexpr const char *kProvider = "dev.squared.FileProvider";

/// PackageInstaller.STATUS_* by name, for the error's code.
std::string status_name( int status )
{
    switch( status ) {
        case 0:
            return "STATUS_SUCCESS";
        case 1:
            return "STATUS_FAILURE";
        case 2:
            return "STATUS_FAILURE_BLOCKED";
        case 3:
            return "STATUS_FAILURE_ABORTED";
        case 4:
            return "STATUS_FAILURE_INVALID";
        case 5:
            return "STATUS_FAILURE_CONFLICT";
        case 6:
            return "STATUS_FAILURE_STORAGE";
        case 7:
            return "STATUS_FAILURE_INCOMPATIBLE";
        case 8:
            return "STATUS_FAILURE_TIMEOUT";
        default:
            return "STATUS_" + std::to_string( status );
    }
}

/// What each status means to the person at the keyboard.
std::string status_hint( int status, const std::string &app )
{
    switch( status ) {
        case 3:
            return "cancelled";
        case 5:
            return "an app with this package is installed, signed with another key: uninstall it "
                   "first";
        case 4:
            return "not a valid APK";
        case 6:
            return "not enough storage";
        case 7:
            return "not for this phone (its ABI or Android version)";
        case 2:
            return "blocked: allow " + app + " in Settings, Install unknown apps";
        default:
            return {};
    }
}

/// The log's tag: the app's name, set once before the server's thread starts.
std::string &log_tag()
{
    static std::string tag = "squared";
    return tag;
}

void say( const char *what, const std::string &detail = {} ) noexcept
{
    __android_log_print( ANDROID_LOG_INFO, log_tag().c_str(), "tool api: %s%s%s", what,
                         detail.empty() ? "" : " ", detail.c_str() );
}

using sq::data::JsonValue;

std::string response( JsonValue value )
{
    auto text = sq::data::write_json( value );
    return text.has_value() ? *text + "\n" : std::string( "{\"sq\": 1, \"ok\": false}\n" );
}

std::string ok( JsonValue result )
{
    return response( JsonValue( JsonValue::Object{ { "sq", JsonValue( std::int64_t{ 1 } ) },
                                                   { "ok", JsonValue( true ) },
                                                   { "result", std::move( result ) } } ) );
}

std::string fail( std::string_view code, std::string message )
{
    return response( JsonValue( JsonValue::Object{
        { "sq", JsonValue( std::int64_t{ 1 } ) },
        { "ok", JsonValue( false ) },
        { "error", JsonValue( JsonValue::Object{
                       { "code", JsonValue( code ) },
                       { "message", JsonValue( std::move( message ) ) } } ) } } ) );
}

/// A package name as Android has them: letters, digits, _ and dots.
bool good_package( std::string_view name )
{
    if( name.empty() || name.size() > 255 || name.front() == '.' || name.back() == '.' ) {
        return false;
    }
    return std::ranges::all_of( name, []( char c ) {
        return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) ||
               c == '_' || c == '.';
    } );
}

/// The pending Java exception's toString, cleared; "" when there is none.
std::string take_exception( JNIEnv *env )
{
    jthrowable thrown = env->ExceptionOccurred();
    if( thrown == nullptr ) {
        return {};
    }
    env->ExceptionClear();
    std::string text = "a Java exception";
    jclass type = env->GetObjectClass( thrown );
    jmethodID to_string =
        type != nullptr ? env->GetMethodID( type, "toString", "()Ljava/lang/String;" ) : nullptr;
    if( to_string != nullptr ) {
        auto s = static_cast<jstring>( env->CallObjectMethod( thrown, to_string ) );
        if( env->ExceptionCheck() ) {
            env->ExceptionClear();
        }
        if( s != nullptr ) {
            const char *chars = env->GetStringUTFChars( s, nullptr );
            if( chars != nullptr ) {
                text = chars;
                env->ReleaseStringUTFChars( s, chars );
            }
        }
    }
    return text;
}

/// A Java string's UTF-8; "" for null.
std::string string_of( JNIEnv *env, jobject value )
{
    if( value == nullptr ) {
        return {};
    }
    auto s = static_cast<jstring>( value );
    const char *chars = env->GetStringUTFChars( s, nullptr );
    if( chars == nullptr ) {
        return {};
    }
    std::string text = chars;
    env->ReleaseStringUTFChars( s, chars );
    return text;
}

/// True (and why, if nothing else said it) when a Java call threw.
bool thrown( JNIEnv *env, std::string &why )
{
    std::string e = take_exception( env );
    if( e.empty() ) {
        return false;
    }
    if( why.empty() ) {
        why = std::move( e );
    }
    return true;
}

bool make_directories( const std::string &dir )
{
    std::error_code ec;
    std::filesystem::create_directories( dir, ec );
    return !ec;
}

/// Writes all of `text` to the command, never raising SIGPIPE: false when
/// the command has gone.
bool send_all( int connection, std::string_view text ) noexcept
{
    std::size_t sent = 0;
    while( sent < text.size() ) {
        const ssize_t n =
            ::send( connection, text.data() + sent, text.size() - sent, MSG_NOSIGNAL );
        if( n < 0 && errno == EINTR ) {
            continue;
        }
        if( n <= 0 ) {
            return false;
        }
        sent += static_cast<std::size_t>( n );
    }
    return true;
}

/// Whether the command at the other end has closed its side for good (it
/// ended, or was interrupted). Its write side ends with its request, so only
/// a full hang-up counts.
bool gone( int connection ) noexcept
{
    pollfd p{ connection, POLLIN, 0 };
    if( ::poll( &p, 1, 0 ) <= 0 ) {
        return false;
    }
    return ( p.revents & ( POLLHUP | POLLERR | POLLNVAL ) ) != 0;
}

/// A progress line, as the request asked for them.
std::string progress_line( std::string_view text )
{
    return response( JsonValue( JsonValue::Object{ { "sq", JsonValue( std::int64_t{ 1 } ) },
                                                   { "progress", JsonValue( text ) } } ) );
}

/// A file's MIME type by its extension; "" when Android does not know it.
std::string mime_of( JNIEnv *env, const std::string &path )
{
    const auto slash = path.rfind( '/' );
    const auto dot = path.rfind( '.' );
    if( dot == std::string::npos || ( slash != std::string::npos && dot < slash ) ) {
        return {};
    }
    std::string extension = path.substr( dot + 1 );
    for( char &c : extension ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    if( extension == "apk" ) {
        return "application/vnd.android.package-archive";
    }
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return {};
    }
    std::string type;
    jclass map_class = env->FindClass( "android/webkit/MimeTypeMap" );
    if( map_class != nullptr && !env->ExceptionCheck() ) {
        jmethodID single =
            env->GetStaticMethodID( map_class, "getSingleton", "()Landroid/webkit/MimeTypeMap;" );
        jobject map =
            single != nullptr ? env->CallStaticObjectMethod( map_class, single ) : nullptr;
        jmethodID of = env->GetMethodID( map_class, "getMimeTypeFromExtension",
                                         "(Ljava/lang/String;)Ljava/lang/String;" );
        if( map != nullptr && of != nullptr && !env->ExceptionCheck() ) {
            type = string_of(
                env, env->CallObjectMethod( map, of, env->NewStringUTF( extension.c_str() ) ) );
        }
    }
    if( env->ExceptionCheck() ) {
        env->ExceptionClear();
    }
    env->PopLocalFrame( nullptr );
    return type;
}

/// A link rather than a path: a scheme before any slash (https:, mailto:).
bool is_link( std::string_view target )
{
    const auto colon = target.find( ':' );
    if( colon == std::string_view::npos || colon == 0 ) {
        return false;
    }
    return std::ranges::all_of( target.substr( 0, colon ), []( char c ) {
        return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) ||
               c == '+' || c == '-' || c == '.';
    } );
}

/// A path's last part, encoded for a URI's path (unreserved characters kept).
std::string uri_name( const std::string &path )
{
    const auto slash = path.rfind( '/' );
    const std::string name = slash == std::string::npos ? path : path.substr( slash + 1 );
    std::string out;
    for( const char ch : name ) {
        const auto c = static_cast<unsigned char>( ch );
        if( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) ||
            c == '-' || c == '_' || c == '.' || c == '~' ) {
            out += static_cast<char>( c );
        } else {
            constexpr const char *hex = "0123456789ABCDEF";
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out.empty() ? "file" : out;
}

} // namespace

namespace
{

class Server final
{
    public:
        /// start_tool_api: once a process.
        bool start( ANativeActivity *activity, const ToolApiOptions &options ) noexcept;
        /// watch_tool_api: each activity.
        void watch( ANativeActivity *activity ) noexcept;

        /// The socket's path: the prefix's var/run/ and the options' socket_name.
        [[nodiscard]] std::string path() const
        {
            const std::lock_guard lock( start_mutex_ );
            return listen_fd_ >= 0 ? path_ : std::string();
        }

        Server() = default;
        Server( const Server & ) = delete;
        Server &operator=( const Server & ) = delete;

    private:
        void serve( std::stop_token stop ) noexcept;
        void answer( int connection, JNIEnv *env ) noexcept;
        std::string handle( std::string_view request, int connection, JNIEnv *env ) noexcept;
        /// The installed APK's path (Context.getPackageCodePath), or "".
        std::string apk_path( JNIEnv *env ) noexcept;
        /// Starts the package's launcher activity: "" when it did, else why not.
        std::string launch( JNIEnv *env, const std::string &package, bool console_only ) noexcept;
        /// Starts one of the app's own activities by its class, in a task of
        /// its own (the play window): "" when it did, else why not.
        std::string start_activity( JNIEnv *env, const std::string &class_name ) noexcept;
        /// Hands a file or a link to Android (ACTION_VIEW, or ACTION_SEND):
        /// "" when an app took it, else why not.
        std::string open( JNIEnv *env, const std::string &target, bool send, bool chooser,
                          std::string type ) noexcept;
        /// An installed package's versionCode (PackageInfo.getLongVersionCode).
        std::optional<std::int64_t> version_code( JNIEnv *env,
                                                  const std::string &package ) noexcept;
        /// the app's PackageInstaller; a local reference (in the caller's frame).
        jobject package_installer( JNIEnv *env ) noexcept;
        /// Whether Android lets the app install (Settings, "Install unknown apps").
        bool can_install( JNIEnv *env ) noexcept;
        /// Abandons the app's own sessions an earlier process left: their prompts
        /// would otherwise turn up with nobody waiting.
        void abandon_leftovers( JNIEnv *env ) noexcept;
        /// Abandons one install session (nothing when it is already over).
        void abandon( JNIEnv *env, int session ) noexcept;

        /// What PackageInstaller said in the end.
        struct Outcome
        {
                int status = 1;      // PackageInstaller.STATUS_*; 1, STATUS_FAILURE, when unknown
                std::string message; // its EXTRA_STATUS_MESSAGE
                std::string package; // its EXTRA_PACKAGE_NAME
        };
        /// One install or uninstall, from commit to Android's final status.
        struct Request
        {
                bool installing = true;
                int session = -1;               // an install's session, to abandon
                std::optional<Outcome> outcome; // the final status, when it came
                std::deque<std::string> notes;  // progress for the waiting command
                // Android's screen, kept for the app's return (a global reference).
                jobject confirm = nullptr;
                bool asked = false;    // STATUS_PENDING_USER_ACTION came
                bool replaced = false; // a newer install took its place
        };
        /// Installs the APK and waits for Android's answer; std::nullopt (why in
        /// `why`) when it could not even be asked, or no answer came.
        std::optional<Outcome> install( JNIEnv *env, const std::string &apk, int connection,
                                        bool progress, std::string &why ) noexcept;
        std::optional<Outcome> uninstall( JNIEnv *env, const std::string &package, int connection,
                                          bool progress, std::string &why ) noexcept;
        /// An IntentSender that brings request `id`'s result to on_receive.
        jobject result_sender( JNIEnv *env, int id ) noexcept;
        /// Waits for request `id`'s final status, passing its notes on when
        /// `progress`: 10 minutes at most (a person is answering), and no longer
        /// than the command that asked (its end of `connection` closed).
        std::optional<Outcome> wait_for( JNIEnv *env, int id, int connection, bool progress,
                                         std::string &why ) noexcept;
        /// A note for request `id`'s command (results_mutex_ held).
        void note( int id, std::string text );
        /// Starts Android's confirmation (on the main thread): false when it
        /// could not be started.
        bool start_confirmation( JNIEnv *env, jobject confirm, std::string &why ) noexcept;
        /// dev.squared.ResultReceiver.onReceive(Context, Intent), on the main thread.
        static void on_receive( JNIEnv *env, jobject receiver, jobject context, jobject intent );
        bool register_receiver( ANativeActivity *activity ) noexcept;
        bool register_provider( ANativeActivity *activity ) noexcept;
        static void on_resume( ANativeActivity *activity );
        static void on_pause( ANativeActivity *activity );

        /// dev.squared.FileProvider's natives (any binder thread).
        static jstring provider_type( JNIEnv *env, jobject self, jobject uri );
        static jobject provider_open( JNIEnv *env, jobject self, jobject uri, jstring mode );
        static jobject provider_query( JNIEnv *env, jobject self, jobject uri,
                                       jobjectArray projection, jstring selection,
                                       jobjectArray selection_args, jstring sort );
        static jobject provider_insert( JNIEnv *env, jobject self, jobject uri, jobject values );
        static jint provider_update( JNIEnv *env, jobject self, jobject uri, jobject values,
                                     jstring selection, jobjectArray selection_args );
        static jint provider_delete( JNIEnv *env, jobject self, jobject uri, jstring selection,
                                     jobjectArray selection_args );
        /// The file a provider URI names: its path, or "" for none it knows.
        std::string shared_file( JNIEnv *env, jobject uri );

        mutable std::mutex start_mutex_; // start() against path()
        std::string app_;                // the options' app_name: in what the commands print
        std::string request_extra_;      // "<package>.REQUEST": which request a result answers
        JavaVM *vm_ = nullptr;
        jobject context_ = nullptr; // the application's: a global reference
        int api_level_ = 0;
        std::string path_;
        std::string authority_; // the provider's: the package name and ".files"
        std::string package_;   // the app's own package: where `activity` looks
        int listen_fd_ = -1;
        bool receiver_ = false;               // the shim's onReceive registered
        bool provider_ = false;               // the shim provider's natives registered
        std::atomic<bool> in_front_{ false }; // the activity is resumed
        std::atomic<int> connections_{ 0 };   // served now, each on its thread

        std::mutex results_mutex_;
        std::condition_variable results_changed_;
        std::map<int, Request> requests_; // waiting installs and uninstalls, by id
        int next_request_ = 1;            // seeded from the clock in start()

        std::mutex files_mutex_;
        std::map<std::string, std::string> files_; // token -> path: what open shared
        std::deque<std::string> file_order_;       // tokens, oldest first

        std::jthread thread_; // last: stopped before the rest goes
};

/// The process's one server.
Server &server() noexcept
{
    static Server one;
    return one;
}

} // namespace

bool Server::start( ANativeActivity *activity, const ToolApiOptions &options ) noexcept
{
    const std::lock_guard start_lock( start_mutex_ );
    if( vm_ != nullptr ) {
        return listen_fd_ >= 0; // once a process
    }
    vm_ = activity->vm;
    app_ = options.app_name.empty() ? std::string( "the app" ) : options.app_name;
    log_tag() = options.app_name.empty() ? std::string( "squared" ) : options.app_name;
    api_level_ = activity->sdkVersion;
    // Request ids name PendingIntents, which outlive the process: from the
    // clock, so a new process never reuses an old one's.
    next_request_ =
        static_cast<int>( ( static_cast<std::uint32_t>( ::time( nullptr ) ) & 0x3FFFFFU ) << 8U ) +
        1;
    JNIEnv *env = activity->env;
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return false;
    }
    jclass activity_class = env->GetObjectClass( activity->clazz );
    jmethodID get_application =
        env->GetMethodID( activity_class, "getApplicationContext", "()Landroid/content/Context;" );
    jobject application = get_application != nullptr
                              ? env->CallObjectMethod( activity->clazz, get_application )
                              : nullptr;
    const std::string failure = take_exception( env );
    if( application != nullptr && failure.empty() ) {
        context_ = env->NewGlobalRef( application );
        jclass context_class = env->GetObjectClass( application );
        jmethodID get_package =
            env->GetMethodID( context_class, "getPackageName", "()Ljava/lang/String;" );
        if( get_package != nullptr ) {
            const std::string package =
                string_of( env, env->CallObjectMethod( application, get_package ) );
            authority_ = package + ".files";
            package_ = package;
            request_extra_ = package + ".REQUEST";
        }
        if( env->ExceptionCheck() ) {
            env->ExceptionClear();
        }
    }
    env->PopLocalFrame( nullptr );
    if( context_ == nullptr ) {
        say( "no application context", failure );
        return false;
    }
    receiver_ = register_receiver( activity );
    provider_ = register_provider( activity );

    // The prefix's var/run/: files/usr, as the shell's $PREFIX (prefix.cpp).
    if( activity->internalDataPath == nullptr ) {
        return false;
    }
    const std::string run = std::string( activity->internalDataPath ) + "/usr/var/run";
    if( options.socket_name.empty() || options.socket_name.find( '/' ) != std::string::npos ) {
        say( "no socket name", options.socket_name );
        return false;
    }
    path_ = run + "/" + options.socket_name;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if( path_.size() >= sizeof( address.sun_path ) || !make_directories( run ) ) {
        say( "no socket path", path_ );
        return false;
    }
    std::memcpy( address.sun_path, path_.c_str(), path_.size() + 1 );
    const int fd = ::socket( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0 );
    if( fd < 0 ) {
        return false;
    }
    ::unlink( path_.c_str() ); // one left by a process that has gone
    if( ::bind( fd, reinterpret_cast<sockaddr *>( &address ), sizeof( address ) ) != 0 ||
        ::chmod( path_.c_str(), 0600 ) != 0 || ::listen( fd, 8 ) != 0 ) {
        say( "cannot serve", path_ + ": " + std::strerror( errno ) );
        ::close( fd );
        return false;
    }
    listen_fd_ = fd;
    thread_ = std::jthread( [this]( std::stop_token stop ) { serve( stop ); } );
    say( "serving", path_ );
    return true;
}

namespace
{
void ( *glue_on_resume )( ANativeActivity * ) = nullptr;
void ( *glue_on_pause )( ANativeActivity * ) = nullptr;
} // namespace

void Server::watch( ANativeActivity *activity ) noexcept
{
    if( activity->callbacks->onResume != &Server::on_resume ) {
        glue_on_resume = activity->callbacks->onResume;
        activity->callbacks->onResume = &Server::on_resume;
    }
    if( activity->callbacks->onPause != &Server::on_pause ) {
        glue_on_pause = activity->callbacks->onPause;
        activity->callbacks->onPause = &Server::on_pause;
    }
}

void Server::on_resume( ANativeActivity *activity )
{
    if( glue_on_resume != nullptr ) {
        glue_on_resume( activity );
    }
    Server &self = server();
    self.in_front_.store( true );
    if( self.context_ == nullptr ) {
        return;
    }
    // A confirmation Android sent while the app was away: now it can show.
    JNIEnv *env = activity->env;
    std::vector<std::pair<int, jobject>> waiting;
    {
        const std::lock_guard lock( self.results_mutex_ );
        for( auto &[id, request] : self.requests_ ) {
            if( request.confirm == nullptr || request.replaced ) {
                continue;
            }
            waiting.emplace_back( id, request.confirm );
            request.confirm = nullptr;
        }
    }
    for( auto &[id, confirm] : waiting ) {
        std::string why;
        const bool shown = self.start_confirmation( env, confirm, why );
        env->DeleteGlobalRef( confirm );
        say( shown ? "asking the person, back in front" : "confirmation not shown",
             std::to_string( id ) + " " + why );
        const std::lock_guard lock( self.results_mutex_ );
        if( !self.requests_.contains( id ) ) {
            continue;
        }
        if( shown ) {
            self.note( id, "confirm on the screen: Android's prompt is showing" );
        } else {
            self.requests_[id].outcome =
                Outcome{ 1, why.empty() ? "Android's confirmation could not be shown" : why, {} };
        }
    }
    if( !waiting.empty() ) {
        self.results_changed_.notify_all();
    }
}

void Server::on_pause( ANativeActivity *activity )
{
    server().in_front_.store( false );
    if( glue_on_pause != nullptr ) {
        glue_on_pause( activity );
    }
}

void Server::serve( std::stop_token stop ) noexcept
{
    {
        JNIEnv *env = nullptr;
        JavaVMAttachArgs args{ JNI_VERSION_1_6, "sq tool api", nullptr };
        if( vm_->AttachCurrentThread( &env, &args ) == JNI_OK && env != nullptr ) {
            if( receiver_ ) {
                abandon_leftovers( env );
            }
            vm_->DetachCurrentThread();
        }
    }
    while( !stop.stop_requested() ) {
        pollfd p{ listen_fd_, POLLIN, 0 };
        const int ready = ::poll( &p, 1, 1000 );
        if( ready <= 0 ) {
            continue;
        }
        const int connection = ::accept4( listen_fd_, nullptr, nullptr, SOCK_CLOEXEC );
        if( connection < 0 ) {
            continue;
        }
        if( connections_.load() >= kMaxConnections ) {
            send_all( connection, fail( "busy", app_ + " is already serving " +
                                                    std::to_string( kMaxConnections ) +
                                                    " commands; try again when one ends" ) );
            ::close( connection );
            continue;
        }
        // Each on its own thread: an install waiting on the person never
        // holds up a status, a launch or the next install.
        ++connections_;
        std::thread( [this, connection] {
            JNIEnv *env = nullptr;
            JavaVMAttachArgs args{ JNI_VERSION_1_6, "sq tool api", nullptr };
            if( vm_->AttachCurrentThread( &env, &args ) == JNI_OK && env != nullptr ) {
                answer( connection, env );
                vm_->DetachCurrentThread();
            } else {
                say( "cannot attach a thread to the VM" );
            }
            ::close( connection );
            --connections_;
        } ).detach();
    }
}

void Server::answer( int connection, JNIEnv *env ) noexcept
{
    // Only the app's own user (the socket's mode says so too).
    ucred peer{};
    socklen_t size = sizeof( peer );
    if( ::getsockopt( connection, SOL_SOCKET, SO_PEERCRED, &peer, &size ) != 0 ||
        peer.uid != ::getuid() ) {
        return;
    }
    // The request: everything until the client ends its side, or a newline.
    std::string request;
    std::array<char, 4096> buffer{};
    for( ;; ) {
        pollfd p{ connection, POLLIN, 0 };
        if( ::poll( &p, 1, kRequestTimeoutMs ) <= 0 ) {
            return;
        }
        const ssize_t n = ::read( connection, buffer.data(), buffer.size() );
        if( n < 0 && errno == EINTR ) {
            continue;
        }
        if( n <= 0 ) {
            break;
        }
        request.append( buffer.data(), static_cast<std::size_t>( n ) );
        if( request.size() > kRequestLimit ) {
            return;
        }
        if( request.find( '\n' ) != std::string::npos ) {
            break;
        }
    }
    send_all( connection, handle( request, connection, env ) );
}

std::string Server::handle( std::string_view request, int connection, JNIEnv *env ) noexcept
{
    auto parsed = sq::data::parse_json( request );
    if( !parsed.has_value() ) {
        return fail( "bad_request", "not JSON" );
    }
    const JsonValue &r = *parsed;
    // sq.data keeps a number that fits as unsigned when it is not negative:
    // 1 is either kind.
    const JsonValue *sq = r.find( "sq" );
    const bool one =
        sq != nullptr &&
        ( ( sq->unsigned_integer_if() != nullptr && *sq->unsigned_integer_if() == 1 ) ||
          ( sq->signed_integer_if() != nullptr && *sq->signed_integer_if() == 1 ) );
    if( !one ) {
        return fail( "bad_request", "not an SDK request (sq: 1)" );
    }
    const JsonValue *command = r.find( "command" );
    const std::string *name = command != nullptr ? command->string_if() : nullptr;
    if( name == nullptr ) {
        return fail( "bad_request", "no command" );
    }
    const JsonValue *args = r.find( "args" );
    const JsonValue *wants_progress = r.find( "progress" );
    const bool progress = wants_progress != nullptr && wants_progress->boolean_if() != nullptr &&
                          *wants_progress->boolean_if();
    const auto text_arg = [&]( const char *key ) -> const std::string * {
        const JsonValue *v = args != nullptr ? args->find( key ) : nullptr;
        return v != nullptr ? v->string_if() : nullptr;
    };
    const auto flag_arg = [&]( const char *key ) {
        const JsonValue *v = args != nullptr ? args->find( key ) : nullptr;
        return v != nullptr && v->boolean_if() != nullptr && *v->boolean_if();
    };

    if( *name == "status" ) {
        JsonValue::Array commands{ JsonValue( "status" ), JsonValue( "launch" ),
                                   JsonValue( "open" ), JsonValue( "activity" ) };
        if( receiver_ ) {
            commands.emplace_back( "install" );
            commands.emplace_back( "uninstall" );
        }
        JsonValue::Object result{ { "commands", JsonValue( std::move( commands ) ) },
                                  { "api_level", JsonValue( std::int64_t{ api_level_ } ) },
                                  { "can_install", JsonValue( can_install( env ) ) },
                                  { "can_open_files", JsonValue( provider_ ) },
                                  { "in_front", JsonValue( in_front_.load() ) } };
        {
            const std::lock_guard lock( results_mutex_ );
            result.emplace( "waiting", JsonValue( static_cast<std::int64_t>( requests_.size() ) ) );
        }
        // The installed APK: `apkpack verify` on it says which key signed it.
        if( const std::string apk = apk_path( env ); !apk.empty() ) {
            result.emplace( "apk", JsonValue( apk ) );
        }
        return ok( JsonValue( std::move( result ) ) );
    }
    if( *name == "launch" ) {
        const std::string *p = text_arg( "package" );
        if( p == nullptr || !good_package( *p ) ) {
            return fail( "bad_request", "launch: args.package, a package name" );
        }
        const std::string why = launch( env, *p, flag_arg( "console_only" ) );
        if( !why.empty() ) {
            return fail( "not_launched", why );
        }
        return ok( JsonValue( JsonValue::Object{ { "package", JsonValue( *p ) } } ) );
    }
    if( *name == "activity" ) {
        const std::string *c = text_arg( "class" );
        if( c == nullptr || !good_package( *c ) ) {
            return fail( "bad_request", "activity: args.class, one of the app's activity classes" );
        }
        const std::string why = start_activity( env, *c );
        if( !why.empty() ) {
            return fail( "not_started", why );
        }
        return ok( JsonValue( JsonValue::Object{ { "class", JsonValue( *c ) } } ) );
    }
    if( *name == "open" ) {
        const std::string *t = text_arg( "target" );
        if( t == nullptr || t->empty() || ( !is_link( *t ) && t->front() != '/' ) ) {
            return fail( "bad_request", "open: args.target, a file's absolute path or a link" );
        }
        const std::string *type = text_arg( "type" );
        const std::string why = open( env, *t, flag_arg( "send" ), flag_arg( "chooser" ),
                                      type != nullptr ? *type : "" );
        if( !why.empty() ) {
            return fail( "not_opened", why );
        }
        return ok( JsonValue( JsonValue::Object{ { "target", JsonValue( *t ) } } ) );
    }
    if( *name == "install" || *name == "uninstall" ) {
        if( !receiver_ ) {
            return fail( "unavailable", "this " + app_ +
                                            " has no dev.squared.ResultReceiver: install a newer " +
                                            app_ );
        }
        const bool installing = *name == "install";
        const std::string *w = text_arg( installing ? "apk" : "package" );
        if( installing && ( w == nullptr || w->empty() || w->front() != '/' ) ) {
            return fail( "bad_request", "install: args.apk, the APK's absolute path" );
        }
        if( !installing && ( w == nullptr || !good_package( *w ) ) ) {
            return fail( "bad_request", "uninstall: args.package, a package name" );
        }
        std::string why;
        const auto outcome = installing ? install( env, *w, connection, progress, why )
                                        : uninstall( env, *w, connection, progress, why );
        if( !outcome ) {
            return fail( installing ? "not_installed" : "not_uninstalled", why );
        }
        if( outcome->status != kStatusSuccess ) {
            std::string message = outcome->message;
            if( const std::string hint = status_hint( outcome->status, app_ ); !hint.empty() ) {
                message = message.empty() ? hint : hint + " (" + message + ")";
            }
            return fail( status_name( outcome->status ),
                         message.empty() ? "Android said no" : message );
        }
        JsonValue::Object result;
        const std::string package = outcome->package.empty() && !installing ? *w : outcome->package;
        if( !package.empty() ) {
            result.emplace( "package", JsonValue( package ) );
        }
        if( installing && !package.empty() ) {
            if( const auto code = version_code( env, package ) ) {
                result.emplace( "version_code", JsonValue( *code ) );
            }
        }
        return ok( JsonValue( std::move( result ) ) );
    }
    return fail( "unknown_command",
                 *name + ": " + app_ +
                     "'s API answers status, launch, open, activity, install and uninstall" );
}

std::string Server::apk_path( JNIEnv *env ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return {};
    }
    std::string path;
    jclass context_class = env->GetObjectClass( context_ );
    jmethodID code_path =
        env->GetMethodID( context_class, "getPackageCodePath", "()Ljava/lang/String;" );
    auto s = code_path != nullptr
                 ? static_cast<jstring>( env->CallObjectMethod( context_, code_path ) )
                 : nullptr;
    if( take_exception( env ).empty() && s != nullptr ) {
        path = string_of( env, s );
    }
    env->PopLocalFrame( nullptr );
    return path;
}

std::string Server::launch( JNIEnv *env, const std::string &package, bool console_only ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return "out of memory";
    }
    std::string why;
    jclass context_class = env->GetObjectClass( context_ );
    jmethodID get_manager = env->GetMethodID( context_class, "getPackageManager",
                                              "()Landroid/content/pm/PackageManager;" );
    jobject manager =
        get_manager != nullptr ? env->CallObjectMethod( context_, get_manager ) : nullptr;
    jclass manager_class = manager != nullptr ? env->GetObjectClass( manager ) : nullptr;
    jmethodID get_launch = manager_class != nullptr
                               ? env->GetMethodID( manager_class, "getLaunchIntentForPackage",
                                                   "(Ljava/lang/String;)Landroid/content/Intent;" )
                               : nullptr;
    jobject intent =
        get_launch != nullptr
            ? env->CallObjectMethod( manager, get_launch, env->NewStringUTF( package.c_str() ) )
            : nullptr;
    why = take_exception( env );
    if( why.empty() && intent == nullptr ) {
        why = package + " is not installed, or has no launcher activity";
    }
    if( why.empty() && !in_front_.load() ) {
        why = app_ + " is not on screen, and Android lets it start an app only while it is";
    }
    if( why.empty() ) {
        jclass intent_class = env->GetObjectClass( intent );
        jmethodID add_flags =
            env->GetMethodID( intent_class, "addFlags", "(I)Landroid/content/Intent;" );
        // Console only (a CONSOLE build's squared.console_only extra): its
        // task cleared, so a running app starts again and reads the extra,
        // and its App waits for `app start` (a crash at start still lets
        // the Console be reached).
        if( add_flags != nullptr ) {
            env->CallObjectMethod( intent, add_flags,
                                   console_only ? kFlagActivityNewTask | kFlagActivityClearTask
                                                : kFlagActivityNewTask );
        }
        if( console_only ) {
            jmethodID put = env->GetMethodID( intent_class, "putExtra",
                                              "(Ljava/lang/String;Z)Landroid/content/Intent;" );
            if( put != nullptr ) {
                env->CallObjectMethod( intent, put, env->NewStringUTF( "squared.console_only" ),
                                       JNI_TRUE );
            }
        }
        jmethodID start =
            env->GetMethodID( context_class, "startActivity", "(Landroid/content/Intent;)V" );
        if( start != nullptr ) {
            env->CallVoidMethod( context_, start, intent );
        }
        why = take_exception( env );
    }
    env->PopLocalFrame( nullptr );
    say( why.empty() ? "launched" : "not launched", why.empty() ? package : package + ": " + why );
    return why;
}

std::string Server::start_activity( JNIEnv *env, const std::string &class_name ) noexcept
{
    if( package_.empty() ) {
        return "the app's package is not known";
    }
    if( !in_front_.load() ) {
        return app_ + " is not on screen, and Android lets it start a window only while it is";
    }
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return "out of memory";
    }
    // new Intent().setClassName(package, class): the app's own class only,
    // so nothing else is reached through this.
    jclass intent_class = env->FindClass( "android/content/Intent" );
    jmethodID make =
        intent_class != nullptr ? env->GetMethodID( intent_class, "<init>", "()V" ) : nullptr;
    jobject intent = make != nullptr ? env->NewObject( intent_class, make ) : nullptr;
    std::string why = take_exception( env );
    if( why.empty() && intent != nullptr ) {
        jmethodID set_class =
            env->GetMethodID( intent_class, "setClassName",
                              "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;" );
        jmethodID add_flags =
            env->GetMethodID( intent_class, "addFlags", "(I)Landroid/content/Intent;" );
        if( set_class != nullptr && add_flags != nullptr ) {
            env->CallObjectMethod( intent, set_class, env->NewStringUTF( package_.c_str() ),
                                   env->NewStringUTF( class_name.c_str() ) );
            env->CallObjectMethod( intent, add_flags, kFlagActivityNewTask );
        }
        why = take_exception( env );
    } else if( why.empty() ) {
        why = "no Intent";
    }
    if( why.empty() ) {
        jclass context_class = env->GetObjectClass( context_ );
        jmethodID start =
            env->GetMethodID( context_class, "startActivity", "(Landroid/content/Intent;)V" );
        if( start != nullptr ) {
            env->CallVoidMethod( context_, start, intent );
        }
        why = take_exception( env );
    }
    env->PopLocalFrame( nullptr );
    say( why.empty() ? "started" : "not started",
         why.empty() ? class_name : class_name + ": " + why );
    return why;
}

std::string Server::open( JNIEnv *env, const std::string &target, bool send, bool chooser,
                          std::string type ) noexcept
{
    std::string path;
    if( !is_link( target ) ) {
        // The file must be one the app can read: the provider serves it as
        // the app, through a token only this open knows.
        struct stat st{};
        if( ::stat( target.c_str(), &st ) != 0 ) {
            return target + ": " + std::strerror( errno );
        }
        if( !S_ISREG( st.st_mode ) ) {
            return target + ": not a file";
        }
        if( ::access( target.c_str(), R_OK ) != 0 ) {
            return target + ": " + std::strerror( errno );
        }
        if( !provider_ ) {
            return "this " + app_ +
                   " has no dev.squared.FileProvider, so it cannot hand files to other apps: "
                   "install a newer " +
                   app_;
        }
        path = target;
        if( type.empty() ) {
            type = mime_of( env, path );
        }
        if( type.empty() ) {
            type = "application/octet-stream";
        }
    }
    if( !in_front_.load() ) {
        return app_ + " is not on screen, and Android lets it open something only while it is";
    }
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return "out of memory";
    }
    std::string why;
    std::string token;
    if( !path.empty() ) {
        std::random_device random;
        token = std::format( "{:08x}{:08x}", random(), random() );
        const std::lock_guard lock( files_mutex_ );
        files_[token] = path;
        file_order_.push_back( token );
        while( file_order_.size() > kSharedFiles ) {
            files_.erase( file_order_.front() );
            file_order_.pop_front();
        }
    }
    const std::string uri_text =
        path.empty() ? target : "content://" + authority_ + "/" + token + "/" + uri_name( path );
    jclass uri_class = env->FindClass( "android/net/Uri" );
    jobject uri = uri_class != nullptr
                      ? env->CallStaticObjectMethod(
                            uri_class,
                            env->GetStaticMethodID( uri_class, "parse",
                                                    "(Ljava/lang/String;)Landroid/net/Uri;" ),
                            env->NewStringUTF( uri_text.c_str() ) )
                      : nullptr;
    jclass intent_class = env->FindClass( "android/content/Intent" );
    jobject intent = nullptr;
    if( !thrown( env, why ) && uri != nullptr && intent_class != nullptr ) {
        const char *action = send ? "android.intent.action.SEND" : "android.intent.action.VIEW";
        intent = env->NewObject(
            intent_class, env->GetMethodID( intent_class, "<init>", "(Ljava/lang/String;)V" ),
            env->NewStringUTF( action ) );
    }
    if( !thrown( env, why ) && intent != nullptr ) {
        if( send ) {
            env->CallObjectMethod(
                intent,
                env->GetMethodID( intent_class, "setType",
                                  "(Ljava/lang/String;)Landroid/content/Intent;" ),
                env->NewStringUTF( type.empty() ? "text/plain" : type.c_str() ) );
            if( path.empty() ) {
                env->CallObjectMethod(
                    intent,
                    env->GetMethodID(
                        intent_class, "putExtra",
                        "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;" ),
                    env->NewStringUTF( "android.intent.extra.TEXT" ),
                    env->NewStringUTF( target.c_str() ) );
            } else {
                env->CallObjectMethod(
                    intent,
                    env->GetMethodID(
                        intent_class, "putExtra",
                        "(Ljava/lang/String;Landroid/os/Parcelable;)Landroid/content/Intent;" ),
                    env->NewStringUTF( "android.intent.extra.STREAM" ), uri );
            }
        } else if( type.empty() ) {
            env->CallObjectMethod(
                intent,
                env->GetMethodID( intent_class, "setData",
                                  "(Landroid/net/Uri;)Landroid/content/Intent;" ),
                uri );
        } else {
            env->CallObjectMethod(
                intent,
                env->GetMethodID( intent_class, "setDataAndType",
                                  "(Landroid/net/Uri;Ljava/lang/String;)Landroid/content/Intent;" ),
                uri, env->NewStringUTF( type.c_str() ) );
        }
        jmethodID add_flags =
            env->GetMethodID( intent_class, "addFlags", "(I)Landroid/content/Intent;" );
        env->CallObjectMethod( intent, add_flags,
                               kFlagActivityNewTask | ( path.empty() ? 0 : kFlagGrantRead ) );
        if( chooser && !thrown( env, why ) ) {
            jmethodID create = env->GetStaticMethodID(
                intent_class, "createChooser",
                "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;" );
            jobject picked = create != nullptr ? env->CallStaticObjectMethod( intent_class, create,
                                                                              intent, nullptr )
                                               : nullptr;
            if( !thrown( env, why ) && picked != nullptr ) {
                intent = picked;
                env->CallObjectMethod( intent, add_flags,
                                       kFlagActivityNewTask |
                                           ( path.empty() ? 0 : kFlagGrantRead ) );
            }
        }
    }
    if( why.empty() && intent != nullptr ) {
        jclass context_class = env->GetObjectClass( context_ );
        env->CallVoidMethod(
            context_,
            env->GetMethodID( context_class, "startActivity", "(Landroid/content/Intent;)V" ),
            intent );
        why = take_exception( env );
        if( why.find( "ActivityNotFoundException" ) != std::string::npos ) {
            why = "no app on this phone opens " +
                  ( type.empty() ? std::string( "this link" ) : type );
        }
    }
    if( why.empty() && intent == nullptr ) {
        why = "Android's intent could not be made";
    }
    env->PopLocalFrame( nullptr );
    say( why.empty() ? "opened" : "not opened", why.empty() ? target : target + ": " + why );
    return why;
}

bool Server::register_receiver( ANativeActivity *activity ) noexcept
{
    JNIEnv *env = activity->env;
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return false;
    }
    bool done = false;
    std::string why;
    // The app's class loader: FindClass would use NativeActivity's (the
    // system's), which has never heard of the shim (as background.cpp).
    jclass activity_class = env->GetObjectClass( activity->clazz );
    jmethodID get_loader =
        env->GetMethodID( activity_class, "getClassLoader", "()Ljava/lang/ClassLoader;" );
    jobject loader =
        get_loader != nullptr ? env->CallObjectMethod( activity->clazz, get_loader ) : nullptr;
    jclass loader_class = env->FindClass( "java/lang/ClassLoader" );
    jmethodID load =
        loader_class != nullptr
            ? env->GetMethodID( loader_class, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;" )
            : nullptr;
    if( !thrown( env, why ) && loader != nullptr && load != nullptr ) {
        auto shim = static_cast<jclass>(
            env->CallObjectMethod( loader, load, env->NewStringUTF( kReceiver ) ) );
        if( !thrown( env, why ) && shim != nullptr ) {
            const JNINativeMethod native{ "onReceive",
                                          "(Landroid/content/Context;Landroid/content/Intent;)V",
                                          reinterpret_cast<void *>( &Server::on_receive ) };
            done = env->RegisterNatives( shim, &native, 1 ) == JNI_OK;
            thrown( env, why );
        }
    }
    env->PopLocalFrame( nullptr );
    say( done ? "dev.squared.ResultReceiver registered: install and uninstall"
              : "no dev.squared.ResultReceiver: install and uninstall unavailable",
         why );
    return done;
}

bool Server::register_provider( ANativeActivity *activity ) noexcept
{
    JNIEnv *env = activity->env;
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return false;
    }
    bool done = false;
    std::string why;
    jclass activity_class = env->GetObjectClass( activity->clazz );
    jmethodID get_loader =
        env->GetMethodID( activity_class, "getClassLoader", "()Ljava/lang/ClassLoader;" );
    jobject loader =
        get_loader != nullptr ? env->CallObjectMethod( activity->clazz, get_loader ) : nullptr;
    jclass loader_class = env->FindClass( "java/lang/ClassLoader" );
    jmethodID load =
        loader_class != nullptr
            ? env->GetMethodID( loader_class, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;" )
            : nullptr;
    if( !thrown( env, why ) && loader != nullptr && load != nullptr ) {
        auto shim = static_cast<jclass>(
            env->CallObjectMethod( loader, load, env->NewStringUTF( kProvider ) ) );
        if( !thrown( env, why ) && shim != nullptr ) {
            const std::array<JNINativeMethod, 6> natives{ {
                { "getType", "(Landroid/net/Uri;)Ljava/lang/String;",
                  reinterpret_cast<void *>( &Server::provider_type ) },
                { "openFile",
                  "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;",
                  reinterpret_cast<void *>( &Server::provider_open ) },
                { "query",
                  "(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/"
                  "lang/String;)"
                  "Landroid/database/Cursor;",
                  reinterpret_cast<void *>( &Server::provider_query ) },
                { "insert", "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;",
                  reinterpret_cast<void *>( &Server::provider_insert ) },
                { "update",
                  "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/"
                  "String;)I",
                  reinterpret_cast<void *>( &Server::provider_update ) },
                { "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I",
                  reinterpret_cast<void *>( &Server::provider_delete ) },
            } };
            done = env->RegisterNatives( shim, natives.data(),
                                         static_cast<jint>( natives.size() ) ) == JNI_OK;
            thrown( env, why );
        }
    }
    env->PopLocalFrame( nullptr );
    say( done ? "dev.squared.FileProvider registered: open hands files to apps"
              : "no dev.squared.FileProvider: open takes links only",
         why );
    return done;
}

std::string Server::shared_file( JNIEnv *env, jobject uri )
{
    if( uri == nullptr ) {
        return {};
    }
    jclass uri_class = env->GetObjectClass( uri );
    const std::string authority =
        string_of( env, env->CallObjectMethod( uri, env->GetMethodID( uri_class, "getAuthority",
                                                                      "()Ljava/lang/String;" ) ) );
    const std::string path =
        string_of( env, env->CallObjectMethod( uri, env->GetMethodID( uri_class, "getPath",
                                                                      "()Ljava/lang/String;" ) ) );
    if( env->ExceptionCheck() ) {
        env->ExceptionClear();
        return {};
    }
    if( authority != authority_ || path.size() < 2 || path.front() != '/' ) {
        return {};
    }
    const auto slash = path.find( '/', 1 );
    const std::string token =
        path.substr( 1, slash == std::string::npos ? std::string::npos : slash - 1 );
    const std::lock_guard lock( files_mutex_ );
    const auto found = files_.find( token );
    return found != files_.end() ? found->second : std::string();
}

jstring Server::provider_type( JNIEnv *env, jobject /*self*/, jobject uri )
{
    const std::string path = server().shared_file( env, uri );
    if( path.empty() ) {
        return nullptr;
    }
    std::string type = mime_of( env, path );
    if( type.empty() ) {
        type = "application/octet-stream";
    }
    return env->NewStringUTF( type.c_str() );
}

jobject Server::provider_open( JNIEnv *env, jobject /*self*/, jobject uri, jstring mode )
{
    const std::string path = server().shared_file( env, uri );
    const std::string how = string_of( env, mode );
    jclass not_found = env->FindClass( "java/io/FileNotFoundException" );
    if( path.empty() ) {
        if( not_found != nullptr ) {
            env->ThrowNew( not_found, "no such shared file" );
        }
        return nullptr;
    }
    if( how != "r" ) {
        if( not_found != nullptr ) {
            env->ThrowNew( not_found, "shared files are read only" );
        }
        return nullptr;
    }
    jclass file_class = env->FindClass( "java/io/File" );
    jobject file = env->NewObject(
        file_class, env->GetMethodID( file_class, "<init>", "(Ljava/lang/String;)V" ),
        env->NewStringUTF( path.c_str() ) );
    jclass pfd_class = env->FindClass( "android/os/ParcelFileDescriptor" );
    jmethodID open_file = env->GetStaticMethodID(
        pfd_class, "open", "(Ljava/io/File;I)Landroid/os/ParcelFileDescriptor;" );
    return env->CallStaticObjectMethod( pfd_class, open_file, file,
                                        kModeReadOnly ); // throws FileNotFoundException itself
}

jobject Server::provider_query( JNIEnv *env, jobject /*self*/, jobject uri, jobjectArray projection,
                                jstring /*selection*/, jobjectArray /*selection_args*/,
                                jstring /*sort*/ )
{
    // What a viewer asks first: the file's name and size (OpenableColumns).
    const std::string path = server().shared_file( env, uri );
    if( path.empty() ) {
        return nullptr;
    }
    struct stat st{};
    const std::int64_t size =
        ::stat( path.c_str(), &st ) == 0 ? static_cast<std::int64_t>( st.st_size ) : 0;
    const auto slash = path.rfind( '/' );
    const std::string name = slash == std::string::npos ? path : path.substr( slash + 1 );
    std::vector<std::string> columns;
    if( projection == nullptr ) {
        columns = { "_display_name", "_size" };
    } else {
        const jsize n = env->GetArrayLength( projection );
        for( jsize i = 0; i < n; ++i ) {
            const std::string column =
                string_of( env, env->GetObjectArrayElement( projection, i ) );
            if( column == "_display_name" || column == "_size" ) {
                columns.push_back( column );
            }
        }
    }
    jclass string_class = env->FindClass( "java/lang/String" );
    jclass object_class = env->FindClass( "java/lang/Object" );
    jobjectArray names =
        env->NewObjectArray( static_cast<jsize>( columns.size() ), string_class, nullptr );
    jobjectArray row =
        env->NewObjectArray( static_cast<jsize>( columns.size() ), object_class, nullptr );
    jclass long_class = env->FindClass( "java/lang/Long" );
    jmethodID long_of = env->GetStaticMethodID( long_class, "valueOf", "(J)Ljava/lang/Long;" );
    for( std::size_t i = 0; i < columns.size(); ++i ) {
        env->SetObjectArrayElement( names, static_cast<jsize>( i ),
                                    env->NewStringUTF( columns[i].c_str() ) );
        jobject value =
            columns[i] == "_size"
                ? env->CallStaticObjectMethod( long_class, long_of, static_cast<jlong>( size ) )
                : static_cast<jobject>( env->NewStringUTF( name.c_str() ) );
        env->SetObjectArrayElement( row, static_cast<jsize>( i ), value );
    }
    jclass cursor_class = env->FindClass( "android/database/MatrixCursor" );
    jobject cursor = env->NewObject(
        cursor_class, env->GetMethodID( cursor_class, "<init>", "([Ljava/lang/String;)V" ), names );
    if( cursor != nullptr && !env->ExceptionCheck() ) {
        env->CallVoidMethod(
            cursor, env->GetMethodID( cursor_class, "addRow", "([Ljava/lang/Object;)V" ), row );
    }
    return cursor;
}

jobject Server::provider_insert( JNIEnv * /*env*/, jobject /*self*/, jobject /*uri*/,
                                 jobject /*values*/ )
{
    return nullptr; // read only
}

jint Server::provider_update( JNIEnv * /*env*/, jobject /*self*/, jobject /*uri*/,
                              jobject /*values*/, jstring /*selection*/,
                              jobjectArray /*selection_args*/ )
{
    return 0;
}

jint Server::provider_delete( JNIEnv * /*env*/, jobject /*self*/, jobject /*uri*/,
                              jstring /*selection*/, jobjectArray /*selection_args*/ )
{
    return 0;
}

void Server::note( int id, std::string text )
{
    const auto found = requests_.find( id );
    if( found != requests_.end() ) {
        found->second.notes.push_back( std::move( text ) );
    }
}

bool Server::start_confirmation( JNIEnv *env, jobject confirm, std::string &why ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return false;
    }
    jclass confirm_class = env->GetObjectClass( confirm );
    jmethodID add_flags =
        env->GetMethodID( confirm_class, "addFlags", "(I)Landroid/content/Intent;" );
    env->CallObjectMethod( confirm, add_flags, kFlagActivityNewTask );
    jclass context_class = env->GetObjectClass( context_ );
    jmethodID start =
        env->GetMethodID( context_class, "startActivity", "(Landroid/content/Intent;)V" );
    env->CallVoidMethod( context_, start, confirm );
    const bool shown = !thrown( env, why );
    env->PopLocalFrame( nullptr );
    return shown;
}

void Server::on_receive( JNIEnv *env, jobject /*receiver*/, jobject /*context*/, jobject intent )
{
    Server &self = server();
    if( intent == nullptr || env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return;
    }
    std::string why;
    jclass intent_class = env->GetObjectClass( intent );
    jmethodID get_int = env->GetMethodID( intent_class, "getIntExtra", "(Ljava/lang/String;I)I" );
    jmethodID get_string = env->GetMethodID( intent_class, "getStringExtra",
                                             "(Ljava/lang/String;)Ljava/lang/String;" );
    const int id =
        env->CallIntMethod( intent, get_int, env->NewStringUTF( self.request_extra_.c_str() ), 0 );
    Outcome outcome;
    outcome.status = env->CallIntMethod(
        intent, get_int, env->NewStringUTF( "android.content.pm.extra.STATUS" ), 1 );
    outcome.message = string_of(
        env,
        env->CallObjectMethod( intent, get_string,
                               env->NewStringUTF( "android.content.pm.extra.STATUS_MESSAGE" ) ) );
    outcome.package = string_of(
        env,
        env->CallObjectMethod( intent, get_string,
                               env->NewStringUTF( "android.content.pm.extra.PACKAGE_NAME" ) ) );
    thrown( env, why );
    {
        // Nobody waits for it (its command ended, or a newer install took
        // its place, or an earlier process asked): never show its prompt.
        const std::lock_guard lock( self.results_mutex_ );
        const auto found = self.requests_.find( id );
        if( found == self.requests_.end() || found->second.replaced ) {
            env->PopLocalFrame( nullptr );
            say( "result for no waiting request",
                 std::to_string( id ) + " " + status_name( outcome.status ) );
            return;
        }
    }
    if( outcome.status == kStatusPendingUserAction ) {
        // Android's own screen, "Do you want to install this app?". Android
        // blocks it, in silence, unless the app is on screen: start it now
        // if it is, else keep it for on_resume.
        jmethodID get_parcelable = env->GetMethodID(
            intent_class, "getParcelableExtra", "(Ljava/lang/String;)Landroid/os/Parcelable;" );
        jobject confirm = env->CallObjectMethod(
            intent, get_parcelable, env->NewStringUTF( "android.intent.extra.INTENT" ) );
        if( !thrown( env, why ) && confirm != nullptr ) {
            if( self.in_front_.load() ) {
                if( self.start_confirmation( env, confirm, why ) ) {
                    say( "asking the person", std::to_string( id ) );
                    const std::lock_guard lock( self.results_mutex_ );
                    if( auto found = self.requests_.find( id ); found != self.requests_.end() ) {
                        found->second.asked = true;
                    }
                    self.note( id, "confirm on the screen: Android's prompt is showing" );
                    env->PopLocalFrame( nullptr );
                    self.results_changed_.notify_all();
                    return;
                }
            } else {
                say( "keeping the confirmation until the app is back on screen",
                     std::to_string( id ) );
                const std::lock_guard lock( self.results_mutex_ );
                if( auto found = self.requests_.find( id ); found != self.requests_.end() ) {
                    found->second.asked = true;
                    if( found->second.confirm != nullptr ) {
                        env->DeleteGlobalRef( found->second.confirm );
                    }
                    found->second.confirm = env->NewGlobalRef( confirm );
                }
                self.note( id, "Android's prompt is ready: switch back to " + self.app_ +
                                   " and it shows there" );
                env->PopLocalFrame( nullptr );
                self.results_changed_.notify_all();
                return;
            }
        }
        outcome.status = 1;
        outcome.message = why.empty() ? "Android's confirmation could not be shown" : why;
    }
    env->PopLocalFrame( nullptr );
    say( "result",
         std::to_string( id ) + " " + status_name( outcome.status ) + " " + outcome.message );
    {
        const std::lock_guard lock( self.results_mutex_ );
        if( auto found = self.requests_.find( id ); found != self.requests_.end() ) {
            found->second.outcome = std::move( outcome );
        }
    }
    self.results_changed_.notify_all();
}

std::optional<Server::Outcome> Server::wait_for( JNIEnv *env, int id, int connection, bool progress,
                                                 std::string &why ) noexcept
{
    const auto began = std::chrono::steady_clock::now();
    bool told_slow = false;
    std::optional<Outcome> outcome;
    int session = -1;
    bool installing = true;
    bool replaced = false;
    bool left = false;
    std::unique_lock lock( results_mutex_ );
    for( ;; ) {
        const auto found = requests_.find( id );
        if( found == requests_.end() ) {
            why = "the request was forgotten before Android answered";
            break;
        }
        Request &request = found->second;
        session = request.session;
        installing = request.installing;
        if( request.outcome ) {
            outcome = std::move( request.outcome );
            break;
        }
        if( request.replaced ) {
            replaced = true;
            break;
        }
        std::deque<std::string> notes;
        notes.swap( request.notes );
        const auto waited = std::chrono::steady_clock::now() - began;
        if( !request.asked && !told_slow && waited >= kSlowAnswer ) {
            told_slow = true;
            notes.push_back(
                installing
                    ? "Android has not asked yet: it may still be checking the APK (Play Protect "
                      "scans can take a while). Keep " +
                          app_ + " on screen."
                    : "Android has not asked yet. Keep " + app_ + " on screen." );
        }
        if( waited >= kAnswerTimeout ) {
            why = request.asked ? "no answer to Android's prompt in 10 minutes"
                                : "Android did not ask in 10 minutes";
            break;
        }
        lock.unlock();
        if( gone( connection ) ) {
            left = true;
        } else if( progress ) {
            for( const std::string &text : notes ) {
                if( !send_all( connection, progress_line( text ) ) ) {
                    left = true;
                    break;
                }
            }
        }
        lock.lock();
        if( left ) {
            break;
        }
        results_changed_.wait_for( lock, std::chrono::milliseconds( 250 ) );
    }
    // Over: forget it, so a late result shows nothing.
    if( auto found = requests_.find( id ); found != requests_.end() ) {
        if( found->second.confirm != nullptr ) {
            env->DeleteGlobalRef( found->second.confirm );
        }
        requests_.erase( found );
    }
    lock.unlock();
    if( !outcome && installing && session >= 0 ) {
        abandon( env, session );
    }
    if( replaced ) {
        why = "replaced by a newer sqterm-install; this one was abandoned";
    }
    if( left ) {
        why = "the command ended before Android answered; abandoned";
        say( "abandoned: its command ended", std::to_string( id ) );
    }
    return outcome;
}

jobject Server::result_sender( JNIEnv *env, int id ) noexcept
{
    jclass intent_class = env->FindClass( "android/content/Intent" );
    jobject intent =
        env->NewObject( intent_class, env->GetMethodID( intent_class, "<init>", "()V" ) );
    jclass context_class = env->GetObjectClass( context_ );
    jobject package = env->CallObjectMethod(
        context_, env->GetMethodID( context_class, "getPackageName", "()Ljava/lang/String;" ) );
    env->CallObjectMethod(
        intent,
        env->GetMethodID( intent_class, "setClassName",
                          "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;" ),
        package, env->NewStringUTF( kReceiver ) );
    env->CallObjectMethod( intent,
                           env->GetMethodID( intent_class, "putExtra",
                                             "(Ljava/lang/String;I)Landroid/content/Intent;" ),
                           env->NewStringUTF( request_extra_.c_str() ), id );
    jclass pending_class = env->FindClass( "android/app/PendingIntent" );
    jmethodID get_broadcast = env->GetStaticMethodID(
        pending_class, "getBroadcast",
        "(Landroid/content/Context;ILandroid/content/Intent;I)Landroid/app/PendingIntent;" );
    const jint flags = kFlagUpdateCurrent | ( api_level_ >= 31 ? kFlagMutable : 0 );
    jobject pending =
        env->CallStaticObjectMethod( pending_class, get_broadcast, context_, id, intent, flags );
    if( env->ExceptionCheck() || pending == nullptr ) {
        return nullptr;
    }
    return env->CallObjectMethod( pending, env->GetMethodID( pending_class, "getIntentSender",
                                                             "()Landroid/content/IntentSender;" ) );
}

jobject Server::package_installer( JNIEnv *env ) noexcept
{
    jclass context_class = env->GetObjectClass( context_ );
    jobject manager = env->CallObjectMethod(
        context_, env->GetMethodID( context_class, "getPackageManager",
                                    "()Landroid/content/pm/PackageManager;" ) );
    if( env->ExceptionCheck() || manager == nullptr ) {
        return nullptr;
    }
    jclass manager_class = env->GetObjectClass( manager );
    return env->CallObjectMethod( manager,
                                  env->GetMethodID( manager_class, "getPackageInstaller",
                                                    "()Landroid/content/pm/PackageInstaller;" ) );
}

void Server::abandon( JNIEnv *env, int session ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return;
    }
    std::string why;
    jobject installer = package_installer( env );
    if( !thrown( env, why ) && installer != nullptr ) {
        env->CallVoidMethod(
            installer,
            env->GetMethodID( env->GetObjectClass( installer ), "abandonSession", "(I)V" ),
            session );
        thrown( env, why ); // already over: nothing to abandon
    }
    env->PopLocalFrame( nullptr );
    say( "abandoned session", std::to_string( session ) + ( why.empty() ? "" : " (" + why + ")" ) );
}

void Server::abandon_leftovers( JNIEnv *env ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return;
    }
    std::string why;
    std::vector<int> sessions;
    jobject installer = package_installer( env );
    if( !thrown( env, why ) && installer != nullptr ) {
        jobject list = env->CallObjectMethod(
            installer, env->GetMethodID( env->GetObjectClass( installer ), "getMySessions",
                                         "()Ljava/util/List;" ) );
        if( !thrown( env, why ) && list != nullptr ) {
            jclass list_class = env->FindClass( "java/util/List" );
            jmethodID size = env->GetMethodID( list_class, "size", "()I" );
            jmethodID get = env->GetMethodID( list_class, "get", "(I)Ljava/lang/Object;" );
            const jint n = env->CallIntMethod( list, size );
            for( jint i = 0; i < n && !thrown( env, why ); ++i ) {
                jobject info = env->CallObjectMethod( list, get, i );
                if( thrown( env, why ) || info == nullptr ) {
                    break;
                }
                jmethodID get_id =
                    env->GetMethodID( env->GetObjectClass( info ), "getSessionId", "()I" );
                sessions.push_back( env->CallIntMethod( info, get_id ) );
                env->DeleteLocalRef( info );
            }
        }
    }
    env->PopLocalFrame( nullptr );
    for( const int session : sessions ) {
        abandon( env, session );
    }
    if( !sessions.empty() ) {
        say( "abandoned sessions an earlier process left", std::to_string( sessions.size() ) );
    }
}

bool Server::can_install( JNIEnv *env ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return false;
    }
    std::string why;
    jclass context_class = env->GetObjectClass( context_ );
    jobject manager = env->CallObjectMethod(
        context_, env->GetMethodID( context_class, "getPackageManager",
                                    "()Landroid/content/pm/PackageManager;" ) );
    bool can = false;
    if( !thrown( env, why ) && manager != nullptr ) {
        jmethodID m =
            env->GetMethodID( env->GetObjectClass( manager ), "canRequestPackageInstalls", "()Z" );
        can = m != nullptr && env->CallBooleanMethod( manager, m ) == JNI_TRUE;
        if( thrown( env, why ) ) {
            can = false;
        }
    }
    env->PopLocalFrame( nullptr );
    return can;
}

std::optional<std::int64_t> Server::version_code( JNIEnv *env, const std::string &package ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        return std::nullopt;
    }
    std::string why;
    std::optional<std::int64_t> code;
    jclass context_class = env->GetObjectClass( context_ );
    jobject manager = env->CallObjectMethod(
        context_, env->GetMethodID( context_class, "getPackageManager",
                                    "()Landroid/content/pm/PackageManager;" ) );
    if( !thrown( env, why ) && manager != nullptr ) {
        jmethodID get_info =
            env->GetMethodID( env->GetObjectClass( manager ), "getPackageInfo",
                              "(Ljava/lang/String;I)Landroid/content/pm/PackageInfo;" );
        jobject info =
            env->CallObjectMethod( manager, get_info, env->NewStringUTF( package.c_str() ), 0 );
        if( !thrown( env, why ) && info != nullptr ) {
            jmethodID long_code =
                env->GetMethodID( env->GetObjectClass( info ), "getLongVersionCode", "()J" );
            const jlong value = env->CallLongMethod( info, long_code );
            if( !thrown( env, why ) ) {
                code = value;
            }
        }
    }
    env->PopLocalFrame( nullptr );
    return code;
}

std::optional<Server::Outcome> Server::install( JNIEnv *env, const std::string &apk, int connection,
                                                bool progress, std::string &why ) noexcept
{
    const int fd = ::open( apk.c_str(), O_RDONLY | O_CLOEXEC );
    if( fd < 0 ) {
        why = apk + ": " + std::strerror( errno );
        return std::nullopt;
    }
    struct stat st{};
    if( ::fstat( fd, &st ) != 0 || !S_ISREG( st.st_mode ) || st.st_size <= 0 ) {
        ::close( fd );
        why = apk + ": not a file";
        return std::nullopt;
    }
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        ::close( fd );
        why = "out of memory";
        return std::nullopt;
    }
    // One install at a time: one still waiting (its command suspended, or
    // its prompt never seen) gives way to this one, and is abandoned.
    {
        const std::lock_guard lock( results_mutex_ );
        for( auto &[id, request] : requests_ ) {
            if( request.installing ) {
                request.replaced = true;
            }
        }
    }
    results_changed_.notify_all();
    int id = 0;
    jint session_id = -1;
    bool committed = false;
    jobject installer = package_installer( env );
    jobject session = nullptr;
    jclass session_class = nullptr;
    if( !thrown( env, why ) && installer != nullptr ) {
        jclass installer_class = env->GetObjectClass( installer );
        jclass params_class = env->FindClass( "android/content/pm/PackageInstaller$SessionParams" );
        jobject params =
            params_class != nullptr
                ? env->NewObject( params_class, env->GetMethodID( params_class, "<init>", "(I)V" ),
                                  1 ) // MODE_FULL_INSTALL
                : nullptr;
        // Android 12 and later: no prompt for an update of an app this one
        // installed before, when that app targets a recent enough API (31
        // on Android 14, 33 on Android 15; android.md) and the manifest
        // declares UPDATE_PACKAGES_WITHOUT_USER_ACTION. Otherwise Android
        // asks, as before (STATUS_PENDING_USER_ACTION).
        if( !thrown( env, why ) && params != nullptr && api_level_ >= 31 ) {
            constexpr jint kUserActionNotRequired = 2; // SessionParams.USER_ACTION_NOT_REQUIRED
            const jmethodID require =
                env->GetMethodID( params_class, "setRequireUserAction", "(I)V" );
            if( require != nullptr ) {
                env->CallVoidMethod( params, require, kUserActionNotRequired );
            }
            if( env->ExceptionCheck() ) {
                env->ExceptionClear(); // not offered: Android asks, as before
            }
        }
        if( !thrown( env, why ) && params != nullptr ) {
            session_id = env->CallIntMethod(
                installer,
                env->GetMethodID( installer_class, "createSession",
                                  "(Landroid/content/pm/PackageInstaller$SessionParams;)I" ),
                params );
        }
        if( !thrown( env, why ) && params != nullptr ) {
            session = env->CallObjectMethod(
                installer,
                env->GetMethodID( installer_class, "openSession",
                                  "(I)Landroid/content/pm/PackageInstaller$Session;" ),
                session_id );
        }
    }
    if( !thrown( env, why ) && session != nullptr ) {
        session_class = env->GetObjectClass( session );
        // The APK's bytes, straight into the session: no file is shared.
        jobject out = env->CallObjectMethod(
            session,
            env->GetMethodID( session_class, "openWrite",
                              "(Ljava/lang/String;JJ)Ljava/io/OutputStream;" ),
            env->NewStringUTF( "base.apk" ), jlong{ 0 }, static_cast<jlong>( st.st_size ) );
        bool written = !thrown( env, why ) && out != nullptr;
        if( written ) {
            jclass out_class = env->GetObjectClass( out );
            jmethodID write = env->GetMethodID( out_class, "write", "([BII)V" );
            constexpr jsize kChunk = 64 * 1024;
            jbyteArray chunk = env->NewByteArray( kChunk );
            std::array<char, kChunk> buffer{};
            while( written && chunk != nullptr ) {
                const ssize_t n = ::read( fd, buffer.data(), buffer.size() );
                if( n < 0 && errno == EINTR ) {
                    continue;
                }
                if( n < 0 ) {
                    why = apk + ": " + std::strerror( errno );
                    written = false;
                }
                if( n <= 0 ) {
                    break;
                }
                env->SetByteArrayRegion( chunk, 0, static_cast<jsize>( n ),
                                         reinterpret_cast<const jbyte *>( buffer.data() ) );
                env->CallVoidMethod( out, write, chunk, 0, static_cast<jint>( n ) );
                if( thrown( env, why ) ) {
                    written = false;
                }
            }
            if( chunk == nullptr ) {
                written = false;
            }
            if( written ) {
                env->CallVoidMethod(
                    session,
                    env->GetMethodID( session_class, "fsync", "(Ljava/io/OutputStream;)V" ), out );
                if( thrown( env, why ) ) {
                    written = false;
                }
            }
            env->CallVoidMethod( out, env->GetMethodID( out_class, "close", "()V" ) );
            if( thrown( env, why ) ) {
                written = false;
            }
        }
        if( written ) {
            {
                const std::lock_guard lock( results_mutex_ );
                id = next_request_++;
                Request &request = requests_[id];
                request.installing = true;
                request.session = session_id;
            }
            jobject sender = result_sender( env, id );
            if( !thrown( env, why ) && sender != nullptr ) {
                env->CallVoidMethod( session,
                                     env->GetMethodID( session_class, "commit",
                                                       "(Landroid/content/IntentSender;)V" ),
                                     sender );
                committed = !thrown( env, why );
            }
            if( !committed ) {
                const std::lock_guard lock( results_mutex_ );
                requests_.erase( id );
            }
        }
        if( !committed ) {
            env->CallVoidMethod( session, env->GetMethodID( session_class, "abandon", "()V" ) );
            thrown( env, why );
        } else {
            env->CallVoidMethod( session, env->GetMethodID( session_class, "close", "()V" ) );
            thrown( env, why );
        }
    }
    env->PopLocalFrame( nullptr );
    ::close( fd );
    if( !committed ) {
        if( why.empty() ) {
            why = "Android's package installer could not be reached";
        }
        return std::nullopt;
    }
    say( "installing", apk );
    if( progress ) {
        send_all( connection,
                  progress_line( in_front_.load() ? "handed to Android; waiting for its prompt"
                                                  : "handed to Android; its prompt shows when " +
                                                        app_ + " is on screen" ) );
    }
    return wait_for( env, id, connection, progress, why );
}

std::optional<Server::Outcome> Server::uninstall( JNIEnv *env, const std::string &package,
                                                  int connection, bool progress,
                                                  std::string &why ) noexcept
{
    if( env->PushLocalFrame( kFrame ) != JNI_OK ) {
        why = "out of memory";
        return std::nullopt;
    }
    int id = 0;
    bool asked = false;
    jobject installer = package_installer( env );
    if( !thrown( env, why ) && installer != nullptr ) {
        {
            const std::lock_guard lock( results_mutex_ );
            id = next_request_++;
            requests_[id].installing = false;
        }
        jobject sender = result_sender( env, id );
        if( !thrown( env, why ) && sender != nullptr ) {
            env->CallVoidMethod(
                installer,
                env->GetMethodID( env->GetObjectClass( installer ), "uninstall",
                                  "(Ljava/lang/String;Landroid/content/IntentSender;)V" ),
                env->NewStringUTF( package.c_str() ), sender );
            asked = !thrown( env, why );
        }
        if( !asked ) {
            const std::lock_guard lock( results_mutex_ );
            requests_.erase( id );
        }
    }
    env->PopLocalFrame( nullptr );
    if( !asked ) {
        if( why.empty() ) {
            why = "Android's package installer could not be reached";
        }
        return std::nullopt;
    }
    say( "uninstalling", package );
    return wait_for( env, id, connection, progress, why );
}

bool start_tool_api( ANativeActivity *activity, const ToolApiOptions &options ) noexcept
{
    return activity != nullptr && server().start( activity, options );
}

void watch_tool_api( ANativeActivity *activity ) noexcept
{
    if( activity != nullptr ) {
        server().watch( activity );
    }
}

std::string tool_api_path()
{
    return server().path();
}

} // namespace sq::android
