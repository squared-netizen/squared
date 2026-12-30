export module sq.function:callback;

import std;

export namespace sq
{

/**
 * @brief What something keeps to call later: a button its tap, a slider what
 * hears its value, a list what fills a row. 16 bytes, whatever it holds.
 *
 * Made from a lambda or a function. What a lambda captures is held in the
 * callback itself when it is at most a pointer's size and trivially copied
 * (`[this]`, an index, nothing): no allocation, ever. More than that (a
 * string, `this` with an index) goes in one allocation as the callback is
 * made, shared by its copies and freed with the last. So calling, copying
 * and moving one never allocate, and a frame may do all three.
 *
 * @code
 * button.set_on_click( [this] { save(); } );                     // held in place
 * button.set_on_click( [this, name] { open( name ); } );         // one allocation, here
 * choice.set_on_change( sq::bind_front<&Screen::chosen>( this ) ); // a member; in place
 * @endcode
 *
 * What it holds lives until the call returns, though the call replaces or
 * destroys the callback itself: a button's tap may rebuild the screen that
 * holds the button. What it holds is called as const, as its copies share it:
 * a `mutable` lambda is refused.
 *
 * Its zero is a value: an empty Callback, tested with `if( f )`.
 *
 * Something called only during a call (a visitor, a painter's extra) is a
 * `FunctionRef`, which copies nothing. Something kept is this.
 */
template<typename Signature>
class Callback;

namespace detail
{

template<typename T>
inline constexpr bool is_callback = false;
template<typename Signature>
inline constexpr bool is_callback<Callback<Signature>> = true;

/// Captures held in the callback itself: no bigger than a pointer, copied as bytes.
template<typename F>
concept HeldInPlace = sizeof( F ) <= sizeof( void * ) && alignof( F ) <= alignof( void * ) &&
                      std::is_trivially_copyable_v<F>;

} // namespace detail

template<typename R, typename... Args>
class Callback<R( Args... )> final
{
    public:
        /** @brief Holds nothing: `if( f )` is false, and calling it is a bug. */
        constexpr Callback() noexcept = default;
        constexpr Callback( std::nullptr_t ) noexcept {}

        /** @brief Holds a lambda, a function or another callable object; a null function: nothing. */
        template<typename F>
            requires( !detail::is_callback<std::remove_cvref_t<F>> &&
                      std::is_invocable_r_v<R, const std::decay_t<F> &, Args...> )
        Callback( F &&callable )
        {
            using Held = std::decay_t<F>;
            if constexpr( std::is_pointer_v<std::remove_cvref_t<F>> ) {
                if( callable == nullptr ) {
                    return;
                }
            }
            if constexpr( detail::HeldInPlace<Held> ) {
                ::new( static_cast<void *>( place_.bytes ) ) Held( std::forward<F>( callable ) );
                kind_ = &in_place<Held>;
            } else {
                // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the callbacks that share it own it
                place_.shared = new Shared<Held>( std::in_place, std::forward<F>( callable ) );
                kind_ = &shared<Held>;
            }
        }

        Callback( const Callback &other ) noexcept
            : kind_( other.kind_ )
            , place_( other.place_ )
        {
            if( kind_ != nullptr && kind_->free != nullptr ) {
                place_.shared->holders.fetch_add( 1, std::memory_order_relaxed );
            }
        }

        Callback( Callback &&other ) noexcept
            : kind_( std::exchange( other.kind_, nullptr ) )
            , place_( other.place_ )
        {}

        // The old one is let go once the new is in place: letting go may
        // run a destructor that looks here.
        // NOLINTNEXTLINE(bugprone-unhandled-self-assignment): a copy, then a swap: safe for itself
        Callback &operator=( const Callback &other ) noexcept
        {
            Callback copy( other );
            swap( copy );
            return *this;
        }

        Callback &operator=( Callback &&other ) noexcept
        {
            Callback taken( std::move( other ) );
            swap( taken );
            return *this;
        }

        ~Callback()
        {
            if( kind_ != nullptr && kind_->free != nullptr &&
                place_.shared->holders.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
                kind_->free( place_.shared );
            }
        }

        /** @brief Calls what it holds; it must hold something. */
        R operator()( Args... args ) const
        {
            // Held for the call: the call may replace this callback, or
            // destroy the widget it is in.
            const Callback held = *this;
            return held.kind_->call( held.place_, std::forward<Args>( args )... );
        }

        /** @brief Whether it holds something. */
        [[nodiscard]] constexpr explicit operator bool() const noexcept { return kind_ != nullptr; }

    private:
        void swap( Callback &other ) noexcept
        {
            std::swap( kind_, other.kind_ );
            std::swap( place_, other.place_ );
        }

        struct Holders
        {
                std::atomic<std::uint32_t> holders{ 1 };
        };
        template<typename Held>
        struct Shared final : Holders
        {
                template<typename F>
                Shared( std::in_place_t, F &&callable )
                    : held( std::forward<F>( callable ) )
                {}
                Held held;
        };
        union Place
        {
                Holders *shared = nullptr;
                alignas( void * ) std::byte bytes[sizeof( void * )];
        };
        struct Kind
        {
                R ( *call )( const Place &place, Args &&...args );
                void ( *free )( Holders *shared ) noexcept; ///< nullptr: held in place
        };

        template<typename Held>
        static constexpr Kind in_place{
            .call = []( const Place &place, Args &&...args ) -> R {
                return std::invoke_r<R>(
                    *std::launder( reinterpret_cast<const Held *>( place.bytes ) ),
                    std::forward<Args>( args )... );
            },
            .free = nullptr,
        };
        template<typename Held>
        static constexpr Kind shared{
            .call = []( const Place &place, Args &&...args ) -> R {
                return std::invoke_r<R>(
                    std::as_const( static_cast<Shared<Held> *>( place.shared )->held ),
                    std::forward<Args>( args )... );
            },
            // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the last of them
            .free = []( Holders *kept ) noexcept { delete static_cast<Shared<Held> *>( kept ); },
        };

        const Kind *kind_ = nullptr;
        Place place_{};
};

namespace detail
{

template<auto Function, typename First>
struct BoundFront
{
        First first;

        template<typename... Args>
            requires std::invocable<decltype( Function ), const First &, Args...>
        constexpr decltype( auto ) operator()( Args &&...args ) const
        {
            return std::invoke( Function, first, std::forward<Args>( args )... );
        }
};

} // namespace detail

/**
 * @brief `Function` with its first argument given: `bind_front<&Screen::chosen>( this )`
 * calls that member of this screen. As big as the argument, so a Callback
 * holds a bound pointer in place.
 *
 * C++26's `std::bind_front<Function>`, for one argument (libc++ 23 has it
 * only with -std=c++26).
 */
template<auto Function, typename First>
[[nodiscard]] constexpr auto bind_front( First first ) noexcept
{
    return detail::BoundFront<Function, First>{ first };
}

} // namespace sq
