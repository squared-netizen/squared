// sq.openpgp's own: packets, the pieces OpenPGP data is made of (RFC 9580,
// section 4), read one after another and written.

export module sq.openpgp:src.packet;

import :stream;
import std;

export namespace sq::openpgp::detail
{

/** @brief The packets this knows. */
enum class Tag : std::uint8_t {
    None = 0,
    EncryptedKey = 1,
    Signature = 2,
    PasswordKey = 3,
    OnePass = 4,
    SecretKey = 5,
    PublicKey = 6,
    SecretSubkey = 7,
    Compressed = 8,
    Unprotected = 9,
    Marker = 10,
    Literal = 11,
    Trust = 12,
    UserId = 13,
    PublicSubkey = 14,
    UserAttribute = 17,
    Protected = 18,
    LibreProtected = 20,
    Padding = 21,
};

/** @brief A source with a buffer, so a header is read byte by byte cheaply. */
class Buffered final
{
    public:
        explicit Buffered( Source &under )
            : under_( under )
            , held_( stream_buffer )
        {}

        /** @brief The next byte, or -1 at the end. */
        [[nodiscard]] PgpResult<int> get();
        /** @brief The next byte, left where it is. */
        [[nodiscard]] PgpResult<int> peek();
        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out );
        [[nodiscard]] std::uint64_t taken() const noexcept { return taken_; }

    private:
        Source &under_;
        std::vector<std::uint8_t> held_;
        std::size_t at_{ 0 };
        std::size_t end_{ 0 };
        std::uint64_t taken_{ 0 };
};

/** @brief Packets one after another; as a Source, the body of the one it is at. */
class PacketReader final : public Source
{
    public:
        explicit PacketReader( Source &under )
            : in_( under )
        {}

        /** @brief Goes to the next packet (past what is left of this one). None at the end. */
        [[nodiscard]] PgpResult<Tag> next();
        [[nodiscard]] Tag tag() const noexcept { return tag_; }
        /** @brief Whether the packet's length runs to the end of the data (an old way). */
        [[nodiscard]] bool endless() const noexcept { return endless_; }

        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override;
        /** @brief The body, or what is left of it. */
        [[nodiscard]] PgpResult<std::vector<std::uint8_t>> body( std::size_t limit );

    private:
        [[nodiscard]] PgpResult<void> length( int first );

        Buffered in_;
        std::uint64_t left_{ 0 };
        Tag tag_{ Tag::None };
        bool more_parts_{ false };
        bool endless_{ false };
};

/** @brief A body already in memory, read field by field. A read past the end makes it `bad`. */
class Fields final
{
    public:
        explicit Fields( Bytes bytes ) noexcept
            : left_( bytes )
        {}

        [[nodiscard]] bool bad() const noexcept { return bad_; }
        [[nodiscard]] bool empty() const noexcept { return left_.empty(); }
        [[nodiscard]] std::size_t left() const noexcept { return left_.size(); }
        [[nodiscard]] Bytes rest() noexcept { return take( left_.size() ); }
        [[nodiscard]] Bytes take( std::size_t size ) noexcept
        {
            if( size > left_.size() ) {
                bad_ = true;
                left_ = {};
                return {};
            }
            const Bytes out = left_.first( size );
            left_ = left_.subspan( size );
            return out;
        }
        [[nodiscard]] std::uint32_t number( std::size_t size ) noexcept
        {
            std::uint32_t out = 0;
            for( const std::uint8_t b : take( size ) ) {
                out = ( out << 8U ) | b;
            }
            return out;
        }
        [[nodiscard]] std::uint8_t byte() noexcept
        {
            return static_cast<std::uint8_t>( number( 1 ) );
        }
        /** @brief A whole number: its size in bits (two bytes), then its bytes. */
        [[nodiscard]] Bytes integer() noexcept { return take( ( number( 2 ) + 7 ) / 8 ); }

    private:
        Bytes left_;
        bool bad_{ false };
};

/** @brief `value`'s low `size` bytes added, the highest first. */
void put_number( std::vector<std::uint8_t> &out, std::uint64_t value, std::size_t size );
void put_bytes( std::vector<std::uint8_t> &out, Bytes bytes );
/** @brief A whole number as OpenPGP has it, no zeroes before it. */
void put_integer( std::vector<std::uint8_t> &out, Bytes number );
void put_integer( Secret &out, Bytes number );

/** @brief A packet: its header and its body. */
[[nodiscard]] std::vector<std::uint8_t> packet( Tag tag, Bytes body );
[[nodiscard]] PgpResult<void> write_packet( Sink &out, Tag tag, Bytes body );

/** @brief One packet written as its bytes come, in parts, so its size need not be known. */
class PartsSink final : public Sink
{
    public:
        PartsSink( Sink &under, Tag tag )
            : under_( under )
            , tag_( tag )
        {
            held_.reserve( stream_buffer );
        }
        ~PartsSink() override { crypto::wipe( held_ ); }
        PartsSink( const PartsSink & ) = delete;
        PartsSink &operator=( const PartsSink & ) = delete;
        PartsSink( PartsSink && ) = delete;
        PartsSink &operator=( PartsSink && ) = delete;

        [[nodiscard]] PgpResult<void> write( Bytes bytes ) override;
        [[nodiscard]] PgpResult<void> finish();

    private:
        Sink &under_;
        std::vector<std::uint8_t> held_{};
        Tag tag_;
        bool begun_{ false };
};

} // namespace sq::openpgp::detail
