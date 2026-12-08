// lua: Lua 5.4's C API as a module. `import lua;` and a tutorial's code
// works as written: lua_State, luaL_newstate, luaL_openlibs, luaL_dostring,
// lua_tostring, lua_pop, LUA_OK, ... The C API's macros are functions and
// constants here, under the same names; everything else is Lua's own.
//
// GENERATED: kit.lua owns this file and replaces it on update. Lua itself is
// beside it (sq_kit/lua, Lua 5.4.8, MIT: its copyright is in lua.h), built
// by sq/build/kit_lua.lua as a library of its own.
module;
#include <stddef.h>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
export module lua;

import std;

// What the macros do, kept before their names are taken back for the
// functions and constants below.
namespace lua_detail
{

inline constexpr int lua_ok = LUA_OK;
inline constexpr int lua_yield = LUA_YIELD;
inline constexpr int lua_errrun = LUA_ERRRUN;
inline constexpr int lua_errsyntax = LUA_ERRSYNTAX;
inline constexpr int lua_errmem = LUA_ERRMEM;
inline constexpr int lua_errerr = LUA_ERRERR;
inline constexpr int lua_errfile = LUA_ERRFILE;
inline constexpr int lua_tnone = LUA_TNONE;
inline constexpr int lua_tnil = LUA_TNIL;
inline constexpr int lua_tboolean = LUA_TBOOLEAN;
inline constexpr int lua_tlightuserdata = LUA_TLIGHTUSERDATA;
inline constexpr int lua_tnumber = LUA_TNUMBER;
inline constexpr int lua_tstring = LUA_TSTRING;
inline constexpr int lua_ttable = LUA_TTABLE;
inline constexpr int lua_tfunction = LUA_TFUNCTION;
inline constexpr int lua_tuserdata = LUA_TUSERDATA;
inline constexpr int lua_tthread = LUA_TTHREAD;
inline constexpr int lua_numtypes = LUA_NUMTYPES;
inline constexpr int lua_multret = LUA_MULTRET;
inline constexpr int lua_registryindex = LUA_REGISTRYINDEX;
inline constexpr int lua_ridx_mainthread = LUA_RIDX_MAINTHREAD;
inline constexpr int lua_ridx_globals = LUA_RIDX_GLOBALS;
inline constexpr int lua_ridx_last = LUA_RIDX_LAST;
inline constexpr int lua_minstack = LUA_MINSTACK;
inline constexpr int lua_opadd = LUA_OPADD;
inline constexpr int lua_opsub = LUA_OPSUB;
inline constexpr int lua_opmul = LUA_OPMUL;
inline constexpr int lua_opmod = LUA_OPMOD;
inline constexpr int lua_oppow = LUA_OPPOW;
inline constexpr int lua_opdiv = LUA_OPDIV;
inline constexpr int lua_opidiv = LUA_OPIDIV;
inline constexpr int lua_opband = LUA_OPBAND;
inline constexpr int lua_opbor = LUA_OPBOR;
inline constexpr int lua_opbxor = LUA_OPBXOR;
inline constexpr int lua_opshl = LUA_OPSHL;
inline constexpr int lua_opshr = LUA_OPSHR;
inline constexpr int lua_opunm = LUA_OPUNM;
inline constexpr int lua_opbnot = LUA_OPBNOT;
inline constexpr int lua_opeq = LUA_OPEQ;
inline constexpr int lua_oplt = LUA_OPLT;
inline constexpr int lua_ople = LUA_OPLE;
inline constexpr int lua_gcstop = LUA_GCSTOP;
inline constexpr int lua_gcrestart = LUA_GCRESTART;
inline constexpr int lua_gccollect = LUA_GCCOLLECT;
inline constexpr int lua_gccount = LUA_GCCOUNT;
inline constexpr int lua_gccountb = LUA_GCCOUNTB;
inline constexpr int lua_gcstep = LUA_GCSTEP;
inline constexpr int lua_gcsetpause = LUA_GCSETPAUSE;
inline constexpr int lua_gcsetstepmul = LUA_GCSETSTEPMUL;
inline constexpr int lua_gcisrunning = LUA_GCISRUNNING;
inline constexpr int lua_gcgen = LUA_GCGEN;
inline constexpr int lua_gcinc = LUA_GCINC;
inline constexpr int lua_hookcall = LUA_HOOKCALL;
inline constexpr int lua_hookret = LUA_HOOKRET;
inline constexpr int lua_hookline = LUA_HOOKLINE;
inline constexpr int lua_hookcount = LUA_HOOKCOUNT;
inline constexpr int lua_hooktailcall = LUA_HOOKTAILCALL;
inline constexpr int lua_maskcall = LUA_MASKCALL;
inline constexpr int lua_maskret = LUA_MASKRET;
inline constexpr int lua_maskline = LUA_MASKLINE;
inline constexpr int lua_maskcount = LUA_MASKCOUNT;
inline constexpr int lua_noref = LUA_NOREF;
inline constexpr int lua_refnil = LUA_REFNIL;
inline constexpr int lua_version_num = LUA_VERSION_NUM;
inline constexpr int lua_version_release_num = LUA_VERSION_RELEASE_NUM;
inline constexpr const char *lua_version_major = LUA_VERSION_MAJOR;
inline constexpr const char *lua_version_minor = LUA_VERSION_MINOR;
inline constexpr const char *lua_version_release = LUA_VERSION_RELEASE;
inline constexpr const char *lua_version = LUA_VERSION;
inline constexpr const char *lua_release = LUA_RELEASE;
inline constexpr const char *lua_copyright = LUA_COPYRIGHT;
inline constexpr const char *lua_authors = LUA_AUTHORS;
inline constexpr const char *lua_signature = LUA_SIGNATURE;
inline constexpr const char *lua_gname = LUA_GNAME;
inline constexpr const char *lua_loaded_table = LUA_LOADED_TABLE;
inline constexpr const char *lua_preload_table = LUA_PRELOAD_TABLE;
inline constexpr const char *lua_filehandle = LUA_FILEHANDLE;
inline constexpr const char *lua_colibname = LUA_COLIBNAME;
inline constexpr const char *lua_tablibname = LUA_TABLIBNAME;
inline constexpr const char *lua_iolibname = LUA_IOLIBNAME;
inline constexpr const char *lua_oslibname = LUA_OSLIBNAME;
inline constexpr const char *lua_strlibname = LUA_STRLIBNAME;
inline constexpr const char *lua_utf8libname = LUA_UTF8LIBNAME;
inline constexpr const char *lua_mathlibname = LUA_MATHLIBNAME;
inline constexpr const char *lua_dblibname = LUA_DBLIBNAME;
inline constexpr const char *lua_loadlibname = LUA_LOADLIBNAME;
inline int m_lua_upvalueindex(int i) { return LUA_REGISTRYINDEX - i; }
inline void m_lua_call(lua_State *L, int nargs, int nresults) { lua_call(L, nargs, nresults); }
inline int m_lua_pcall(lua_State *L, int nargs, int nresults, int msgh) { return lua_pcall(L, nargs, nresults, msgh); }
inline int m_lua_yield(lua_State *L, int nresults) { return lua_yield(L, nresults); }
inline void * m_lua_getextraspace(lua_State *L) { return lua_getextraspace(L); }
inline lua_Number m_lua_tonumber(lua_State *L, int index) { return lua_tonumber(L, index); }
inline lua_Integer m_lua_tointeger(lua_State *L, int index) { return lua_tointeger(L, index); }
inline void m_lua_pop(lua_State *L, int n) { lua_pop(L, n); }
inline void m_lua_newtable(lua_State *L) { lua_newtable(L); }
inline void m_lua_register(lua_State *L, const char *name, lua_CFunction f) { lua_register(L, name, f); }
inline void m_lua_pushcfunction(lua_State *L, lua_CFunction f) { lua_pushcfunction(L, f); }
inline bool m_lua_isfunction(lua_State *L, int index) { return lua_isfunction(L, index); }
inline bool m_lua_istable(lua_State *L, int index) { return lua_istable(L, index); }
inline bool m_lua_islightuserdata(lua_State *L, int index) { return lua_islightuserdata(L, index); }
inline bool m_lua_isnil(lua_State *L, int index) { return lua_isnil(L, index); }
inline bool m_lua_isboolean(lua_State *L, int index) { return lua_isboolean(L, index); }
inline bool m_lua_isthread(lua_State *L, int index) { return lua_isthread(L, index); }
inline bool m_lua_isnone(lua_State *L, int index) { return lua_isnone(L, index); }
inline bool m_lua_isnoneornil(lua_State *L, int index) { return lua_isnoneornil(L, index); }
inline const char * m_lua_pushliteral(lua_State *L, const char *s) { return lua_pushstring(L, s); }
inline void m_lua_pushglobaltable(lua_State *L) { lua_pushglobaltable(L); }
inline const char * m_lua_tostring(lua_State *L, int index) { return lua_tostring(L, index); }
inline void m_lua_insert(lua_State *L, int index) { lua_insert(L, index); }
inline void m_lua_remove(lua_State *L, int index) { lua_remove(L, index); }
inline void m_lua_replace(lua_State *L, int index) { lua_replace(L, index); }
inline void * m_lua_newuserdata(lua_State *L, std::size_t size) { return lua_newuserdata(L, size); }
inline int m_lua_getuservalue(lua_State *L, int index) { return lua_getuservalue(L, index); }
inline int m_lua_setuservalue(lua_State *L, int index) { return lua_setuservalue(L, index); }
inline void m_luaL_checkversion(lua_State *L) { luaL_checkversion(L); }
inline int m_luaL_loadfile(lua_State *L, const char *filename) { return luaL_loadfile(L, filename); }
inline void m_luaL_argcheck(lua_State *L, bool cond, int arg, const char *extramsg) { luaL_argcheck(L, cond, arg, extramsg); }
inline void m_luaL_argexpected(lua_State *L, bool cond, int arg, const char *tname) { luaL_argexpected(L, cond, arg, tname); }
inline const char * m_luaL_checkstring(lua_State *L, int arg) { return luaL_checkstring(L, arg); }
inline const char * m_luaL_optstring(lua_State *L, int arg, const char *d) { return luaL_optstring(L, arg, d); }
inline const char * m_luaL_typename(lua_State *L, int index) { return luaL_typename(L, index); }
inline int m_luaL_dofile(lua_State *L, const char *filename) { return luaL_dofile(L, filename); }
inline int m_luaL_dostring(lua_State *L, const char *s) { return luaL_dostring(L, s); }
inline int m_luaL_getmetatable(lua_State *L, const char *tname) { return luaL_getmetatable(L, tname); }
inline int m_luaL_loadbuffer(lua_State *L, const char *buff, std::size_t size, const char *name) { return luaL_loadbuffer(L, buff, size, name); }
inline void m_luaL_pushfail(lua_State *L) { luaL_pushfail(L); }
inline void m_luaL_addchar(luaL_Buffer *B, char c) { luaL_addchar(B, c); }
inline void m_luaL_addsize(luaL_Buffer *B, std::size_t s) { luaL_addsize(B, s); }
inline void m_luaL_buffsub(luaL_Buffer *B, std::size_t s) { luaL_buffsub(B, s); }
inline char * m_luaL_buffaddr(luaL_Buffer *B) { return luaL_buffaddr(B); }
inline std::size_t m_luaL_bufflen(luaL_Buffer *B) { return luaL_bufflen(B); }
inline char * m_luaL_prepbuffer(luaL_Buffer *B) { return luaL_prepbuffer(B); }
} // namespace lua_detail

