// sq.openpgp's signatures: one signature read, checked against a key, or
// made. Whether its key may sign, and when, is the certificate's to say.

export module sq.openpgp:signature;

import :key;
import :stream;
import sq.crypto;
import std;

export namespace sq::openpgp
{

/** @brief What a signature is over. */
enum class SignatureKind : std::uint8_t {
    Binary = 0x00,
    Text = 0x01,
    /// A key and a name belong together: said with no care, casually, or carefully (0x10 to 0x13).
    Name = 0x10,
    NamePersona = 0x11,
    NameCasual = 0x12,
    NamePositive = 0x13,
    Subkey = 0x18,
    /// By a signing subkey, that it is this primary key's.
    PrimaryBySubkey = 0x19,
    Key = 0x1f,
    KeyRevoked = 0x20,
    SubkeyRevoked = 0x28,
    NameRevoked = 0x30,
};

/** @brief What a key may be used for. */
struct KeyUse
{
        bool certify{ false };
        bool sign{ false };
        bool encrypt{ false };
        bool authenticate{ false };
        /// The signature said so; without it, whatever the algorithm can do.
        bool said{ false };
};

/** @brief Why a key was revoked. */
enum class RevocationReason : std::uint8_t {
    None = 0,
    Replaced = 1,
    Stolen = 2,
    Retired = 3,
    NameInvalid = 32,
};

/** @brief A signature, read. Only what is in its signed part is believed, but for who made it. */
struct Signature
{
        std::uint8_t version{ 4 };
        SignatureKind kind{ SignatureKind::Binary };
        KeyAlgorithm algorithm{ KeyAlgorithm::None };
        /// The hash by OpenPGP's number, known here or not.
        std::uint8_t hash_number{ 0 };
        std::array<std::uint8_t, 2> hash_start{};
        std::uint32_t created{ 0 };
        /// Seconds after `created`; 0 for never.
        std::uint32_t expires_after{ 0 };
        /// The key's own, seconds after the key was made; 0 for never.
        std::uint32_t key_expires_after{ 0 };
        std::uint64_t signer_id{ 0 };
        Fingerprint signer{};
        KeyUse use{};
        RevocationReason reason{ RevocationReason::None };
        std::string reason_text{};
        /// The signer can read: a SHA-1-checked message, RFC 9580's.
        bool reads_protected{ false };
        bool reads_v2{ false };
        bool primary_name{ false };
        /// It says something this must understand and does not, or it says no time.
        bool unclear{ false };
        /// Ciphers its key prefers, by number.
        std::vector<std::uint8_t> ciphers{};
        /// The signature inside it (a subkey's own word), a packet's body.
        std::vector<std::uint8_t> inner{};
        /// What is hashed after the data: the signature's own first part and its size.
        std::vector<std::uint8_t> trailer{};
        std::vector<std::uint8_t> salt{};
        /// Its numbers: two at most, or one run of bytes (Ed25519's of version 6).
        std::array<std::vector<std::uint8_t>, 2> numbers{};
        /// The packet's body, as it came.
        std::vector<std::uint8_t> body{};

        [[nodiscard]] std::optional<crypto::HashKind> hash_kind() const noexcept;
        /** @brief Whether `key` could be the one that made it: its names fit. */
        [[nodiscard]] bool names( const Key &key ) const noexcept;
};

[[nodiscard]] PgpResult<Signature> read_signature( Bytes body );

/** @brief A hash ready for what `signature` is over: its salt taken in. */
[[nodiscard]] std::optional<crypto::Hash> begin_hash( const Signature &signature ) noexcept;

/**
 * @brief Whether `key` made `signature` over what `hash` took in. The key's
 * and the hash's strength are looked at too: None when it did, WrongKind
 * for a signature that does not check, the reason when it can't count.
 */
[[nodiscard]] PgpError check( const Signature &signature, const Key &key, crypto::Hash hash );

/** @brief What a signature to be made says. */
struct SignatureWords
{
        SignatureKind kind{ SignatureKind::Binary };
        std::uint32_t created{ 0 };
        std::uint32_t expires_after{ 0 };
        std::uint32_t key_expires_after{ 0 };
        std::optional<KeyUse> use{};
        std::optional<RevocationReason> reason{};
        std::string_view reason_text{};
        /// It is about its own key: what the key reads and prefers is said too.
        bool about_itself{ false };
        bool primary_name{ false };
        Bytes inner{};
};

/** @brief A signature about to be made: its salt is chosen, the data is not hashed yet. */
class Signing final
{
    public:
        /** @brief By `key`, whose `numbers` outlive this. */
        [[nodiscard]] static PgpResult<Signing> begin( const Key &key,
                                                       const SecretNumbers &numbers );

        [[nodiscard]] crypto::Hash &hash() noexcept { return hash_; }
        [[nodiscard]] std::uint8_t hash_number() const noexcept;
        [[nodiscard]] Bytes salt() const noexcept { return salt_; }
        /** @brief The signature packet's body. */
        [[nodiscard]] PgpResult<std::vector<std::uint8_t>> finish( const SignatureWords &words );

    private:
        Signing( const Key &key, const SecretNumbers &numbers, crypto::HashKind kind ) noexcept
            : key_( &key )
            , numbers_( &numbers )
            , hash_( kind )
        {}

        const Key *key_;
        const SecretNumbers *numbers_;
        crypto::Hash hash_;
        std::vector<std::uint8_t> salt_{};
};

} // namespace sq::openpgp
