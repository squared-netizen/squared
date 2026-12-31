module;

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>

module sqgpg.terminal;

import sq.openpgp;
import sq.text;
import std;

namespace sqgpg
{

using sq::openpgp::failed;
using sq::openpgp::PgpErrorCode;

namespace
{

/** @brief /dev/tty with its echo and line editing off, put back as it was. */
class Terminal final
{
    public:
        Terminal() noexcept
            : descriptor_( ::open( "/dev/tty", O_RDWR | O_CLOEXEC | O_NOCTTY ) )
        {}
        Terminal( const Terminal & ) = delete;
        Terminal &operator=( const Terminal & ) = delete;
        Terminal( Terminal && ) = delete;
        Terminal &operator=( Terminal && ) = delete;
        ~Terminal()
        {
            if( quiet_ ) {
                ::tcsetattr( descriptor_, TCSAFLUSH, &before_ );
            }
            if( descriptor_ >= 0 ) {
                ::close( descriptor_ );
            }
        }

        [[nodiscard]] bool there() const noexcept { return descriptor_ >= 0; }

        /** @brief No echo; Ctrl-C comes as a character, so the terminal is never left like this. */
        [[nodiscard]] bool be_quiet() noexcept
        {
            if( ::tcgetattr( descriptor_, &before_ ) != 0 ) {
                return false;
            }
            termios now = before_;
            now.c_lflag &= ~static_cast<tcflag_t>( ECHO | ECHONL | ICANON | ISIG );
            now.c_cc[VMIN] = 1;
            now.c_cc[VTIME] = 0;
            quiet_ = ::tcsetattr( descriptor_, TCSAFLUSH, &now ) == 0;
            return quiet_;
        }

        void write( std::string_view text ) const noexcept
        {
            while( !text.empty() ) {
                const ssize_t wrote = ::write( descriptor_, text.data(), text.size() );
                if( wrote <= 0 ) {
                    return;
                }
                text.remove_prefix( static_cast<std::size_t>( wrote ) );
            }
        }

        /** @brief The next byte, or nothing at the end. */
        [[nodiscard]] std::optional<std::uint8_t> read() const noexcept
        {
            std::uint8_t byte = 0;
            for( ;; ) {
                const ssize_t got = ::read( descriptor_, &byte, 1 );
                if( got == 1 ) {
                    return byte;
                }
                if( got == 0 || errno != EINTR ) {
                    return std::nullopt;
                }
            }
        }