#undef LUA_OK
#undef LUA_YIELD
#undef LUA_ERRRUN
#undef LUA_ERRSYNTAX
#undef LUA_ERRMEM
#undef LUA_ERRERR
#undef LUA_ERRFILE
#undef LUA_TNONE
#undef LUA_TNIL
#undef LUA_TBOOLEAN
#undef LUA_TLIGHTUSERDATA
#undef LUA_TNUMBER
#undef LUA_TSTRING
#undef LUA_TTABLE
#undef LUA_TFUNCTION
#undef LUA_TUSERDATA
#undef LUA_TTHREAD
#undef LUA_NUMTYPES
#undef LUA_MULTRET
#undef LUA_REGISTRYINDEX
#undef LUA_RIDX_MAINTHREAD
#undef LUA_RIDX_GLOBALS
#undef LUA_RIDX_LAST
#undef LUA_MINSTACK
#undef LUA_OPADD
#undef LUA_OPSUB
#undef LUA_OPMUL
#undef LUA_OPMOD
#undef LUA_OPPOW
#undef LUA_OPDIV
#undef LUA_OPIDIV
#undef LUA_OPBAND
#undef LUA_OPBOR
#undef LUA_OPBXOR
#undef LUA_OPSHL
#undef LUA_OPSHR
#undef LUA_OPUNM
#undef LUA_OPBNOT
#undef LUA_OPEQ
#undef LUA_OPLT
#undef LUA_OPLE
#undef LUA_GCSTOP
#undef LUA_GCRESTART
#undef LUA_GCCOLLECT
#undef LUA_GCCOUNT
#undef LUA_GCCOUNTB
#undef LUA_GCSTEP
#undef LUA_GCSETPAUSE
#undef LUA_GCSETSTEPMUL
#undef LUA_GCISRUNNING
#undef LUA_GCGEN
#undef LUA_GCINC
#undef LUA_HOOKCALL
#undef LUA_HOOKRET
#undef LUA_HOOKLINE
#undef LUA_HOOKCOUNT
#undef LUA_HOOKTAILCALL
#undef LUA_MASKCALL
#undef LUA_MASKRET
#undef LUA_MASKLINE
#undef LUA_MASKCOUNT
#undef LUA_NOREF
#undef LUA_REFNIL
#undef LUA_VERSION_NUM
#undef LUA_VERSION_RELEASE_NUM
#undef LUA_VERSION_MAJOR
#undef LUA_VERSION_MINOR
#undef LUA_VERSION_RELEASE
#undef LUA_VERSION
#undef LUA_RELEASE
#undef LUA_COPYRIGHT
#undef LUA_AUTHORS
#undef LUA_SIGNATURE
#undef LUA_GNAME
#undef LUA_LOADED_TABLE
#undef LUA_PRELOAD_TABLE
#undef LUA_FILEHANDLE
#undef LUA_COLIBNAME
#undef LUA_TABLIBNAME
#undef LUA_IOLIBNAME
#undef LUA_OSLIBNAME
#undef LUA_STRLIBNAME
#undef LUA_UTF8LIBNAME
#undef LUA_MATHLIBNAME
#undef LUA_DBLIBNAME
#undef LUA_LOADLIBNAME
#undef lua_upvalueindex
#undef lua_call
#undef lua_pcall
#undef lua_yield
#undef lua_getextraspace
#undef lua_tonumber
#undef lua_tointeger
#undef lua_pop
#undef lua_newtable
#undef lua_register
#undef lua_pushcfunction
#undef lua_isfunction
#undef lua_istable
#undef lua_islightuserdata
#undef lua_isnil
#undef lua_isboolean
#undef lua_isthread
#undef lua_isnone
#undef lua_isnoneornil
#undef lua_pushliteral
#undef lua_pushglobaltable
#undef lua_tostring
#undef lua_insert
#undef lua_remove
#undef lua_replace
#undef lua_newuserdata
#undef lua_getuservalue
#undef lua_setuservalue
#undef luaL_checkversion
#undef luaL_loadfile
#undef luaL_argcheck
#undef luaL_argexpected
#undef luaL_checkstring
#undef luaL_optstring
#undef luaL_typename
#undef luaL_dofile
#undef luaL_dostring
#undef luaL_getmetatable
#undef luaL_loadbuffer
#undef luaL_pushfail
#undef luaL_addchar
#undef luaL_addsize
#undef luaL_buffsub
#undef luaL_buffaddr
#undef luaL_bufflen
#undef luaL_prepbuffer
#undef luaL_newlibtable
#undef luaL_newlib

