module;

#include <assert.h>

export module sq.messaging:harness;

export import :telegraph;
import sq.memory;
import sq.time;
import std;

export namespace sq::messaging
{

/** @brief Asks a `Harness` for no thread: the UI calls `turn()` once a frame. */
struct OnUiThread
{
        explicit OnUiThread() = default;
};
inline constexpr OnUiThread on_ui_thread{};

/**
 * @brief The names of `keys`, for a model's `takes` and `hears`:
 *
 *     static constexpr auto takes = sq::messaging::names_of( git_refresh, git_commit );
 *     static constexpr auto hears = sq::messaging::names_of( workspace_opened );
 *
 * What a model takes, it alone is sent (`do`, `set`); what it hears, any
 * number of models may (`event`, `state`). A model that says no `takes` is
 * sent what no other takes: one of those to an app.
 */
template<typename... K>
    requires( is_key<std::remove_cvref_t<K>> && ... )
[[nodiscard]] consteval std::array<Name, sizeof...( K )> names_of( const K &...keys ) noexcept
{
    return { keys.name()... };
}

/**
 * @brief A model: it takes what the UI and other models send. Its other hooks are optional:
 * `start(Telegraph&)`, `tick(Telegraph&, double seconds)`,
 * `readable(Telegraph&, int fd)` (a descriptor it watches, `Telegraph::watch`,
 * has something to read or has closed),
 * `low_memory(Telegraph&)`, `background(Telegraph&)` (save here),
 * `foreground(Telegraph&, std::uint64_t elapsed_milliseconds)`, and for
 * timers the pair `std::optional<sq::time::TimePoint> wake_at()` (when it
 * next needs a turn; a `DeadlineQueue`'s `next_due()`) and
 * `due(Telegraph&, sq::time::TimePoint now)` (that time has come).
 */
template<typename M>
concept TelegraphModel = requires( M &model, Telegraph &telegraph, const Received &received ) {
    model.receive( telegraph, received );
};

/**
 * @brief A model that runs its own loop, on a thread of its own: it has
 * `main_loop( Telegraph & )`, which asks for each telegram with
 * `telegraph.next()` until there is none, and then returns. It needs no
 * `receive`, and cannot be a part of a `Composite`: a thread has one loop.
 */
template<typename M>
concept LoopModel = requires( M &model, Telegraph &telegraph ) { model.main_loop( telegraph ); };

namespace detail
{

/// A wrapper's model (sq::detail::Saving), or the model itself.
template<typename M>
struct ModelIn
{
        using type = M;
};
template<typename M>
    requires requires { typename M::Model; }
struct ModelIn<M>
{
        using type = typename M::Model;
};

/// A list of names a model says, as it says it (`takes`, `hears`).
template<typename L>
concept NameList =
    std::ranges::contiguous_range<L> && std::same_as<std::ranges::range_value_t<L>, Name>;

/// A type's name as the compiler writes it, `sqide::Git`,
/// `sq::messaging::Composite<sqide::Git, sqide::Runner>`.
template<typename T>
[[nodiscard]] consteval std::string_view type_text() noexcept
{
    const std::string_view text = __PRETTY_FUNCTION__;
    const std::size_t from = text.find( "T = " ) + 4;
    return text.substr( from, text.rfind( ']' ) - from );
}

/// Names the calling thread, as `top -H` and a debugger show it (15 characters at most).
void name_this_thread( const char *name ) noexcept;

/// What a model goes by, from what it says of itself.
template<typename M>
[[nodiscard]] constexpr ModelNames goes_by() noexcept
{
    using T = typename ModelIn<M>::type;
    ModelNames names;
    names.type = type_text<T>();
    if constexpr( requires { requires NameList<decltype( T::takes )>; } ) {
        names.takes = T::takes;
        if constexpr( requires { T::takes_rest; } ) {
            names.rest = T::takes_rest;
        }
    } else {
        names.rest = true;
    }
    if constexpr( requires { requires NameList<decltype( T::hears )>; } ) {
        names.hears = T::hears;
    }
    if constexpr( requires { std::span<const ServiceKind>( T::provides ); } ) {
        names.provides = T::provides;
    }
    if constexpr( requires { std::span<const Tag>( T::tags ); } ) {
        names.tags = T::tags;
    }
    return names;
}

/// The settings a model asks for its harness, or the defaults.
template<typename M>
[[nodiscard]] constexpr HarnessSettings settings_of() noexcept
{
    using T = typename ModelIn<M>::type;
    if constexpr( requires { HarnessSettings( T::harness ); } ) {
        return T::harness;
    } else {
        return {};
    }
}

/// Whether it is made of parts, which may hear each other.
template<typename M>
inline constexpr bool has_parts = requires { ModelIn<M>::type::part_count; };

/// Names the calling thread after its model's type (`type_text`).
void name_this_thread_after( std::string_view type ) noexcept;

/// Whole milliseconds from `now` until `at`, rounded up: 0 when it has come.
[[nodiscard]] int milliseconds_until( time::TimePoint at, time::TimePoint now ) noexcept;

/// The earlier of two timeouts in milliseconds, -1 meaning none.
[[nodiscard]] constexpr int earliest( int first, int second ) noexcept
{
    if( first < 0 ) {
        return second;
    }
    if( second < 0 ) {
        return first;
    }
    return first < second ? first : second;
}

/// When a model's `tick` is due; its steps measured by a `time::Timepiece`.
class TickClock final
{
    public:
        /** @brief Milliseconds from `now` until the next tick: 0 when due, -1 when there is none. */
        [[nodiscard]] int until_due( std::uint32_t interval_ms, time::TimePoint now ) noexcept;

