// sq.openpgp's key folder: the keys a person has, a standard OpenPGP file
// each, so any other program can read them and nothing need be running.
//
//   keys/<fingerprint>.pgp     each key, its public part
//   secret/<fingerprint>.pgp   those whose secret part is here too
//   trusted                    the fingerprints the person vouched for
//
// Nobody but the person can open any of it (0700, 0600).

export module sq.openpgp:folder;

import :certificate;
import :key;
import :signature;
import :stream;
import sq.function;
import std;

export namespace sq::openpgp
{

/** @brief A folder of keys. It holds a path: every call reads what is there now. */
class KeyFolder final
{
    public:
        /** @brief What `add` did. */
        enum class Added : std::uint8_t { New, More, Nothing };

        /** @brief The folder at `path`, made if it is not there. */
        [[nodiscard]] static PgpResult<KeyFolder> open( std::string path );
        /** @brief $SQGPG_HOME, else $XDG_DATA_HOME/sqgpg, else ~/.local/share/sqgpg. */
        [[nodiscard]] static std::string usual_path();

        [[nodiscard]] const std::string &path() const noexcept { return path_; }

        /** @brief Every key, one in memory at a time, in the order of their fingerprints. */
        [[nodiscard]] PgpResult<void>
        each( FunctionRef<PgpResult<bool>( Certificate && )> visit ) const;
        /** @brief The key with this fingerprint, with its secret part if that is here. */
        [[nodiscard]] PgpResult<std::optional<Certificate>> load( const Fingerprint &name ) const;
        /**
         * @brief The keys `text` could mean: a fingerprint or the 16 digits
         * it is called by for short (a subkey's too), a mail address, or part of a name.
         */
        [[nodiscard]] PgpResult<std::vector<Certificate>> find( std::string_view text ) const;
        /** @brief The keys a signature's names fit. */
        [[nodiscard]] std::vector<Certificate> signers( const Signature &signature ) const;
        /** @brief The keys with a secret part and this short name, of the primary or a subkey (0: all). */
        [[nodiscard]] std::vector<Certificate> secret_keys( std::uint64_t key_id ) const;

        /** @brief Adds a key, or what of it is new. */
        [[nodiscard]] PgpResult<Added> add( const Certificate &certificate ) const;
        /** @brief Writes the key as it is, over what was there (a new passphrase). */
        [[nodiscard]] PgpResult<void> replace( const Certificate &certificate ) const;
        /** @brief Removes the secret part, or all of it. */
        [[nodiscard]] PgpResult<void> remove( const Fingerprint &name, bool secret_only ) const;

        [[nodiscard]] bool trusted( const Fingerprint &name ) const;
        [[nodiscard]] PgpResult<void> set_trusted( const Fingerprint &name, bool trusted ) const;

    private:
        explicit KeyFolder( std::string path ) noexcept
            : path_( std::move( path ) )
        {}

        std::string path_;
};

/**
 * @brief Writes a file whole or not at all: beside it first, flushed, then
 * renamed over it. Only its owner can open it. `replace` false: File, with
 * EEXIST, when it is already there.
 */
[[nodiscard]] PgpResult<void> write_private_file( const std::string &path, bool replace,
                                                  FunctionRef<PgpResult<void>( Sink & )> write );

} // namespace sq::openpgp