    private:
        int descriptor_;
        termios before_{};
        bool quiet_{ false };
};

/** @brief OpenPGP's ciphers this does not do, by number. */
std::string_view cipher_name( std::int32_t number ) noexcept
{
    switch( number ) {
        case 1:
            return "IDEA";
        case 2:
            return "3DES";
        case 3:
            return "CAST5";
        case 4:
            return "Blowfish";
        case 10:
            return "Twofish";
        case 11:
        case 12:
        case 13:
            return "Camellia";
        default:
            return {};
    }
}

std::string_view hash_name( std::int32_t number ) noexcept
{
    switch( number ) {
        case 1:
            return "MD5, which can be forged";
        case 2:
            return "SHA-1, which can be forged";
        case 3:
            return "RIPEMD-160";
        default:
            return {};
    }
}

std::string_view algorithm_name( std::int32_t number ) noexcept
{
    switch( number ) {
        case 16:
        case 20:
            return "ElGamal";
        case 17:
            return "DSA";
        case 26:
            return "X448";
        case 28:
            return "Ed448";
        case 8:
            return "Kyber";
        default:
            return {};
    }
}

bool invisible( char32_t c ) noexcept
{
    return c < 0x20 || ( c >= 0x7f && c < 0xa0 ) ||
           ( c >= 0x200b && c <= 0x200f ) || // no width, and which way text runs
           ( c >= 0x2028 && c <= 0x202e ) || ( c >= 0x2060 && c <= 0x206f ) || c == 0xfeff;
}

std::string formatted( std::uint32_t when, const char *how )
{
    const std::time_t time = when;
    std::tm parts{};
    std::array<char, 40> out{};
    if( ::localtime_r( &time, &parts ) == nullptr ) {
        return std::to_string( when );
    }
    return { out.data(), std::strftime( out.data(), out.size(), how, &parts ) };
}

} // namespace

std::string shown( std::string_view text )
{
    std::string out;
    out.reserve( text.size() );
    for( std::size_t at = 0; at < text.size(); ) {
        const auto [c, size] = sq::text::decode_utf8( text, at );
        if( c == sq::text::invalid_code_point ) {
            out += std::format( "\\x{:02x}", static_cast<unsigned char>( text[at] ) );
        } else if( invisible( c ) ) {
            out += std::format( "\\u{{{:x}}}", static_cast<std::uint32_t>( c ) );
        } else {
            out += text.substr( at, size );
        }
        at += size;
    }
    return out;
}

std::string why( const PgpError &error )
{
    std::string_view name;
    switch( error.code ) {
        case PgpErrorCode::File:
            return error.system == 0 ? std::string( error.what() )
                                     : std::string( std::strerror( error.system ) );
        case PgpErrorCode::UnknownCipher:
            name = cipher_name( error.system );
            break;
        case PgpErrorCode::UnknownHash:
            name = hash_name( error.system );
            break;
        case PgpErrorCode::UnknownAlgorithm:
            name = algorithm_name( error.system );
            break;
        case PgpErrorCode::UnknownVersion:
            return std::format( "{} ({}{})", error.what(), error.system,
                                error.system == 5 ? ", GnuPG's own" : "" );
        case PgpErrorCode::NotUsable:
            return error.system == 0
                       ? std::string( error.what() )
                       : std::format( "a key of its kind with {} bits is too short to be safe",
                                      error.system );
        default:
            return error.what();
    }
    return !name.empty()       ? std::format( "{} ({})", error.what(), name )
           : error.system != 0 ? std::format( "{} (number {})", error.what(), error.system )
                               : std::string( error.what() );
}

void say( std::string_view line )
{
    const std::string whole = std::format( "sqgpg: {}\n", line );
    std::fwrite( whole.data(), 1, whole.size(), stderr );
}

std::string day( std::uint32_t when )
{
    return formatted( when, "%Y-%m-%d" );
}

std::string day_and_time( std::uint32_t when )
{
    return formatted( when, "%Y-%m-%d %H:%M" );
}

PgpResult<Secret> ask_passphrase( std::string_view question )
{
    Terminal terminal;
    if( !terminal.there() || !terminal.be_quiet() ) {
        return failed( PgpErrorCode::NoPassphrase );
    }
    terminal.write( std::format( "{}: ", question ) );
    Secret out;
    bool cancelled = false;
    for( ;; ) {
        const auto byte = terminal.read();
        if( !byte.has_value() || *byte == 3 || ( *byte == 4 && out.empty() ) ) { // Ctrl-C, Ctrl-D
            cancelled = true;
            break;
        }
        if( *byte == '\r' || *byte == '\n' ) {
            break;
        }
        if( *byte == 0x7f || *byte == 8 ) { // the last character, all its bytes
            std::size_t size = out.size();
            while( size > 0 && ( out.data()[size - 1] & 0xc0U ) == 0x80U ) {
                --size;
            }
            out.shrink( size == 0 ? 0 : size - 1 );
        } else if( *byte == 21 ) { // Ctrl-U
            out.clear();
        } else if( out.size() < 1024 ) {
            out.append( { &*byte, 1 } );
        }
    }
    terminal.write( "\n" );
    if( cancelled ) {
        return failed( PgpErrorCode::NoPassphrase, 1 );
    }
    return out;
}

bool ask_yes( std::string_view question )
{
    const Terminal terminal;
    if( !terminal.there() ) {
        return false;
    }
    terminal.write( std::format( "{} (y/N) ", question ) );
    bool first = true;
    bool yes = false;
    while( const auto byte = terminal.read() ) {
        if( *byte == '\n' ) {
            break;
        }
        yes = first && ( *byte == 'y' || *byte == 'Y' );
        first = false;
        if( yes ) { // "yes" is one too
            while( const auto rest = terminal.read() ) {
                if( *rest == '\n' ) {
                    break;
                }
            }
            break;
        }
    }
    return yes;
}

} // namespace sqgpg
