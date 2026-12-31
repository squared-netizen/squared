// sq.crypto's own: whole numbers of a fixed size, and arithmetic modulo an
// odd number (Montgomery's), for RSA, DSA and the curves. Not exported to
// users.
//
// A number is a run of 64-bit limbs, the lowest first; its size is known, its
// value is not told: nothing here but `power_public` and `compare_public`
// branches or reads memory by a value.

export module sq.crypto:src.number;

import :bytes;
import std;

export namespace sq::crypto::detail
{

using Limb = std::uint64_t;
using Limbs = std::span<Limb>;
using ConstLimbs = std::span<const Limb>;

/** @brief The largest modulus: RSA's 8192 bits. */
inline constexpr std::size_t max_limbs = 128;

/** @brief How many limbs hold `size` bytes. */
[[nodiscard]] constexpr std::size_t limbs_for( std::size_t size ) noexcept
{
    return ( size + 7 ) / 8;
}

/** @brief Limbs for a while: on the heap (RSA's are large), wiped when they go. */
class Scratch final
{
    public:
        explicit Scratch( std::size_t count )
            : limbs_( count )
        {}
        Scratch( const Scratch & ) = delete;
        Scratch &operator=( const Scratch & ) = delete;
        Scratch( Scratch && ) noexcept = default;
        Scratch &operator=( Scratch && ) noexcept = default;
        ~Scratch()
        {
            wipe( MutableBytes( reinterpret_cast<std::uint8_t *>( limbs_.data() ),
                                limbs_.size() * sizeof( Limb ) ) );
        }
        [[nodiscard]] Limbs all() noexcept { return limbs_; }
        [[nodiscard]] ConstLimbs all() const noexcept { return limbs_; }

    private:
        std::vector<Limb> limbs_;
};

/** @brief A number from bytes, the highest first. False if it does not fit. */
[[nodiscard]] bool from_bytes( Limbs out, Bytes in ) noexcept;
/** @brief A number as bytes, the highest first, filling `out`. */
void to_bytes( MutableBytes out, ConstLimbs in ) noexcept;

/** @brief a + b; the carry out. */
Limb add( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept;
/** @brief a - b; the borrow out. */
Limb subtract( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept;
/** @brief a * b, as long as the two together. */
void multiply( Limbs out, ConstLimbs a, ConstLimbs b ) noexcept;
/** @brief `in` modulo `m` (any m but 0), by shifting and taking away. */
void modulo( Limbs out, ConstLimbs in, ConstLimbs m );
/** @brief All ones if the number is zero, else 0. */
[[nodiscard]] Limb zero_mask( ConstLimbs a ) noexcept;
/** @brief `out` = mask ? a : b. */
void select( Limbs out, Limb mask, ConstLimbs a, ConstLimbs b ) noexcept;
/** @brief All ones if a < b, else 0. */
[[nodiscard]] Limb less_mask( ConstLimbs a, ConstLimbs b ) noexcept;
/** @brief How many bits the number has. For what is public. */
[[nodiscard]] std::size_t bits_public( ConstLimbs a ) noexcept;

/**
 * @brief An odd modulus and what Montgomery's multiplication needs of it.
 * Values "inside" are times R (2^(64 n)); `in` and `out` cross over.
 */
class Modulus final
{
    public:
        /** @brief `m` odd and above 1, as many limbs as its values will have. */
        explicit Modulus( ConstLimbs m );

        [[nodiscard]] std::size_t size() const noexcept { return m_.all().size(); }
        [[nodiscard]] ConstLimbs value() const noexcept { return m_.all(); }

        void in( Limbs out, ConstLimbs a ) const noexcept { multiply( out, a, r2_.all() ); }
        void out( Limbs out, ConstLimbs a ) const noexcept;
        /** @brief 1, inside. */
        [[nodiscard]] ConstLimbs one() const noexcept { return one_.all(); }

        /** @brief a b, all inside. `out` may be either. */
        void multiply( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept;
        void add( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept;
        void subtract( Limbs out, ConstLimbs a, ConstLimbs b ) const noexcept;

        /** @brief a^e, inside; the time says how long `e` is, not what it is. */
        void power( Limbs out, ConstLimbs a, ConstLimbs e ) const;
        /** @brief a^e, inside, for an `e` everyone knows. */
        void power_public( Limbs out, ConstLimbs a, ConstLimbs e ) const;
        /** @brief 1 / a, inside, where the modulus is prime (a^(m-2)). */
        void invert( Limbs out, ConstLimbs a ) const;

    private:
        // Wiped when it goes: RSA's primes are moduli too.
        Scratch m_;
        Scratch r2_;
        Scratch one_;
        Limb negative_inverse_{ 0 };
};

} // namespace sq::crypto::detail
