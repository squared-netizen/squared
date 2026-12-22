# sq.lua

People's Lua, in one sandbox: a Lua 5.4 state on a memory and step budget,
the environment a tool's Lua runs in, and settings files read as values only.
sqedit's recipes and sqmake's build files run here (docs/plans/extensions.md,
Sprint 5). The rules it keeps are docs/developer/sdk-tools.md's: people write
Lua, sandboxed; a settings file holds values only.

```cpp
import sq.lua;
```

Lua itself is squared's copy, 5.4.7 (`third_party/lua`), compiled as C++ so a
Lua error unwinds through a tool's own frames and their destructors run. A
program that does not import sq.lua does not build it.

## A sandbox

```cpp
sq::lua::Sandbox sandbox;                       // its own state, on the default Budget
const std::array<sq::lua::ApiFunction, 1> api{ { { "recipe", &l_recipe, &run } } };
sandbox.add( api );                             // the tool's own functions, by name
std::string why;
if( auto ran = sandbox.run( code, "@refactors.lua", &why ); !ran.has_value() ) {
    report( ran.error().what(), why );          // Lua's own words, with the line
}
```

| What | Gives |
|---|---|
| `Sandbox( Budget )` | a state of its own, closed with it; `valid()` false when no state could be made |
| `Sandbox( sq::lua::borrowed, L )` | the environment in a host's state (a tool embedded in another program): no budget, and the state stays the host's |
| `add( functions )` | the tool's own functions in the environment, each with its `context` (a later one of a name wins) |
| `run( code, name, message )` | `code` as text (never bytecode) in the environment; a failure is a `LuaError`, and `message` gets Lua's words |
| `push_environment()` | the environment table on the stack, for a tool that runs chunks itself |
| `memory_used()`, `steps_used()`, `past_steps()` | what the state has spent, and whether a run went past the step cap |
| `context( L )` | the `context` of the tool's function Lua is calling now |

The environment: `string`, `table`, `math`, `utf8`; the base functions that
reach nothing outside the state (`ipairs`, `pairs`, `next`, `type`,
`tostring`, `tonumber`, `error`, `assert`, `select`, `pcall`, `rawget`,
`rawset`, `rawequal`, `rawlen`, `setmetatable`, `getmetatable`); and
`os.getenv`. No `io`, `require`, `load`, `dofile`, `debug`, `coroutine` or
`print`: a tool that wants `print` adds its own. Globals a run sets stay in
the environment, so the next run of the same sandbox sees them.

## The budget

```cpp
struct Budget { std::size_t memory = 64 MiB; std::uint64_t steps = 100'000'000; std::uint32_t step_every = 10'000; };
```

One set for every tool. sqedit's recipes over all of squared peak at about
1.3 MB and 140 thousand steps, squared's own build.lua at 348 KB and 209
thousand: these leave hundreds of times that, and still stop a runaway in
about a second.

- **Memory**: the state's allocator counts every byte. Past the cap Lua is
  told there is no memory and raises "not enough memory": `MemoryCap`.
- **Steps**: a hook counts every `step_every` instructions. Past the cap the
  run stops with the line it was on: `StepCap`. From then on the hook runs at
  every step, so a `pcall` that caught the stop is stopped again at its next
  instruction, and every later `run` of that sandbox is refused.

## Settings files

```cpp
std::string why;
auto values = sq::lua::read_settings( text, "@toolchain.lua", &why );   // a JsonValue record
```

The file runs in an empty environment with nothing to call, so it can only
set values. Its globals come back as a record of strings, numbers, booleans,
lists (keys 1 to n) and records (string keys); an empty table is a record.
A function, a table that is neither, or a call is `NotSettings`; a loop is
stopped by the budget.

## Errors

`LuaErrorCode`: `NoState`, `Syntax`, `Runtime`, `MemoryCap`, `StepCap`,
`NotSettings`, read as every module's are (sq.errors): `if( !r.has_value() )
{ r.error().what(); }`. Lua's own words, with the file and line, go to the
`message` a call is given.
