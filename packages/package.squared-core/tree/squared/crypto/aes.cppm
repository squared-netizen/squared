// sq.crypto's AES (FIPS 197) and the modes OpenPGP uses it in: CFB, OCB, EAX
// and GCM, and key wrap (RFC 3394).
//
// No table and no branch depends on the key or the data: the S-box is worked
// out in logic, eight planes of 64 bytes at a time, or by the processor's
// own instructions where it has them (docs/developer/crypto.md).

export module sq.crypto:aes;

import :bytes;
import std;

export namespace sq::crypto
{

/** @brief AES's block, in bytes. */
inline constexpr std::size_t aes_block = 16;
/** @brief The size of the check OCB, EAX and GCM add. */
inline constexpr std::size_t aes_tag = 16;

/** @brief A block of AES. */
using Block = std::array<std::uint8_t, aes_block>;

/** @brief An AES key, made ready: 16, 24 or 32 bytes. Wiped when it goes. */
class Aes final
{
    public:
        /** @brief A key of another size than 16, 24 or 32 is a mistake in the program. */
        explicit Aes( Bytes key ) noexcept;
        Aes( const Aes & ) noexcept = default;
        Aes &operator=( const Aes & ) noexcept = default;
        Aes( Aes && ) noexcept = default;
        Aes &operator=( Aes && ) noexcept = default;
        ~Aes() { wipe_object( keys_ ); }

        /** @brief Whole blocks, each encrypted by itself, in place. */
        void encrypt( MutableBytes blocks ) const noexcept;
        /** @brief Whole blocks, each decrypted by itself, in place. */
        void decrypt( MutableBytes blocks ) const noexcept;

    private:
        /// A round key a row, 11 to 15 of them.
        alignas( 16 ) std::array<Block, 15> keys_{};
        std::uint8_t rounds_{ 0 };
};

/** @brief Whether the processor's AES instructions are used (else the logic is). */
[[nodiscard]] bool aes_in_hardware() noexcept;
/** @brief Turns the instructions off, so a test reaches both. */
void use_aes_hardware( bool on ) noexcept;

/** @brief AES in cipher feedback mode with a full block, from a zero start, a piece at a time. */
class Cfb final
{
    public:
        explicit Cfb( Bytes key ) noexcept
            : aes_( key )
        {}
        /** @brief Starts from `start`, not from zero (a locked private key's). */
        Cfb( Bytes key, Bytes start ) noexcept;
        Cfb( const Cfb & ) = delete;
        Cfb &operator=( const Cfb & ) = delete;
        Cfb( Cfb && ) noexcept = default;
        Cfb &operator=( Cfb && ) noexcept = default;
        ~Cfb()
        {
            wipe( feed_ );
            wipe( mask_ );
        }

        void encrypt( MutableBytes bytes ) noexcept;
        void decrypt( MutableBytes bytes ) noexcept;

    private:
        Aes aes_;
        Block feed_{};
        Block mask_{};
        std::size_t used_{ aes_block };
};

/** @brief The authenticated modes. */
enum class AeadKind : std::uint8_t { Eax, Ocb, Gcm };

/** @brief How long the mode's nonce is. */
[[nodiscard]] constexpr std::size_t aead_nonce( AeadKind kind ) noexcept
{
    switch( kind ) {
        case AeadKind::Eax:
            return 16;
        case AeadKind::Ocb:
            return 15;
        case AeadKind::Gcm:
            return 12;
    }
    return 0;
}

/**
 * @brief One key in one authenticated mode. `data` is changed in place;
 * `extra` is checked but not hidden.
 */
class Aead final
{
    public:
        Aead( AeadKind kind, Bytes key ) noexcept;
        Aead( const Aead & ) = delete;
        Aead &operator=( const Aead & ) = delete;
        Aead( Aead && ) noexcept = default;
        Aead &operator=( Aead && ) noexcept = default;
        ~Aead() { wipe( sub_ ); }

        /** @brief Encrypts `data` and gives its check. A nonce is used once. */
        void seal( Bytes nonce, Bytes extra, MutableBytes data,
                   std::span<std::uint8_t, aes_tag> tag ) const noexcept;
        /**
         * @brief Decrypts `data` if `tag` is its check. If not, false, and
         * `data` is zeroed: nobody sees what was not checked.
         */
        [[nodiscard]] bool open( Bytes nonce, Bytes extra, MutableBytes data,
                                 Bytes tag ) const noexcept;

    private:
        void run( bool sealing, Bytes nonce, Bytes extra, MutableBytes data,
                  Block &tag ) const noexcept;

        Aes aes_;
        /// OCB's L$ and EAX's B; GCM's H.
        Block sub_{};
        AeadKind kind_{ AeadKind::Ocb };
};

/** @brief `key` (a multiple of 8 bytes, 16 or more) wrapped under `with`: 8 bytes longer. */
[[nodiscard]] std::vector<std::uint8_t> wrap_key( Bytes with, Bytes key );
/** @brief What `wrap_key` wrapped, if `with` is the key it was wrapped under. */
[[nodiscard]] CryptoResult<Secret> unwrap_key( Bytes with, Bytes wrapped );

} // namespace sq::crypto
