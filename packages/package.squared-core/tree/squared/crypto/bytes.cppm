// sq.crypto's bytes: what it reads and writes, memory that is wiped when it
// goes, comparing without telling where, and random bytes.
//
// Bytes are std::uint8_t here, not std::byte: this module does arithmetic
// on them.

export module sq.crypto:bytes;

export import sq.errors;
import std;

export namespace sq::crypto
{

/** @brief Bytes read. */
using Bytes = std::span<const std::uint8_t>;
/** @brief Bytes written. */
using MutableBytes = std::span<std::uint8_t>;

/** @brief Why a call here failed; `None` when it did not. */
enum class CryptoErrorCode : std::uint8_t {
    None,
    /// The key's numbers do not belong together, or are out of range.
    BadKey,
    /// The input cannot be what it is said to be (a wrong size, a point off the curve).
    BadInput,
    /// The check over the data failed: the wrong key, or the data was changed.
    BadTag,
    /// Not enough memory for what was asked (Argon2's).
    OutOfMemory,
    /// The system gave no random bytes: `system` holds errno.
    NoRandom,
    /// A signature did not check against its own key: a fault in the machine. Nothing was given out.
    Fault,
};

/** @brief Fixed text for `code`. */
[[nodiscard]] constexpr const char *describe( CryptoErrorCode code ) noexcept
{
    switch( code ) {
        case CryptoErrorCode::None:
            return "no error";
        case CryptoErrorCode::BadKey:
            return "the key's numbers do not belong together";
        case CryptoErrorCode::BadInput:
            return "the input is not what it is said to be";
        case CryptoErrorCode::BadTag:
            return "the wrong key, or the data was changed";
        case CryptoErrorCode::OutOfMemory:
            return "not enough memory";
        case CryptoErrorCode::NoRandom:
            return "the system gave no random bytes";
        case CryptoErrorCode::Fault:
            return "the signature made did not check";
    }
    return "unknown error";
}

/** @brief What went wrong: sq.errors' shape. */
using CryptoError = errors::Error<CryptoErrorCode>;

/** @brief A `T`, or the CryptoError that says why not. */
template<class T>
using CryptoResult = errors::Result<T, CryptoErrorCode>;

/** @brief Zeroes `bytes` in a way the compiler keeps, whatever is done with them after. */
void wipe( MutableBytes bytes ) noexcept;

/** @brief Zeroes an object made of plain bytes. */
template<class T>
    requires std::is_trivially_copyable_v<T>
void wipe_object( T &object ) noexcept
{
    wipe( MutableBytes( reinterpret_cast<std::uint8_t *>( &object ), sizeof( T ) ) );
}

/** @brief Whether two runs of bytes are the same, in a time that depends on their size alone. */
[[nodiscard]] bool same( Bytes a, Bytes b ) noexcept;

/** @brief Fills `out` from the system's generator (getrandom). */
[[nodiscard]] CryptoResult<void> random( MutableBytes out ) noexcept;

/**
 * @brief Bytes nobody else should read: a passphrase, a session key, a
 * private number. Wiped when it goes, moves or shrinks; moved, not copied,
 * so there is one of it. `copy()` when a second is meant.
 */
class Secret final
{
    public:
        Secret() noexcept = default;
        explicit Secret( std::size_t size )
            : bytes_( size )
        {}
        explicit Secret( Bytes bytes )
            : bytes_( bytes.begin(), bytes.end() )
        {}
        Secret( const Secret & ) = delete;
        Secret &operator=( const Secret & ) = delete;
        Secret( Secret &&other ) noexcept
            : bytes_( std::exchange( other.bytes_, {} ) )
        {}
        Secret &operator=( Secret &&other ) noexcept
        {
            if( this != &other ) {
                clear();
                bytes_ = std::exchange( other.bytes_, {} );
            }
            return *this;
        }
        ~Secret() { clear(); }

        [[nodiscard]] Secret copy() const { return Secret( Bytes( bytes_ ) ); }
        [[nodiscard]] std::size_t size() const noexcept { return bytes_.size(); }
        [[nodiscard]] bool empty() const noexcept { return bytes_.empty(); }
        [[nodiscard]] std::uint8_t *data() noexcept { return bytes_.data(); }
        [[nodiscard]] const std::uint8_t *data() const noexcept { return bytes_.data(); }
        [[nodiscard]] MutableBytes bytes() noexcept { return bytes_; }
        [[nodiscard]] Bytes bytes() const noexcept { return bytes_; }

        /** @brief Wiped and empty. */
        void clear() noexcept
        {
            wipe( bytes_ );
            bytes_.clear();
        }
        /** @brief The first `size` bytes alone; what is cut off is wiped. */
        void shrink( std::size_t size ) noexcept
        {
            if( size < bytes_.size() ) {
                wipe( MutableBytes( bytes_ ).subspan( size ) );
                bytes_.resize( size );
            }
        }
        /** @brief Bytes added at the end. A larger store is made and the old one wiped, not left. */
        void append( Bytes more )
        {
            if( bytes_.capacity() - bytes_.size() < more.size() ) {
                std::vector<std::uint8_t> larger;
                larger.reserve( std::max( bytes_.capacity() * 2, bytes_.size() + more.size() ) );
                larger.assign( bytes_.begin(), bytes_.end() );
                wipe( bytes_ );
                bytes_ = std::move( larger );
            }
            bytes_.insert( bytes_.end(), more.begin(), more.end() );
        }

    private:
        std::vector<std::uint8_t> bytes_{};
};

} // namespace sq::crypto
