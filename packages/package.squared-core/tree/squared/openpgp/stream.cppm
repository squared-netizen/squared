// sq.openpgp's streams: where bytes come from and go to. A message is a
// stack of sources, each asking the one under it for the next bytes, so a
// file of any size passes through a few buffers.

export module sq.openpgp:stream;

export import :error;
import sq.crypto;
import std;

export namespace sq::openpgp
{

using crypto::Bytes;
using crypto::MutableBytes;
using crypto::Secret; // NOLINT(misc-unused-using-decls): for its importers

/** @brief Bytes to read, in order, once. */
class Source
{
    public:
        Source() noexcept = default;
        Source( const Source & ) = delete;
        Source &operator=( const Source & ) = delete;
        Source( Source && ) = delete;
        Source &operator=( Source && ) = delete;
        virtual ~Source() = default;

        /** @brief Up to `out.size()` bytes; how many, 0 at the end alone. */
        [[nodiscard]] virtual PgpResult<std::size_t> read( MutableBytes out ) = 0;
};

/** @brief Somewhere bytes go, in order. */
class Sink
{
    public:
        Sink() noexcept = default;
        Sink( const Sink & ) = delete;
        Sink &operator=( const Sink & ) = delete;
        Sink( Sink && ) = delete;
        Sink &operator=( Sink && ) = delete;
        virtual ~Sink() = default;

        [[nodiscard]] virtual PgpResult<void> write( Bytes bytes ) = 0;
};

/** @brief Bytes already in memory, which outlive it. */
class MemorySource final : public Source
{
    public:
        explicit MemorySource( Bytes bytes ) noexcept
            : left_( bytes )
        {}
        explicit MemorySource( std::string_view text ) noexcept
            : left_( reinterpret_cast<const std::uint8_t *>( text.data() ), text.size() )
        {}
        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override;

    private:
        Bytes left_;
};

/** @brief An open file descriptor, which stays its owner's. */
class FileSource final : public Source
{
    public:
        explicit FileSource( int descriptor ) noexcept
            : descriptor_( descriptor )
        {}
        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override;

    private:
        int descriptor_;
};

/** @brief Bytes kept in memory. */
class MemorySink final : public Sink
{
    public:
        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override
        {
            kept.insert( kept.end(), bytes.begin(), bytes.end() );
            return {};
        }
        [[nodiscard]] std::string_view text() const noexcept
        {
            return { reinterpret_cast<const char *>( kept.data() ), kept.size() };
        }

        std::vector<std::uint8_t> kept{};
};

/** @brief An open file descriptor, which stays its owner's. */
class FileSink final : public Sink
{
    public:
        explicit FileSink( int descriptor ) noexcept
            : descriptor_( descriptor )
        {}
        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override;

    private:
        int descriptor_;
};

/** @brief A text's bytes. */
[[nodiscard]] inline Bytes as_bytes( std::string_view text ) noexcept
{
    return { reinterpret_cast<const std::uint8_t *>( text.data() ), text.size() };
}

/** @brief How much is read and written at a time. */
inline constexpr std::size_t stream_buffer = std::size_t{ 32 } << 10U;

/** @brief All of a source, up to `limit` bytes (TooLarge past it). */
[[nodiscard]] PgpResult<std::vector<std::uint8_t>> read_all( Source &source, std::size_t limit );

} // namespace sq::openpgp
