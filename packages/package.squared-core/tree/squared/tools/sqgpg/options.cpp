module sqgpg.options;

import std;

namespace sqgpg
{

namespace
{

/** @brief One word for a command. */
struct CommandWord
{
        std::string_view word{};
        Command command{ Command::None };
        char letter{ 0 };
};

constexpr auto command_words = std::to_array<CommandWord>( {
    { "help", Command::Help, 'h' },
    { "version", Command::Version },
    { "new", Command::New },
    { "generate-key", Command::New },
    { "gen-key", Command::New },
    { "full-generate-key", Command::New },
    { "quick-generate-key", Command::New },
    { "quick-gen-key", Command::New },
    { "keys", Command::Keys },
    { "list-keys", Command::Keys, 'k' },
    { "list-public-keys", Command::Keys },
    { "fingerprint", Command::Keys },
    { "secret-keys", Command::SecretKeys },
    { "list-secret-keys", Command::SecretKeys, 'K' },
    { "import", Command::Import },
    { "export", Command::Export },
    { "export-secret-keys", Command::ExportSecret },
    { "trust", Command::Trust },
    { "distrust", Command::Distrust },
    { "expire", Command::Expire },
    { "quick-set-expire", Command::Expire },
    { "passwd", Command::Passphrase },
    { "change-passphrase", Command::Passphrase },
    { "revoke", Command::Revoke },
    { "gen-revoke", Command::MakeRevocation },
    { "generate-revocation", Command::MakeRevocation },
    { "delete-keys", Command::DeleteKeys },
    { "delete-key", Command::DeleteKeys },
    { "delete-secret-keys", Command::DeleteSecret },
    { "delete-secret-key", Command::DeleteSecret },
    { "detach-sign", Command::DetachSign, 'b' },
    { "clear-sign", Command::ClearSign },
    { "clearsign", Command::ClearSign },
    { "verify", Command::Verify },
    { "decrypt", Command::Decrypt, 'd' },
    { "sign", Command::Seal, 's' },
    { "encrypt", Command::Seal, 'e' },
    { "symmetric", Command::Seal, 'c' },
} );

/** @brief One option: a switch, or one with a value. */
struct OptionWord
{
        std::string_view word{};
        char letter{ 0 };
        bool Options::*on{ nullptr };
        std::string Options::*text{ nullptr };
        std::vector<std::string> Options::*list{ nullptr };
        int Options::*number{ nullptr };
};

constexpr auto option_words = std::to_array<OptionWord>( {
    { .word = "armor", .letter = 'a', .on = &Options::armor },
    { .word = "armour", .on = &Options::armor },
    { .word = "no-armor", .on = &Options::no_armor },
    { .word = "no-armour", .on = &Options::no_armor },
    { .word = "batch", .on = &Options::batch },
    { .word = "no-tty", .on = &Options::batch },
    { .word = "yes", .on = &Options::yes },
    { .word = "quiet", .letter = 'q', .on = &Options::quiet },
    { .word = "always-trust", .on = &Options::always_trust },
    { .word = "sign-only", .on = &Options::sign_only },
    { .word = "no-passphrase", .on = &Options::no_passphrase },
    { .word = "output", .letter = 'o', .text = &Options::output },
    { .word = "local-user", .letter = 'u', .text = &Options::signer },
    { .word = "homedir", .text = &Options::home },
    { .word = "expires", .text = &Options::expires },
    { .word = "reason", .text = &Options::reason },
    { .word = "note", .text = &Options::note },
    { .word = "passphrase-file", .text = &Options::passphrase_file },
    { .word = "recipient", .letter = 'r', .list = &Options::recipients },
    { .word = "passphrase-fd", .number = &Options::passphrase_fd },
    { .word = "status-fd", .number = &Options::status_fd },
} );

/** @brief gpg's options that say what sqgpg does anyway, with the values that do. */
struct GivenWord
{
        std::string_view word{};
        std::array<std::string_view, 5> values{}; // none: a switch
};
constexpr auto given_words = std::to_array<GivenWord>( {
    { "verbose", {} },
    { "keyid-format",
      { "long", "0xlong", "short", "0xshort", "none" } }, // always the whole fingerprint
    { "with-fingerprint", {} },
    { "pinentry-mode", { "loopback" } },
    { "trust-model", { "always" } },
    { "no-emit-version", {} },
    { "no-comments", {} },
    { "compress-algo", { "none" } },
} );

class Reader final
{
    public:
        explicit Reader( std::span<const char *const> arguments ) noexcept
            : left_( arguments )
        {}

        [[nodiscard]] std::expected<Options, std::string> read()
        {
            while( !left_.empty() ) {
                const std::string_view word = take();
                std::string wrong;
                if( only_operands_ || word == "-" || !word.starts_with( '-' ) ) {
                    wrong = operand( word );
                } else if( word == "--" ) {
                    only_operands_ = true;
                } else if( word.starts_with( "--" ) ) {
                    wrong = long_option( word.substr( 2 ) );
                } else {
                    wrong = letters( word.substr( 1 ) );
                }
                if( !wrong.empty() ) {
                    return std::unexpected( std::move( wrong ) );
                }
            }
            if( out_.armor && out_.no_armor ) {
                return std::unexpected( "--armor and --no-armor say opposite things" );
            }
            return std::move( out_ );
        }

