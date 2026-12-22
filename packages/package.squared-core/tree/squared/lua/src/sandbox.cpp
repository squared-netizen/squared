// sq.lua's sandbox (sandbox.cppm says what each part does). sqedit's
// recipes.cppm and sqmake's lua.cppm built this by hand, each its own way;
// this is sqedit's budget and both tools' environment, in one place.
module;

// Lua compiled as C++ (squared.lua): its errors unwind, its names are C++'s.
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

module sq.lua;

import sq.data;
import sq.errors;
import std;

namespace sq::lua
{

namespace
{

/// The base functions people's Lua may call: none reaches past the state.
constexpr std::array base_functions = { "ipairs",   "pairs",    "next",         "type",
                                        "tostring", "tonumber", "error",        "assert",
                                        "select",   "pcall",    "rawget",       "rawset",
                                        "rawequal", "rawlen",   "setmetatable", "getmetatable" };

/// Lua's libraries opened in a state of the sandbox's own: the safe ones, and
/// os only for os.getenv (the environment takes nothing else of it).
void open_libraries( ::lua_State *state ) noexcept
{
    constexpr std::array<std::pair<const char *, lua_CFunction>, 6> libraries = { {
        { LUA_GNAME, &luaopen_base },
        { LUA_STRLIBNAME, &luaopen_string },
        { LUA_TABLIBNAME, &luaopen_table },
        { LUA_MATHLIBNAME, &luaopen_math },
        { LUA_UTF8LIBNAME, &luaopen_utf8 },
        { LUA_OSLIBNAME, &luaopen_os },
    } };
    for( const auto &[name, open] : libraries ) {
        luaL_requiref( state, name, open, 1 );
        lua_pop( state, 1 );
    }
}

/// The text on top of the stack, or `fallback` when it is not text.
std::string top_text( ::lua_State *state, std::string_view fallback )
{
    const char *text = lua_tostring( state, -1 );
    return text != nullptr ? std::string( text ) : std::string( fallback );
}

void tell( std::string *message, std::string text )
{
    if( message != nullptr ) {
        *message = std::move( text );
    }
}

[[nodiscard]] LuaError fail( LuaErrorCode code ) noexcept
{
    return LuaError{ code, 0, 0 };
}

} // namespace

void *context( ::lua_State *state ) noexcept
{
    return lua_touserdata( state, lua_upvalueindex( 1 ) );
}

Sandbox::Sandbox( Budget budget ) noexcept
    : budget_( budget )
    , owned_( true )
{
    state_ = lua_newstate( &Sandbox::allocate, this );
    if( state_ == nullptr ) {
        return;
    }
    lua_sethook( state_, &Sandbox::count_steps, LUA_MASKCOUNT,
                 static_cast<int>( budget_.step_every ) );
    open_libraries( state_ );
    make_environment();
}

Sandbox::Sandbox( Borrowed /*borrowed*/, ::lua_State *host ) noexcept
    : state_( host )
{
    if( state_ != nullptr ) {
        make_environment();
    }
}

Sandbox::~Sandbox()
{
    if( state_ == nullptr ) {
        return;
    }
    if( owned_ ) {
        lua_close( state_ );
    } else {
        luaL_unref( state_, LUA_REGISTRYINDEX, environment_ );
    }
}

void Sandbox::make_environment() noexcept
{
    lua_newtable( state_ );
    const int env = lua_gettop( state_ );
    for( const char *library :
         { LUA_STRLIBNAME, LUA_TABLIBNAME, LUA_MATHLIBNAME, LUA_UTF8LIBNAME } ) {
        lua_getglobal( state_, library );
        lua_setfield( state_, env, library );
    }
    for( const char *function : base_functions ) {
        lua_getglobal( state_, function );
        lua_setfield( state_, env, function );
    }
    // os: getenv alone.
    lua_newtable( state_ );
    lua_getglobal( state_, LUA_OSLIBNAME );
    if( lua_istable( state_, -1 ) ) {
        lua_getfield( state_, -1, "getenv" );
        lua_setfield( state_, -3, "getenv" );
    }
    lua_pop( state_, 1 );
    lua_setfield( state_, env, LUA_OSLIBNAME );
    environment_ = luaL_ref( state_, LUA_REGISTRYINDEX );
}

void Sandbox::add( std::span<const ApiFunction> functions ) noexcept
{
    if( state_ == nullptr ) {
        return;
    }
    push_environment();
    const int env = lua_gettop( state_ );
    for( const ApiFunction &one : functions ) {
        lua_pushlightuserdata( state_, one.context );
        lua_pushcclosure( state_, one.function, 1 );
        lua_setfield( state_, env, std::string( one.name ).c_str() );
    }
    lua_settop( state_, env - 1 );
}

void Sandbox::push_environment() const noexcept
{
    lua_rawgeti( state_, LUA_REGISTRYINDEX, environment_ );
}

LuaResult<void> Sandbox::run( std::string_view code, std::string_view name, std::string *message )
{
    if( state_ == nullptr ) {
        return std::unexpected( fail( LuaErrorCode::NoState ) );
    }
    if( past_steps_ ) {
        tell( message, "the Lua already ran past its steps" );
        return std::unexpected( fail( LuaErrorCode::StepCap ) );
    }
    const int top = lua_gettop( state_ );
    const std::string chunk( name );
    refused_memory_ = false;
    if( luaL_loadbufferx( state_, code.data(), code.size(), chunk.c_str(), "t" ) != LUA_OK ) {
        const bool memory = refused_memory_;
        tell( message, top_text( state_, "does not compile" ) );
        lua_settop( state_, top );
        return std::unexpected( fail( memory ? LuaErrorCode::MemoryCap : LuaErrorCode::Syntax ) );
    }
    push_environment();
    lua_setupvalue( state_, -2, 1 ); // _ENV
    const int status = lua_pcall( state_, 0, 0, 0 );
    if( status == LUA_OK ) {
        lua_settop( state_, top );
        return {};
    }
    tell( message, top_text( state_, "an error" ) );
    lua_settop( state_, top );
    if( past_steps_ ) {
        return std::unexpected( fail( LuaErrorCode::StepCap ) );
    }
    if( status == LUA_ERRMEM || refused_memory_ ) {
        return std::unexpected( fail( LuaErrorCode::MemoryCap ) );
    }
    return std::unexpected( fail( LuaErrorCode::Runtime ) );
}

void *Sandbox::allocate( void *self, void *ptr, std::size_t old_size,
                         std::size_t new_size ) noexcept
{
    auto &sandbox = *static_cast<Sandbox *>( self );
    const std::size_t had = ptr != nullptr ? old_size : 0;
    if( new_size == 0 ) {
        // Lua's allocator contract: malloc's family, as lua_Alloc requires.
        // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
        std::free( ptr );
        sandbox.used_ -= had;
        return nullptr;
    }
    if( new_size > had && new_size - had > sandbox.budget_.memory - sandbox.used_ ) {
        sandbox.refused_memory_ = true;
        return nullptr;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    void *got = std::realloc( ptr, new_size );
    if( got != nullptr ) {
        sandbox.used_ = sandbox.used_ - had + new_size;
    }
    return got;
}

void Sandbox::count_steps( ::lua_State *state, ::lua_Debug * /*debug*/ )
{
    void *self = nullptr;
    lua_getallocf( state, &self );
    auto &sandbox = *static_cast<Sandbox *>( self );
    sandbox.steps_ += sandbox.past_steps_ ? 1 : sandbox.budget_.step_every;
    if( sandbox.steps_ <= sandbox.budget_.steps && !sandbox.past_steps_ ) {
        return;
    }
    // From now on at every step: a pcall that caught it is stopped again at
    // its next instruction.
    sandbox.past_steps_ = true;
    lua_sethook( state, &Sandbox::count_steps, LUA_MASKCOUNT, 1 );
    luaL_where( state, 0 ); // the line that was running
    lua_pushfstring( state, "ran past %d million steps",
                     static_cast<int>( sandbox.budget_.steps / 1'000'000 ) );
    lua_concat( state, 2 );
    lua_error( state );
}

namespace
{

/// The value at `index` as JSON; false, with why said, when it is no setting.
// NOLINTNEXTLINE(misc-no-recursion): a settings table's own depth, bounded by its memory
bool to_json( ::lua_State *state, int index, data::JsonValue &out, std::string &why, int depth )
{
    index = lua_absindex( state, index );
    switch( lua_type( state, index ) ) {
        case LUA_TBOOLEAN:
            out = data::JsonValue( lua_toboolean( state, index ) != 0 );
            return true;
        case LUA_TNUMBER:
            if( lua_isinteger( state, index ) != 0 ) {
                out = data::JsonValue( static_cast<std::int64_t>( lua_tointeger( state, index ) ) );
            } else {
                out = data::JsonValue( static_cast<double>( lua_tonumber( state, index ) ) );
            }
            return true;
        case LUA_TSTRING: {
            std::size_t size = 0;
            const char *text = lua_tolstring( state, index, &size );
            out = data::JsonValue( std::string_view( text, size ) );
            return true;
        }
        case LUA_TTABLE:
            break;
        default:
            why = std::format( "a {} is not a value",
                               lua_typename( state, lua_type( state, index ) ) );
            return false;
    }
    if( depth > 64 ) {
        why = "tables nested past 64 levels";
        return false;
    }
    // A list (keys 1 to n) or a record (string keys); an empty table is a record.
    const lua_Integer length = static_cast<lua_Integer>( lua_rawlen( state, index ) );
    std::size_t keys = 0;
    bool strings = true;
    lua_pushnil( state );
    while( lua_next( state, index ) != 0 ) {
        ++keys;
        strings = strings && lua_type( state, -2 ) == LUA_TSTRING;
        lua_pop( state, 1 );
    }
    if( length > 0 && keys == static_cast<std::size_t>( length ) ) {
        data::JsonValue::Array list;
        list.reserve( keys );
        for( lua_Integer i = 1; i <= length; ++i ) {
            lua_rawgeti( state, index, i );
            data::JsonValue item;
            const bool ok = to_json( state, -1, item, why, depth + 1 );
            lua_pop( state, 1 );
            if( !ok ) {
                return false;
            }
            list.push_back( std::move( item ) );
        }
        out = data::JsonValue( std::move( list ) );
        return true;
    }
    if( !strings ) {
        why = "a table that is neither a list nor a record";
        return false;
    }
    data::JsonValue::Object record;
    lua_pushnil( state );
    while( lua_next( state, index ) != 0 ) {
        std::size_t size = 0;
        const char *key = lua_tolstring( state, -2, &size );
        data::JsonValue value;
        if( !to_json( state, -1, value, why, depth + 1 ) ) {
            why = std::format( "{}: {}", std::string_view( key, size ), why );
            lua_pop( state, 2 );
            return false;
        }
        record.insert_or_assign( std::string( key, size ), std::move( value ) );
        lua_pop( state, 1 );
    }
    out = data::JsonValue( std::move( record ) );
    return true;
}

} // namespace

LuaResult<data::JsonValue> read_settings( std::string_view code, std::string_view name,
                                          std::string *message, Budget budget )
{
    {
        // A state with no libraries at all: the file sees an empty table, and
        // has nothing to call.
        Sandbox sandbox( budget );
        ::lua_State *state = sandbox.state();
        if( state == nullptr ) {
            return std::unexpected( fail( LuaErrorCode::NoState ) );
        }
        const std::string chunk( name );
        if( luaL_loadbufferx( state, code.data(), code.size(), chunk.c_str(), "t" ) != LUA_OK ) {
            tell( message, top_text( state, "does not compile" ) );
            return std::unexpected( fail( LuaErrorCode::Syntax ) );
        }
        lua_newtable( state );
        const int values = lua_gettop( state );
        lua_pushvalue( state, values );
        lua_setupvalue( state, -3, 1 ); // _ENV: the empty table, then what the file sets
        lua_pushvalue( state, values - 1 );
        const int status = lua_pcall( state, 0, 0, 0 );
        if( status != LUA_OK ) {
            tell( message, top_text( state, "an error" ) );
            // A call of anything is a call of nil here: no settings file does it.
            if( sandbox.past_steps() ) {
                return std::unexpected( fail( LuaErrorCode::StepCap ) );
            }
            return std::unexpected( fail( status == LUA_ERRMEM ? LuaErrorCode::MemoryCap
                                                               : LuaErrorCode::NotSettings ) );
        }
        data::JsonValue out;
        std::string why;
        if( !to_json( state, values, out, why, 0 ) ) {
            tell( message, std::move( why ) );
            return std::unexpected( fail( LuaErrorCode::NotSettings ) );
        }
        return out;
    }
}

} // namespace sq::lua
