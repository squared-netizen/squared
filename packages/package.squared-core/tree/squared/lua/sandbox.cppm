// sq.lua's sandbox: a Lua 5.4 state on a budget, the environment people's
// Lua runs in, and the settings-file reader. The SDK's rule for Lua
// (docs/developer/sdk-tools.md): people write Lua, sandboxed; a settings file
// holds values only. sqedit's recipes and sqmake's build files both run here
// (docs/plans/extensions.md, Sprint 5).
module;

struct lua_State;
struct lua_Debug;

export module sq.lua:sandbox;

import sq.data;
import sq.errors;
import std;

export namespace sq::lua
{

/** @brief Why Lua did not run, or did not finish; `None` when it did. */
enum class LuaErrorCode : std::uint8_t {
    None,
    /// No Lua state could be made (no memory at all).
    NoState,
    /// The code did not compile (`message`: Lua's, with its line).
    Syntax,
    /// It raised an error (`message`: Lua's, with its line).
    Runtime,
    /// It wanted more memory than its budget.
    MemoryCap,
    /// It ran more steps than its budget (`message`: the line it was on).
    StepCap,
    /// A settings file held what is not a value (a function, a table that is
    /// neither a list nor a record), or called something.
    NotSettings,
};

/** @brief Fixed text for `code` (what `LuaError::what()` gives). */
[[nodiscard]] constexpr const char *describe( LuaErrorCode code ) noexcept
{
    switch( code ) {
        case LuaErrorCode::None:
            return "no error";
        case LuaErrorCode::NoState:
            return "no memory for a Lua state";
        case LuaErrorCode::Syntax:
            return "the Lua does not compile";
        case LuaErrorCode::Runtime:
            return "the Lua raised an error";
        case LuaErrorCode::MemoryCap:
            return "the Lua wanted more memory than it may use";
        case LuaErrorCode::StepCap:
            return "the Lua ran more steps than it may";
        case LuaErrorCode::NotSettings:
            return "a settings file may hold values only";
    }
    return "unknown Lua error";
}

/** @brief Why Lua failed: sq.errors' shape. */
using LuaError = errors::Error<LuaErrorCode>;
/** @brief A `T`, or the LuaError that kept it from being had. */
template<class T>
using LuaResult = errors::Result<T, LuaErrorCode>;

/**
 * @brief What one Lua state may spend. sqedit's recipes over all of squared
 * peak at about 1.3 MB and 140 thousand steps, squared's own build.lua at
 * 348 KB and 209 thousand: these leave hundreds of times that, and still stop
 * a runaway (a loop that never ends, a table that grows forever) in about a
 * second.
 */
struct Budget final
{
        /// Bytes of Lua heap.
        std::size_t memory = std::size_t{ 64 } << 20U;
        /// VM instructions, counted every `step_every`.
        std::uint64_t steps = 100'000'000;
        std::uint32_t step_every = 10'000;
};

/** @brief A C function Lua calls (`lua_CFunction`). */
using Function = int ( * )( ::lua_State * );

/**
 * @brief One of a tool's own functions in the environment: `name`, and
 * `context`, which the function reads back with `context( L )`.
 */
struct ApiFunction final
{
        std::string_view name;
        Function function = nullptr;
        void *context = nullptr;
};

/** @brief Says a Sandbox borrows a host's state: `Sandbox sandbox( sq::lua::borrowed, L );`. */
struct Borrowed final
{};
inline constexpr Borrowed borrowed{};

/** @brief The `context` of the ApiFunction that Lua is calling now. */
[[nodiscard]] void *context( ::lua_State *state ) noexcept;

/**
 * @brief A Lua state and the environment people's Lua runs in: Lua's safe
 * libraries (string, table, math, utf8), the base functions that reach
 * nothing outside the state, `os.getenv`, and the tool's own functions. No
 * `io`, `require`, `load`, `dofile`, `debug` or `coroutine`; code is text,
 * never bytecode.
 *
 * Made on a Budget (its own state), the state is closed with it, and the
 * budget holds: past the memory cap Lua is told there is no memory, past the
 * step cap the run stops, and from then on at every step, so `pcall` cannot
 * catch the stop and carry on. Borrowed (a host's state, for a tool embedded
 * in another program), the allocator and hook are the host's: no budget, and
 * the state is left open.
 *
 * Not movable: the state's allocator holds the Sandbox's address.
 */
class Sandbox final
{
    public:
        /** @brief A state of its own, on `budget`. `valid()` false: no memory for one. */
        explicit Sandbox( Budget budget = {} ) noexcept;
        /** @brief The environment in `host`'s state, which stays the host's (no budget). */
        Sandbox( Borrowed borrowed, ::lua_State *host ) noexcept;
        ~Sandbox();
        Sandbox( const Sandbox & ) = delete;
        Sandbox &operator=( const Sandbox & ) = delete;
        Sandbox( Sandbox && ) = delete;
        Sandbox &operator=( Sandbox && ) = delete;

        /** @brief Whether there is a state (false: a budget's could not be made). */
        [[nodiscard]] bool valid() const noexcept { return state_ != nullptr; }
        /** @brief The state, for the tool's own functions; nullptr when not valid(). */
        [[nodiscard]] ::lua_State *state() const noexcept { return state_; }

        /** @brief Puts `functions` in the environment by name; a later one of a name wins. */
        void add( std::span<const ApiFunction> functions ) noexcept;

        /**
         * @brief Runs `code` (text; `name` says where it came from, as
         * "@build.lua" or "=prelude") in the environment. `message`, when
         * given, gets Lua's own words for a failure, with the line.
         */
        [[nodiscard]] LuaResult<void> run( std::string_view code, std::string_view name,
                                           std::string *message = nullptr );

        /**
         * @brief Pushes the environment table onto the state's stack, for a
         * tool that keeps its own references or runs chunks itself.
         */
        void push_environment() const noexcept;

        /** @brief Bytes of Lua heap in use now; 0 when borrowed. */
        [[nodiscard]] std::size_t memory_used() const noexcept { return used_; }
        /** @brief Steps run so far (to `step_every`); 0 when borrowed. */
        [[nodiscard]] std::uint64_t steps_used() const noexcept { return steps_; }
        /** @brief Whether a run went past the step cap: every later run is refused. */
        [[nodiscard]] bool past_steps() const noexcept { return past_steps_; }

    private:
        void make_environment() noexcept;
        static void *allocate( void *self, void *ptr, std::size_t old_size,
                               std::size_t new_size ) noexcept;
        static void count_steps( ::lua_State *state, ::lua_Debug *debug );

        ::lua_State *state_ = nullptr;
        Budget budget_;
        std::size_t used_ = 0;
        std::uint64_t steps_ = 0;
        int environment_ = 0;
        bool owned_ = false;
        bool refused_memory_ = false;
        bool past_steps_ = false;
};

/**
 * @brief Reads a settings file: `code` run in an empty environment with no
 * functions, so it can only set values. Its globals come back as a record:
 * strings, numbers, booleans, and tables that are lists (keys 1 to n) or
 * records (string keys). Anything else, or a call, is NotSettings.
 */
[[nodiscard]] LuaResult<data::JsonValue> read_settings( std::string_view code,
                                                        std::string_view name,
                                                        std::string *message = nullptr,
                                                        Budget budget = {} );

} // namespace sq::lua