export
{
using ::lua_State;
using ::lua_Number;
using ::lua_Integer;
using ::lua_Unsigned;
using ::lua_KContext;
using ::lua_CFunction;
using ::lua_KFunction;
using ::lua_Reader;
using ::lua_Writer;
using ::lua_Alloc;
using ::lua_WarnFunction;
using ::lua_Debug;
using ::lua_Hook;
using ::luaL_Reg;
using ::luaL_Buffer;
using ::luaL_Stream;

using ::luaL_addgsub;
using ::luaL_addlstring;
using ::luaL_addstring;
using ::luaL_addvalue;
using ::luaL_argerror;
using ::luaL_buffinit;
using ::luaL_buffinitsize;
using ::luaL_callmeta;
using ::luaL_checkany;
using ::luaL_checkinteger;
using ::luaL_checklstring;
using ::luaL_checknumber;
using ::luaL_checkoption;
using ::luaL_checkstack;
using ::luaL_checktype;
using ::luaL_checkudata;
using ::luaL_checkversion_;
using ::luaL_error;
using ::luaL_execresult;
using ::luaL_fileresult;
using ::luaL_getmetafield;
using ::luaL_getsubtable;
using ::luaL_gsub;
using ::luaL_len;
using ::luaL_loadbufferx;
using ::luaL_loadfilex;
using ::luaL_loadstring;
using ::luaL_newmetatable;
using ::luaL_newstate;
using ::luaL_openlibs;
using ::luaL_optinteger;
using ::luaL_optlstring;
using ::luaL_optnumber;
using ::luaL_prepbuffsize;
using ::luaL_pushresult;
using ::luaL_pushresultsize;
using ::luaL_ref;
using ::luaL_requiref;
using ::luaL_setfuncs;
using ::luaL_setmetatable;
using ::luaL_testudata;
using ::luaL_tolstring;
using ::luaL_traceback;
using ::luaL_typeerror;
using ::luaL_unref;
using ::luaL_where;
using ::lua_absindex;
using ::lua_arith;
using ::lua_atpanic;
using ::lua_callk;
using ::lua_checkstack;
using ::lua_close;
using ::lua_closeslot;
using ::lua_closethread;
using ::lua_compare;
using ::lua_concat;
using ::lua_copy;
using ::lua_createtable;
using ::lua_dump;
using ::lua_error;
using ::lua_gc;
using ::lua_getallocf;
using ::lua_getfield;
using ::lua_getglobal;
using ::lua_gethook;
using ::lua_gethookcount;
using ::lua_gethookmask;
using ::lua_geti;
using ::lua_getinfo;
using ::lua_getiuservalue;
using ::lua_getlocal;
using ::lua_getmetatable;
using ::lua_getstack;
using ::lua_gettable;
using ::lua_gettop;
using ::lua_getupvalue;
using ::lua_iscfunction;
using ::lua_isinteger;
using ::lua_isnumber;
using ::lua_isstring;
using ::lua_isuserdata;
using ::lua_isyieldable;
using ::lua_len;
using ::lua_load;
using ::lua_newstate;
using ::lua_newthread;
using ::lua_newuserdatauv;
using ::lua_next;
using ::lua_pcallk;
using ::lua_pushboolean;
using ::lua_pushcclosure;
using ::lua_pushfstring;
using ::lua_pushinteger;
using ::lua_pushlightuserdata;
using ::lua_pushlstring;
using ::lua_pushnil;
using ::lua_pushnumber;
using ::lua_pushstring;
using ::lua_pushthread;
using ::lua_pushvalue;
using ::lua_pushvfstring;
using ::lua_rawequal;
using ::lua_rawget;
using ::lua_rawgeti;
using ::lua_rawgetp;
using ::lua_rawlen;
using ::lua_rawset;
using ::lua_rawseti;
using ::lua_rawsetp;
using ::lua_resetthread;
using ::lua_resume;
using ::lua_rotate;
using ::lua_setallocf;
using ::lua_setcstacklimit;
using ::lua_setfield;
using ::lua_setglobal;
using ::lua_sethook;
using ::lua_seti;
using ::lua_setiuservalue;
using ::lua_setlocal;
using ::lua_setmetatable;
using ::lua_settable;
using ::lua_settop;
using ::lua_setupvalue;
using ::lua_setwarnf;
using ::lua_status;
using ::lua_stringtonumber;
using ::lua_toboolean;
using ::lua_tocfunction;
using ::lua_toclose;
using ::lua_tointegerx;
using ::lua_tolstring;
using ::lua_tonumberx;
using ::lua_topointer;
using ::lua_tothread;
using ::lua_touserdata;
using ::lua_type;
using ::lua_typename;
using ::lua_upvalueid;
using ::lua_upvaluejoin;
using ::lua_version;
using ::lua_warning;
using ::lua_xmove;
using ::lua_yieldk;
using ::luaopen_base;
using ::luaopen_coroutine;
using ::luaopen_debug;
using ::luaopen_io;
using ::luaopen_math;
using ::luaopen_os;
using ::luaopen_package;
using ::luaopen_string;
using ::luaopen_table;
using ::luaopen_utf8;

inline constexpr int LUA_OK = lua_detail::lua_ok;
inline constexpr int LUA_YIELD = lua_detail::lua_yield;
inline constexpr int LUA_ERRRUN = lua_detail::lua_errrun;
inline constexpr int LUA_ERRSYNTAX = lua_detail::lua_errsyntax;
inline constexpr int LUA_ERRMEM = lua_detail::lua_errmem;
inline constexpr int LUA_ERRERR = lua_detail::lua_errerr;
inline constexpr int LUA_ERRFILE = lua_detail::lua_errfile;
inline constexpr int LUA_TNONE = lua_detail::lua_tnone;
inline constexpr int LUA_TNIL = lua_detail::lua_tnil;
inline constexpr int LUA_TBOOLEAN = lua_detail::lua_tboolean;
inline constexpr int LUA_TLIGHTUSERDATA = lua_detail::lua_tlightuserdata;
inline constexpr int LUA_TNUMBER = lua_detail::lua_tnumber;
inline constexpr int LUA_TSTRING = lua_detail::lua_tstring;
inline constexpr int LUA_TTABLE = lua_detail::lua_ttable;
inline constexpr int LUA_TFUNCTION = lua_detail::lua_tfunction;
inline constexpr int LUA_TUSERDATA = lua_detail::lua_tuserdata;
inline constexpr int LUA_TTHREAD = lua_detail::lua_tthread;
inline constexpr int LUA_NUMTYPES = lua_detail::lua_numtypes;
inline constexpr int LUA_MULTRET = lua_detail::lua_multret;
inline constexpr int LUA_REGISTRYINDEX = lua_detail::lua_registryindex;
inline constexpr int LUA_RIDX_MAINTHREAD = lua_detail::lua_ridx_mainthread;
inline constexpr int LUA_RIDX_GLOBALS = lua_detail::lua_ridx_globals;
inline constexpr int LUA_RIDX_LAST = lua_detail::lua_ridx_last;
inline constexpr int LUA_MINSTACK = lua_detail::lua_minstack;
inline constexpr int LUA_OPADD = lua_detail::lua_opadd;
inline constexpr int LUA_OPSUB = lua_detail::lua_opsub;
inline constexpr int LUA_OPMUL = lua_detail::lua_opmul;
inline constexpr int LUA_OPMOD = lua_detail::lua_opmod;
inline constexpr int LUA_OPPOW = lua_detail::lua_oppow;
inline constexpr int LUA_OPDIV = lua_detail::lua_opdiv;
inline constexpr int LUA_OPIDIV = lua_detail::lua_opidiv;
inline constexpr int LUA_OPBAND = lua_detail::lua_opband;
inline constexpr int LUA_OPBOR = lua_detail::lua_opbor;
inline constexpr int LUA_OPBXOR = lua_detail::lua_opbxor;
inline constexpr int LUA_OPSHL = lua_detail::lua_opshl;
inline constexpr int LUA_OPSHR = lua_detail::lua_opshr;
inline constexpr int LUA_OPUNM = lua_detail::lua_opunm;
inline constexpr int LUA_OPBNOT = lua_detail::lua_opbnot;
inline constexpr int LUA_OPEQ = lua_detail::lua_opeq;
inline constexpr int LUA_OPLT = lua_detail::lua_oplt;
inline constexpr int LUA_OPLE = lua_detail::lua_ople;
inline constexpr int LUA_GCSTOP = lua_detail::lua_gcstop;
inline constexpr int LUA_GCRESTART = lua_detail::lua_gcrestart;
inline constexpr int LUA_GCCOLLECT = lua_detail::lua_gccollect;
inline constexpr int LUA_GCCOUNT = lua_detail::lua_gccount;
inline constexpr int LUA_GCCOUNTB = lua_detail::lua_gccountb;
inline constexpr int LUA_GCSTEP = lua_detail::lua_gcstep;
inline constexpr int LUA_GCSETPAUSE = lua_detail::lua_gcsetpause;
inline constexpr int LUA_GCSETSTEPMUL = lua_detail::lua_gcsetstepmul;
inline constexpr int LUA_GCISRUNNING = lua_detail::lua_gcisrunning;
inline constexpr int LUA_GCGEN = lua_detail::lua_gcgen;
inline constexpr int LUA_GCINC = lua_detail::lua_gcinc;
inline constexpr int LUA_HOOKCALL = lua_detail::lua_hookcall;
inline constexpr int LUA_HOOKRET = lua_detail::lua_hookret;
inline constexpr int LUA_HOOKLINE = lua_detail::lua_hookline;
inline constexpr int LUA_HOOKCOUNT = lua_detail::lua_hookcount;
inline constexpr int LUA_HOOKTAILCALL = lua_detail::lua_hooktailcall;
inline constexpr int LUA_MASKCALL = lua_detail::lua_maskcall;
inline constexpr int LUA_MASKRET = lua_detail::lua_maskret;
inline constexpr int LUA_MASKLINE = lua_detail::lua_maskline;
inline constexpr int LUA_MASKCOUNT = lua_detail::lua_maskcount;
inline constexpr int LUA_NOREF = lua_detail::lua_noref;
inline constexpr int LUA_REFNIL = lua_detail::lua_refnil;
inline constexpr int LUA_VERSION_NUM = lua_detail::lua_version_num;
inline constexpr int LUA_VERSION_RELEASE_NUM = lua_detail::lua_version_release_num;
inline constexpr const char *LUA_VERSION_MAJOR = lua_detail::lua_version_major;
inline constexpr const char *LUA_VERSION_MINOR = lua_detail::lua_version_minor;
inline constexpr const char *LUA_VERSION_RELEASE = lua_detail::lua_version_release;
inline constexpr const char *LUA_VERSION = lua_detail::lua_version;
inline constexpr const char *LUA_RELEASE = lua_detail::lua_release;
inline constexpr const char *LUA_COPYRIGHT = lua_detail::lua_copyright;
inline constexpr const char *LUA_AUTHORS = lua_detail::lua_authors;
inline constexpr const char *LUA_SIGNATURE = lua_detail::lua_signature;
inline constexpr const char *LUA_GNAME = lua_detail::lua_gname;
inline constexpr const char *LUA_LOADED_TABLE = lua_detail::lua_loaded_table;
inline constexpr const char *LUA_PRELOAD_TABLE = lua_detail::lua_preload_table;
inline constexpr const char *LUA_FILEHANDLE = lua_detail::lua_filehandle;
inline constexpr const char *LUA_COLIBNAME = lua_detail::lua_colibname;
inline constexpr const char *LUA_TABLIBNAME = lua_detail::lua_tablibname;
inline constexpr const char *LUA_IOLIBNAME = lua_detail::lua_iolibname;
inline constexpr const char *LUA_OSLIBNAME = lua_detail::lua_oslibname;
inline constexpr const char *LUA_STRLIBNAME = lua_detail::lua_strlibname;
inline constexpr const char *LUA_UTF8LIBNAME = lua_detail::lua_utf8libname;
inline constexpr const char *LUA_MATHLIBNAME = lua_detail::lua_mathlibname;
inline constexpr const char *LUA_DBLIBNAME = lua_detail::lua_dblibname;
inline constexpr const char *LUA_LOADLIBNAME = lua_detail::lua_loadlibname;

inline int lua_upvalueindex(int i) { return lua_detail::m_lua_upvalueindex(i); }
inline void lua_call(lua_State *L, int nargs, int nresults) { lua_detail::m_lua_call(L, nargs, nresults); }
inline int lua_pcall(lua_State *L, int nargs, int nresults, int msgh) { return lua_detail::m_lua_pcall(L, nargs, nresults, msgh); }
inline int lua_yield(lua_State *L, int nresults) { return lua_detail::m_lua_yield(L, nresults); }
inline void * lua_getextraspace(lua_State *L) { return lua_detail::m_lua_getextraspace(L); }
inline lua_Number lua_tonumber(lua_State *L, int index) { return lua_detail::m_lua_tonumber(L, index); }
inline lua_Integer lua_tointeger(lua_State *L, int index) { return lua_detail::m_lua_tointeger(L, index); }
inline void lua_pop(lua_State *L, int n) { lua_detail::m_lua_pop(L, n); }
inline void lua_newtable(lua_State *L) { lua_detail::m_lua_newtable(L); }
inline void lua_register(lua_State *L, const char *name, lua_CFunction f) { lua_detail::m_lua_register(L, name, f); }
inline void lua_pushcfunction(lua_State *L, lua_CFunction f) { lua_detail::m_lua_pushcfunction(L, f); }
inline bool lua_isfunction(lua_State *L, int index) { return lua_detail::m_lua_isfunction(L, index); }
inline bool lua_istable(lua_State *L, int index) { return lua_detail::m_lua_istable(L, index); }
inline bool lua_islightuserdata(lua_State *L, int index) { return lua_detail::m_lua_islightuserdata(L, index); }
inline bool lua_isnil(lua_State *L, int index) { return lua_detail::m_lua_isnil(L, index); }
inline bool lua_isboolean(lua_State *L, int index) { return lua_detail::m_lua_isboolean(L, index); }
inline bool lua_isthread(lua_State *L, int index) { return lua_detail::m_lua_isthread(L, index); }
inline bool lua_isnone(lua_State *L, int index) { return lua_detail::m_lua_isnone(L, index); }
inline bool lua_isnoneornil(lua_State *L, int index) { return lua_detail::m_lua_isnoneornil(L, index); }
inline const char * lua_pushliteral(lua_State *L, const char *s) { return lua_detail::m_lua_pushliteral(L, s); }
inline void lua_pushglobaltable(lua_State *L) { lua_detail::m_lua_pushglobaltable(L); }
inline const char * lua_tostring(lua_State *L, int index) { return lua_detail::m_lua_tostring(L, index); }
inline void lua_insert(lua_State *L, int index) { lua_detail::m_lua_insert(L, index); }
inline void lua_remove(lua_State *L, int index) { lua_detail::m_lua_remove(L, index); }
inline void lua_replace(lua_State *L, int index) { lua_detail::m_lua_replace(L, index); }
inline void * lua_newuserdata(lua_State *L, std::size_t size) { return lua_detail::m_lua_newuserdata(L, size); }
inline int lua_getuservalue(lua_State *L, int index) { return lua_detail::m_lua_getuservalue(L, index); }
inline int lua_setuservalue(lua_State *L, int index) { return lua_detail::m_lua_setuservalue(L, index); }
inline void luaL_checkversion(lua_State *L) { lua_detail::m_luaL_checkversion(L); }
inline int luaL_loadfile(lua_State *L, const char *filename) { return lua_detail::m_luaL_loadfile(L, filename); }
inline void luaL_argcheck(lua_State *L, bool cond, int arg, const char *extramsg) { lua_detail::m_luaL_argcheck(L, cond, arg, extramsg); }
inline void luaL_argexpected(lua_State *L, bool cond, int arg, const char *tname) { lua_detail::m_luaL_argexpected(L, cond, arg, tname); }
inline const char * luaL_checkstring(lua_State *L, int arg) { return lua_detail::m_luaL_checkstring(L, arg); }
inline const char * luaL_optstring(lua_State *L, int arg, const char *d) { return lua_detail::m_luaL_optstring(L, arg, d); }
inline const char * luaL_typename(lua_State *L, int index) { return lua_detail::m_luaL_typename(L, index); }
inline int luaL_dofile(lua_State *L, const char *filename) { return lua_detail::m_luaL_dofile(L, filename); }
inline int luaL_dostring(lua_State *L, const char *s) { return lua_detail::m_luaL_dostring(L, s); }
inline int luaL_getmetatable(lua_State *L, const char *tname) { return lua_detail::m_luaL_getmetatable(L, tname); }
inline int luaL_loadbuffer(lua_State *L, const char *buff, std::size_t size, const char *name) { return lua_detail::m_luaL_loadbuffer(L, buff, size, name); }
inline void luaL_pushfail(lua_State *L) { lua_detail::m_luaL_pushfail(L); }
inline void luaL_addchar(luaL_Buffer *B, char c) { lua_detail::m_luaL_addchar(B, c); }
inline void luaL_addsize(luaL_Buffer *B, std::size_t s) { lua_detail::m_luaL_addsize(B, s); }
inline void luaL_buffsub(luaL_Buffer *B, std::size_t s) { lua_detail::m_luaL_buffsub(B, s); }
inline char * luaL_buffaddr(luaL_Buffer *B) { return lua_detail::m_luaL_buffaddr(B); }
inline std::size_t luaL_bufflen(luaL_Buffer *B) { return lua_detail::m_luaL_bufflen(B); }
inline char * luaL_prepbuffer(luaL_Buffer *B) { return lua_detail::m_luaL_prepbuffer(B); }

/// A table sized for `functions` (luaL_newlibtable), then those functions in
/// it (luaL_newlib): `static const luaL_Reg lib[] = {{"f", f}, {nullptr, nullptr}};`
template <std::size_t N>
inline void luaL_newlibtable(lua_State *L, const luaL_Reg (&)[N])
{
    lua_createtable(L, 0, static_cast<int>(N - 1));
}
template <std::size_t N>
inline void luaL_newlib(lua_State *L, const luaL_Reg (&functions)[N])
{
    luaL_checkversion(L);
    luaL_newlibtable(L, functions);
    luaL_setfuncs(L, functions, 0);
}
}
