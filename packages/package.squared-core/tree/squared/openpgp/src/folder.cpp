module;

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>

module sq.openpgp;

import sq.function;
import std;

namespace sq::openpgp
{

namespace
{

/** @brief A file descriptor, closed when it goes. */
class Descriptor final
{
    public:
        explicit Descriptor( int descriptor ) noexcept
            : descriptor_( descriptor )
        {}
        Descriptor( const Descriptor & ) = delete;
        Descriptor &operator=( const Descriptor & ) = delete;
        Descriptor( Descriptor && ) = delete;
        Descriptor &operator=( Descriptor && ) = delete;
        ~Descriptor()
        {
            if( descriptor_ >= 0 ) {
                ::close( descriptor_ );
            }
        }
        [[nodiscard]] int get() const noexcept { return descriptor_; }

    private:
        int descriptor_;
};

PgpResult<void> make_folder( const std::string &path )
{
    if( ::mkdir( path.c_str(), 0700 ) != 0 && errno != EEXIST ) {
        return failed( PgpErrorCode::File, errno );
    }
    return {};
}

PgpResult<std::optional<Certificate>> read_one( const std::string &path )
{
    const Descriptor file( ::open( path.c_str(), O_RDONLY | O_CLOEXEC ) );
    if( file.get() < 0 ) {
        return errno == ENOENT ? PgpResult<std::optional<Certificate>>( std::nullopt )
                               : failed( PgpErrorCode::File, errno );
    }
    std::optional<Certificate> out;
    FileSource source( file.get() );
    const auto read = read_certificates( source, [&]( Certificate &&c ) -> PgpResult<bool> {
        out.emplace( std::move( c ) );
        return false;
    } );
    if( !read.has_value() ) {
        return std::unexpected( read.error() );
    }
    return out;
}

char lower( char c ) noexcept
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c;
}

std::string lowered( std::string_view text )
{
    std::string out( text );
    std::ranges::transform( out, out.begin(), lower );
    return out;
}

/** @brief What was typed as hexadecimal digits, in capitals; empty when it is not that. */
std::string as_digits( std::string_view text )
{
    if( text.starts_with( "0x" ) || text.starts_with( "0X" ) ) {
        text.remove_prefix( 2 );
    }
    std::string out;
    for( const char c : text ) {
        if( c == ' ' || c == ':' ) {
            continue;
        }
        const bool digit = ( c >= '0' && c <= '9' ) || ( lower( c ) >= 'a' && lower( c ) <= 'f' );
        if( !digit ) {
            return {};
        }
        out.push_back( c >= 'a' && c <= 'f' ? static_cast<char>( c - 'a' + 'A' ) : c );
    }
    return out.size() == 16 || out.size() == 40 || out.size() == 64 ? out : std::string();
}

/** @brief The mail address in a name: what is between < and >, or all of it. */
std::string_view mail_of( std::string_view name ) noexcept
{
    const std::size_t open = name.rfind( '<' );
    const std::size_t close = name.rfind( '>' );
    return open != std::string_view::npos && close != std::string_view::npos && open < close
               ? name.substr( open + 1, close - open - 1 )
               : name;
}

} // namespace

PgpResult<void> write_private_file( const std::string &path, bool replace,
                                    FunctionRef<PgpResult<void>( Sink & )> write )
{
    std::string beside = path + ".XXXXXX";
    PgpResult<void> result;
    {
        const Descriptor file( ::mkostemp( beside.data(), O_CLOEXEC ) ); // 0600 from the start
        if( file.get() < 0 ) {
            return failed( PgpErrorCode::File, errno );
        }
        FileSink sink( file.get() );
        result = write( sink );
        if( result.has_value() && ::fsync( file.get() ) != 0 && errno != EINVAL ) {
            result = failed( PgpErrorCode::File, errno );
        }
    }
    if( result.has_value() ) {
        // A link is made only where nothing is; not every phone's storage has
        // links, and there a look first has to do.
        bool there = false;
        if( !replace ) {
            if( ::link( beside.c_str(), path.c_str() ) == 0 ) {
                ::unlink( beside.c_str() );
                return {};
            }
            struct stat info{};
            there = errno == EEXIST || ::lstat( path.c_str(), &info ) == 0;
        }
        if( there ) {
            result = failed( PgpErrorCode::File, EEXIST );
        } else if( std::rename( beside.c_str(), path.c_str() ) != 0 ) {
            result = failed( PgpErrorCode::File, errno );
        } else {
            return {};
        }
    }
    ::unlink( beside.c_str() );
    return result;
}

