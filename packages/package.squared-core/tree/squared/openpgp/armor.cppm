// sq.openpgp's armor: OpenPGP data as text to paste (RFC 9580, section 6).

export module sq.openpgp:armor;

import :stream;
import std;

export namespace sq::openpgp
{

/** @brief What a block of armor says it holds. */
enum class ArmorKind : std::uint8_t {
    /// Not armor: binary OpenPGP data.
    None,
    Message,
    PublicKey,
    PrivateKey,
    Signature,
    /// A text signed as it stands, readable; its signature follows it.
    SignedText,
};

/**
 * @brief OpenPGP data from a file that may be armored or not. What it holds
 * is known once it is made ready (`start`); then it reads as binary.
 *
 * Text before the first block is skipped, as mail has it. The checksum armor
 * may carry is not looked at: RFC 9580 forbids going by it, and what it
 * would catch the signature or the message's own check does.
 */
class ArmorSource final : public Source
{
    public:
        explicit ArmorSource( Source &under )
            : under_( under )
            , held_( stream_buffer )
        {}

        /** @brief Finds the data. NotOpenPgp when there is none. */
        [[nodiscard]] PgpResult<ArmorKind> start();
        /** @brief The block after this one, if the text has another (keys pasted one after another). */
        [[nodiscard]] PgpResult<ArmorKind> next_block();
        [[nodiscard]] ArmorKind kind() const noexcept { return kind_; }

        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override;

        /**
         * @brief The text of a SignedText block, its dashes undone, each line
         * without what follows its last visible character, "\r\n" between
         * lines: the bytes its signature is over. Then the signature reads
         * as binary.
         */
        [[nodiscard]] PgpResult<std::vector<std::uint8_t>> signed_text();

    private:
        [[nodiscard]] PgpResult<int> peek();
        [[nodiscard]] PgpResult<int> get();
        [[nodiscard]] PgpResult<bool> line( std::string &out, std::size_t limit );
        [[nodiscard]] PgpResult<ArmorKind> find_block();
        [[nodiscard]] PgpResult<void> skip_headers();

        Source &under_;
        std::vector<std::uint8_t> held_;
        std::size_t at_{ 0 };
        std::size_t end_{ 0 };
        std::uint64_t taken_{ 0 };
        std::string name_{};
        std::uint32_t bits_{ 0 };
        std::uint8_t bit_count_{ 0 };
        ArmorKind kind_{ ArmorKind::None };
        bool line_start_{ false };
        bool done_{ false };
};

/** @brief Binary data written as armor. `finish` writes its last line. */
class ArmorSink final : public Sink
{
    public:
        ArmorSink( Sink &under, ArmorKind kind ) noexcept
            : under_( under )
            , kind_( kind )
        {}

        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override;
        [[nodiscard]] PgpResult<void> finish();

    private:
        [[nodiscard]] PgpResult<void> begin();
        [[nodiscard]] PgpResult<void> line();

        Sink &under_;
        std::array<std::uint8_t, 48> held_{};
        std::uint32_t sum_{ 0xb704ce };
        std::uint8_t held_size_{ 0 };
        ArmorKind kind_;
        bool begun_{ false };
};

} // namespace sq::openpgp