        /** @brief A tick happens at `now`: the seconds since the last, at most a quarter second. */
        [[nodiscard]] double take( time::TimePoint now ) noexcept;

    private:
        time::Timepiece time_;
        time::TimePoint next_{};
        std::uint32_t interval_ms_ = 0;
};

template<typename... Args>
inline constexpr bool starts_on_ui_thread = false;
template<typename First, typename... Rest>
inline constexpr bool starts_on_ui_thread<First, Rest...> =
    std::is_same_v<std::remove_cvref_t<First>, OnUiThread>;

} // namespace detail

/**
 * @brief Runs one model: its thread, its sleep, its turns, its line to the
 * UI. An app has one for each model it launches (`App::launch`); nothing in
 * a model's own code deals with a thread.
 *
 * The model is made on its thread, from the arguments (copied, as
 * `std::thread` copies them: `std::ref` for a reference), and it sleeps
 * between turns until the UI or another model sends, Android's lifecycle
 * reaches it, a `tick` is due, or its `wake_at()` time comes. A turn is
 * `deliver`, then `tick` if due, then `due` if its time has come; the clock
 * is read once a turn. Each turn starts with its scratch (`sq::scratch()`)
 * taken back. A `LoopModel` runs its own loop instead, and the same happens
 * as it asks for its next telegram.
 *
 * With `on_ui_thread` it has no thread: the UI calls `turn()`, and a turn
 * shares the frame's scratch.
 *
 * The destructor asks the model to quit (it saves, in `background`), wakes
 * it, and waits for its thread: the model is destroyed on the thread it
 * lived on. The model lives inside the harness, not on a stack.
 */
template<typename M>
class Harness final
{
        static_assert(
            TelegraphModel<M> || LoopModel<M>,
            "a model has receive(Telegraph&, const Received&), or main_loop(Telegraph&)" );

    public:
        // NOLINTBEGIN(cppcoreguidelines-missing-std-forward): `args` is
        // forwarded into the lambda's init-capture below, which clang-tidy 18
        // does not see. The blank line keeps this out of the API reference.

