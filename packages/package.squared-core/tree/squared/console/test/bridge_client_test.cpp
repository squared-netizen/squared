// The bridge client against a real bridge on 127.0.0.1, the app's event loop
// played by poll(): the secret taken and refused, commands in and lines out
// with their end marks, a pulled file, a newer client taking over, the app
// going away. sqIDE's editor link is this client.

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

import sq.console;

import std;

namespace
{

using sq::console::Bridge;
using sq::console::BridgeClient;
using sq::console::BridgeClientState;
using sq::console::BridgeEvent;
using sq::console::Level;

constexpr std::string_view secret = "0123456789abcdef0123456789abcdef";

int failures = 0;

void check( bool good, std::string_view what )
{
    if( !good ) {
        ++failures;
        std::println( "FAIL: {}", what );
    }
}

/// The app's side: the bridge's sockets under poll(), and each command
/// answered with a line and its end mark (as the template's Console does).
struct App
{
        struct Watched
        {
                int fd;
                bool write;
        };
        std::vector<Watched> watched;
        std::vector<std::string> commands;
        std::string pull_source;
        Bridge bridge;

        static void watch( void *context, int fd, bool read, bool write ) noexcept
        {
            auto &self = *static_cast<App *>( context );
            std::erase_if( self.watched, [fd]( const Watched &w ) { return w.fd == fd; } );
            if( read || write ) {
                self.watched.push_back( { fd, write } );
            }
        }
        static void command( void *context, std::string_view line ) noexcept
        {
            auto &self = *static_cast<App *>( context );
            self.commands.emplace_back( line );
            if( line == "pull" ) {
                // As the console's `pull` does: the file, then (once it is all
                // sent) the command's end mark.
                const int fd = ::open( self.pull_source.c_str(), O_RDONLY | O_CLOEXEC );
                struct stat about{};
                if( fd < 0 || ::fstat( fd, &about ) != 0 ||
                    !self.bridge.send_file( fd, "crash.txt",
                                            static_cast<std::uint64_t>( about.st_size ) ) ) {
                    self.bridge.send( Level::error, "pull: no file" );
                }
            } else if( line == "fail" ) {
                self.bridge.send( Level::error, "fail: no such thing" );
            } else {
                self.bridge.send( Level::info, std::format( "ran {}", line ) );
            }
        }
        static void connected( void *, bool ) noexcept {}

        void pump()
        {
            std::vector<pollfd> fds;
            for( const Watched &w : watched ) {
                fds.push_back(
                    { w.fd, static_cast<short>( POLLIN | ( w.write ? POLLOUT : 0 ) ), 0 } );
            }
            if( fds.empty() || ::poll( fds.data(), fds.size(), 5 ) <= 0 ) {
                return;
            }
            for( const pollfd &p : fds ) {
                if( p.revents != 0 ) {
                    bridge.ready( p.fd, ( p.revents & ( POLLIN | POLLHUP | POLLERR ) ) != 0,
                                  ( p.revents & POLLOUT ) != 0 );
                }
            }
        }
};

/// Both ends turned a few times; what the client heard.
std::vector<BridgeEvent> turn( App &app, BridgeClient &client, int rounds = 20 )
{
    std::vector<BridgeEvent> heard;
    for( int i = 0; i < rounds; ++i ) {
        app.pump();
        client.poll( heard );
    }
    return heard;
}

bool has( const std::vector<BridgeEvent> &events, BridgeEvent::Kind kind,
          std::string_view text = {} )
{
    return std::ranges::any_of( events, [&]( const BridgeEvent &e ) {
        return e.kind == kind && ( text.empty() || e.text == text );
    } );
}

} // namespace

