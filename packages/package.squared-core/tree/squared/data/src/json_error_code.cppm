export module sq.data:src.json_error_code;

import std;

export namespace sq::data
{

/** @brief Stable error categories produced by JSON and msgpack reading and writing. */
enum class JsonErrorCode : std::uint8_t {
    None,
    InputTooLarge,
    /// Not JSON (or msgpack), with no finer code below; `at` is the byte.
    /// A JSON read error's `system` holds yyjson's read code. is_syntax()
    /// covers this and every finer syntax code.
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
    NotRpc,
    /// The finer syntax codes (from yyjson's read code); `at` is the byte.
    EmptyInput,
    TrailingContent,
    UnexpectedEnd,
    UnexpectedCharacter,
    TrailingComma,
    InvalidNumber,
    InvalidString,
    InvalidLiteral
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
        case JsonErrorCode::EmptyInput:
            return "no value: the text is empty or only whitespace";
        case JsonErrorCode::TrailingContent:
            return "more text after the value";
        case JsonErrorCode::UnexpectedEnd:
            return "the text ends inside a value";
        case JsonErrorCode::UnexpectedCharacter:
            return "a character no JSON value allows here";
        case JsonErrorCode::TrailingComma:
            return "a comma before a closing bracket";
        case JsonErrorCode::InvalidNumber:
            return "a number that is not valid JSON, or too big for a double";
        case JsonErrorCode::InvalidString:
            return "a string with a bad escape, control character or UTF-8";
        case JsonErrorCode::InvalidLiteral:
            return "a misspelt true, false or null";
    }
    return "unknown JSON error";
}

/** @brief Whether `code` says the input is not JSON (or msgpack): Syntax or a finer code. */
[[nodiscard]] constexpr bool is_syntax( JsonErrorCode code ) noexcept
{
    return code == JsonErrorCode::Syntax ||
           ( code >= JsonErrorCode::EmptyInput && code <= JsonErrorCode::InvalidLiteral );
}

} // namespace sq::data
