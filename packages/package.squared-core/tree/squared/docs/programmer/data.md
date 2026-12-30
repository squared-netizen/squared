# data

Strict RFC 8259 JSON: an owned value type independent of the parser backend,
plus one parse function and one write function. Used by the skin loader, and
for saves and layouts. And zstd: bytes compressed and decompressed, squared's
one copy of it. And msgpack, read and written as the same JsonValue.

Developer counterpart: [../developer/data.md](../developer/data.md)

| Type | Header | Purpose |
|---|---|---|
| `JsonValue` | `squared/data/json_value.cppm` | One owned JSON value independent of the parser backend |
| `JsonErrorCode` | `squared/data/src/json_error_code.cppm` | Stable error categories produced by JSON parsing and writing |
| `JsonError` | `squared/data/src/json_error.cppm` | `errors::Error<JsonErrorCode>`: the code, the byte it went wrong at (`at`), fixed text (`what()`) |
| `JsonResult` | `squared/data/src/json_error.cppm` | `errors::Result<void, JsonErrorCode>`: what `MsgpackRpc::feed` returns |
| `JsonPlace` | `squared/data/src/json_error.cppm` | A line and column (from 1), from `json_place(text, error.at)` |
| `JsonParseOptions` | `squared/data/src/json_parse_options.cppm` | Limits and strictness applied to one parse operation |
| `JsonParseResult` | `squared/data/src/json_parse_result.cppm` | `errors::Result<JsonValue, JsonErrorCode>`: the value parsed, or why not |
| `JsonWriteOptions` | `squared/data/src/json_write_options.cppm` | Formatting controls for deterministic JSON serialization |
| `JsonWriteResult` | `squared/data/src/json_write_result.cppm` | `errors::Result<std::string, JsonErrorCode>`: the text (or msgpack bytes) written, or why not |
| `MsgpackReadResult` | `squared/data/msgpack.cppm` | `errors::Result<MsgpackValue, JsonErrorCode>`: one msgpack value read from the front of some bytes (`value`), and how many it took (`used`) (1.26.0) |
| `MsgpackRpc` | `squared/data/msgpack_rpc.cppm` | msgpack-RPC's protocol at one peer: requests numbered, bytes fed, messages read (1.37.0) |
| `RpcMessage` | `squared/data/msgpack_rpc.cppm` | One message read: a response, a notification or a request (1.37.0) |
| `ZstdResult` | `squared/data/zstd.cppm` | `errors::Result<std::vector<std::byte>, ZstdErrorCode>`: what `compress` or `decompress` made, or why not |
| `ZstdErrorCode` | `squared/data/zstd.cppm` | Why zstd failed; `Refused` keeps zstd's own code in `system`, `TooLarge` the limit in `at` |

## Free functions

`squared/data/json.cppm` is the module's aggregate header and also declares:

| Function | Purpose |
|---|---|
| `parse_json(std::string_view, const JsonParseOptions&)` | parse exactly one strict JSON document |
| `write_json(const JsonValue&, const JsonWriteOptions&)` | serialize with stable key ordering |

Both are `noexcept` and report failure through the returned result, in
sq.errors' shape ([errors.md](errors.md)): ask `has_value()`, take the value
with `*r` or `r->`, and the error with `r.error()`. An error holds the byte
it went wrong at, not a copy of the text: `json_place(text, r.error().at)`
gives the line and column when they are wanted.

## I-JSON, and the canonical form

