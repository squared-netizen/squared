// sq.lua: people's Lua in the sandbox (the safe libraries, a tool's own
// functions, nothing outside), each budget holding (memory, steps, even under
// pcall), bytecode refused, and settings files read as values only.

#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

#include <cstdio>

import std;
import sq.data;
import sq.lua;

namespace
{

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

using sq::lua::LuaErrorCode;
using sq::lua::Sandbox;

/// A tool's function: adds its arguments to the total its context points at.
int add_to( lua_State *state )
{
    auto &total = *static_cast<long long *>( sq::lua::context( state ) );
    total += luaL_checkinteger( state, 1 );
    lua_pushinteger( state, static_cast<lua_Integer>( total ) );
    return 1;
}

/// Counts what was undone: a tool's own frame, left by a Lua error.
int undone = 0;
struct Undo
{
        Undo() = default;
        Undo( const Undo & ) = delete;
        Undo &operator=( const Undo & ) = delete;
        Undo( Undo && ) = delete;
        Undo &operator=( Undo && ) = delete;
        ~Undo() { ++undone; }
};

/// A tool's function that raises a Lua error with a C++ object on its frame.
int raises( lua_State *state )
{
    const Undo undo;
    return luaL_error( state, "refused" );
}

void unwinds_a_tools_frame()
{
    Sandbox sandbox;
    const std::array<sq::lua::ApiFunction, 1> api{ { { "raises", &raises, nullptr } } };
    sandbox.add( api );
    std::string message;
    const auto ran = sandbox.run( "raises()", "=unwind", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::Runtime,
           "a tool's function raised" );
    check( undone == 1, "its frame was unwound (Lua compiled as C++)" );
}

void runs_with_the_tools_functions()
{
    Sandbox sandbox;
    check( sandbox.valid(), "a sandbox has a state" );
    long long total = 0;
    const std::array<sq::lua::ApiFunction, 1> api{ { { "add", &add_to, &total } } };
    sandbox.add( api );
    std::string message;
    const auto ran = sandbox.run( "local t = {} for i = 1, 4 do t[#t + 1] = add(i) end\n"
                                  "assert(string.format('%d', t[4]) == '10')\n"
                                  "assert(math.max(1, 2) == 2 and utf8.char(72) == 'H')\n"
                                  "assert(table.concat({'a', 'b'}) == 'ab')\n"
                                  "assert(type(os.getenv) == 'function' and os.execute == nil)",
                                  "=test", &message );
    check( ran.has_value(), "the safe libraries and the tool's own function run" );
    check( message.empty(), "a run that worked says nothing" );
    check( total == 10, "the function reached its context" );
    check( sandbox.memory_used() > 0, "the heap is counted" );
}

void reaches_nothing_outside()
{
    Sandbox sandbox;
    for( const char *name : { "io", "require", "load", "loadfile", "dofile", "debug", "coroutine",
                              "package", "collectgarbage", "print" } ) {
        const std::string code = std::format( "assert({} == nil, '{} is in reach')", name, name );
        std::string message;
        check( sandbox.run( code, "=outside", &message ).has_value(),
               std::format( "{} is out of reach ({})", name, message ) );
    }
    // A global set by one run stays in the environment, not in the state's globals.
    check( sandbox.run( "kept = 1", "=one" ).has_value(), "a run sets a global" );
    check( sandbox.run( "assert(kept == 1)", "=two" ).has_value(),
           "the next run of the sandbox sees it" );
}

void refuses_bytecode()
{
    Sandbox sandbox;
    // string.dump makes bytecode; the sandbox takes text only.
    lua_State *state = sandbox.state();
    luaL_loadstring( state, "return 1" );
    std::string dumped;
    lua_dump(
        state,
        []( lua_State *, const void *data, std::size_t size, void *out ) -> int {
            static_cast<std::string *>( out )->append( static_cast<const char *>( data ), size );
            return 0;
        },
        &dumped, 1 );
    lua_pop( state, 1 );
    std::string message;
    const auto ran = sandbox.run( dumped, "=bytecode", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::Syntax, "bytecode is refused" );
    check( message.find( "binary" ) != std::string::npos, "and Lua says why" );
}

void reports_errors()
{
    Sandbox sandbox;
    std::string message;
    auto ran = sandbox.run( "local x = = 1", "@broken.lua", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::Syntax, "a syntax error" );
    check( message.find( "broken.lua:1" ) != std::string::npos, "names its file and line" );
    ran = sandbox.run( "\nerror('no')", "@raise.lua", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::Runtime, "a raised error" );
    check( message.find( "raise.lua:2: no" ) != std::string::npos, "with its line" );
    check( sandbox.run( "assert(true)", "=after" ).has_value(), "the sandbox runs on after one" );
}

void stops_at_the_step_cap()
{
    Sandbox sandbox(
        { .memory = std::size_t{ 64 } << 20U, .steps = 1'000'000, .step_every = 1'000 } );
    std::string message;
    // A loop that never ends, wrapped in pcall that would swallow the stop.
    const auto ran = sandbox.run( "while true do pcall(function() while true do end end) end",
                                  "@loop.lua", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::StepCap,
           "the step cap stops a loop" );
    check( message.find( "loop.lua:1" ) != std::string::npos, "naming the line" );
    check( sandbox.past_steps(), "and the sandbox knows" );
    check( !sandbox.run( "x = 1", "=after" ).has_value(), "a later run is refused" );
}

void stops_at_the_memory_cap()
{
    Sandbox sandbox( { .memory = std::size_t{ 2 } << 20U } );
    std::string message;
    const auto ran =
        sandbox.run( "local t = {} while true do t[#t + 1] = string.rep('x', 1000) .. #t end",
                     "=grow", &message );
    check( !ran.has_value() && ran.error().code == LuaErrorCode::MemoryCap,
           "the memory cap stops a table that grows forever" );
    check( sandbox.memory_used() <= ( std::size_t{ 2 } << 20U ), "and the heap stayed under it" );
    // Under pcall too: the error is Lua's "not enough memory", caught, but the
    // heap never grew past the cap.
    Sandbox caught( { .memory = std::size_t{ 2 } << 20U } );
    const auto under_pcall = caught.run(
        "local ok = pcall(function() local t = {} while true do t[#t + 1] = {} end end)\n"
        "assert(not ok)",
        "=caught" );
    check( under_pcall.has_value(), "pcall sees the memory error as an error" );
    check( caught.memory_used() <= ( std::size_t{ 2 } << 20U ), "the heap never passed the cap" );
}

void borrows_a_hosts_state()
{
    lua_State *host = luaL_newstate();
    luaL_openlibs( host );
    {
        Sandbox sandbox( sq::lua::borrowed, host );
        check( sandbox.valid(), "a host's state is borrowed" );
        std::string message;
        check(
            sandbox.run( "assert(io == nil and string.upper('a') == 'A')", "=borrowed", &message )
                .has_value(),
            "the borrowed environment is the sandbox's" );
        check( sandbox.memory_used() == 0, "with no budget of its own" );
    }
    // The host's state is still open, its own globals untouched.
    check( lua_getglobal( host, "io" ) == LUA_TTABLE, "the host keeps its own io" );
    lua_close( host );
}

void reads_settings()
{
    std::string message;
    const auto read = sq::lua::read_settings( "name = 'sqide'\nzoom = 1.5\nlines = 3\non = true\n"
                                              "tags = {'a', 'b'}\nlook = {dark = true, size = 2}\n"
                                              "empty = {}",
                                              "@settings.lua", &message );
    check( read.has_value(), "a settings file reads" );
    if( read.has_value() ) {
        const sq::data::JsonValue &v = *read;
        const auto *name = v.find( "name" );
        check( name != nullptr && name->string_if() != nullptr && *name->string_if() == "sqide",
               "a string" );
        const auto *tags = v.find( "tags" );
        check( tags != nullptr && tags->array_if() != nullptr && tags->array_if()->size() == 2,
               "a list" );
        const auto *look = v.find( "look" );
        check( look != nullptr && look->find( "dark" ) != nullptr, "a record" );
        const auto *empty = v.find( "empty" );
        check( empty != nullptr && empty->object_if() != nullptr, "an empty table is a record" );
    }
    auto refused = sq::lua::read_settings( "x = string.rep('a', 3)", "@calls.lua", &message );
    check( !refused.has_value() && refused.error().code == LuaErrorCode::NotSettings,
           "a settings file cannot call anything" );
    refused = sq::lua::read_settings( "f = function() end", "@function.lua", &message );
    check( !refused.has_value() && refused.error().code == LuaErrorCode::NotSettings,
           "nor hold a function" );
    refused = sq::lua::read_settings( "t = {1, 2, x = 3}", "@mixed.lua", &message );
    check( !refused.has_value() && refused.error().code == LuaErrorCode::NotSettings,
           "nor a table that is neither a list nor a record" );
    refused = sq::lua::read_settings(
        "while true do end", "@loop.lua", &message,
        { .memory = std::size_t{ 1 } << 20U, .steps = 100'000, .step_every = 1'000 } );
    check( !refused.has_value() && refused.error().code == LuaErrorCode::StepCap,
           "a settings file that loops is stopped" );
}

} // namespace

int main()
{
    runs_with_the_tools_functions();
    unwinds_a_tools_frame();
    reaches_nothing_outside();
    refuses_bytecode();
    reports_errors();
    stops_at_the_step_cap();
    stops_at_the_memory_cap();
    borrows_a_hosts_state();
    reads_settings();
    if( failures != 0 ) {
        std::fprintf( stderr, "sandbox_test: %d failed\n", failures );
        return 1;
    }
    std::printf( "sandbox_test: ok (sizeof(Sandbox) %zu)\n", sizeof( Sandbox ) );
    return 0;
}
