# tool

The SDK's tools called as [sdk-tools.md](../developer/sdk-tools.md) has
them called: `TOOL call`, one JSON request on its standard input, one JSON
response on its standard output. An app asks sqedit for a refactor's plan,
and later sqmake for a build or pkg for a package, the same way.

| Type or function | Header | Purpose |
|---|---|---|
| `call(ToolCall)` | `squared/tool/call.cppm` | The program run, the request written as its response is read, the response parsed |
| `ToolCall` | `squared/tool/call.cppm` | Program (a path, or a name on PATH), command, args; the most bytes and time it may take |
| `ToolResponse` | `squared/tool/call.cppm` | `ok` with `result`, or the tool's own `code` and `message`; the exit status |
| `ToolErrorCode`, `ToolError`, `ToolResult` | `squared/tool/call.cppm` | Why there is no response: not found, not JSON, not a response, too large, too long, no process |

```cpp
import sq.tool;

auto r = sq::tool::call( { .program = "sqedit", .command = "recipe.list",
                           .args = sq::data::JsonValue( sq::data::JsonValue::Object{
                               { "root", sq::data::JsonValue( workspace ) } } ) } );
if( !r.has_value() ) { /* r.error().what(): no answer at all */ }
else if( !r->ok ) { /* r->code, r->message: the tool said no */ }
else { /* r->result */ }
```

- **A refusal is an answer.** `ok` false is a `ToolResponse`, with the
  tool's code (`no_recipe`) and its sentence; a `ToolError` means there is
  no answer to read.
- **It blocks** until the tool exits or is stopped: call it from a worker
  thread, not the UI's.
- **Nothing stalls on a large request**: it is written while the response
  is read, so a tool may answer before it has read all it was sent.
- **Bounded**: past `most_bytes` of response (64 MiB) or `most_time` (two
  minutes) the tool is stopped (SIGKILL) and the call says which.
- The tool's standard error is discarded (the protocol keeps it for logs),
  and SIGPIPE, should the tool stop reading, never reaches the caller.
