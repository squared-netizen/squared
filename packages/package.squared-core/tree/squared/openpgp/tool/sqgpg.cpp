// sqgpg: OpenPGP keys, signatures and encrypted files, together with gpg's
// and anybody else's (docs/programmer/openpgp.md).
//
//   sqgpg new "Name <mail>"          sqgpg sign, detach-sign, clear-sign FILE
//   sqgpg keys, import, export       sqgpg verify SIGNATURE FILE
//   sqgpg trust, expire, revoke      sqgpg encrypt -r THEM FILE, decrypt FILE
//
// It answers to gpg's own words for all of these, `gpg.program = sqgpg` is
// all git needs, and it exits 0 when all is well, 1 when it is not (a bad
// signature, no such key) and 2 when it was asked wrongly.
//
// What it is made of is sq.openpgp. Here is only what a person or a script
// sees: options.cppm the command line, terminal.cppm what is shown and
// asked, files.cppm where output goes.

import sq.crypto;
import sq.openpgp;
import sqgpg.files;
import sqgpg.options;
import sqgpg.terminal;
import std;

#include <cstdio>
#include <ctime>
#include <unistd.h>

namespace
{

using namespace sqgpg;
using namespace sq::openpgp;

constexpr std::string_view version = "1.0.0";

constexpr int good = 0;
constexpr int not_good = 1;
constexpr int asked_wrongly = 2;

constexpr std::string_view help = R"(usage: sqgpg COMMAND [OPTIONS] [FILE]

Keys
  new "Name <mail>"       make a key (--expires 2y, --sign-only)
  keys [WHO]              list keys; secret-keys: your own
  import [FILE]           add keys, from gpg or anyone
  export [WHO]            public keys, to give away
  export-secret-keys WHO  your own key, to move it: keep it to yourself
  trust WHO               you have checked that a key is theirs (distrust)
  expire WHO WHEN         2y, 6m, 10d, 2030-01-31 or never
  passwd WHO              change your key's passphrase
  revoke WHO              your key is not to be used again
  gen-revoke WHO          the same, as a file for later
  delete-keys WHO         forget a key; delete-secret-keys: your own part
Files
  detach-sign FILE        a signature beside it (-b)
  clear-sign FILE         a text, readable, with its signature
  sign FILE               the file and its signature in one (-s)
  verify SIGNATURE FILE   who signed it, and whether it changed
  encrypt -r WHO FILE     only WHO can open it (-e; with -s signed too)
  symmetric FILE          anyone with the password can (-c)
  decrypt FILE            open it, to standard output unless -o (-d)
Options
  -o FILE                 where the result goes ("-": standard output)
  -a, --no-armor          as text to paste, or not
  -u WHO                  which of your keys signs
  -r WHO                  who it is for; as many as there are
  --yes, --batch          answer yes; ask nothing
  --passphrase-file FILE, --passphrase-fd N
  --homedir DIR           the key folder ($SQGPG_HOME)
  --status-fd N           gpg's lines for programs

WHO is a mail address, part of a name, or a fingerprint. Without FILE it
reads standard input. git: git config --global gpg.program sqgpg
)";

/** @brief gpg's lines for programs (`--status-fd`). */
class Status final
{
    public:
        void to( int descriptor ) noexcept { descriptor_ = descriptor; }

        template<typename... Args>
        void operator()( std::format_string<Args...> format, Args &&...args )
        {
            if( descriptor_ < 0 ) {
                return;
            }
            const std::string line = std::format(
                "[GNUPG:] {}\n", std::format( format, std::forward<Args>( args )... ) );
            std::fflush( nullptr );
            static_cast<void>( FileSink( descriptor_ ).write( as_bytes( line ) ) );
        }

        /** @brief A name on such a line: nothing in it can start another. */
        [[nodiscard]] static std::string name( std::string_view text )
        {
            std::string out;
            for( const char c : text ) {
                if( static_cast<unsigned char>( c ) < 0x20 || c == 0x7f || c == '%' ) {
                    out += std::format( "%{:02X}", static_cast<unsigned char>( c ) );
                } else {
                    out.push_back( c );
                }
            }
            return out;
        }

    private:
        int descriptor_{ -1 };
};

std::uint32_t clock_now() noexcept
{
    return static_cast<std::uint32_t>( std::time( nullptr ) );
}

/** @brief When `text` says, counted from `now`; 0 for never. */
std::optional<std::uint32_t> read_when( std::string_view text, std::uint32_t now )
{
    if( text == "never" || text == "0" ) {
        return 0;
    }
    std::uint32_t count = 0;
    const char *const end = text.data() + text.size();
    const auto r = std::from_chars( text.data(), end, count );
    if( r.ec != std::errc{} ) {
        return std::nullopt;
    }
    std::uint64_t when = 0;
    if( r.ptr == end || r.ptr + 1 == end ) {
        const char unit = r.ptr == end ? 'd' : *r.ptr;
        const std::uint64_t days = unit == 'd'   ? 1
                                   : unit == 'w' ? 7
                                   : unit == 'm' ? 30
                                   : unit == 'y' ? 365
                                                 : 0;
        if( days == 0 || count == 0 ) {
            return std::nullopt;
        }
        when = now + ( count * days * 86400 );
    } else {
        std::uint32_t month = 0;
        std::uint32_t day = 0;
        if( text.size() != 10 || text[4] != '-' || text[7] != '-' ||
            std::from_chars( text.data() + 5, text.data() + 7, month ).ec != std::errc{} ||
            std::from_chars( text.data() + 8, end, day ).ptr != end ) {
            return std::nullopt;
        }
        const std::chrono::year_month_day date{ std::chrono::year( static_cast<int>( count ) ),
                                                std::chrono::month( month ),
                                                std::chrono::day( day ) };
        if( !date.ok() || count < 1970 ) {
            return std::nullopt;
        }
        when = static_cast<std::uint64_t>( std::chrono::duration_cast<std::chrono::seconds>(
                                               std::chrono::sys_days( date ).time_since_epoch() )
                                               .count() );
    }
    return when > now && when < 0xffffffffU ? std::optional( static_cast<std::uint32_t>( when ) )
                                            : std::nullopt;
}

/** @brief Seconds from a key's making to `when`, 0 staying never. */
std::uint32_t after( std::uint32_t made, std::uint32_t when ) noexcept
{
    return when == 0 ? 0 : when - made;
}

/** @brief The sixteen digits a key is called by for short. */
std::string short_name( const Certificate &c )
{
    return std::format( "{:016X}", c.fingerprint().key_id() );
}

/** @brief One run of the program. */
class Sqgpg final
{
    public:
        Sqgpg( Options options, KeyFolder folder ) noexcept
            : options_( std::move( options ) ), folder_( std::move( folder ) )
        {
            status_.to( options_.status_fd );
        }

        [[nodiscard]] int run();