        /** @brief The model on its own thread, made there from `args`, at `lane` (`Dispatcher::open`). */
        template<typename... Args>
            requires( !detail::starts_on_ui_thread<Args...> )
        explicit Harness( Dispatcher &dispatcher, detail::Lane &lane, Args &&...args ) noexcept
            // NOLINTEND(cppcoreguidelines-missing-std-forward)
            : dispatcher_( dispatcher )
            , lane_( lane )
            , telegraph_( dispatcher, lane )
        {
            claim();
            lane_.threaded = true; // before the thread starts, so it sees it
            // A thread that cannot be made is unrecoverable at start: std::thread
            // throws, and noexcept makes that a terminate.
            auto body = [this, ... copied = std::forward<Args>( args )]() mutable noexcept {
                detail::name_this_thread_after(
                    detail::type_text<typename detail::ModelIn<M>::type>() );
                // sq::scratch() on this thread is the model's own, taken
                // back at each turn; its pages go when the thread ends.
                const ScratchThread scratch;
                model_.emplace( std::move( copied )... );
                run();
                model_.reset();
            };
            thread_ = std::thread( std::move( body ) );
        }

        /** @brief The model on the UI thread, made now: call `turn()` once a frame (ticks and timers run there). */
        template<typename... Args>
        Harness( Dispatcher &dispatcher, detail::Lane &lane, OnUiThread /*on_ui_thread*/,
                 Args &&...args ) noexcept
            : dispatcher_( dispatcher )
            , lane_( lane )
            , telegraph_( dispatcher, lane )
        {
            static_assert( !LoopModel<M>, "a model with a main_loop has a thread of its own" );
            claim();
            model_.emplace( std::forward<Args>( args )... );
            telegraph_.start( *model_ );
        }

        /** @brief The model at a line made on its own (a test's), which stays when it ends. */
        template<typename... Args>
        explicit Harness( TelegraphLine &line, Args &&...args ) noexcept
            : Harness( line.dispatcher_, line.lane_, std::forward<Args>( args )... )
        {
            keeps_lane_ = true;
        }

        Harness( const Harness & ) = delete;
        Harness &operator=( const Harness & ) = delete;
        Harness( Harness && ) = delete;
        Harness &operator=( Harness && ) = delete;

        ~Harness()
        {
            dispatcher_.quit( lane_ );
            if( thread_.joinable() ) {
                thread_.join();
            } else {
                turn(); // the model saves, inline
                model_.reset();
            }
            lane_.threaded = false;
            lane_.has_runner = false;
            lane_.reads = false;
            lane_.watched_count = 0;
            if( !keeps_lane_ ) {
                dispatcher_.close( lane_ );
            }
        }

        /**
         * @brief Inline only: one turn of the model, on the UI thread. The
         * telegrams it handled; 0 once it has quit.
         */
        std::uint32_t turn() noexcept
        {
            assert( !thread_.joinable() && "the model has its own thread" );
            if constexpr( TelegraphModel<M> ) {
                if( telegraph_.quitting() ) {
                    return 0;
                }
                const std::uint32_t handled = telegraph_.deliver( *model_ );
                if( !telegraph_.quitting() ) {
                    telegraph_.look_at_watched();
                    telegraph_.read_watched( *model_ );
                    static_cast<void>( after_deliver( telegraph_ ) );
                }
                return handled;
            } else {
                return 0;
            }
        }

        /** @brief Whether the model runs on its own thread. */
        [[nodiscard]] bool threaded() const noexcept { return thread_.joinable(); }

    private:
        void claim() noexcept
        {
            assert( !lane_.has_runner && "one Harness to a line" );
            lane_.has_runner = true;
            lane_.reads = requires( M &model, Telegraph &t ) { model.readable( t, 0 ); };
            lane_.parts = detail::has_parts<M>;
        }

