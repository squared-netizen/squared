// sq.crypto's hashes: SHA-1 (FIPS 180-4, for what still needs it), SHA-2 and
// SHA-3 (FIPS 202), and HMAC over them.

export module sq.crypto:hash;

import :bytes;
import std;

export namespace sq::crypto
{

/** @brief The hashes there are. SHA-1 is broken for signing: a collision can be bought. */
enum class HashKind : std::uint8_t {
    Sha1,
    Sha224,
    Sha256,
    Sha384,
    Sha512,
    Sha3_256,
    Sha3_512,
};

/** @brief The largest hash's size, and the largest block HMAC pads to. */
inline constexpr std::size_t max_hash_size = 64;
inline constexpr std::size_t max_hash_block = 144;

/** @brief How many bytes the hash gives. */
[[nodiscard]] constexpr std::size_t hash_size( HashKind kind ) noexcept
{
    switch( kind ) {
        case HashKind::Sha1:
            return 20;
        case HashKind::Sha224:
            return 28;
        case HashKind::Sha256:
        case HashKind::Sha3_256:
            return 32;
        case HashKind::Sha384:
            return 48;
        case HashKind::Sha512:
        case HashKind::Sha3_512:
            return 64;
    }
    return 0;
}

/** @brief How many bytes the hash takes at a time. */
[[nodiscard]] constexpr std::size_t hash_block( HashKind kind ) noexcept
{
    switch( kind ) {
        case HashKind::Sha1:
        case HashKind::Sha224:
        case HashKind::Sha256:
            return 64;
        case HashKind::Sha384:
        case HashKind::Sha512:
            return 128;
        case HashKind::Sha3_256:
            return 136;
        case HashKind::Sha3_512:
            return 72;
    }
    return 0;
}

/** @brief A hash's bytes, as many as its kind gives. */
struct Digest
{
        std::array<std::uint8_t, max_hash_size> store{};
        std::size_t size{ 0 };

        [[nodiscard]] Bytes bytes() const noexcept { return Bytes( store ).first( size ); }
};

/**
 * @brief A hash, fed a piece at a time. No heap; copied as bytes, so what
 * has been hashed so far can go two ways.
 */
class Hash final
{
    public:
        explicit Hash( HashKind kind ) noexcept;

        [[nodiscard]] HashKind kind() const noexcept { return kind_; }

        void update( Bytes bytes ) noexcept;
        void update( std::string_view text ) noexcept
        {
            update( Bytes( reinterpret_cast<const std::uint8_t *>( text.data() ), text.size() ) );
        }
        void update( std::uint8_t byte ) noexcept { update( Bytes( &byte, 1 ) ); }
        /** @brief A number, its high byte first, in `size` bytes. */
        void update_number( std::uint64_t value, std::size_t size ) noexcept;

        /** @brief The hash of all of it. The Hash is spent. */
        [[nodiscard]] Digest finish() noexcept;

    private:
        void blocks( const std::uint8_t *data, std::size_t count ) noexcept;

        std::array<std::uint64_t, 25> state_{};
        std::array<std::uint8_t, max_hash_block> held_{};
        std::uint64_t total_{ 0 };
        std::uint8_t held_size_{ 0 };
        HashKind kind_{ HashKind::Sha256 };
};

/** @brief One hash of one run of bytes. */
[[nodiscard]] Digest hash( HashKind kind, Bytes bytes ) noexcept;

/** @brief HMAC (RFC 2104), fed a piece at a time. */
class Hmac final
{
    public:
        Hmac( HashKind kind, Bytes key ) noexcept;
        Hmac( const Hmac & ) noexcept = default;
        Hmac &operator=( const Hmac & ) noexcept = default;
        Hmac( Hmac && ) noexcept = default;
        Hmac &operator=( Hmac && ) noexcept = default;
        ~Hmac()
        {
            wipe_object( inner_ );
            wipe_object( outer_ );
        }

        void update( Bytes bytes ) noexcept { inner_.update( bytes ); }
        void update( std::uint8_t byte ) noexcept { inner_.update( byte ); }
        [[nodiscard]] Digest finish() noexcept;

    private:
        Hash inner_;
        Hash outer_;
};

} // namespace sq::crypto
