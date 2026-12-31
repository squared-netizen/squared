// sq.openpgp's certificates: a person's key as it is passed round, a primary
// key with names, subkeys, and the primary's own signatures that say what
// each is for and until when. gpg calls the whole of it "a key".

export module sq.openpgp:certificate;

import :key;
import :signature;
import :stream;
import sq.crypto;
import sq.function;
import std;

export namespace sq::openpgp
{

/** @brief A name on a key: "Jesse <me@example.org>", by habit. */
struct UserName
{
        std::string text{};
        /// The primary key's own, its revocations among them; other people's are not kept.
        std::vector<Signature> signatures{};
};

/** @brief A subkey and the primary key's word that it is its own. */
struct Subkey
{
        Key key{};
        std::vector<Signature> signatures{};
};

/** @brief How a key stands at some moment. */
struct Standing
{
        enum class Kind : std::uint8_t {
            Good,
            /// Its secret may be out, or it was given up: `since`, `reason`.
            Revoked,
            /// Its time was over at `since`.
            Expired,
            /// It was not made yet.
            Early,
            /// No signature of the primary key says it is its own.
            Unproven,
            /// A kind of key this does not do, or one too short: `trouble`.
            NotDone,
        };
        Kind kind{ Kind::Unproven };
        std::uint32_t since{ 0 };
        /// When it will expire; 0 for never.
        std::uint32_t expires{ 0 };
        KeyUse use{};
        RevocationReason reason{ RevocationReason::None };
        std::string reason_text{};
        PgpError trouble{};

        [[nodiscard]] bool good() const noexcept { return kind == Kind::Good; }
};

/** @brief A primary key, its names and its subkeys. */
struct Certificate
{
        Key primary{};
        /// Over the key alone, and its revocations.
        std::vector<Signature> signatures{};
        std::vector<UserName> names{};
        std::vector<Subkey> subkeys{};

        [[nodiscard]] const Fingerprint &fingerprint() const noexcept
        {
            return primary.fingerprint;
        }
        /** @brief How many keys it has: the primary is 0, subkeys follow. */
        [[nodiscard]] std::size_t keys() const noexcept { return 1 + subkeys.size(); }
        [[nodiscard]] const Key &key( std::size_t which ) const noexcept
        {
            return which == 0 ? primary : subkeys[which - 1].key;
        }
        [[nodiscard]] Key &key( std::size_t which ) noexcept
        {
            return which == 0 ? primary : subkeys[which - 1].key;
        }
        /** @brief Whether any of its keys has a secret part here. */
        [[nodiscard]] bool has_secret() const noexcept;
        [[nodiscard]] Certificate copy() const;
        /** @brief Without any secret part. */
        [[nodiscard]] Certificate public_part() const;

        /** @brief How one of its keys stands at `now`, every signature that says so checked. */
        [[nodiscard]] Standing standing( std::size_t which, std::uint32_t now ) const;
        /** @brief The name to show: the one marked, or the newest, of those that hold at `now`; empty if none does. */
        [[nodiscard]] std::string_view name( std::uint32_t now ) const;
        /** @brief Whether a name holds at `now`: the key signed it and did not take it back. */
        [[nodiscard]] bool name_holds( std::size_t which, std::uint32_t now ) const;
        /** @brief Which of its keys a signature's names fit, if any. */
        [[nodiscard]] std::optional<std::size_t> find( const Signature &signature ) const noexcept;
        /** @brief The newest key that can sign at `now` and whose secret part is here. */
        [[nodiscard]] std::optional<std::size_t> signing_key( std::uint32_t now ) const;
        /** @brief Every key that can be written to at `now`. */
        [[nodiscard]] std::vector<std::size_t> encryption_keys( std::uint32_t now ) const;
        /** @brief The primary key's own word on how to write to it; null if it says nothing. */
        [[nodiscard]] const Signature *about( std::uint32_t now ) const;

    private:
        [[nodiscard]] Standing primary_standing( std::uint32_t now ) const;
};

/** @brief What reading a file of keys left out, for the person to be told. */
struct ReadNotes
{
        /// Keys of a kind this does not know, and the last one's reason.
        std::size_t skipped{ 0 };
        PgpError reason{};
        /// Revocations that came without their key, as gpg writes them. Not checked.
        std::vector<Signature> revocations{};
};

/**
 * @brief Every certificate in `in` (armored or not, one after another),
 * handed on one at a time, so a large key ring takes the memory of its
 * largest key. Kept: what the primary key signed itself. Other people's
 * signatures, pictures and the marks of other programs are passed over.
 * `each` answers false to stop.
 */
[[nodiscard]] PgpResult<ReadNotes>
read_certificates( Source &in, FunctionRef<PgpResult<bool>( Certificate && )> each );

/** @brief A certificate as packets; with its secret parts if `secret`. */
[[nodiscard]] PgpResult<void> write_certificate( Sink &out, const Certificate &certificate,
                                                 bool secret );

/** @brief What `more` has and `into` has not is added: signatures, names, subkeys, secrets. Whether anything was. */
bool merge( Certificate &into, const Certificate &more );

/** @brief What a new key is to be. */
struct NewKey
{
        std::string_view name{};
        std::uint32_t created{ 0 };
        /// Seconds until it expires; 0 for never.
        std::uint32_t expires_after{ 0 };
        /// Without the subkey others write to it with.
        bool sign_only{ false };
};

/** @brief A new certificate, its secret parts locked by `passphrase` (empty: not locked). */
[[nodiscard]] PgpResult<Certificate> make_certificate( const NewKey &wanted, Bytes passphrase );

/** @brief The primary key's word, not yet part of the certificate, that it is not to be used. */
[[nodiscard]] PgpResult<Signature> make_revocation( const Certificate &certificate,
                                                    const SecretNumbers &primary, std::uint32_t now,
                                                    RevocationReason reason,
                                                    std::string_view words );
/** @brief The same as packets, to be kept apart from its key. */
[[nodiscard]] PgpResult<void> write_revocation( Sink &out, const Signature &revocation );
/** @brief New signatures that say the key and its subkeys expire at `when` (0: never). */
[[nodiscard]] PgpResult<void> set_expiry( Certificate &certificate, const SecretNumbers &primary,
                                          Bytes passphrase, std::uint32_t now, std::uint32_t when );

} // namespace sq::openpgp