int main()
{
    App app;
    const auto status =
        app.bridge.open( { .port = 0, .secret = secret, .announce = false, .push_directory = {} },
                         { .watch = App::watch,
                           .command = App::command,
                           .connected = App::connected,
                           .context = &app } );
    check( status == sq::console::BridgeStatus::listening, "the bridge listens" );
    const std::uint16_t port = app.bridge.port();

    // A wrong secret: closed, and the app goes on.
    {
        BridgeClient wrong;
        check( !wrong.connect( port, "short" ), "a secret that does not read is refused" );
        check( wrong.connect( port, "ffffffffffffffffffffffffffffffff" ), "connecting" );
        const auto heard = turn( app, wrong );
        check( has( heard, BridgeEvent::Kind::closed ) &&
                   wrong.state() == BridgeClientState::closed,
               "a wrong secret is closed" );
        check( app.bridge.listening(), "the app keeps listening after a wrong secret" );
    }

    // The secret taken; commands in, lines and end marks out.
    BridgeClient client;
    check( client.connect( port, secret ), "connecting with the secret" );
    check( !client.send( "early" ), "nothing is sent before the secret is taken" );
    auto heard = turn( app, client );
    check( has( heard, BridgeEvent::Kind::connected ) &&
               client.state() == BridgeClientState::connected,
           "the secret is taken" );
    check( client.send( "time" ) && client.send( "fail" ), "two commands sent" );
    heard = turn( app, client );
    check( app.commands == std::vector<std::string>{ "time", "fail" },
           "the app ran both, in order" );
    check( has( heard, BridgeEvent::Kind::line, "ran time" ), "the first answer came back" );
    const auto error =
        std::ranges::find( heard, std::string( "fail: no such thing" ), &BridgeEvent::text );
    check( error != heard.end() && error->level == Level::error, "an error line keeps its level" );
    check( std::ranges::count( heard, BridgeEvent::Kind::done, &BridgeEvent::kind ) == 2,
           "each command's end mark" );

    // A newer client takes the bridge; the first hears it close.
    BridgeClient second;
    check( second.connect( port, secret ), "a second client" );
    std::vector<BridgeEvent> first_heard;
    std::vector<BridgeEvent> second_heard;
    for( int i = 0; i < 20; ++i ) {
        app.pump();
        client.poll( first_heard );
        second.poll( second_heard );
    }
    check( has( second_heard, BridgeEvent::Kind::connected ), "the second client is taken" );
    check( has( first_heard, BridgeEvent::Kind::closed ) &&
               client.state() == BridgeClientState::closed,
           "the first client is told it lost the bridge" );

    // A pulled file, written in the pull folder.
    char folder_template[] = "/tmp/bridge_client_test.XXXXXX";
    const char *folder = ::mkdtemp( folder_template );
    check( folder != nullptr, "a folder for pulls" );
    second.close();
    BridgeClient puller;
    check( puller.connect( port, secret, true, folder != nullptr ? folder : "" ), "a puller" );
    heard = turn( app, puller );
    check( has( heard, BridgeEvent::Kind::connected ), "the puller is taken" );
    {
        const std::string source = std::string( folder != nullptr ? folder : "/tmp" ) + "/source";
        const int fd = ::open( source.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644 );
        const std::string body( 10000, 'x' );
        check( fd >= 0 &&
                   ::write( fd, body.data(), body.size() ) == static_cast<ssize_t>( body.size() ),
               "a file to send" );
        ::close( fd );
        app.pull_source = source;
        check( puller.send( "pull" ), "pull sent" );
        heard = turn( app, puller, 40 );
        check( has( heard, BridgeEvent::Kind::file, "crash.txt" ), "the file arrived whole" );
        struct stat got{};
        const std::string pulled =
            std::string( folder != nullptr ? folder : "/tmp" ) + "/crash.txt";
        check( ::stat( pulled.c_str(), &got ) == 0 && got.st_size == 10000, "and is all there" );
        ::unlink( pulled.c_str() );
        ::unlink( source.c_str() );
        if( folder != nullptr ) {
            ::rmdir( folder );
        }
    }

    // The app goes away.
    app.bridge.close();
    heard = turn( app, puller );
    check( has( heard, BridgeEvent::Kind::closed ) && puller.state() == BridgeClientState::closed,
           "the app going is heard" );
    check( !puller.send( "time" ), "nothing is sent once closed" );

    if( failures == 0 ) {
        std::println( "bridge_client_test: all passed" );
        return 0;
    }
    return 1;
}
