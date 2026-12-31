// sqgpg's command line, in the words gpg has for things.
//
// Every command is taken with its dashes or without (`sqgpg --verify`,
// `sqgpg verify`), short options may be run together (`-bsau KEY`, which is
// how git asks), and what is not known is an error: an option that is
// quietly passed over is how somebody believes they asked for something.

export module sqgpg.options;

import std;

export namespace sqgpg
{

/** @brief What to do. */
enum class Command : std::uint8_t {
    None,
    Help,
    Version,
    New,
    Keys,
    SecretKeys,
    Import,
    Export,
    ExportSecret,
    Trust,
    Distrust,
    Expire,
    Passphrase,
    Revoke,
    MakeRevocation,
    DeleteKeys,
    DeleteSecret,
    /// Signing and encrypting go together (`-se`): `Options` says which.
    Seal,
    DetachSign,
    ClearSign,
    Verify,
    Decrypt,
};

/** @brief The command line, read. */
struct Options
{
        Command command{ Command::None };
        bool sign{ false };
        bool encrypt{ false };
        bool symmetric{ false };

        bool armor{ false };
        bool no_armor{ false };
        /// Ask nothing.
        bool batch{ false };
        /// Yes to what would be asked, and files may be written over.
        bool yes{ false };
        bool quiet{ false };
        bool always_trust{ false };
        bool sign_only{ false };
        bool no_passphrase{ false };
        std::string output{};
        std::string signer{};
        std::string home{};
        std::string expires{};
        std::string reason{};
        std::string note{};
        std::string passphrase_file{};
        int passphrase_fd{ -1 };
        int status_fd{ -1 };
        std::vector<std::string> recipients{};
        std::vector<std::string> operands{};
};

/** @brief The options, or what is wrong with them, to be shown as it is. */
[[nodiscard]] std::expected<Options, std::string>
read_options( std::span<const char *const> arguments );

} // namespace sqgpg
