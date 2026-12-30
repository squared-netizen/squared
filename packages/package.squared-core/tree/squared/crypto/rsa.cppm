// sq.crypto's RSA (RFC 8017), PKCS #1 version 1.5: what OpenPGP uses.

export module sq.crypto:rsa;

import :bytes;
import :hash;
import std;

export namespace sq::crypto
{

/** @brief The longest RSA key taken, in bits. */
inline constexpr std::size_t max_rsa_bits = 8192;

/** @brief An RSA key everyone may have: its numbers as bytes, the highest first. */
struct RsaPublic
{
        Bytes n{};
        Bytes e{};
};

/** @brief An RSA key's secret numbers: d, its primes, and 1/p modulo q (OpenPGP's u). */
struct RsaPrivate
{
        Bytes d{};
        Bytes p{};
        Bytes q{};
        Bytes u{};
};

/** @brief How many bits `number` has. */
[[nodiscard]] std::size_t bit_size( Bytes number ) noexcept;

/** @brief Whether `signature` is this key's over a hash of `kind`. */
[[nodiscard]] bool rsa_verify( const RsaPublic &key, HashKind kind, Bytes hashed, Bytes signature );

/** @brief A signature over a hash, as long as n. Checked before it is given. */
[[nodiscard]] CryptoResult<std::vector<std::uint8_t>>
rsa_sign( const RsaPublic &key, const RsaPrivate &secret, HashKind kind, Bytes hashed );

/** @brief A short message (a session key) encrypted to the key: n's size less 11 at most. */
[[nodiscard]] CryptoResult<std::vector<std::uint8_t>> rsa_encrypt( const RsaPublic &key,
                                                                   Bytes message );

/** @brief What `rsa_encrypt` encrypted. BadTag, and no more, when it was not to this key. */
[[nodiscard]] CryptoResult<Secret> rsa_decrypt( const RsaPublic &key, const RsaPrivate &secret,
                                                Bytes encrypted );

/** @brief Whether the secret numbers are this public key's (p q = n, u p = 1 modulo q, e d fits). */
[[nodiscard]] bool rsa_matches( const RsaPublic &key, const RsaPrivate &secret );

} // namespace sq::crypto
