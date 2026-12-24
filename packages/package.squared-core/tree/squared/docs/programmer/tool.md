# tool

The SDK's tools called as [sdk-tools.md](../developer/sdk-tools.md) has
them called: `TOOL call`, one JSON request on its standard input, one JSON
response on its standard output. An app asks sqedit for a refactor's plan,
and later sqmake for a build or pkg for a package, the same way.

| Type or function | Header | Purpose |
|---|---|---|
| `call(ToolCall)` | `squared/tool/call.cppm` | The program run, the request written as its response is read, the response parsed; stopped when `ToolCall::stop` asks (Cancelled) |
| `ToolCall` | `squared/tool/call.cppm` | Program (a path, or a name on PATH), command, args; the most bytes and time it may take |
| `ToolResponse` | `squared/tool/call.cppm` | `ok` with `result`, or the tool's own `code` and `message`; the exit status |
| `describe_tool(ToolDescribe)` | `squared/tool/call.cppm` | `TOOL describe` run, its description read: what the tool offers |
| `ToolDescription`, `ToolCommand`, `ToolArgument` | `squared/tool/call.cppm` | The tool's name and version; each command (`noun.verb`) with its summary and arguments, each with its JSON type and whether it is required |
| `answer_of(JsonValue)`, `ToolAnswer`, `AnswerKind`, `AnswerItem` | `squared/tool/call.cppm` | A result read by its `kind`: text, open a file, edits for a yes, a list, a program to run; text when it has none |
| `health_of(JsonValue)`, `HealthLine`, `HealthLevel` | `squared/tool/call.cppm` | A `health` result as lines: `[{"level": "ok" \| "info" \| "warn" \| "error", "text", "advice"}]`; a list of strings (what is wrong, as before levels) reads as errors; an empty list is nothing wrong. sq.settings' `PluginHealth` and `make_health_view` show them the same way in every app |
| `version_in(version, range)` | `squared/tool/call.cppm` | Whether a version is in a range such as `>=0.2 <0.3` |
| `declared(ToolDescription)` | `squared/tool/call.cppm` | What a description offers as a cartridge declares it ([declare](declare.md)): an app keeps it at import and asks no more at launch |
| `ToolErrorCode`, `ToolError`, `ToolResult` | `squared/tool/call.cppm` | Why there is no response: not found, not JSON, not a response (or a description), too large, too long, no process |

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

## What a tool offers

```cpp
auto d = sq::tool::describe_tool( { .program = "sqgame" } );
if( d.has_value() ) {
    for( const sq::tool::ToolCommand &c : d->commands ) { /* c.name, c.summary, c.arguments */ }
}
```

- **The same door as `call`**: the same spawn, pipes and bounds (1 MiB,
  ten seconds), nothing sent on its standard input.
- **Protocol 1 or nothing**: a description whose `speaks` lacks 1 is
  `NotDescription`, as none of its commands could be called.
- Commands and arguments come sorted by name, as JSON keeps an object's
  members; `ToolDescription::find( name )` looks one up.
- How an app asks a plugin what it offers (sqIDE's Commands sheet).
