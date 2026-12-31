// sq.crypto's Ed25519 (RFC 8032) and X25519 (RFC 7748): Monocypher's, the
// copy squared carries with sqcart.

export module sq.crypto:curve25519;

import :bytes;
import std;

export namespace sq::crypto
{

/** @brief Whether `signature` is `key`'s over `message`. Encodings that are not the one form are refused. */
[[nodiscard]] bool ed25519_verify( Bytes key, Bytes message, Bytes signature ) noexcept;

/** @brief The public key of a private one (32 bytes, RFC 8032's seed). */
[[nodiscard]] std::array<std::uint8_t, 32> ed25519_public( Bytes secret ) noexcept;

/** @brief `secret`'s signature over `message`. */
[[nodiscard]] std::array<std::uint8_t, 64> ed25519_sign( Bytes secret, Bytes message ) noexcept;

/** @brief The public key of a private one (32 bytes, the lowest first, as RFC 7748 has it). */
[[nodiscard]] std::array<std::uint8_t, 32> x25519_public( Bytes secret ) noexcept;

/** @brief What both sides reach. BadInput when the other's key leads nowhere (all zero). */
[[nodiscard]] CryptoResult<Secret> x25519( Bytes secret, Bytes other );

} // namespace sq::crypto
