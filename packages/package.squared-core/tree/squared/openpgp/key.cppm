// sq.openpgp's keys: one key's public numbers, its fingerprint, and its
// secret part, locked or not. A person's key is a primary key and its
// subkeys together: sq.openpgp:certificate's.

export module sq.openpgp:key;

import :stream;
import sq.crypto;
import std;

export namespace sq::openpgp
{

/** @brief Public-key algorithms, by OpenPGP's numbers. */
enum class KeyAlgorithm : std::uint8_t {
    None = 0,
    Rsa = 1,
    RsaEncryptOnly = 2,
    RsaSignOnly = 3,
    ElGamal = 16,
    Dsa = 17,
    Ecdh = 18,
    Ecdsa = 19,
    EdDsa = 22, // Ed25519 as GnuPG has it
    X25519 = 25,
    X448 = 26,
    Ed25519 = 27,
    Ed448 = 28,
};

/** @brief The curves a key may be on. */
enum class KeyCurve : std::uint8_t {
    None,
    P256,
    P384,
    P521,
    BrainpoolP256,
    BrainpoolP384,
    BrainpoolP512,
    Secp256k1,
    Ed25519,
    Curve25519,
    /// One that is not done here (Ed448, X448, Brainpool's twisted ones).
    Other,
};

/** @brief A key's name for life: a hash of it. 20 bytes (version 4) or 32 (version 6). */
struct Fingerprint
{
        std::array<std::uint8_t, 32> store{};
        std::uint8_t size{ 0 };

        [[nodiscard]] Bytes bytes() const noexcept { return Bytes( store ).first( size ); }
        [[nodiscard]] bool empty() const noexcept { return size == 0; }
        /** @brief The short name: 8 of its bytes. Two keys can be made to share one. */
        [[nodiscard]] std::uint64_t key_id() const noexcept;
        /** @brief In capitals, as gpg prints it. */
        [[nodiscard]] std::string text() const;

        friend bool operator==( const Fingerprint &, const Fingerprint & ) noexcept = default;
};

/** @brief How a secret part is kept. */
enum class SecretState : std::uint8_t {
    /// There is none: a public key.
    None,
    /// The key says its secret is elsewhere (GnuPG's mark for a card, or for a primary left out).
    Elsewhere,
    Unlocked,
    Locked,
};

/** @brief A secret part's numbers, as OpenPGP packs them. Wiped when it goes. */
struct SecretNumbers
{
        Secret packed{};
        /** @brief The numbers one by one: RSA's d, p, q, u; a curve's one. */
        [[nodiscard]] std::array<Bytes, 4> each( KeyAlgorithm algorithm ) const noexcept;
};

/** @brief One key: a primary or a subkey. */
struct Key
{
        std::uint8_t version{ 4 };
        KeyAlgorithm algorithm{ KeyAlgorithm::None };
        KeyCurve curve{ KeyCurve::None };
        /// ECDH's: which hash and cipher its session keys are wrapped with.
        std::uint8_t kdf_hash{ 0 };
        std::uint8_t kdf_cipher{ 0 };
        bool subkey{ false };
        /// When it was made: seconds since 1970.
        std::uint32_t created{ 0 };
        Fingerprint fingerprint{};
        /// The public packet's body.
        std::vector<std::uint8_t> body{};
        /// Where its numbers are in `body`: RSA's n and e, DSA's p, q, g and y, a curve's point.
        struct Part
        {
                std::uint32_t at{ 0 };
                std::uint32_t size{ 0 };
        };
        std::array<Part, 4> parts{};
        /// The secret packet's body after the public one's; empty for a public key.
        Secret secret{};

        [[nodiscard]] Bytes number( std::size_t which ) const noexcept
        {
            return Bytes( body ).subspan( parts[which].at, parts[which].size );
        }
        [[nodiscard]] SecretState secret_state() const noexcept;
        /** @brief How long it is: RSA's and DSA's size, a curve's. */
        [[nodiscard]] std::size_t bits() const noexcept;
        /** @brief "ed25519", "rsa4096", "nistp256": gpg's words. */
        [[nodiscard]] std::string algorithm_name() const;
        /** @brief Whether the algorithm can sign, and encrypt, at all. */
        [[nodiscard]] bool can_sign() const noexcept;
        [[nodiscard]] bool can_encrypt() const noexcept;
        /** @brief Why this key can't be worked with here; None when it can. */
        [[nodiscard]] PgpError trouble() const noexcept;

        [[nodiscard]] Key copy() const;
        /** @brief Without its secret part. */
        [[nodiscard]] Key public_part() const;
};

/** @brief A key packet's body, read. `secret`: it is a secret key's packet. */
[[nodiscard]] PgpResult<Key> read_key( Bytes body, bool secret, bool subkey );

/** @brief The bytes a signature over the key takes in: its header, then its body. */
void hash_key( crypto::Hash &hash, const Key &key ) noexcept;

/** @brief The secret numbers, if `passphrase` opens them (or they are not locked). */
[[nodiscard]] PgpResult<SecretNumbers> unlock( const Key &key, Bytes passphrase );
/** @brief Puts the numbers back under another passphrase; an empty one leaves them open. */
[[nodiscard]] PgpResult<void> lock( Key &key, const SecretNumbers &numbers, Bytes passphrase );

/** @brief A new Ed25519 key to sign with, or Curve25519 to be written to; not locked yet. */
[[nodiscard]] PgpResult<Key> make_key( bool encryption, std::uint32_t created );

} // namespace sq::openpgp
