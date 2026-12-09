# sq_app/lua: your Lua scripts

Seeded once; the generator never touches these files again.

kit.lua puts Lua 5.4 in this workspace: its sources (`sq_kit/lua`) and a
module that has its C API, so in C++ it is one line:

```cpp
import std;
import lua;

int main()
{
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);
    if (luaL_dofile(L, "sq_app/lua/main.lua") != LUA_OK) {
        std::println("{}", lua_tostring(L, -1));
    }
    lua_close(L);
}
```

Everything a Lua C API tutorial uses works as written: `lua_State`,
`luaL_newstate`, `luaL_dostring`, `lua_pushinteger`, `lua_tostring`,
`lua_pop`, `lua_register`, `LUA_OK`, `luaL_newlib` ... (in Lua's headers
some of these are macros; the module has them as functions and constants
of the same names).

Nothing to install: the build compiles Lua with the app (`sq/build/kit_lua.lua`).
