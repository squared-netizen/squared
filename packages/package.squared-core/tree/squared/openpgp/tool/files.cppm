// Where sqgpg's output goes. A file comes into being whole or not at all; a
// decrypted text is held until it is known nobody changed the message.

export module sqgpg.files;

import sq.openpgp;
import std;

export namespace sqgpg
{

using sq::openpgp::Bytes;
using sq::openpgp::PgpResult;
using sq::openpgp::Sink;
using sq::openpgp::Source;

/** @brief A file to read, or standard input ("-", or no name). */
class Input final : public Source
{
    public:
        Input() noexcept = default;
        ~Input() override;
        [[nodiscard]] PgpResult<void> open( const std::string &name );
        [[nodiscard]] PgpResult<std::size_t> read( sq::openpgp::MutableBytes out ) override;

    private:
        int descriptor_{ -1 };
};

/** @brief Whether standard output is a terminal. */
[[nodiscard]] bool to_terminal( const std::string &name ) noexcept;
/** @brief Whether something has this name. */
[[nodiscard]] bool exists( const std::string &name ) noexcept;

/**
 * @brief The output: a file, or standard output ("-"). Nothing has its name
 * until `finish`; without it, what was written is gone.
 *
 * `held`: nothing reaches standard output, or a pipe, before `finish` either.
 * It waits in memory, and past a few megabytes in a file that has no name, in
 * `scratch_folder`.
 */
class Output final : public Sink
{
    public:
        struct With
        {
                bool replace{ false };
                bool held{ false };
                /// Its owner alone can read it.
                bool secret{ false };
                std::string scratch_folder{};
        };
        Output() noexcept = default;
        ~Output() override;
        [[nodiscard]] PgpResult<void> open( const std::string &name, With with );
        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override;
        [[nodiscard]] PgpResult<void> finish();

    private:
        [[nodiscard]] PgpResult<void> spill();

        std::string name_{};
        std::string beside_{};
        With with_{};
        std::vector<std::uint8_t> memory_{};
        int descriptor_{ -1 }; // where it ends up, or the file beside it
        int scratch_{ -1 };
        bool terminal_{ false };
};

} // namespace sqgpg
