// sq.openpgp's own: the encryption of a message (RFC 9580, 5.1, 5.3 and
// 5.13), and a session key handed to each who may open it.

export module sq.openpgp:src.session;

import :key;
import :src.packet;
import :stream;
import sq.crypto;
import std;

export namespace sq::openpgp::detail
{

/** @brief A message's key: a cipher's number (0 when the packet leaves it to the message) and its bytes. */
struct SessionKey
{
        std::uint8_t cipher{ 0 };
        Secret key{};
};

/** @brief A session key as one recipient gets it. */
struct EncryptedKey
{
        std::uint8_t version{ 3 };
        /// Whose it is; 0 when it does not say.
        std::uint64_t key_id{ 0 };
        KeyAlgorithm algorithm{ KeyAlgorithm::None };
        std::vector<std::uint8_t> rest{};
};

[[nodiscard]] PgpResult<EncryptedKey> read_encrypted_key( Bytes body );
/** @brief The session key, if `key` is whose it is. */
[[nodiscard]] PgpResult<SessionKey> open_session( const EncryptedKey &from, const Key &key,
                                                  const SecretNumbers &numbers );
/** @brief The packet's body that gives `session` to `key`; `v2` in RFC 9580's form. */
[[nodiscard]] PgpResult<std::vector<std::uint8_t>> give_session( const SessionKey &session,
                                                                 const Key &key, bool v2 );

/** @brief The session key a password's packet holds. WrongPassphrase when it can tell. */
[[nodiscard]] PgpResult<SessionKey> open_password_session( Bytes body, Bytes password );
[[nodiscard]] PgpResult<std::vector<std::uint8_t>> give_password_session( const SessionKey &session,
                                                                          Bytes password );

/**
 * @brief An encrypted packet's text. Its end is an error, Altered, when the
 * data is not what was encrypted; so is any place in it that shows that.
 */
[[nodiscard]] PgpResult<std::unique_ptr<Source>> open_protected( PacketReader &packet,
                                                                 const SessionKey &session );

/** @brief Text encrypted as it comes, one packet. `finish` writes its check. */
class ProtectedSink : public Sink
{
    public:
        [[nodiscard]] virtual PgpResult<void> finish() = 0;
};
[[nodiscard]] PgpResult<std::unique_ptr<ProtectedSink>>
protect( Sink &out, const SessionKey &session, bool v2 );

} // namespace sq::openpgp::detail
