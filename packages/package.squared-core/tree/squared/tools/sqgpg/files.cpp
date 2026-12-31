module;

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>

module sqgpg.files;

import sq.crypto;
import sq.openpgp;
import std;

namespace sqgpg
{

using sq::openpgp::failed;
using sq::openpgp::FileSink;
using sq::openpgp::FileSource;
using sq::openpgp::PgpErrorCode;

namespace
{

/// The most that is held in memory.
constexpr std::size_t most_held = std::size_t{ 4 } << 20U;

/// The file being written beside its name, for a signal to remove: a half
/// file, or a text decrypted and not yet checked, is not to be left.
std::array<char, 4096> unfinished{};

extern "C" void stopped( int signal )
{
    if( unfinished[0] != '\0' ) {
        ::unlink( unfinished.data() );
    }
    ::_exit( 128 + signal );
}

void watch( const std::string &path )
{
    if( path.size() < unfinished.size() ) {
        std::ranges::copy( path, unfinished.begin() );
        unfinished[path.size()] = '\0';
        for( const int signal : { SIGINT, SIGTERM, SIGHUP } ) {
            struct sigaction action{};
            action.sa_handler = stopped;
            ::sigaction( signal, &action, nullptr );
        }
    }
}

/** @brief What a terminal is given of a text: its control characters written out. */
std::vector<std::uint8_t> for_terminal( Bytes bytes )
{
    std::vector<std::uint8_t> out;
    out.reserve( bytes.size() );
    for( const std::uint8_t byte : bytes ) {
        if( ( byte < 0x20 && byte != '\n' && byte != '\t' ) || byte == 0x7f ) {
            out.push_back( '^' );
            out.push_back( static_cast<std::uint8_t>( byte ^ 0x40U ) );
        } else {
            out.push_back( byte );
        }
    }
    return out;
}

} // namespace

bool to_terminal( const std::string &name ) noexcept
{
    return ( name.empty() || name == "-" ) && ::isatty( STDOUT_FILENO ) == 1;
}

bool exists( const std::string &name ) noexcept
{
    struct stat info{};
    return ::lstat( name.c_str(), &info ) == 0;
}

Input::~Input()
{
    if( descriptor_ > STDERR_FILENO ) {
        ::close( descriptor_ );
    }
}

PgpResult<void> Input::open( const std::string &name )
{
    if( name.empty() || name == "-" ) {
        descriptor_ = STDIN_FILENO;
        return {};
    }
    descriptor_ = ::open( name.c_str(), O_RDONLY | O_CLOEXEC );
    struct stat info{};
    if( descriptor_ < 0 || ::fstat( descriptor_, &info ) != 0 ) {
        return failed( PgpErrorCode::File, errno );
    }
    return S_ISDIR( info.st_mode ) ? failed( PgpErrorCode::File, EISDIR ) : PgpResult<void>();
}

PgpResult<std::size_t> Input::read( sq::openpgp::MutableBytes out )
{
    return FileSource( descriptor_ ).read( out );
}

Output::~Output()
{
    if( descriptor_ > STDERR_FILENO ) {
        ::close( descriptor_ );
    }
    if( scratch_ >= 0 ) {
        ::close( scratch_ );
    }
    if( !beside_.empty() ) {
        ::unlink( beside_.c_str() );
        unfinished[0] = '\0';
    }
    sq::crypto::wipe( memory_ );
}

PgpResult<void> Output::open( const std::string &name, With with )
{
    name_ = name.empty() ? std::string( "-" ) : name;
    with_ = std::move( with );
    if( name_ == "-" ) {
        descriptor_ = STDOUT_FILENO;
        terminal_ = ::isatty( STDOUT_FILENO ) == 1;
        return {};
    }
    struct stat info{};
    if( ::stat( name_.c_str(), &info ) == 0 && !S_ISREG( info.st_mode ) ) {
        // A pipe or a device: there is nothing to put in its place.
        descriptor_ = ::open( name_.c_str(), O_WRONLY | O_CLOEXEC );
        return descriptor_ < 0 ? failed( PgpErrorCode::File, errno ) : PgpResult<void>();
    }
    if( !with_.replace && exists( name_ ) ) {
        return failed( PgpErrorCode::File, EEXIST );
    }
    beside_ = name_ + ".XXXXXX";
    descriptor_ = ::mkostemp( beside_.data(), O_CLOEXEC );
    if( descriptor_ < 0 ) {
        beside_.clear();
        return failed( PgpErrorCode::File, errno );
    }
    watch( beside_ );
    with_.held = false; // it has no name of its own yet: that holds it
    return {};
}

PgpResult<void> Output::spill()
{
    if( scratch_ < 0 ) {
        std::string path = with_.scratch_folder + "/held.XXXXXX";
        scratch_ = ::mkostemp( path.data(), O_CLOEXEC );
        if( scratch_ < 0 ) {
            return failed( PgpErrorCode::File, errno );
        }
        ::unlink( path.c_str() );
    }
    auto r = FileSink( scratch_ ).write( memory_ );
    sq::crypto::wipe( memory_ );
    memory_.clear();
    return r;
}

PgpResult<void> Output::write( Bytes bytes )
{
    if( with_.held ) {
        if( memory_.capacity() < most_held ) {
            memory_.reserve( most_held ); // once, so no copy of the text is left behind
        }
        while( !bytes.empty() ) {
            if( memory_.size() == most_held ) {
                if( auto r = spill(); !r.has_value() ) {
                    return r;
                }
            }
            const Bytes now = bytes.first( std::min( bytes.size(), most_held - memory_.size() ) );
            memory_.insert( memory_.end(), now.begin(), now.end() );
            bytes = bytes.subspan( now.size() );
        }
        return {};
    }
    return terminal_ ? FileSink( descriptor_ ).write( for_terminal( bytes ) )
                     : FileSink( descriptor_ ).write( bytes );
}

PgpResult<void> Output::finish()
{
    if( with_.held ) {
        with_.held = false;
        if( scratch_ >= 0 ) {
            if( ::lseek( scratch_, 0, SEEK_SET ) != 0 ) {
                return failed( PgpErrorCode::File, errno );
            }
            FileSource back( scratch_ );
            std::vector<std::uint8_t> buffer( sq::openpgp::stream_buffer );
            for( ;; ) {
                const auto got = back.read( buffer );
                if( !got.has_value() ) {
                    return std::unexpected( got.error() );
                }
                if( *got == 0 ) {
                    break;
                }
                if( auto r = write( Bytes( buffer ).first( *got ) ); !r.has_value() ) {
                    return r;
                }
            }
        }
        if( auto r = write( memory_ ); !r.has_value() ) {
            return r;
        }
    }
    if( beside_.empty() ) {
        return {};
    }
    if( !with_.secret ) { // as any new file here is
        const mode_t mask = ::umask( 0 );
        ::umask( mask );
        static_cast<void>( ::fchmod( descriptor_, 0666 & ~mask ) );
    }
    if( ::fsync( descriptor_ ) != 0 && errno != EINVAL ) {
        return failed( PgpErrorCode::File, errno );
    }
    if( !with_.replace && exists( name_ ) ) {
        return failed( PgpErrorCode::File, EEXIST );
    }
    if( std::rename( beside_.c_str(), name_.c_str() ) != 0 ) {
        return failed( PgpErrorCode::File, errno );
    }
    beside_.clear();
    unfinished[0] = '\0';
    return {};
}

} // namespace sqgpg
