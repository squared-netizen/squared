// sq.openpgp's messages: files signed, encrypted, or both; opened and made.

export module sq.openpgp:message;

import :armor;
import :certificate;
import :key;
import :signature;
import :stream;
import sq.crypto;
import sq.function;
import std;

export namespace sq::openpgp
{

/** @brief What came of checking one signature. */
struct SignatureReport
{
        enum class Verdict : std::uint8_t {
            /// The key made it, over this data, while it could.
            Good,
            /// So, and the key's time has been over since.
            GoodKeyExpired,
            /// It is not this key's signature over this data.
            Bad,
            /// The key that made it is not here.
            NoKey,
            /// The key was revoked: nothing it signs counts, whenever it says it was made.
            KeyRevoked,
            /// Made after the key's time was over.
            KeyExpired,
            /// The signature's own time is over.
            Expired,
            /// It says it was made in the future, or before its key.
            WrongTime,
            /// The key is not one for signing.
            NotForSigning,
            /// No signature proves the key is what it says.
            KeyUnproven,
            /// A kind of signature, key or hash not done here, or not trusted: `trouble`.
            NotDone,
        };
        Verdict verdict{ Verdict::Bad };
        /// The key that made it, and the primary key it is part of.
        Fingerprint signer{};
        Fingerprint primary{};
        std::uint64_t signer_id{ 0 };
        std::string name{};
        std::uint32_t created{ 0 };
        std::uint32_t expires{ 0 };
        KeyAlgorithm algorithm{ KeyAlgorithm::None };
        std::uint8_t hash_number{ 0 };
        SignatureKind kind{ SignatureKind::Binary };
        /// How the key stands now.
        Standing standing{};
        PgpError trouble{};

        [[nodiscard]] bool good() const noexcept
        {
            return verdict == Verdict::Good || verdict == Verdict::GoodKeyExpired;
        }
};

/**
 * @brief Whether at least one signature is good and none is bad or suspect.
 * One that could not be checked (its key is not here, or it is of a kind not
 * done here) neither helps nor harms: some sign twice, in an old way and a new.
 */
[[nodiscard]] bool all_good( std::span<const SignatureReport> reports ) noexcept;

/** @brief Asked for the certificates a signature's names fit. Two keys may share a short name. */
using FindSigner = FunctionRef<std::vector<Certificate>( const Signature & )>;

/**
 * @brief Checks a signature kept beside what it signs. `signatures` must
 * hold signatures and nothing else: a message with a text of its own is
 * WrongKind, so nobody is told a good signature over a text they did not name.
 */
[[nodiscard]] PgpResult<std::vector<SignatureReport>>
verify_beside( Source &signatures, Source &data, FindSigner find, std::uint32_t now );

/** @brief A key with its secret numbers open. */
struct OpenKey
{
        Key key{};
        SecretNumbers numbers{};
};

/** @brief What opening a message may ask for. */
struct OpenWith
{
        FindSigner signer{};
        /// The secret keys with this short name (0: the message does not say whose it is).
        FunctionRef<PgpResult<std::vector<OpenKey>>( std::uint64_t )> secret{};
        /// The message's own password.
        FunctionRef<PgpResult<Secret>()> password{};
        std::uint32_t now{ 0 };
};

/** @brief What a message was. */
struct MessageReport
{
        bool encrypted{ false };
        bool is_signed{ false };
        /// It was opened with a password, not a key.
        bool by_password{ false };
        std::vector<SignatureReport> signatures{};
        /// Which key opened it.
        Fingerprint opened_by{};
        /// Short names of every key it was encrypted to.
        std::vector<std::uint64_t> recipients{};
};

/**
 * @brief Opens a message: decrypts it, checks what signed it, and writes its
 * text to `out`.
 *
 * What reaches `out` is not to be used until this has returned without an
 * error: a changed message is known only at its end. The name a message gives
 * its text is not passed on.
 */
[[nodiscard]] PgpResult<MessageReport> open_message( Source &in, const OpenWith &with, Sink &out );

/** @brief How a message is to be made. */
struct SealWith
{
        /// Everyone it is encrypted to: nobody and no password, and it is only signed.
        std::span<const Certificate *const> recipients{};
        const Secret *password{ nullptr };
        /// Who signs it; null for nobody.
        const OpenKey *signer{ nullptr };
        std::uint32_t now{ 0 };
};

/** @brief `in` as a message: signed, encrypted, or both. */
[[nodiscard]] PgpResult<void> seal_message( Source &in, const SealWith &with, Sink &out );

/** @brief A signature, as a packet, to keep beside `in`. */
[[nodiscard]] PgpResult<std::vector<std::uint8_t>> sign_beside( Source &in, const OpenKey &signer,
                                                                std::uint32_t now );
/** @brief A text that stays readable, with its signature after it. */
[[nodiscard]] PgpResult<void> sign_text( Source &in, const OpenKey &signer, std::uint32_t now,
                                         Sink &out );

} // namespace sq::openpgp
