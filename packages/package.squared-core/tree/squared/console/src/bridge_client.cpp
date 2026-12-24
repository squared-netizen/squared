module;

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

module sq.console;

import std;

namespace sq::console
{

namespace
{

namespace protocol = bridge_protocol;

/// The most bytes send() lets wait for the app.
constexpr std::size_t most_waiting = std::size_t{ 64 } << 10;

[[nodiscard]] bool good_secret( std::string_view secret ) noexcept
{
    if( secret.size() < protocol::secret_min || secret.size() > protocol::secret_max ) {
        return false;
    }
    return std::ranges::all_of( secret, []( char c ) {
        return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' );
    } );
}

[[nodiscard]] std::uint64_t number_of( std::string_view text ) noexcept
{
    std::uint64_t n = 0;
    std::from_chars( text.data(), text.data() + text.size(), n );
    return n;
}

} // namespace

bool BridgeClient::connect( std::uint16_t port, std::string_view secret, bool quiet,
                            std::string_view pull_directory ) noexcept
{
    close();
    if( !good_secret( secret ) || port == 0 ) {
        return false;
    }
    const int fd = ::socket( AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0 );
    if( fd < 0 ) {
        return false;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons( port );
    address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
    if( ::connect( fd, reinterpret_cast<const sockaddr *>( &address ), sizeof( address ) ) != 0 &&
        errno != EINPROGRESS ) {
        ::close( fd );
        return false;
    }
    secret_.assign( secret );
    pull_directory_.assign( pull_directory );
    out_.clear();
    in_.clear();
    fd_ = fd;
    quiet_ = quiet;
    sent_hello_ = false;
    dropped_ = 0;
    state_ = BridgeClientState::connecting;
    return true;
}

void BridgeClient::close() noexcept
{
    if( fd_ >= 0 ) {
        ::close( fd_ );
        fd_ = -1;
    }
    if( file_fd_ >= 0 ) {
        ::close( file_fd_ );
        file_fd_ = -1;
    }
    in_file_ = false;
    file_left_ = 0;
    state_ = BridgeClientState::closed;
}

bool BridgeClient::send( std::string_view line )
{
    if( state_ != BridgeClientState::connected ) {
        return false;
    }
    line = line.substr( 0, line.find( '\n' ) );
    if( out_.size() + line.size() + 1 > most_waiting ) {
        return false;
    }
    out_.append( line );
    out_.push_back( '\n' );
    flush();
    return true;
}

void BridgeClient::flush() noexcept
{
    while( fd_ >= 0 && !out_.empty() ) {
        const ssize_t sent = ::send( fd_, out_.data(), out_.size(), MSG_NOSIGNAL | MSG_DONTWAIT );
        if( sent <= 0 ) {
            return; // waits for the next poll (a closed socket is seen on reading)
        }
        out_.erase( 0, static_cast<std::size_t>( sent ) );
    }
}

void BridgeClient::finish( std::vector<BridgeEvent> &out )
{
    const bool was = fd_ >= 0;
    close();
    if( was ) {
        out.push_back( { .kind = BridgeEvent::Kind::closed } );
    }
}

void BridgeClient::poll( std::vector<BridgeEvent> &out )
{
    if( fd_ < 0 ) {
        return;
    }
    if( !sent_hello_ ) {
        // The connection is made once the socket can be written to.
        int failure = 0;
        socklen_t length = sizeof( failure );
        if( ::getsockopt( fd_, SOL_SOCKET, SO_ERROR, &failure, &length ) != 0 || failure != 0 ) {
            finish( out );
            return;
        }
        std::string hello( protocol::hello );
        hello += secret_;
        if( quiet_ ) {
            hello += protocol::quiet;
        }
        hello.push_back( '\n' );
        const ssize_t sent = ::send( fd_, hello.data(), hello.size(), MSG_NOSIGNAL | MSG_DONTWAIT );
        if( sent < 0 && ( errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOTCONN ) ) {
            return; // still connecting
        }
        if( sent != static_cast<ssize_t>( hello.size() ) ) {
            finish( out );
            return;
        }
        sent_hello_ = true;
    }
    flush();
    std::array<char, 8192> buffer{};
    while( fd_ >= 0 ) {
        const ssize_t got = ::recv( fd_, buffer.data(), buffer.size(), MSG_DONTWAIT );
        if( got == 0 ) {
            finish( out );
            return;
        }
        if( got < 0 ) {
            if( errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ) {
                break;
            }
            finish( out );
            return;
        }
        in_.append( buffer.data(), static_cast<std::size_t>( got ) );
    }
    // Lines, and between them a "d" chunk's raw bytes.
    std::size_t at = 0;
    while( at < in_.size() && fd_ >= 0 ) {
        if( file_left_ > 0 ) {
            const std::size_t n =
                static_cast<std::size_t>( std::min<std::uint64_t>( file_left_, in_.size() - at ) );
            if( file_fd_ >= 0 &&
                ::write( file_fd_, in_.data() + at, n ) != static_cast<ssize_t>( n ) ) {
                ::close( file_fd_ );
                file_fd_ = -1;
            }
            file_left_ -= n;
            at += n;
            continue;
        }
        const std::size_t end = in_.find( '\n', at );
        if( end == std::string::npos ) {
            break;
        }
        const std::string_view line( in_.data() + at, end - at );
        at = end + 1;
        take_line( line, out );
    }
    in_.erase( 0, at );
}

void BridgeClient::take_line( std::string_view text, std::vector<BridgeEvent> &out )
{
    if( state_ == BridgeClientState::connecting ) {
        if( text == protocol::ok ) {
            state_ = BridgeClientState::connected;
            out.push_back( { .kind = BridgeEvent::Kind::connected } );
        }
        return; // nothing else comes before "ok"
    }
    if( text.size() == 1 && text[0] == protocol::done ) {
        if( in_file_ ) {
            in_file_ = false;
            const bool written = file_fd_ >= 0;
            if( file_fd_ >= 0 ) {
                ::close( file_fd_ );
                file_fd_ = -1;
            }
            if( written ) {
                const std::string part = pull_directory_ + "/" + file_name_ + ".part";
                const std::string whole = pull_directory_ + "/" + file_name_;
                if( ::rename( part.c_str(), whole.c_str() ) == 0 ) {
                    out.push_back( { .kind = BridgeEvent::Kind::file, .text = file_name_ } );
                }
            }
        }
        out.push_back( { .kind = BridgeEvent::Kind::done } );
        return;
    }
    if( text.size() >= 2 && text[1] == ' ' && text[0] == protocol::file ) {
        // "p <size|?> <name>": a file follows, until the next end mark.
        const std::string_view header = text.substr( 2 );
        const std::size_t space = header.find( ' ' );
        const std::string_view name =
            space == std::string_view::npos ? std::string_view{} : header.substr( space + 1 );
        if( file_fd_ >= 0 ) {
            ::close( file_fd_ );
            file_fd_ = -1;
        }
        in_file_ = true;
        file_name_.assign( name );
        if( !pull_directory_.empty() && protocol::good_name( name ) ) {
            ::mkdir( pull_directory_.c_str(), 0755 );
            const std::string part = pull_directory_ + "/" + file_name_ + ".part";
            file_fd_ = ::open( part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644 );
        }
        return;
    }
    if( text.size() >= 2 && text[1] == ' ' && text[0] == protocol::data ) {
        file_left_ = number_of( text.substr( 2 ) );
        return;
    }
    Level level = Level::info;
    std::string_view line = text;
    if( text.size() >= 2 && text[1] == ' ' ) {
        if( text[0] == protocol::warning ) {
            level = Level::warning;
        } else if( text[0] == protocol::error ) {
            level = Level::error;
        }
        line = text.substr( 2 );
    }
    // The bridge's own count of what it dropped (bridge.cpp): kept here too.
    constexpr std::string_view dropped_note = "bridge: ";
    if( level == Level::warning && line.starts_with( dropped_note ) &&
        line.find( " lines dropped" ) != std::string_view::npos ) {
        dropped_ += number_of( line.substr( dropped_note.size() ) );
    }
    out.push_back(
        { .kind = BridgeEvent::Kind::line, .level = level, .text = std::string( line ) } );
}

} // namespace sq::console