        // The model's thread: turns, and sleep between them.
        void run() noexcept
        {
            telegraph_.start( *model_ );
            if constexpr( LoopModel<M> ) {
                telegraph_.harness_ = this;
                telegraph_.between_ = &Harness::between;
                model_->main_loop( telegraph_ );
                assert( telegraph_.asked_to_end() &&
                        "a main_loop goes on until next() gives nothing" );
                finish_loop();
            } else {
                for( ;; ) {
                    reset_scratch(); // a turn starts: the last one's scratch is taken back
                    telegraph_.deliver( *model_ );
                    if( telegraph_.quitting() ) {
                        break;
                    }
                    telegraph_.read_watched( *model_ );
                    telegraph_.idle( after_deliver( telegraph_ ) );
                }
            }
        }

        // Between two telegrams of a model's own loop: what a turn does but
        // `receive`. The milliseconds until the next timer.
        static int between( void *harness, Telegraph &telegraph ) noexcept
        {
            auto &self = *static_cast<Harness *>( harness );
            reset_scratch();
            telegraph.lifecycle( *self.model_ );
            if( telegraph.quitting() ) {
                return 0;
            }
            telegraph.look_at_watched();
            telegraph.read_watched( *self.model_ );
            return self.after_deliver( telegraph );
        }

        // A loop that returned early (a long turn that looked at
        // asked_to_end) still saves; one that returned for no reason waits
        // here, taking nothing, until the app ends it.
        void finish_loop() noexcept
        {
            while( !telegraph_.quitting() ) {
                telegraph_.lifecycle( *model_ );
                if( !telegraph_.quitting() ) {
                    telegraph_.idle( -1 );
                }
            }
        }

        // The rest of a turn: the tick if due, then the timers if due. The
        // milliseconds until the next of either, -1 for neither.
        int after_deliver( Telegraph &telegraph ) noexcept
        {
            const time::TimePoint now = time::now(); // one clock read a turn
            const int until_tick = tick_if_due( telegraph, now );
            return detail::earliest( until_tick, timers_if_due( telegraph, now ) );
        }

        int tick_if_due( Telegraph &telegraph, time::TimePoint now ) noexcept
        {
            if constexpr( requires { model_->tick( telegraph, 0.0 ); } ) {
                const std::uint32_t interval = telegraph.tick_interval();
                if( clock_.until_due( interval, now ) == 0 ) {
                    model_->tick( telegraph, clock_.take( now ) );
                }
                return clock_.until_due( interval, now );
            } else {
                return -1;
            }
        }

        int timers_if_due( Telegraph &telegraph, time::TimePoint now ) noexcept
        {
            if constexpr( requires { model_->wake_at(); } ) {
                constexpr bool has_due = requires { model_->due( telegraph, now ); };
                static_assert( has_due, "a model with wake_at() has due(Telegraph&, TimePoint)" );
                std::optional<time::TimePoint> at = model_->wake_at();
                if( at && *at <= now ) {
                    model_->due( telegraph, now );
                    at = model_->wake_at();
                }
                return at ? detail::milliseconds_until( *at, now ) : -1;
            } else {
                return -1;
            }
        }

        Dispatcher &dispatcher_;
        detail::Lane &lane_;
        Telegraph telegraph_;
        std::optional<M> model_;
        detail::TickClock clock_;
        std::thread thread_;
        bool keeps_lane_ = false;
};

template<typename M, typename... Args>
std::expected<std::unique_ptr<Harness<M>>, LaunchRefusal> Dispatcher::launch( Args &&...args )
{
    return open( detail::goes_by<M>(), detail::settings_of<M>() )
        .transform( [&]( detail::Lane *lane ) {
            return std::make_unique<Harness<M>>( *this, *lane, std::forward<Args>( args )... );
        } );
}

/** @brief The harness's name until 1.83.0. */
template<typename M>
using ModelRunner = Harness<M>;

} // namespace sq::messaging
