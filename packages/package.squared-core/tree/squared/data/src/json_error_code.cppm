export module sq.data:src.json_error_code;

import std;

export namespace sq::data
{

/** @brief Stable error categories produced by JSON and msgpack reading and writing. */
enum class JsonErrorCode : std::uint8_t {
    None,
    InputTooLarge,
    /// Not JSON: `system` holds yyjson's read code, `at` the byte.
    Syntax,
    DuplicateKey,
    NestingTooDeep,
    NonFiniteNumber,
    AllocationFailure,
    InvalidValue,
    IntegerOutOfRange,
    /// msgpack: the bytes end inside a value; read again with more.
    Truncated,
    /// msgpack-RPC: msgpack, but not a message (or the stream broke earlier).
    NotRpc
};

/** @brief Fixed text for `code` (what `JsonError::what()` gives). */
[[nodiscard]] constexpr const char *describe( JsonErrorCode code ) noexcept
{
    switch( code ) {
        case JsonErrorCode::None:
            return "no error";
        case JsonErrorCode::InputTooLarge:
            return "the input is over the configured maximum size";
        case JsonErrorCode::Syntax:
            return "not valid JSON";
        case JsonErrorCode::DuplicateKey:
            return "an object repeats a key";
        case JsonErrorCode::NestingTooDeep:
            return "nested deeper than the configured maximum";
        case JsonErrorCode::NonFiniteNumber:
            return "a number is not finite";
        case JsonErrorCode::AllocationFailure:
            return "out of memory";
        case JsonErrorCode::InvalidValue:
            return "a value that cannot be read or written";
        case JsonErrorCode::IntegerOutOfRange:
            return "an integer is out of range";
        case JsonErrorCode::Truncated:
            return "the bytes end inside a value";
        case JsonErrorCode::NotRpc:
            return "not a msgpack-RPC message";
    }
    return "unknown JSON error";
}

} // namespace sq::data
