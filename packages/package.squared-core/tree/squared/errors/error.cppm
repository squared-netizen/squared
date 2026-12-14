export module sq.errors:error;

import std;

export namespace sq::errors
{

/**
 * @brief What went wrong, the same in every module.
 *
 * - `code`: the module's own enum, `None` first (so `Error{}` is nothing
 *   wrong).
 * - `system`: the number the system gave, when it gave one (errno,
 *   FreeType's error, GL's); 0 when none.
 * - `at`: where in the input it went wrong, a byte offset (a JSON text, a
 *   font file); 0 when there is no input. A line and column are worked out
 *   from it when shown, not kept.
 *
 * It owns nothing: 12 bytes, copied as bytes, returned in registers. What
 * the caller already has (the path it asked for) is not copied in.
 * `what()` is fixed text, from the module's `describe( code )`.
 *
 * A call that can fail returns `Result<T, Code>`, so every failure is read
 * the same way:
 *
 *     if( auto r = f(); !r ) { log( r.error().what() ); }
 */
template<class Code>
    requires std::is_enum_v<Code>
struct Error
{
        Code code{};
        std::int32_t system = 0;
        std::uint32_t at = 0;

        /** @brief Fixed text for `code`: never null, never freed. */
        [[nodiscard]] const char *what() const noexcept { return describe( code ); }

        friend constexpr bool operator==( const Error &, const Error & ) noexcept = default;
};

/** @brief A `T`, or the `Error` that kept it from being made. */
template<class T, class Code>
using Result = std::expected<T, Error<Code>>;

} // namespace sq::errors
