// sq.crypto's keys from other secrets: HKDF (RFC 5869) from a good one,
// Argon2id (RFC 9106, Monocypher's) from a passphrase.

export module sq.crypto:derive;

import :bytes;
import :hash;
import std;

export namespace sq::crypto
{

/** @brief HKDF: `out` filled from `secret`. */
void hkdf( HashKind kind, Bytes secret, Bytes salt, Bytes info, MutableBytes out ) noexcept;

/** @brief Argon2's costs: how many passes, lanes, and KiB of memory. */
struct Argon2Cost
{
        std::uint32_t passes{ 1 };
        std::uint32_t lanes{ 4 };
        std::uint32_t kibibytes{ std::uint32_t{ 1 } << 16U };
};

/**
 * @brief Argon2id: `out` filled from a passphrase. OutOfMemory, before any
 * is taken, when the machine has not got what it costs.
 */
[[nodiscard]] CryptoResult<void> argon2id( Bytes passphrase, Bytes salt, Argon2Cost cost,
                                           MutableBytes out );

} // namespace sq::crypto
