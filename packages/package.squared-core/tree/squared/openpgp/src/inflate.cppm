// sq.openpgp's own: DEFLATE undone (RFC 1951), and zlib's wrapping of it
// (RFC 1950). gpg compresses what it encrypts and signs. When something else
// in squared wants it, it moves to sq.data.

export module sq.openpgp:src.inflate;

import :src.packet;
import :stream;
import std;

export namespace sq::openpgp::detail
{

/** @brief Compressed bytes read as what they were. 34 KB, whatever the size. */
class InflateSource final : public Source
{
    public:
        InflateSource( Source &under, bool zlib )
            : in_( under )
            , window_( window_size )
            , zlib_( zlib )
        {}

        [[nodiscard]] PgpResult<std::size_t> read( MutableBytes out ) override;

    private:
        static constexpr std::size_t window_size = std::size_t{ 32 } << 10U;

        /** @brief A Huffman code: how many symbols have each length, and the symbols in order. */
        struct Code
        {
                std::array<std::uint16_t, 16> count{};
                std::array<std::uint16_t, 288> symbol{};

                /** @brief From each symbol's length. False when they are no code. */
                [[nodiscard]] bool make( std::span<const std::uint8_t> lengths ) noexcept;
        };
        enum class State : std::uint8_t { Start, Block, Stored, Coded, End };

        [[nodiscard]] PgpResult<std::uint32_t> bits( unsigned count );
        [[nodiscard]] PgpResult<unsigned> symbol( const Code &code );
        [[nodiscard]] PgpResult<void> begin_block();
        [[nodiscard]] PgpResult<void> read_codes();
        void put( std::uint8_t byte ) noexcept
        {
            window_[written_ % window_size] = byte;
            ++written_;
            sum_a_ = ( sum_a_ + byte ) % 65521;
            sum_b_ = ( sum_b_ + sum_a_ ) % 65521;
        }

        Buffered in_;
        std::vector<std::uint8_t> window_;
        std::uint64_t written_{ 0 };
        std::uint32_t held_{ 0 };
        std::uint32_t left_{ 0 }; // of a stored block, or of a run being copied
        std::uint32_t distance_{ 0 };
        std::uint32_t sum_a_{ 1 };
        std::uint32_t sum_b_{ 0 };
        Code letters_{};
        Code distances_{};
        std::uint8_t held_count_{ 0 };
        State state_{ State::Start };
        bool last_{ false };
        bool zlib_;
};

} // namespace sq::openpgp::detail
