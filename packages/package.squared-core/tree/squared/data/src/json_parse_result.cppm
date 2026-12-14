export module sq.data:src.json_parse_result;

export import :json_value;
export import :src.json_error;

export namespace sq::data
{

/** @brief One parsed RFC 8259 JSON document, or the JsonError that kept it from parsing. */
using JsonParseResult = errors::Result<JsonValue, JsonErrorCode>;

} // namespace sq::data
