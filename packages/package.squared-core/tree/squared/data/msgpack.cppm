// msgpack, as sq.data's JSON is: the same JsonValue both ways, so a program
// that talks msgpack-RPC (nvim --embed) reads what it is sent as it reads JSON.
//
//   write_msgpack(value)        the bytes, the smallest encoding of each value
//   read_msgpack(bytes)         one value from the front, and how many bytes
//                               it took; Truncated when they end inside it,
//                               so a pipe's reader keeps them and reads again
//                               when more come
//
// What JSON has no room for: bin becomes a String of its bytes; a map's
// integer key becomes its decimal text (any other non-string key is
// InvalidValue); ext whose payload is a msgpack integer (nvim's Buffer,
// Window and Tabpage handles) becomes that integer (the call that returned
// it says what it is); any other ext an Object {"ext": type, "data": bytes}. A float32
// is read as a Real. Nothing here throws but std::bad_alloc.

export module sq.data:msgpack;

export import :json_value;
export import :src.json_error;
export import :src.json_parse_options;
export import :src.json_write_result;
import std;

export namespace sq::data
{

/** @brief One msgpack value read from the front of some bytes. */
struct MsgpackValue
{
        JsonValue value;
        /// How many bytes the value took: drop them, read the rest.
        std::size_t used{ 0 };
};

/** @brief One msgpack value, or the JsonError that kept it from being read (Truncated: read again with more). */
using MsgpackReadResult = errors::Result<MsgpackValue, JsonErrorCode>;

/**
 * @brief `value` as msgpack, each part in its smallest encoding.
 * @return The bytes; an error only for a value too large for msgpack.
 */
[[nodiscard]] JsonWriteResult write_msgpack( const JsonValue &value );

/**
 * @brief The first msgpack value in `bytes`.
 * @param bytes What has come so far; a value may end before them (see `used`).
 * @param options `maximum_bytes` bounds a value, `maximum_depth` its nesting;
 *        `reject_duplicate_keys` refuses a map that repeats a key.
 * @return The value and the bytes it took; Truncated when `bytes` end inside it.
 */
[[nodiscard]] MsgpackReadResult read_msgpack( std::string_view bytes,
                                              const JsonParseOptions &options = {} );

} // namespace sq::data
