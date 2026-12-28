export module sq.function:function_ref;

import std;

export namespace sq
{

/**
 * @brief What a callee calls back, for as long as the call lasts: a function,
 * a lambda or another callable object, referred to and never copied, owned
 * or allocated. 16 bytes, two pointers, whatever is referred to.
 *
 * The shape of C++26's `std::function_ref` (libc++ 23 has none yet), with
 * one addition: like squared's other types its zero is a value, an empty
 * FunctionRef that refers to nothing, tested with `if( f )`.
 *
 * Take one as a parameter, by value, in place of `const std::function&` or a
 * function pointer and a `void *`:
 *
 * @code
 * void paint_cells( Painter &painter, FunctionRef<void() noexcept> between = {} );
 * paint_cells( painter, [&]() noexcept { fill_selection( painter ); } );
 * @endcode
 *
 * It refers to what it was made from, so it must not outlive it. A lambda
 * written in the call lives until the call returns, which is long enough; a
 * FunctionRef kept in a member, past the call, is a dangling reference.
 * Keep a callback with `std::function`, or a function pointer and its
 * context, instead.
 */
template<typename Signature>
class FunctionRef;

template<typename R, typename... Args, bool NoExcept>
class FunctionRef<R( Args... ) noexcept( NoExcept )> final
{
    public:
        /** @brief Refers to nothing: `if( f )` is false, and calling it is a bug. */
        constexpr FunctionRef() noexcept = default;
        constexpr FunctionRef( std::nullptr_t ) noexcept {}

        /** @brief Refers to a function: its address is kept, not a pointer to it. */
        FunctionRef( R ( *function )( Args... ) noexcept( NoExcept ) ) noexcept
        {
            if( function != nullptr ) {
                bound_.function = reinterpret_cast<void ( * )()>( function );
                call_ = []( Bound bound, Args &&...args ) noexcept( NoExcept ) -> R {
                    return reinterpret_cast<R ( * )( Args... ) noexcept( NoExcept )>(
                        bound.function )( std::forward<Args>( args )... );
                };
            }
        }

        /** @brief Refers to a lambda or another callable object, which must outlive it. */
        template<typename F>
            requires( !std::is_same_v<std::remove_cvref_t<F>, FunctionRef> &&
                      !std::is_pointer_v<std::remove_cvref_t<F>> &&
                      !std::is_function_v<std::remove_reference_t<F>> &&
                      ( NoExcept ? std::is_nothrow_invocable_r_v<R, F &, Args...>
                                 : std::is_invocable_r_v<R, F &, Args...> ))
        // NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): referred to, never moved
        FunctionRef( F &&callable ) noexcept
            : bound_{ .object = const_cast<void *>(
                          static_cast<const void *>( std::addressof( callable ) ) ) }
            , call_{ []( Bound bound, Args &&...args ) noexcept( NoExcept ) -> R {
                using Object = std::remove_reference_t<F>;
                return std::invoke_r<R>( *static_cast<Object *>( bound.object ),
                                         std::forward<Args>( args )... );
            } }
        {}

        /** @brief Calls what it refers to; it must refer to something. */
        R operator()( Args... args ) const noexcept( NoExcept )
        {
            return call_( bound_, std::forward<Args>( args )... );
        }

        /** @brief Whether it refers to something. */
        [[nodiscard]] constexpr explicit operator bool() const noexcept { return call_ != nullptr; }

    private:
        union Bound
        {
                void *object;
                void ( *function )();
        };
        using Call = R ( * )( Bound, Args &&... ) noexcept( NoExcept );

        Bound bound_{ .object = nullptr };
        Call call_{};
};

} // namespace sq