std::string KeyFolder::usual_path()
{
    const auto from = []( const char *name ) -> std::string {
        const char *const value = std::getenv( name );
        return value == nullptr ? std::string() : std::string( value );
    };
    if( std::string own = from( "SQGPG_HOME" ); !own.empty() ) {
        return own;
    }
    if( const std::string data = from( "XDG_DATA_HOME" ); !data.empty() ) {
        return data + "/sqgpg";
    }
    return from( "HOME" ) + "/.local/share/sqgpg";
}

PgpResult<KeyFolder> KeyFolder::open( std::string path )
{
    while( path.size() > 1 && path.ends_with( '/' ) ) {
        path.pop_back();
    }
    // The folders above it, as the system makes them; its own, for its owner alone.
    for( std::size_t at = path.find( '/', 1 ); at != std::string::npos;
         at = path.find( '/', at + 1 ) ) {
        const std::string above = path.substr( 0, at );
        struct stat info{};
        if( ::stat( above.c_str(), &info ) != 0 && ::mkdir( above.c_str(), 0755 ) != 0 &&
            errno != EEXIST ) {
            return failed( PgpErrorCode::File, errno );
        }
    }
    for( const std::string &folder : { path, path + "/keys", path + "/secret" } ) {
        if( auto r = make_folder( folder ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
    }
    return KeyFolder( std::move( path ) );
}

PgpResult<std::optional<Certificate>> KeyFolder::load( const Fingerprint &name ) const
{
    auto found = read_one( std::format( "{}/keys/{}.pgp", path_, name.text() ) );
    if( !found.has_value() || !found->has_value() ) {
        return found;
    }
    auto secret = read_one( std::format( "{}/secret/{}.pgp", path_, name.text() ) );
    if( !secret.has_value() ) {
        return secret;
    }
    if( secret->has_value() ) {
        merge( **found, **secret );
    }
    return found;
}

PgpResult<void> KeyFolder::each( FunctionRef<PgpResult<bool>( Certificate && )> visit ) const
{
    std::vector<Fingerprint> names;
    std::error_code error;
    for( std::filesystem::directory_iterator at( path_ + "/keys", error ), end; !error && at != end;
         at.increment( error ) ) {
        const std::string file = at->path().filename().string();
        if( !file.ends_with( ".pgp" ) || ( file.size() != 44 && file.size() != 68 ) ) {
            continue;
        }
        Fingerprint name;
        name.size = static_cast<std::uint8_t>( ( file.size() - 4 ) / 2 );
        bool good = true;
        for( std::size_t i = 0; i < name.size; ++i ) {
            const auto r = std::from_chars( file.data() + ( 2 * i ), file.data() + ( 2 * i ) + 2,
                                            name.store[i], 16 );
            good = good && r.ec == std::errc{};
        }
        if( good ) {
            names.push_back( name );
        }
    }
    if( error ) {
        return failed( PgpErrorCode::File, error.value() );
    }
    std::ranges::sort( names, {}, &Fingerprint::store );
    for( const Fingerprint &name : names ) {
        auto c = load( name );
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        // A file that holds another key than its name says is not believed.
        if( !c->has_value() || ( *c )->fingerprint() != name ) {
            continue;
        }
        const auto more = visit( std::move( **c ) );
        if( !more.has_value() ) {
            return std::unexpected( more.error() );
        }
        if( !*more ) {
            break;
        }
    }
    return {};
}

PgpResult<std::vector<Certificate>> KeyFolder::find( std::string_view text ) const
{
    std::vector<Certificate> exact;
    std::vector<Certificate> part;
    const std::string digits = as_digits( text );
    const std::string wanted = lowered( text );
    const std::string mail = lowered( mail_of( text ) );
    const auto now = static_cast<std::uint32_t>( std::time( nullptr ) );
    auto r = each( [&]( Certificate &&c ) -> PgpResult<bool> {
        if( !digits.empty() ) {
            for( std::size_t i = 0; i < c.keys(); ++i ) {
                const Fingerprint &name = c.key( i ).fingerprint;
                if( name.text() == digits ||
                    ( digits.size() == 16 && std::format( "{:016X}", name.key_id() ) == digits ) ) {
                    exact.push_back( std::move( c ) );
                    return true;
                }
            }
        }
        bool within = false;
        for( std::size_t i = 0; i < c.names.size(); ++i ) {
            const std::string own = lowered( c.names[i].text );
            const bool all = own == wanted || mail_of( own ) == mail;
            // Anyone can write a name on a key; the key's own word makes it its.
            if( ( all || own.contains( wanted ) ) && c.name_holds( i, now ) ) {
                if( all ) {
                    exact.push_back( std::move( c ) );
                    return true;
                }
                within = true;
            }
        }
        if( within && !wanted.empty() ) {
            part.push_back( std::move( c ) );
        }
        return true;
    } );
    if( !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return exact.empty() ? std::move( part ) : std::move( exact );
}

std::vector<Certificate> KeyFolder::signers( const Signature &signature ) const
{
    std::vector<Certificate> out;
    static_cast<void>( each( [&]( Certificate &&c ) -> PgpResult<bool> {
        if( c.find( signature ).has_value() ) {
            out.push_back( std::move( c ) );
        }
        return true;
    } ) );
    return out;
}

std::vector<Certificate> KeyFolder::secret_keys( std::uint64_t key_id ) const
{
    std::vector<Certificate> out;
    static_cast<void>( each( [&]( Certificate &&c ) -> PgpResult<bool> {
        for( std::size_t i = 0; i < c.keys(); ++i ) {
            if( !c.key( i ).secret.empty() &&
                ( key_id == 0 || c.key( i ).fingerprint.key_id() == key_id ) ) {
                out.push_back( std::move( c ) );
                break;
            }
        }
        return true;
    } ) );
    return out;
}

PgpResult<void> KeyFolder::replace( const Certificate &certificate ) const
{
    const std::string file = certificate.fingerprint().text() + ".pgp";
    bool any_secret = false;
    for( std::size_t i = 0; i < certificate.keys(); ++i ) {
        any_secret = any_secret || !certificate.key( i ).secret.empty();
    }
    if( any_secret ) {
        // First the one that can't be got again.
        if( auto r = write_private_file(
                path_ + "/secret/" + file, true,
                [&]( Sink &out ) { return write_certificate( out, certificate, true ); } );
            !r.has_value() ) {
            return r;
        }
    }
    return write_private_file( path_ + "/keys/" + file, true, [&]( Sink &out ) {
        return write_certificate( out, certificate, false );
    } );
}

PgpResult<KeyFolder::Added> KeyFolder::add( const Certificate &certificate ) const
{
    auto here = load( certificate.fingerprint() );
    if( !here.has_value() ) {
        return std::unexpected( here.error() );
    }
    if( !here->has_value() ) {
        if( auto r = replace( certificate ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        return Added::New;
    }
    if( !merge( **here, certificate ) ) {
        return Added::Nothing;
    }
    if( auto r = replace( **here ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    return Added::More;
}

PgpResult<void> KeyFolder::remove( const Fingerprint &name, bool secret_only ) const
{
    const std::string file = name.text() + ".pgp";
    if( ::unlink( ( path_ + "/secret/" + file ).c_str() ) != 0 && errno != ENOENT ) {
        return failed( PgpErrorCode::File, errno );
    }
    if( !secret_only && ::unlink( ( path_ + "/keys/" + file ).c_str() ) != 0 && errno != ENOENT ) {
        return failed( PgpErrorCode::File, errno );
    }
    return secret_only ? PgpResult<void>() : set_trusted( name, false );
}

bool KeyFolder::trusted( const Fingerprint &name ) const
{
    std::ifstream in( path_ + "/trusted" );
    const std::string wanted = name.text();
    for( std::string line; std::getline( in, line ); ) {
        if( line == wanted ) {
            return true;
        }
    }
    return false;
}

PgpResult<void> KeyFolder::set_trusted( const Fingerprint &name, bool trusted ) const
{
    if( this->trusted( name ) == trusted ) {
        return {};
    }
    std::string text;
    {
        std::ifstream in( path_ + "/trusted" );
        for( std::string line; std::getline( in, line ); ) {
            if( line != name.text() ) {
                text += line + '\n';
            }
        }
    }
    if( trusted ) {
        text += name.text() + '\n';
    }
    return write_private_file( path_ + "/trusted", true,
                               [&]( Sink &out ) { return out.write( as_bytes( text ) ); } );
}

} // namespace sq::openpgp