    private:
        // keys
        [[nodiscard]] int make_new();
        [[nodiscard]] int list( bool secret );
        [[nodiscard]] int import_keys();
        [[nodiscard]] int export_keys( bool secret );
        [[nodiscard]] int trust( bool trusted );
        [[nodiscard]] int expire();
        [[nodiscard]] int change_passphrase();
        [[nodiscard]] int revoke( bool now );
        [[nodiscard]] int remove( bool secret_only );
        // files
        [[nodiscard]] int seal();
        [[nodiscard]] int sign_apart( bool readable );
        [[nodiscard]] int verify();
        [[nodiscard]] int decrypt();

        /** @brief Says what went wrong; what the program exits with. */
        int fail( std::string_view line );
        int wrong( std::string_view line );
        int fail( std::string_view what, const PgpError &error )
        {
            return fail( std::format( "{}: {}", shown( what ), why( error ) ) );
        }
        /** @brief For the person alone; `--quiet` leaves it out. */
        void tell( std::string_view line )
        {
            if( !options_.quiet ) {
                say( line );
            }
        }

        /** @brief A key's name as it is shown. */
        [[nodiscard]] std::string title( const Certificate &c ) const
        {
            const std::string_view name = c.name( now_ );
            return name.empty() ? std::string( "(a key with no name)" ) : shown( name );
        }

        [[nodiscard]] bool operands( std::size_t least, std::size_t most );
        /** @brief The input's name: the one operand, or "-". */
        [[nodiscard]] std::string input_name() const
        {
            return options_.operands.empty() ? std::string( "-" ) : options_.operands.front();
        }
        /** @brief Where the result goes: -o, or beside the input with `ending`, or standard output. */
        [[nodiscard]] std::string output_name( std::string_view ending ) const;
        [[nodiscard]] bool armored( const std::string &output ) const noexcept
        {
            return options_.armor || ( !options_.no_armor && to_terminal( output ) );
        }
        /** @brief Opens the output, or says why not. */
        [[nodiscard]] bool open( Output &out, const std::string &name, bool held, bool secret );

        /** @brief The one key `who` means; says so when there is none, or several. */
        [[nodiscard]] std::optional<Certificate> one( std::string_view who, bool secret );
        /** @brief Its secret numbers: the passphrase is asked for when it is locked. */
        [[nodiscard]] PgpResult<OpenKey> open_key( const Certificate &certificate,
                                                   std::size_t which );
        /** @brief The key -u means, or the only one there is, opened for signing. */
        [[nodiscard]] std::optional<OpenKey> signer();
        /** @brief From where the options say, or the terminal. */
        [[nodiscard]] PgpResult<Secret> passphrase( std::string_view question );
        /** @brief The same, asked twice when it is a new one. */
        [[nodiscard]] PgpResult<Secret> new_passphrase( std::string_view question );
        [[nodiscard]] PgpResult<Secret> given_passphrase();
        [[nodiscard]] bool sure( std::string_view question );
        /** @brief Every locked key of a certificate opened, for changes to it. */
        [[nodiscard]] std::optional<SecretNumbers> primary_numbers( const Certificate &c );

        void show( const Certificate &c, std::string_view mark );
        /** @brief Says what came of the signatures; whether all is well. */
        [[nodiscard]] bool report( std::span<const SignatureReport> reports );
        void report_status( const SignatureReport &r );
        void signed_by( char kind, const OpenKey &key, SignatureKind as );
        [[nodiscard]] FindSigner finder() const noexcept { return find_; }

        Options options_;
        KeyFolder folder_;
        Status status_{};
        std::uint32_t now_{ clock_now() };
        /// The passphrase that last opened something: a key and its subkeys mostly share one.
        Secret last_{};
        struct Find
        {
                const KeyFolder *folder{ nullptr };
                std::vector<Certificate> operator()( const Signature &s ) const
                {
                    return folder->signers( s );
                }
        };
        Find find_{ &folder_ };
};

int Sqgpg::fail( std::string_view line )
{
    say( line );
    return not_good;
}

int Sqgpg::wrong( std::string_view line )
{
    say( line );
    std::fputs( "       sqgpg help lists what it does\n", stderr );
    return asked_wrongly;
}

bool Sqgpg::operands( std::size_t least, std::size_t most )
{
    const std::size_t count = options_.operands.size();
    if( count < least ) {
        static_cast<void>( wrong( "something is missing after the command" ) );
        return false;
    }
    if( count > most ) {
        static_cast<void>(
            wrong( std::format( "\"{}\" is one too many", shown( options_.operands[most] ) ) ) );
        return false;
    }
    return true;
}

std::string Sqgpg::output_name( std::string_view ending ) const
{
    if( !options_.output.empty() ) {
        return options_.output;
    }
    const std::string in = input_name();
    return in == "-" ? in : in + std::string( ending );
}

bool Sqgpg::open( Output &out, const std::string &name, bool held, bool secret )
{
    const auto r = out.open( name, { .replace = options_.yes,
                                     .held = held,
                                     .secret = secret,
                                     .scratch_folder = folder_.path() } );
    if( r.has_value() ) {
        return true;
    }
    const PgpError error = r.error();
    static_cast<void>( fail( name, error ) );
    if( exists( name ) ) {
        say( "--yes writes over it, -o FILE writes somewhere else" );
    }
    return false;
}

bool Sqgpg::sure( std::string_view question )
{
    return options_.yes || ( !options_.batch && ask_yes( question ) );
}

// --- passphrases

PgpResult<Secret> Sqgpg::given_passphrase()
{
    Input file;
    std::optional<FileSource> open;
    if( options_.passphrase_fd >= 0 ) {
        open.emplace( options_.passphrase_fd );
    } else if( auto r = file.open( options_.passphrase_file ); !r.has_value() ) {
        return std::unexpected( r.error() );
    }
    Secret out;
    for( std::uint8_t byte = 0; out.size() < 1024; ) { // its first line
        const auto got = open.has_value() ? open->read( { &byte, 1 } ) : file.read( { &byte, 1 } );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 || byte == '\n' ) {
            break;
        }
        out.append( { &byte, 1 } );
    }
    // It can be read once, and may be wanted again.
    options_.passphrase_fd = -1;
    options_.passphrase_file.clear();
    last_ = out.copy();
    return out;
}

PgpResult<Secret> Sqgpg::passphrase( std::string_view question )
{
    if( options_.passphrase_fd >= 0 || !options_.passphrase_file.empty() ) {
        return given_passphrase();
    }
    if( options_.batch ) {
        return failed( PgpErrorCode::NoPassphrase );
    }
    return ask_passphrase( question );
}

PgpResult<Secret> Sqgpg::new_passphrase( std::string_view question )
{
    if( options_.no_passphrase ) {
        return Secret();
    }
    const bool given = options_.passphrase_fd >= 0 || !options_.passphrase_file.empty();
    auto first = passphrase( question );
    if( !first.has_value() || given ) {
        return first;
    }
    if( first->empty() ) {
        say( "an empty passphrase locks nothing; --no-passphrase if that is what you want" );
        return failed( PgpErrorCode::NoPassphrase, 1 );
    }
    auto second = ask_passphrase( "The same again" );
    if( !second.has_value() ) {
        return second;
    }
    if( !sq::crypto::same( first->bytes(), second->bytes() ) ) {
        say( "the two are not the same; nothing was done" );
        return failed( PgpErrorCode::NoPassphrase, 1 );
    }
    return first;
}

