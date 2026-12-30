// sq.openpgp's own: what its files share about keys and signatures.

export module sq.openpgp:src.inside;

import :key;
import :stream;
import sq.crypto;
import std;

export namespace sq::openpgp::detail
{

/** @brief The curve as sq.crypto knows it; nothing for Ed25519 and Curve25519. */
[[nodiscard]] std::optional<crypto::CurveKind> crypto_curve( KeyCurve curve ) noexcept;
/** @brief A curve key's point as the curve wants it. */
[[nodiscard]] Bytes point_bytes( const Key &key ) noexcept;
/** @brief A curve key's secret number as the curve wants it, at its full size. */
[[nodiscard]] Secret curve_secret( const Key &key, const SecretNumbers &numbers );

} // namespace sq::openpgp::detail