Two options for JSON that is hashed, signed or exchanged between programs
that must agree on it (sqcart's 3.0 cartridges, for one):

- `JsonParseOptions::ijson`: accept only I-JSON (RFC 7493). Duplicate keys,
  invalid UTF-8 and lone surrogates are refused anyway; this also refuses an
  integer beyond ±(2^53 − 1), which a double cannot hold exactly
  (`JsonErrorCode::IntegerOutOfRange`). Write such a number as a string.
- `JsonWriteOptions::canonical`: write the canonical form of RFC 8785 (JSON
  Canonicalization Scheme): members ordered by their names' UTF-16 code
  units, numbers as ECMAScript writes them (`1e+21`, `0.000001`, `5e-324`),
  the fewest escapes, no whitespace. The same value always gives the same
  bytes. `pretty` and `newline_at_end` are ignored, and an integer beyond
  ±(2^53 − 1) is an error.

```cpp
const auto parsed = sq::data::parse_json(text, {.ijson = true});
const auto canonical = sq::data::write_json(*parsed, {.canonical = true});
```

## Reading a value

Accessors return a pointer that is null when the value holds a different type,
so there is no throwing alternative to guard against:

```cpp
const auto result = sq::data::parse_json(text);
if (!result.has_value()) {
    const sq::data::JsonPlace place = sq::data::json_place(text, result.error().at);
    report(place.line, place.column, result.error().what());
    return;
}

if (const auto* object = result->object_if()) {
    if (const auto* name = object->find("name")->string_if()) {
        use(*name);
    }
}
```

## msgpack

`squared/data/msgpack.cppm` (1.26.0) writes and reads msgpack with the same
`JsonValue`, so a program that talks msgpack-RPC (`nvim --embed`) reads what
it is sent as it reads JSON.

| Function | Purpose |
|---|---|
| `write_msgpack(const JsonValue&)` | the bytes (a `JsonWriteResult`), each part in its smallest encoding |
| `read_msgpack(std::string_view, const JsonParseOptions&)` | the first value in the bytes, and `used`: how many it took |

A pipe brings bytes as they come, so a value may be cut short: the error is
then `Truncated`, and the reader keeps the bytes and reads again when more
arrive; on success it drops `used` bytes and reads the rest.

```cpp
std::string pending;   // the pipe's bytes, kept
pending += chunk;
for( ;; ) {
    auto read = sq::data::read_msgpack( pending );
    if( !read.has_value() ) {
        break;         // Truncated: wait for more; anything else: a broken peer
    }
    handle( read->value );
    pending.erase( 0, read->used );
}
```

### A view, for what is read once

`squared/data/msgpack_view.cppm` (1.81.0) reads a value where its bytes are:
nothing copied, nothing allocated. `view_msgpack( bytes )` checks the first
value to its end and gives a `MsgpackView` of it, and how many bytes it took.
The view answers `integer()`, `boolean()`, `text()` (a `std::string_view` of
the bytes), `array()` (loop over it) and `find( key )`, each empty for
anything else, and `value()` copies it out as a `JsonValue`. Use it for a
message read once and let go of; the bytes must stay while it is used.

```cpp
if( const auto seen = sq::data::view_msgpack( bytes ); seen.has_value() ) {
    for( const sq::data::MsgpackView event : seen->value.array().value_or( {} ) ) {
        handle( event );
    }
}
```

### msgpack-RPC

`squared/data/msgpack_rpc.cppm` (1.37.0): the protocol `nvim --embed`
speaks, without the pipes. `MsgpackRpc` numbers requests and queues their
bytes; whoever owns the pipes writes `take_outgoing()` and feeds what it
reads; `take_messages()` gives each whole message read, as an `RpcMessage`
(a response, a notification, or a request from the peer, answered with
`respond`). `feed( bytes, seen )` first shows each notification to `seen` as
a view; one it takes (nvim's `redraw`, several a key) makes no message. A message cut short is kept until the next
feed completes it; bytes that are not msgpack-RPC break the stream
(`broken()`), and nothing more is read from it. One thread; nothing blocks.

```cpp
sq::data::MsgpackRpc rpc;
const auto id = rpc.request( "nvim_ui_attach", { JsonValue( 80 ), JsonValue( 24 ), options } );
write( pipe_in, rpc.take_outgoing() );
// ... as bytes come from nvim's stdout:
rpc.feed( chunk );
for( sq::data::RpcMessage &m : rpc.take_messages() ) {
    if( m.kind == sq::data::RpcMessage::Kind::notification && m.method == "ready" ) {
        apply( m.params );
    }
}
```

What JSON has no room for: `bin` becomes a String of its bytes; a map's
integer key becomes its decimal text (any other non-string key is
`InvalidValue`); an `ext` whose payload is a msgpack integer (nvim's Buffer,
Window and Tabpage handles) becomes that integer; any other `ext` an object
`{"ext": type, "data": bytes}`; a float32 is read as a Real. `maximum_bytes`
bounds one value and `maximum_depth` its nesting.

## yyjson

`parse_json` and `write_json` are implemented over yyjson, but nothing in the
public API exposes it: `JsonValue` owns its own storage and outlives the parse.
Only `data/src/json.cpp` includes `yyjson.h`.

## zstd

```cpp
const sq::data::ZstdResult packed = sq::data::compress(bytes);   // one frame, level 3
const sq::data::ZstdResult plain = sq::data::decompress(*packed);
if (!plain.has_value()) { log(plain.error().what()); }
```

`compress` makes one zstd frame (`level` clamped to zstd's range);
`decompress` takes one frame or several in a row, and refuses more than
`limit` bytes (256 MiB unless told), a truncated frame, and what is not zstd.

squared carries one copy of zstd 1.5.7 (`third_party/zstd`), the library
`squared.zstd`, which `sq.data` links. What wants more than two functions
(streaming, dictionaries) includes `<zstd.h>`, on the include path of every
library that depends on it, and links the same one; it carries no copy of
its own. `sq.cart` is given it too (`sqcart_settings.zstd`), so an app with
Settings, whose preferences are cartridges, links zstd once. Only
`data/src/zstd.cpp` includes it in `sq.data`, an object of its own: an app
that never calls these links none of zstd.