PgpResult<OpenKey> Sqgpg::open_key( const Certificate &certificate, std::size_t which )
{
    const Key &key = certificate.key( which );
    if( key.secret_state() == SecretState::None || key.secret_state() == SecretState::Elsewhere ) {
        return failed( PgpErrorCode::PublicOnly );
    }
    // Trying one costs a third of a second, on purpose: not for nothing.
    if( key.secret_state() == SecretState::Unlocked || !last_.empty() ) {
        if( auto r = unlock( key, last_.bytes() ); r.has_value() ) {
            return OpenKey{ key.copy(), std::move( *r ) };
        } else if( r.error().code != PgpErrorCode::WrongPassphrase ) {
            return std::unexpected( r.error() );
        }
    }
    const std::string question =
        std::format( "Passphrase for {}", title( certificate ) );
    const bool given = options_.passphrase_fd >= 0 || !options_.passphrase_file.empty();
    for( int tries = 0; tries < 3; ++tries ) {
        auto typed = passphrase( question );
        if( !typed.has_value() ) {
            return std::unexpected( typed.error() );
        }
        auto r = unlock( key, typed->bytes() );
        if( r.has_value() ) {
            last_ = std::move( *typed );
            return OpenKey{ key.copy(), std::move( *r ) };
        }
        if( given || r.error().code != PgpErrorCode::WrongPassphrase ) {
            return std::unexpected( r.error() );
        }
        say( "that is not it" );
    }
    return failed( PgpErrorCode::WrongPassphrase );
}

// --- finding keys

std::optional<Certificate> Sqgpg::one( std::string_view who, bool secret )
{
    auto found = folder_.find( who );
    if( !found.has_value() ) {
        static_cast<void>( fail( folder_.path(), found.error() ) );
        return std::nullopt;
    }
    if( secret ) {
        std::erase_if( *found, []( const Certificate &c ) { return !c.has_secret(); } );
    }
    if( found->empty() ) {
        static_cast<void>( fail( std::format( "no {}key here is \"{}\"", secret ? "secret " : "",
                                              shown( who ) ) ) );
        return std::nullopt;
    }
    if( found->size() > 1 ) {
        // Those that can't be used any more are not what was meant.
        std::vector<std::size_t> live;
        for( std::size_t i = 0; i < found->size(); ++i ) {
            if( ( *found )[i].standing( 0, now_ ).good() ) {
                live.push_back( i );
            }
        }
        if( live.size() == 1 ) {
            return std::move( ( *found )[live.front()] );
        }
        static_cast<void>( fail(
            std::format( "\"{}\" could be any of these; say which by its fingerprint:", shown( who ) ) ) );
        for( const Certificate &c : *found ) {
            std::fprintf( stderr, "  %s  %s\n", c.fingerprint().text().c_str(),
                          title( c ).c_str() );
        }
        return std::nullopt;
    }
    return std::move( found->front() );
}

std::string how_it_stands( const Standing &s )
{
    switch( s.kind ) {
        case Standing::Kind::Good:
            return s.expires == 0 ? std::string( "does not expire" )
                                  : std::format( "until {}", day( s.expires ) );
        case Standing::Kind::Revoked:
            return s.reason_text.empty()
                       ? std::format( "REVOKED {}", day( s.since ) )
                       : std::format( "REVOKED {}: {}", day( s.since ), shown( s.reason_text ) );
        case Standing::Kind::Expired:
            return std::format( "EXPIRED {}", day( s.since ) );
        case Standing::Kind::Early:
            return std::format( "says it is made on {}, which has not come", day( s.since ) );
        case Standing::Kind::Unproven:
            return "NOT PROVEN to be its own";
        case Standing::Kind::NotDone:
            return std::format( "NOT USABLE: {}", why( s.trouble ) );
    }
    return {};
}

std::string what_for( const KeyUse &use )
{
    std::string out;
    for( const auto &[has, word] :
         { std::pair{ use.sign, "signs" }, std::pair{ use.encrypt, "encrypts" },
           std::pair{ use.authenticate, "logs in" } } ) {
        if( has ) {
            out += out.empty() ? word : std::string( ", " ) + word;
        }
    }
    return out.empty() ? std::string( "vouches for the others" ) : out;
}

void Sqgpg::show( const Certificate &c, std::string_view mark )
{
    std::string out = std::format( "{}\n", title( c ) );
    if( !mark.empty() ) {
        out.insert( 0, std::format( "{} ", mark ) );
    }
    out += std::format( "  {}\n", c.fingerprint().text() );
    for( std::size_t i = 0; i < c.names.size(); ++i ) {
        if( c.names[i].text != c.name( now_ ) ) {
            out += std::format( "  {} {}\n", c.name_holds( i, now_ ) ? "also" : "not, or no longer:",
                                shown( c.names[i].text ) );
        }
    }
    for( std::size_t i = 0; i < c.keys(); ++i ) {
        const Key &key = c.key( i );
        const Standing s = c.standing( i, now_ );
        const SecretState secret = key.secret_state();
        out += std::format( "  {} {}, {}\n    made {}, {}{}\n", i == 0 ? "key" : "+  ",
                            key.algorithm_name(), what_for( s.use ), day( key.created ),
                            how_it_stands( s ),
                            secret == SecretState::Unlocked    ? ", secret here, NOT LOCKED"
                            : secret == SecretState::Elsewhere ? ", secret elsewhere"
                            : secret == SecretState::Locked    ? ", secret here"
                                                               : "" );
    }
    out += folder_.trusted( c.fingerprint() ) ? "  trusted\n" : "";
    std::fwrite( out.data(), 1, out.size(), stdout );
    std::fflush( stdout ); // what is said next goes to the other one
}

// --- the commands for keys

