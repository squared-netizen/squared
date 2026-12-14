export module sq.data:src.json_error;

export import :src.json_error_code;
export import sq.errors;
import std;

export namespace sq::data
{

/**
 * @brief What went wrong with JSON or msgpack: sq.errors' shape (12 bytes,
 * owns nothing). `at` is the byte where it went wrong, when there is one;
 * json_place() turns it into a line and column for showing.
 */
using JsonError = errors::Error<JsonErrorCode>;

/** @brief Done (true), or the JsonError that says why not. */
using JsonResult = errors::Result<void, JsonErrorCode>;

/** @brief A line and column in a text, both from 1. */
struct JsonPlace
{
        std::size_t line = 0;
        std::size_t column = 0;
};

/**
 * @brief Where byte `at` of `text` is, as a line and column (counted in
 * characters), for showing an error to a person. Work it out when it is shown;
 * nothing keeps it.
 */
[[nodiscard]] JsonPlace json_place( std::string_view text, std::uint32_t at ) noexcept;

} // namespace sq::data
