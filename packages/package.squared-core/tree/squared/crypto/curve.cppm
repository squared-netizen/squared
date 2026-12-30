// sq.crypto's elliptic curves with a prime number of points: NIST's P-256,
// P-384 and P-521, Brainpool's, and secp256k1; ECDSA (FIPS 186-5) and ECDH.
// Ed25519 and X25519 are sq.crypto:curve25519's.

export module sq.crypto:curve;

import :bytes;
import :hash;
import std;

export namespace sq::crypto
{

/** @brief The curves there are. */
enum class CurveKind : std::uint8_t {
    P256,
    P384,
    P521,
    BrainpoolP256,
    BrainpoolP384,
    BrainpoolP512,
    Secp256k1,
};

/** @brief How many bytes a coordinate, a private number and half a signature take. */
[[nodiscard]] constexpr std::size_t curve_size( CurveKind kind ) noexcept
{
    switch( kind ) {
        case CurveKind::P256:
        case CurveKind::BrainpoolP256:
        case CurveKind::Secp256k1:
            return 32;
        case CurveKind::P384:
        case CurveKind::BrainpoolP384:
            return 48;
        case CurveKind::BrainpoolP512:
            return 64;
        case CurveKind::P521:
            return 66;
    }
    return 0;
}

/** @brief A signature: r and s, `curve_size` bytes each. */
struct EcdsaSignature
{
        std::vector<std::uint8_t> r{};
        std::vector<std::uint8_t> s{};
};

/// Points are 0x04, x, y (SEC 1, uncompressed): 1 + 2 `curve_size` bytes.

/** @brief Whether `point` is on the curve and is not its zero. */
[[nodiscard]] bool curve_has( CurveKind kind, Bytes point );

/** @brief The public point of a private number, or BadKey when it is out of range. */
[[nodiscard]] CryptoResult<std::vector<std::uint8_t>> curve_public( CurveKind kind, Bytes secret );

/** @brief Whether (r, s) is `point`'s signature over `hashed`. */
[[nodiscard]] bool ecdsa_verify( CurveKind kind, Bytes point, Bytes hashed, Bytes r, Bytes s );

/** @brief A signature over a hash of `hash_kind`, its secret number drawn as RFC 6979 says. */
[[nodiscard]] CryptoResult<EcdsaSignature> ecdsa_sign( CurveKind kind, Bytes secret,
                                                       HashKind hash_kind, Bytes hashed );

/** @brief The x both sides reach: `secret` times the other's `point`. */
[[nodiscard]] CryptoResult<Secret> ecdh( CurveKind kind, Bytes secret, Bytes point );

/** @brief A private number for one use, from the system's generator. */
[[nodiscard]] CryptoResult<Secret> curve_secret( CurveKind kind );

} // namespace sq::crypto