int Sqgpg::make_new()
{
    if( !operands( 1, 1 ) ) {
        return asked_wrongly;
    }
    const std::string &name = options_.operands.front();
    if( shown( name ) != name || name.empty() || name.size() > 1000 ) {
        return wrong( "a key's name is a text, like \"Name <name@example.org>\"" );
    }
    std::uint32_t expires = 0;
    if( !options_.expires.empty() ) {
        const auto when = read_when( options_.expires, now_ );
        if( !when.has_value() ) {
            return wrong( "--expires takes 2y, 6m, 10d, 2030-01-31 or never" );
        }
        expires = *when;
    }
    if( const auto same = folder_.find( name ); same.has_value() && !options_.yes ) {
        for( const Certificate &c : *same ) {
            if( c.has_secret() && c.standing( 0, now_ ).good() ) {
                return fail( std::format( "you have a key for that: {}\n"
                                          "       --yes makes another",
                                          c.fingerprint().text() ) );
            }
        }
    }
    auto locked_by = new_passphrase( "A passphrase to lock it with" );
    if( !locked_by.has_value() ) {
        return locked_by.error().system == 1 ? not_good : fail( "no key made", locked_by.error() );
    }
    const auto made = make_certificate( { .name = name,
                                          .created = now_,
                                          .expires_after = after( now_, expires ),
                                          .sign_only = options_.sign_only },
                                        locked_by->bytes() );
    if( !made.has_value() ) {
        return fail( "no key made", made.error() );
    }
    const auto numbers = unlock( made->primary, locked_by->bytes() );
    if( !numbers.has_value() ) {
        return fail( "no key made", numbers.error() );
    }
    // Written now, while its secret is at hand: for the day it is not.
    const auto revocation = make_revocation( *made, *numbers, now_, RevocationReason::None, "" );
    if( !revocation.has_value() ) {
        return fail( "no key made", revocation.error() );
    }
    if( const auto r = folder_.add( *made ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    if( const auto r = folder_.set_trusted( made->fingerprint(), true ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    const std::string fingerprint = made->fingerprint().text();
    const std::string beside = std::format( "{}/revoke-{}.asc", folder_.path(), fingerprint );
    const auto kept = write_private_file( beside, true, [&]( Sink &out ) -> PgpResult<void> {
        ArmorSink armor( out, ArmorKind::PublicKey );
        if( auto r = write_revocation( armor, *revocation ); !r.has_value() ) {
            return r;
        }
        return armor.finish();
    } );
    if( !kept.has_value() ) {
        return fail( beside, kept.error() );
    }
    status_( "KEY_CREATED {} {}", options_.sign_only ? 'P' : 'B', fingerprint );
    tell( "made this key:" );
    show( *folder_.load( made->fingerprint() ).value(), "" );
    if( !options_.quiet ) {
        std::fprintf( stderr,
                      "\nTo give it away:   sqgpg export -a %s\n"
                      "To keep a copy:    sqgpg export-secret-keys -a %s\n"
                      "Should it get out: sqgpg import %s\n"
                      "                   and send the key out again\n",
                      short_name( *made ).c_str(), short_name( *made ).c_str(), beside.c_str() );
    }
    return good;
}

int Sqgpg::list( bool secret )
{
    std::size_t count = 0;
    const auto show_one = [&]( const Certificate &c ) {
        if( !secret || c.has_secret() ) {
            std::fputs( count++ == 0 ? "" : "\n", stdout );
            show( c, "" );
        }
    };
    if( options_.operands.empty() ) {
        const auto r = folder_.each( [&]( Certificate &&c ) -> PgpResult<bool> {
            show_one( c );
            return true;
        } );
        if( !r.has_value() ) {
            return fail( folder_.path(), r.error() );
        }
        if( count == 0 ) {
            tell( secret ? "no key of your own here yet: sqgpg new \"Name <mail>\""
                         : "no keys here yet: sqgpg new \"Name <mail>\", or sqgpg import FILE" );
        }
        return good;
    }
    int result = good;
    for( const std::string &who : options_.operands ) {
        const std::size_t before = count;
        const auto found = folder_.find( who );
        if( !found.has_value() ) {
            return fail( folder_.path(), found.error() );
        }
        for( const Certificate &c : *found ) {
            show_one( c );
        }
        if( count == before ) {
            result = fail( std::format( "no key here is \"{}\"", shown( who ) ) );
        }
    }
    return result;
}

int Sqgpg::import_keys()
{
    if( options_.operands.empty() ) {
        options_.operands.emplace_back( "-" );
    }
    int result = good;
    for( const std::string &file : options_.operands ) {
        Input in;
        if( const auto r = in.open( file ); !r.has_value() ) {
            result = fail( file, r.error() );
            continue;
        }
        std::size_t found = 0;
        const auto notes =
            read_certificates( in, [&]( Certificate &&c ) -> PgpResult<bool> {
                ++found;
                const std::string name = title( c );
                const Standing s = c.standing( 0, now_ );
                const auto here = folder_.load( c.fingerprint() );
                if( s.kind == Standing::Kind::Unproven &&
                    ( !here.has_value() || !here->has_value() ) ) {
                    result = fail( std::format( "{}: left out, nothing its key signed is with it",
                                                c.fingerprint().text() ) );
                    return true;
                }
                const auto added = folder_.add( c );
                if( !added.has_value() ) {
                    return std::unexpected( added.error() );
                }
                status_( "IMPORT_OK {} {}",
                         *added == KeyFolder::Added::New    ? 1
                         : *added == KeyFolder::Added::More ? 4
                                                            : 0,
                         c.fingerprint().text() );
                tell( std::format( "{}{}: {}\n       {}{}",
                                   *added == KeyFolder::Added::New    ? "new"
                                   : *added == KeyFolder::Added::More ? "more about"
                                                                      : "nothing new about",
                                   c.has_secret() ? ", with its secret part" : "", name,
                                   c.fingerprint().text(),
                                   s.good() ? std::string() : ", " + how_it_stands( s ) ) );
                if( c.has_secret() && !folder_.trusted( c.fingerprint() ) ) {
                    tell( std::format( "if this key is yours: sqgpg trust {}",
                                       short_name( c ) ) );
                }
                return true;
            } );
        if( !notes.has_value() ) {
            status_( "NODATA 1" );
            result = fail( file, notes.error() );
            continue;
        }
        if( notes->skipped > 0 ) {
            result = fail( std::format( "{}: {} left out: {}", shown( file ), notes->skipped,
                                        why( notes->reason ) ) );
        }
        for( const Signature &s : notes->revocations ) {
            bool taken = false;
            for( Certificate &c : folder_.signers( s ) ) {
                const bool was = c.standing( 0, now_ ).kind == Standing::Kind::Revoked;
                c.signatures.push_back( s );
                if( was || c.standing( 0, now_ ).kind != Standing::Kind::Revoked ) {
                    taken = taken || was;
                    continue;
                }
                if( const auto r = folder_.replace( c ); !r.has_value() ) {
                    return fail( folder_.path(), r.error() );
                }
                taken = true;
                tell( std::format( "revoked: {}\n       {}", title( c ),
                                   c.fingerprint().text() ) );
            }
            if( !taken ) {
                result = fail( std::format( "{}: a revocation of a key that is not here",
                                            shown( file ) ) );
            }
        }
    }
    return result;
}

int Sqgpg::export_keys( bool secret )
{
    if( secret && options_.operands.empty() ) {
        return wrong( "whose? export-secret-keys takes a name" );
    }
    std::vector<Certificate> keys;
    for( const std::string &who : options_.operands ) {
        auto found = one( who, secret );
        if( !found.has_value() ) {
            return not_good;
        }
        keys.push_back( std::move( *found ) );
    }
    const std::string name = options_.output.empty() ? std::string( "-" ) : options_.output;
    Output out;
    if( !open( out, name, false, secret ) ) {
        return not_good;
    }
    std::optional<ArmorSink> armor;
    if( armored( name ) ) {
        armor.emplace( out, secret ? ArmorKind::PrivateKey : ArmorKind::PublicKey );
    }
    Sink &to = armor.has_value() ? static_cast<Sink &>( *armor ) : out;
    PgpResult<void> r;
    std::size_t count = keys.size();
    if( options_.operands.empty() ) {
        r = folder_.each( [&]( Certificate &&c ) -> PgpResult<bool> {
            ++count;
            if( auto w = write_certificate( to, c, false ); !w.has_value() ) {
                return std::unexpected( w.error() );
            }
            return true;
        } );
    }
    for( const Certificate &c : keys ) {
        if( r.has_value() ) {
            r = write_certificate( to, c, secret );
        }
        for( std::size_t i = 0; secret && i < c.keys(); ++i ) {
            if( c.key( i ).secret_state() == SecretState::Unlocked ) {
                say( "this key has no passphrase: whoever has this copy has the key" );
                break;
            }
        }
    }
    if( count == 0 ) {
        return fail( "there are no keys here to export" );
    }
    if( r.has_value() && armor.has_value() ) {
        r = armor->finish();
    }
    if( r.has_value() ) {
        r = out.finish();
    }
    return r.has_value() ? good : fail( name, r.error() );
}

int Sqgpg::trust( bool trusted )
{
    if( !operands( 1, 1 ) ) {
        return asked_wrongly;
    }
    const auto c = one( options_.operands.front(), false );
    if( !c.has_value() ) {
        return not_good;
    }
    if( trusted ) {
        show( *c, "" );
            if( !sure( "Is this fingerprint the one they gave you themselves?" ) ) {
            return fail( "not marked" );
        }
    }
    if( const auto r = folder_.set_trusted( c->fingerprint(), trusted ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    tell( trusted ? "trusted" : "no longer trusted" );
    return good;
}

std::optional<SecretNumbers> Sqgpg::primary_numbers( const Certificate &c )
{
    auto key = open_key( c, 0 );
    if( !key.has_value() ) {
        static_cast<void>( fail( title( c ), key.error() ) );
        return std::nullopt;
    }
    return std::move( key->numbers );
}

int Sqgpg::expire()
{
    if( options_.operands.size() == 1 && !options_.expires.empty() ) {
        options_.operands.push_back( options_.expires );
    }
    if( !operands( 2, 2 ) ) {
        return asked_wrongly;
    }
    const auto when = read_when( options_.operands[1], now_ );
    if( !when.has_value() ) {
        return wrong( "when it expires is 2y, 6m, 10d, 2030-01-31 or never" );
    }
    auto c = one( options_.operands.front(), true );
    if( !c.has_value() ) {
        return not_good;
    }
    const auto numbers = primary_numbers( *c );
    if( !numbers.has_value() ) {
        return not_good;
    }
    if( const auto r = set_expiry( *c, *numbers, last_.bytes(), now_, *when ); !r.has_value() ) {
        return fail( title( *c ), r.error() );
    }
    if( const auto r = folder_.replace( *c ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    tell( std::format( "{}; export it again for those who have it",
                       *when == 0 ? std::string( "does not expire" )
                                  : std::format( "expires {}", day( *when ) ) ) );
    return good;
}

int Sqgpg::change_passphrase()
{
    if( !operands( 1, 1 ) ) {
        return asked_wrongly;
    }
    auto c = one( options_.operands.front(), true );
    if( !c.has_value() ) {
        return not_good;
    }
    std::vector<std::pair<std::size_t, SecretNumbers>> opened;
    for( std::size_t i = 0; i < c->keys(); ++i ) {
        if( c->key( i ).secret.empty() || c->key( i ).secret_state() == SecretState::Elsewhere ) {
            continue;
        }
        auto key = open_key( *c, i );
        if( !key.has_value() ) {
            return fail( title( *c ), key.error() );
        }
        opened.emplace_back( i, std::move( key->numbers ) );
    }
    const auto to = new_passphrase( "The new passphrase" );
    if( !to.has_value() ) {
        return to.error().system == 1 ? not_good : fail( "not changed", to.error() );
    }
    for( const auto &[i, numbers] : opened ) {
        if( const auto r = lock( c->key( i ), numbers, to->bytes() ); !r.has_value() ) {
            return fail( "not changed", r.error() );
        }
    }
    if( const auto r = folder_.replace( *c ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    tell( "changed; copies made before still open with the old one" );
    return good;
}

int Sqgpg::revoke( bool now )
{
    if( !operands( 1, 1 ) ) {
        return asked_wrongly;
    }
    RevocationReason reason = RevocationReason::None;
    if( options_.reason == "stolen" ) {
        reason = RevocationReason::Stolen;
    } else if( options_.reason == "replaced" ) {
        reason = RevocationReason::Replaced;
    } else if( options_.reason == "retired" ) {
        reason = RevocationReason::Retired;
    } else if( !options_.reason.empty() ) {
        return wrong( "--reason is stolen, replaced or retired; --note is for words of your own" );
    }
    auto c = one( options_.operands.front(), true );
    if( !c.has_value() ) {
        return not_good;
    }
    if( now ) {
        show( *c, "" );
            if( !sure( "Revoke this key for good?" ) ) {
            return fail( "not revoked" );
        }
    }
    const auto numbers = primary_numbers( *c );
    if( !numbers.has_value() ) {
        return not_good;
    }
    auto word = make_revocation( *c, *numbers, now_, reason, options_.note );
    if( !word.has_value() ) {
        return fail( title( *c ), word.error() );
    }
    if( now ) {
        c->signatures.push_back( std::move( *word ) );
        if( const auto r = folder_.replace( *c ); !r.has_value() ) {
            return fail( folder_.path(), r.error() );
        }
        tell( "revoked; export it again for those who have it" );
        return good;
    }
    const std::string name = options_.output.empty() ? std::string( "-" ) : options_.output;
    Output out;
    if( !open( out, name, false, true ) ) {
        return not_good;
    }
    ArmorSink armor( out, ArmorKind::PublicKey );
    auto r = write_revocation( armor, *word );
    if( r.has_value() ) {
        r = armor.finish();
    }
    if( r.has_value() ) {
        r = out.finish();
    }
    if( !r.has_value() ) {
        return fail( name, r.error() );
    }
    tell( "whoever has this can revoke your key: keep it where the key is not" );
    return good;
}

int Sqgpg::remove( bool secret_only )
{
    if( !operands( 1, 1 ) ) {
        return asked_wrongly;
    }
    const auto c = one( options_.operands.front(), secret_only );
    if( !c.has_value() ) {
        return not_good;
    }
    if( !secret_only && c->has_secret() ) {
        return fail( "this key is your own: delete-secret-keys first" );
    }
    show( *c, "" );
    if( !sure( secret_only ? "Delete its secret part? What was encrypted to it can't be opened again."
                           : "Delete this key?" ) ) {
        return fail( "not deleted" );
    }
    if( const auto r = folder_.remove( c->fingerprint(), secret_only ); !r.has_value() ) {
        return fail( folder_.path(), r.error() );
    }
    tell( "deleted" );
    return good;
}

// --- signing and encrypting

std::optional<OpenKey> Sqgpg::signer()
{
    std::optional<Certificate> c;
    std::optional<std::size_t> which;
    if( !options_.signer.empty() ) {
        const bool exactly = options_.signer.ends_with( '!' ); // that key itself, as gpg has it
        const std::string_view who =
            std::string_view( options_.signer ).substr( 0, options_.signer.size() - ( exactly ? 1 : 0 ) );
        c = one( who, true );
        if( !c.has_value() ) {
            status_( "INV_SGNR 9 {}", Status::name( who ) );
            return std::nullopt;
        }
        for( std::size_t i = 0; exactly && i < c->keys(); ++i ) {
            const std::string own = c->key( i ).fingerprint.text();
            const std::string id = std::format( "{:016X}", c->key( i ).fingerprint.key_id() );
            const auto alike = [&who]( std::string_view with ) {
                return std::ranges::equal( who.starts_with( "0x" ) ? who.substr( 2 ) : who, with,
                                           []( char a, char b ) {
                                               return a == b || ( a >= 'a' && a - 'a' + 'A' == b );
                                           } );
            };
            const Standing s = c->standing( i, now_ );
            if( ( alike( own ) || alike( id ) ) && s.good() && s.use.sign ) {
                which = i;
            }
        }
        if( !exactly ) {
            which = c->signing_key( now_ );
        }
    } else {
        std::vector<Certificate> own = folder_.secret_keys( 0 );
        std::erase_if( own, [this]( const Certificate &k ) {
            return !k.signing_key( now_ ).has_value();
        } );
        if( own.empty() ) {
            static_cast<void>( fail( "you have no key to sign with: sqgpg new \"Name <mail>\"" ) );
            return std::nullopt;
        }
        if( own.size() > 1 ) {
            static_cast<void>( fail( "you have several keys; -u says which signs:" ) );
            for( const Certificate &k : own ) {
                std::fprintf( stderr, "  %s  %s\n", k.fingerprint().text().c_str(),
                              title( k ).c_str() );
            }
            return std::nullopt;
        }
        c = std::move( own.front() );
        which = c->signing_key( now_ );
    }
    if( !which.has_value() ) {
        const Standing s = c->standing( 0, now_ );
        static_cast<void>( fail( std::format( "{} can't sign: {}", title( *c ),
                                              s.good() ? "none of its keys is for that, or its "
                                                         "secret part is not here"
                                                       : how_it_stands( s ) ) ) );
        return std::nullopt;
    }
    auto key = open_key( *c, *which );
    if( !key.has_value() ) {
        if( key.error().system != 1 ) {
            static_cast<void>( fail( title( *c ), key.error() ) );
        }
        return std::nullopt;
    }
    return std::move( *key );
}

void Sqgpg::signed_by( char kind, const OpenKey &key, SignatureKind as )
{
    const auto how = Signing::begin( key.key, key.numbers );
    status_( "SIG_CREATED {} {} {} {:02x} {} {}", kind,
             static_cast<unsigned>( key.key.algorithm ),
             how.has_value() ? static_cast<unsigned>( how->hash_number() ) : 0U,
             static_cast<unsigned>( as ), now_, key.key.fingerprint.text() );
}

int Sqgpg::seal()
{
    if( !operands( 0, 1 ) ) {
        return asked_wrongly;
    }
    if( options_.encrypt && options_.recipients.empty() ) {
        return wrong( "who is it for? -r WHO, as often as there are people" );
    }
    if( !options_.encrypt && !options_.recipients.empty() ) {
        return wrong( "-r goes with encrypt" );
    }
    std::vector<Certificate> to;
    for( const std::string &who : options_.recipients ) {
        auto c = one( who, false );
        if( !c.has_value() ) {
            status_( "INV_RECP 0 {}", Status::name( who ) );
            return not_good;
        }
        if( c->encryption_keys( now_ ).empty() ) {
            const Standing s = c->standing( 0, now_ );
            status_( "INV_RECP {} {}", s.kind == Standing::Kind::Revoked ? 4 : 0,
                     Status::name( who ) );
            return fail( std::format( "nothing can be encrypted to {}: {}",
                                      title( *c ),
                                      s.good() ? "it has no key for that that can be used now"
                                               : how_it_stands( s ) ) );
        }
        if( !options_.always_trust && !folder_.trusted( c->fingerprint() ) ) {
            tell( std::format( "you have not marked this key as trusted: {}\n       {}",
                               title( *c ), c->fingerprint().text() ) );
        }
        to.push_back( std::move( *c ) );
    }
    std::optional<OpenKey> by;
    if( options_.sign ) {
        by = signer();
        if( !by.has_value() ) {
            return not_good;
        }
    }
    std::optional<Secret> password;
    if( options_.symmetric ) {
        auto typed = new_passphrase( "A password for the file" );
        if( !typed.has_value() || typed->empty() ) {
            return typed.has_value() || typed.error().system != 1
                       ? fail( "not encrypted: a password is needed" )
                       : not_good;
        }
        password = std::move( *typed );
    }

    Input in;
    if( const auto r = in.open( input_name() ); !r.has_value() ) {
        return fail( input_name(), r.error() );
    }
    const std::string name = output_name( options_.armor ? ".asc" : ".gpg" );
    Output out;
    if( !open( out, name, false, false ) ) {
        return not_good;
    }
    std::optional<ArmorSink> armor;
    if( armored( name ) ) {
        armor.emplace( out, ArmorKind::Message );
    }
    if( by.has_value() ) {
        status_( "BEGIN_SIGNING H8" );
    }
    if( !to.empty() || password.has_value() ) {
        status_( "BEGIN_ENCRYPTION 2 9" );
    }
    std::vector<const Certificate *> recipients;
    for( const Certificate &c : to ) {
        recipients.push_back( &c );
    }
    auto r = seal_message( in,
                           { .recipients = recipients,
                             .password = password.has_value() ? &*password : nullptr,
                             .signer = by.has_value() ? &*by : nullptr,
                             .now = now_ },
                           armor.has_value() ? static_cast<Sink &>( *armor ) : out );
    if( r.has_value() && armor.has_value() ) {
        r = armor->finish();
    }
    if( r.has_value() ) {
        r = out.finish();
    }
    if( !r.has_value() ) {
        return fail( input_name(), r.error() );
    }
    if( by.has_value() ) {
        signed_by( 'S', *by, SignatureKind::Binary );
    }
    if( !to.empty() || password.has_value() ) {
        status_( "END_ENCRYPTION" );
    }
    if( name != "-" ) {
        tell( std::format( "wrote {}", shown( name ) ) );
    }
    return good;
}

int Sqgpg::sign_apart( bool readable )
{
    if( !operands( 0, 1 ) ) {
        return asked_wrongly;
    }
    const auto by = signer();
    if( !by.has_value() ) {
        return not_good;
    }
    Input in;
    if( const auto r = in.open( input_name() ); !r.has_value() ) {
        return fail( input_name(), r.error() );
    }
    const std::string name = output_name( readable || options_.armor ? ".asc" : ".sig" );
    Output out;
    if( !open( out, name, false, false ) ) {
        return not_good;
    }
    status_( "BEGIN_SIGNING H8" );
    PgpResult<void> r;
    if( readable ) {
        r = sign_text( in, *by, now_, out );
    } else {
        const auto made = sign_beside( in, *by, now_ );
        if( !made.has_value() ) {
            r = std::unexpected( made.error() );
        } else if( armored( name ) ) {
            ArmorSink armor( out, ArmorKind::Signature );
            r = armor.write( *made );
            if( r.has_value() ) {
                r = armor.finish();
            }
        } else {
            r = out.write( *made );
        }
    }
    if( r.has_value() ) {
        r = out.finish();
    }
    if( !r.has_value() ) {
        return fail( input_name(), r.error() );
    }
    signed_by( readable ? 'C' : 'D', *by,
               readable ? SignatureKind::Text : SignatureKind::Binary );
    if( name != "-" ) {
        tell( std::format( "wrote {}", shown( name ) ) );
    }
    return good;
}

// --- checking and decrypting

void Sqgpg::report_status( const SignatureReport &r )
{
    using Verdict = SignatureReport::Verdict;
    const std::string id = std::format( "{:016X}", r.signer_id );
    const std::string name = Status::name( r.name );
    status_( "NEWSIG" );
    bool valid = true;
    switch( r.verdict ) {
        case Verdict::Good:
            status_( "GOODSIG {} {}", id, name );
            break;
        case Verdict::GoodKeyExpired:
            status_( "KEYEXPIRED {}", r.standing.since );
            status_( "EXPKEYSIG {} {}", id, name );
            break;
        case Verdict::KeyRevoked:
            status_( "REVKEYSIG {} {}", id, name );
            break;
        case Verdict::Expired:
            status_( "EXPSIG {} {}", id, name );
            break;
        case Verdict::Bad:
            status_( "BADSIG {} {}", id, name );
            valid = false;
            break;
        case Verdict::NoKey:
        case Verdict::KeyExpired:
        case Verdict::WrongTime:
        case Verdict::NotForSigning:
        case Verdict::KeyUnproven:
        case Verdict::NotDone:
            // gpg's word for "could not be checked": 9, its key is missing.
            status_( "ERRSIG {} {} {} {:02x} {} {} {}", id, static_cast<unsigned>( r.algorithm ),
                     r.hash_number, static_cast<unsigned>( r.kind ), r.created,
                     r.verdict == Verdict::NoKey ? 9 : 4,
                     r.signer.empty() ? std::string( "-" ) : r.signer.text() );
            if( r.verdict == Verdict::NoKey ) {
                status_( "NO_PUBKEY {}", id );
            }
            valid = false;
            break;
    }
    if( !valid ) {
        return;
    }
    const std::time_t created = r.created;
    std::tm parts{};
    ::gmtime_r( &created, &parts );
    status_( "VALIDSIG {} {:04}-{:02}-{:02} {} {} {} 0 {} {} {:02X} {}", r.signer.text(),
             parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, r.created, r.expires,
             r.signer.size == 32 ? 6 : 4, static_cast<unsigned>( r.algorithm ), r.hash_number,
             static_cast<unsigned>( r.kind ), r.primary.text() );
    status_( "TRUST_{} 0 pgp", folder_.trusted( r.primary ) ? "ULTIMATE" : "UNDEFINED" );
}

bool Sqgpg::report( std::span<const SignatureReport> reports )
{
    using Verdict = SignatureReport::Verdict;
    for( const SignatureReport &r : reports ) {
        report_status( r );
        const std::string name =
            r.name.empty() ? std::string( "a key with no name" ) : shown( r.name );
        const std::string made = day_and_time( r.created );
        std::string line;
        switch( r.verdict ) {
            case Verdict::Good:
                line = std::format( "GOOD signature by {}, made {}", name, made );
                break;
            case Verdict::GoodKeyExpired:
                line = std::format( "GOOD signature by {}, made {}; the key expired {}", name, made,
                                    day( r.standing.since ) );
                break;
            case Verdict::Bad:
                line = std::format( "BAD signature: it says {}, and it does not fit. The file or "
                                    "the signature was changed.",
                                    name );
                break;
            case Verdict::NoKey:
                line = std::format( "NOT CHECKED: signed {} by a key that is not here, {}", made,
                                    r.signer.empty() ? std::format( "{:016X}", r.signer_id )
                                                     : r.signer.text() );
                break;
            case Verdict::KeyRevoked:
                line = std::format( "NOT GOOD: the key of {} was revoked {}{}", name,
                                    day( r.standing.since ),
                                    r.standing.reason_text.empty()
                                        ? std::string()
                                        : ": " + shown( r.standing.reason_text ) );
                break;
            case Verdict::KeyExpired:
                line = std::format( "NOT GOOD: made {}, after the key of {} expired", made, name );
                break;
            case Verdict::Expired:
                line = std::format( "NOT GOOD: the signature by {} expired {}", name,
                                    day_and_time( r.expires ) );
                break;
            case Verdict::WrongTime:
                line = std::format( "NOT GOOD: the signature by {} says it was made {}, before its "
                                    "key or after now",
                                    name, made );
                break;
            case Verdict::NotForSigning:
                line = std::format( "NOT GOOD: made by a key of {} that is not for signing", name );
                break;
            case Verdict::KeyUnproven:
                line = std::format( "NOT GOOD: nothing proves the key that made it is one of {}'s",
                                    name );
                break;
            case Verdict::NotDone:
                line = std::format( "NOT CHECKED: {}", why( r.trouble ) );
                break;
        }
        say( line );
        if( r.good() ) {
            std::fprintf( stderr, "       key %s\n", r.primary.text().c_str() );
            if( !folder_.trusted( r.primary ) ) {
                std::fputs( "       You have not marked this key as trusted: check the\n"
                            "       fingerprint with them, then sqgpg trust it.\n",
                            stderr );
            }
        }
    }
    return all_good( reports );
}

int Sqgpg::verify()
{
    if( !operands( 0, 2 ) ) {
        return asked_wrongly;
    }
    std::string data = options_.operands.size() == 2 ? options_.operands[1] : std::string();
    const std::string from = input_name();
    if( data == "-" && from == "-" ) {
        return wrong( "the signature and the file can't both be standard input" );
    }
    Input in;
    if( const auto r = in.open( from ); !r.has_value() ) {
        return fail( from, r.error() );
    }
    if( data.empty() ) {
        // One file: a message that holds its own text, or a signature whose
        // file is beside it. Which, is the file's to say.
        std::optional<Output> nowhere( std::in_place );
        class Nothing final : public Sink
        {
            public:
                [[nodiscard]] PgpResult<void> write( Bytes ) override { return {}; }
        } nothing;
        const auto m = open_message( in, { .signer = finder(), .now = now_ }, nothing );
        if( m.has_value() ) {
            if( !m->is_signed ) {
                return fail( std::format( "{}: nobody signed it", shown( from ) ) );
            }
            const bool all = report( m->signatures );
            if( all ) {
                tell( "this is about the text inside the file; sqgpg decrypt shows it" );
            }
            return all ? good : not_good;
        }
        if( m.error().code != PgpErrorCode::WrongKind ) {
            status_( "NODATA 1" );
            return fail( from, m.error() );
        }
        for( const std::string_view ending : { ".asc", ".sig", ".sign" } ) {
            if( from.ends_with( ending ) &&
                exists( from.substr( 0, from.size() - ending.size() ) ) ) {
                data = from.substr( 0, from.size() - ending.size() );
            }
        }
        if( data.empty() ) {
            return wrong( "a signature of what? sqgpg verify SIGNATURE FILE" );
        }
        tell( std::format( "it is taken to be a signature of {}", shown( data ) ) );
    }
    Input signature;
    Input file;
    if( from != "-" ) {
        if( const auto r = signature.open( from ); !r.has_value() ) {
            return fail( from, r.error() );
        }
    }
    if( const auto r = file.open( data ); !r.has_value() ) {
        return fail( data, r.error() );
    }
    const auto reports = verify_beside( from == "-" ? in : signature, file, finder(), now_ );
    if( !reports.has_value() ) {
        status_( "NODATA 1" );
        if( reports.error().code == PgpErrorCode::WrongKind ) {
            return fail( std::format( "{}: it is not a signature of another file; alone, "
                                      "sqgpg verify {} checks the text it holds",
                                      shown( from ), shown( from ) ) );
        }
        return fail( from, reports.error() );
    }
    return report( *reports ) ? good : not_good;
}

int Sqgpg::decrypt()
{
    if( !operands( 0, 1 ) ) {
        return asked_wrongly;
    }
    const std::string from = input_name();
    Input in;
    if( const auto r = in.open( from ); !r.has_value() ) {
        return fail( from, r.error() );
    }
    const std::string name = options_.output.empty() ? std::string( "-" ) : options_.output;
    Output out;
    if( !open( out, name, true, false ) ) {
        return not_good;
    }
    bool cancelled = false;
    const auto secret = [&]( std::uint64_t id ) -> PgpResult<std::vector<OpenKey>> {
        std::vector<OpenKey> opened;
        for( const Certificate &c : folder_.secret_keys( id ) ) {
            for( std::size_t i = 0; i < c.keys(); ++i ) {
                const Key &key = c.key( i );
                if( ( id != 0 && key.fingerprint.key_id() != id ) || !key.can_encrypt() ||
                    key.secret.empty() || key.secret_state() == SecretState::Elsewhere ) {
                    continue;
                }
                auto r = open_key( c, i );
                if( !r.has_value() ) {
                    cancelled = r.error().system == 1;
                    return std::unexpected( r.error() );
                }
                opened.push_back( std::move( *r ) );
            }
        }
        return opened;
    };
    const auto password = [&]() -> PgpResult<Secret> {
        auto r = passphrase( std::format( "Password for {}", from == "-" ? "it" : shown( from ) ) );
        cancelled = !r.has_value() && r.error().system == 1;
        return r;
    };
    const auto m = open_message(
        in, { .signer = finder(), .secret = secret, .password = password, .now = now_ }, out );
    if( !m.has_value() ) {
        status_( "DECRYPTION_FAILED" );
        return cancelled ? not_good : fail( from, m.error() );
    }
    if( m->encrypted ) {
        status_( "BEGIN_DECRYPTION" );
        for( const std::uint64_t id : m->recipients ) {
            status_( "ENC_TO {:016X} 0 0", id );
        }
        status_( "DECRYPTION_OKAY" );
        status_( "GOODMDC" );
        status_( "END_DECRYPTION" );
    }
    const bool all = !m->is_signed || report( m->signatures );
    if( std::ranges::any_of( m->signatures, []( const SignatureReport &r ) {
            return r.verdict == SignatureReport::Verdict::Bad;
        } ) ) {
        return fail( std::format( "{}: its text is not given out, as somebody changed it",
                                  shown( from ) ) );
    }
    if( const auto r = out.finish(); !r.has_value() ) {
        return fail( name, r.error() );
    }
    return all ? good : not_good;
}

int Sqgpg::run()
{
    switch( options_.command ) {
        case Command::None:
        case Command::Help:
        case Command::Version:
            break; // main's
        case Command::New:
            return make_new();
        case Command::Keys:
            return list( false );
        case Command::SecretKeys:
            return list( true );
        case Command::Import:
            return import_keys();
        case Command::Export:
            return export_keys( false );
        case Command::ExportSecret:
            return export_keys( true );
        case Command::Trust:
            return trust( true );
        case Command::Distrust:
            return trust( false );
        case Command::Expire:
            return expire();
        case Command::Passphrase:
            return change_passphrase();
        case Command::Revoke:
            return revoke( true );
        case Command::MakeRevocation:
            return revoke( false );
        case Command::DeleteKeys:
            return remove( false );
        case Command::DeleteSecret:
            return remove( true );
        case Command::Seal:
            return seal();
        case Command::DetachSign:
            return sign_apart( false );
        case Command::ClearSign:
            return sign_apart( true );
        case Command::Verify:
            return verify();
        case Command::Decrypt:
            return decrypt();
    }
    return asked_wrongly;
}

} // namespace

int main( int argc, char **argv )
{
    auto options = read_options( { argv + 1, static_cast<std::size_t>( argc > 0 ? argc - 1 : 0 ) } );
    if( !options.has_value() ) {
        say( shown( options.error() ) );
        std::fputs( "       sqgpg help lists what it does\n", stderr );
        return asked_wrongly;
    }
    if( options->command == Command::Version ) {
        std::printf( "sqgpg %s\nOpenPGP (RFC 4880, RFC 9580), from squared\n",
                     std::string( version ).c_str() );
        return good;
    }
    if( options->command == Command::Help || options->command == Command::None ) {
        const bool asked = options->command == Command::Help;
        std::fwrite( help.data(), 1, help.size(), asked ? stdout : stderr );
        return asked ? good : asked_wrongly;
    }
    const std::string home = options->home.empty() ? KeyFolder::usual_path() : options->home;
    auto folder = KeyFolder::open( home );
    if( !folder.has_value() ) {
        say( std::format( "{}: {}", shown( home ), why( folder.error() ) ) );
        return not_good;
    }
    return Sqgpg( std::move( *options ), std::move( *folder ) ).run();
}
