// sq.openpgp's own: a cipher's key from a passphrase (RFC 9580, 3.7).

export module sq.openpgp:src.s2k;

import :src.packet;
import :stream;
import sq.crypto;
import std;

export namespace sq::openpgp::detail
{

/** @brief How a passphrase is made a key: the ways OpenPGP has. */
struct S2k
{
        enum class Kind : std::uint8_t {
            Simple = 0,
            Salted = 1,
            Iterated = 3,
            Argon2 = 4,
            /// GnuPG's: there is no secret here at all.
            Elsewhere = 101,
        };
        Kind kind{ Kind::Iterated };
        std::uint8_t hash{ 8 }; // SHA-256
        std::uint8_t count{ 0xff };
        std::array<std::uint8_t, 16> salt{};
        crypto::Argon2Cost cost{};

        /** @brief Its bytes, as a packet has them. */
        void put( std::vector<std::uint8_t> &out ) const;
        /** @brief The key, `size` bytes. */
        [[nodiscard]] PgpResult<Secret> key( Bytes passphrase, std::size_t size ) const;
};

[[nodiscard]] PgpResult<S2k> read_s2k( Fields &in );
/** @brief gpg's own way at its highest cost, with a new salt. */
[[nodiscard]] PgpResult<S2k> new_s2k();

/** @brief The hash with this OpenPGP number. */
[[nodiscard]] std::optional<crypto::HashKind> hash_of( std::uint8_t number ) noexcept;
[[nodiscard]] std::uint8_t number_of( crypto::HashKind kind ) noexcept;
/** @brief The key size of an AES by its OpenPGP number (7, 8, 9); 0 for any other cipher. */
[[nodiscard]] constexpr std::size_t cipher_key( std::uint8_t number ) noexcept
{
    return number == 7 ? 16 : number == 8 ? 24 : number == 9 ? 32 : 0;
}
/** @brief The mode with this OpenPGP number (1 EAX, 2 OCB, 3 GCM). */
[[nodiscard]] std::optional<crypto::AeadKind> aead_of( std::uint8_t number ) noexcept;

} // namespace sq::openpgp::detail
