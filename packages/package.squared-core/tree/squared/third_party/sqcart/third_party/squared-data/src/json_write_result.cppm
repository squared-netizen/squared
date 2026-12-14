export module sq.data:src.json_write_result;

export import :src.json_error;
import std;

export namespace sq::data
{

/** @brief One value's serialized UTF-8 text (or msgpack bytes), or the JsonError that kept it from being written. */
using JsonWriteResult = errors::Result<std::string, JsonErrorCode>;

} // namespace sq::data