    private:
        std::string_view take() noexcept
        {
            const std::string_view word( left_.front() );
            left_ = left_.subspan( 1 );
            return word;
        }

        std::string operand( std::string_view word )
        {
            if( out_.command == Command::None && !only_operands_ && word != "-" ) {
                const auto found = std::ranges::find( command_words, word, &CommandWord::word );
                return found != command_words.end()
                           ? command( *found )
                           : std::format( "\"{}\" is not one of its commands", word );
            }
            out_.operands.emplace_back( word );
            return {};
        }

        std::string command( const CommandWord &found )
        {
            if( found.command == Command::Seal ) {
                ( found.word == "sign"      ? out_.sign
                  : found.word == "encrypt" ? out_.encrypt
                                            : out_.symmetric ) = true;
                // -b -s is git's way to say -b.
                if( out_.command == Command::DetachSign || out_.command == Command::ClearSign ) {
                    return found.word == "sign" ? std::string() : two( found.word );
                }
            } else if( ( found.command == Command::DetachSign ||
                         found.command == Command::ClearSign ) &&
                       out_.command == Command::Seal && !out_.encrypt && !out_.symmetric ) {
                out_.command = found.command;
                return {};
            }
            if( out_.command != Command::None && out_.command != found.command ) {
                return two( found.word );
            }
            out_.command = found.command;
            return {};
        }

        static std::string two( std::string_view word )
        {
            return std::format( "{} does not go together with the command before it", word );
        }

        std::string set( const OptionWord &option, std::string_view value )
        {
            if( option.text != nullptr ) {
                out_.*option.text = value;
            } else if( option.list != nullptr ) {
                ( out_.*option.list ).emplace_back( value );
            } else {
                int number = 0;
                const auto r = std::from_chars( value.data(), value.data() + value.size(), number );
                if( r.ec != std::errc{} || r.ptr != value.data() + value.size() || number < 0 ) {
                    return std::format( "--{} takes a file descriptor's number, not \"{}\"",
                                        option.word, value );
                }
                out_.*option.number = number;
            }
            return {};
        }

        std::string long_option( std::string_view word )
        {
            const std::size_t equals = word.find( '=' );
            const std::string_view name = word.substr( 0, equals );
            const bool given = equals != std::string_view::npos;
            const std::string_view value = given ? word.substr( equals + 1 ) : std::string_view();

            if( const auto found = std::ranges::find( command_words, name, &CommandWord::word );
                found != command_words.end() ) {
                return given ? std::format( "--{} takes no value after a =", name )
                             : command( *found );
            }
            if( const auto found = std::ranges::find( option_words, name, &OptionWord::word );
                found != option_words.end() ) {
                if( found->on != nullptr ) {
                    out_.*found->on = true;
                    return given ? std::format( "--{} takes no value", name ) : std::string();
                }
                if( !given && left_.empty() ) {
                    return std::format( "--{} needs a value after it", name );
                }
                return set( *found, given ? value : take() );
            }
            if( const auto found = std::ranges::find( given_words, name, &GivenWord::word );
                found != given_words.end() ) {
                if( found->values[0].empty() ) {
                    return {};
                }
                if( !given && left_.empty() ) {
                    return std::format( "--{} needs a value after it", name );
                }
                const std::string_view said = given ? value : take();
                if( said.empty() || !std::ranges::contains( found->values, said ) ) {
                    return std::format( "--{} {} is not something sqgpg does", name, said );
                }
                out_.always_trust = out_.always_trust || name == "trust-model";
                return {};
            }
            if( name == "passphrase" ) {
                return "a passphrase on the command line can be read by every program that runs "
                       "beside this one; use --passphrase-file or --passphrase-fd";
            }
            return std::format( "--{} is not one of its options", name );
        }

        std::string letters( std::string_view word )
        {
            for( std::size_t i = 0; i < word.size(); ++i ) {
                const char letter = word[i];
                if( letter == 'v' ) {
                    continue;
                }
                if( const auto found =
                        std::ranges::find( command_words, letter, &CommandWord::letter );
                    letter != 0 && found != command_words.end() ) {
                    if( std::string wrong = command( *found ); !wrong.empty() ) {
                        return wrong;
                    }
                    continue;
                }
                const auto found = std::ranges::find( option_words, letter, &OptionWord::letter );
                if( found == option_words.end() ) {
                    return std::format( "-{} is not one of its options", letter );
                }
                if( found->on != nullptr ) {
                    out_.*found->on = true;
                    continue;
                }
                const std::string_view rest = word.substr( i + 1 );
                if( rest.empty() && left_.empty() ) {
                    return std::format( "-{} needs a value after it", letter );
                }
                return set( *found, rest.empty() ? take() : rest );
            }
            return {};
        }

        std::span<const char *const> left_;
        Options out_{};
        bool only_operands_{ false };
};

} // namespace

std::expected<Options, std::string> read_options( std::span<const char *const> arguments )
{
    return Reader( arguments ).read();
}

} // namespace sqgpg
