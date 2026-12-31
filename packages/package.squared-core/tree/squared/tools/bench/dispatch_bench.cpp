// What several models cost (messaging's Dispatcher and Harness), on this
// machine: an ask and its answer between two threads that sleep, straight
// through two rings with no dispatcher, then through it from the UI to a
// model and from one model to another; a burst from one model to another;
// and the memory of an app's first model and of each one after it.
// `sqmake dispatch-bench` (docs/design/research/model-threads.md, Measured).

#include <poll.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

import sq.messaging;

import std;

namespace
{

using namespace sq::messaging;
using Clock = std::chrono::steady_clock;

constexpr int rounds = 5'000;
constexpr std::int64_t burst = 200'000;

namespace names
{
inline constexpr Key<std::int64_t, do_> ask{ "bench.ask" };
inline constexpr Key<std::int64_t, event> answered{ "bench.answered" };
inline constexpr Key<std::int64_t, do_> start{ "bench.start" };
inline constexpr Key<std::int64_t, do_> flood{ "bench.flood" };
inline constexpr Key<std::int64_t, state> done{ "bench.done" };
} // namespace names

[[nodiscard]] bool is( const Received &received, Name name ) noexcept
{
    return received.telegram.address().name == name;
}

[[nodiscard]] std::int64_t now_ns() noexcept
{
    return Clock::now().time_since_epoch().count();
}

// The middle one, and the one nine in ten are under.
void print_times( const char *what, std::vector<std::int64_t> &times )
{
    std::ranges::sort( times );
    std::printf( "%-34s %6.1f us, nine in ten under %6.1f us\n", what,
                 static_cast<double>( times[times.size() / 2] ) / 1000.0,
                 static_cast<double>( times[times.size() * 9 / 10] ) / 1000.0 );
}

// ---- no dispatcher: two rings, two wakes -------------------------------------------------

class Box final
{
    public:
        void send( const Telegram &telegram ) noexcept
        {
            static_cast<void>( ring_.push( telegram ) );
            std::atomic_thread_fence( std::memory_order_seq_cst );
            if( sleeping_.load( std::memory_order_relaxed ) &&
                sleeping_.exchange( false, std::memory_order_relaxed ) ) {
                wake_.signal();
            }
        }
        [[nodiscard]] Telegram take() noexcept
        {
            for( ;; ) {
                if( const auto got = ring_.front() ) {
                    const Telegram telegram = got->telegram;
                    ring_.pop();
                    return telegram;
                }
                sleeping_.store( true, std::memory_order_relaxed );
                std::atomic_thread_fence( std::memory_order_seq_cst );
                if( !ring_.front() ) {
                    wake_.wait( -1 );
                }
                wake_.clear();
                sleeping_.store( false, std::memory_order_relaxed );
            }
        }

    private:
        std::array<std::byte, std::size_t{ 64 } * 32> slots_{};
        std::array<std::byte, 1024> data_{};
        TelegramRing ring_{ slots_, data_ };
        std::atomic<bool> sleeping_{ false };
        Wake wake_;
};

void straight()
{
    Box there;
    Box back;
    std::thread other( [&] {
        for( int i = 0; i < rounds; ++i ) {
            back.send( there.take() );
        }
    } );
    std::vector<std::int64_t> times;
    for( int i = 0; i < rounds; ++i ) {
        const std::int64_t from = now_ns();
        there.send( Telegram::integer( Verb::do_, { names::ask.name(), 0 }, i ) );
        static_cast<void>( back.take() );
        times.push_back( now_ns() - from );
    }
    other.join();
    print_times( "two rings, no dispatcher", times );
}

// ---- through it ----------------------------------------------------------------------------

struct Answerer
{
        static constexpr auto takes = names_of( names::ask, names::flood );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::ask.name() ) ) {
                static_cast<void>(
                    t.answer( received, names::answered, received.telegram.as_integer() ) );
            } else if( ++taken_ == burst ) {
                static_cast<void>( t.state( names::done, taken_ ) );
            }
        }
        std::int64_t taken_ = 0;
};

// Asks the other model `rounds` times, one after another; then floods it.
struct Asker
{
        static constexpr auto takes = names_of( names::start );
        explicit Asker( std::vector<std::int64_t> *times ) noexcept
            : times_( times )
        {}
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( received.answer ) {
                times_->push_back( now_ns() - from_ );
            } else if( received.telegram.as_integer() == 2 ) {
                for( std::int64_t i = 0; i < burst; ++i ) {
                    while( t.do_( names::flood, i ).result == SendResult::full ) {
                        std::this_thread::yield();
                    }
                }
                return;
            }
            if( times_->size() == rounds ) {
                static_cast<void>( t.state( names::done, std::int64_t{ 1 } ) );
                return;
            }
            from_ = now_ns();
            static_cast<void>( t.do_( names::ask, std::int64_t{ 1 } ) );
        }

    private:
        std::vector<std::int64_t> *times_;
        std::int64_t from_ = 0;
};

template<typename M, typename... Args>
[[nodiscard]] std::unique_ptr<Harness<M>> launch( Dispatcher &dispatcher, Args &&...args )
{
    const auto lane = dispatcher.open( detail::goes_by<M>() );
    if( !lane ) {
        std::abort();
    }
    return std::make_unique<Harness<M>>( dispatcher, **lane, std::forward<Args>( args )... );
}

// The UI's thread between frames, as a looper runs it: asleep on the wake.
template<typename H, typename F>
void sleep_until( TelegraphUi &ui, H &handler, F ready )
{
    for( ;; ) {
        static_cast<void>( ui.drain( handler ) );
        if( ready() ) {
            return;
        }
        if( ui.ready_to_sleep() ) {
            pollfd fd{ ui.wake_fd(), POLLIN, 0 };
            static_cast<void>( ::poll( &fd, 1, -1 ) );
        }
        ui.woke();
    }
}

struct Events
{
        void event( const Received & /*received*/ ) noexcept { ++count; }
        int count = 0;
};

void through_it()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    std::vector<std::int64_t> between;
    between.reserve( rounds );
    const auto answerer = launch<Answerer>( *dispatcher );
    const auto asker = launch<Asker>( *dispatcher, &between );
    Events events;
    std::vector<std::int64_t> times;
    for( int i = 0; i < rounds; ++i ) {
        const std::int64_t from = now_ns();
        static_cast<void>( ui.do_( names::ask, std::int64_t{ i } ) );
        sleep_until( ui, events, [&] { return events.count == i + 1; } );
        times.push_back( now_ns() - from );
    }
    print_times( "the UI asks a model", times );

    static_cast<void>( ui.do_( names::start, std::int64_t{ 1 } ) );
    sleep_until( ui, events, [&] { return ui.value( names::done ) == 1; } );
    print_times( "a model asks a model", between );

    const std::int64_t from = now_ns();
    static_cast<void>( ui.do_( names::start, std::int64_t{ 2 } ) );
    sleep_until( ui, events, [&] { return ui.value( names::done ) == burst; } );
    std::printf( "%-34s %6.0f ns each, of %lld\n", "a burst, model to model",
                 static_cast<double>( now_ns() - from ) / static_cast<double>( burst ),
                 static_cast<long long>( burst ) );
}

// ---- memory ----------------------------------------------------------------------------------

// This process's own memory in use, in KB (its private pages that are real).
[[nodiscard]] long private_kb()
{
    std::ifstream file( "/proc/self/smaps_rollup" );
    std::string word;
    long total = 0;
    while( file >> word ) {
        if( word == "Private_Dirty:" ) {
            file >> total;
        }
    }
    return total;
}

template<int N>
struct Idle
{
        static constexpr std::array<Name, 1> takes{ Name::from_id( 1000 + N ) };
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept {}
};

// In a process of its own, so nothing measured before it counts.
void memory()
{
    std::fflush( stdout );
    const pid_t child = ::fork();
    if( child != 0 ) {
        int status = 0;
        ::waitpid( child, &status, 0 );
        return;
    }
    const auto settle = [] { std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) ); };
    // First what any program pays once, on its first thread: not the model's.
    static_cast<void>( private_kb() );
    const long nothing = private_kb();
    std::thread( [] { std::make_unique<std::array<char, 16'384>>()->back() = 1; } ).join();
    settle();
    const long before = private_kb();
    const auto dispatcher = std::make_unique<Dispatcher>();
    const long made = private_kb();
    const auto first = launch<Idle<0>>( *dispatcher );
    settle();
    const long one = private_kb();
    const auto a = launch<Idle<1>>( *dispatcher );
    const auto b = launch<Idle<2>>( *dispatcher );
    const auto c = launch<Idle<3>>( *dispatcher );
    const auto d = launch<Idle<4>>( *dispatcher );
    settle();
    const long five = private_kb();
    std::printf( "%-34s %6ld KB (the dispatcher %ld), each one after it %ld KB\n",
                 "memory: an app's first model", one - before, made - before, ( five - one ) / 4 );
    std::printf( "%-34s %6ld KB, whatever it does\n", "  a program's first thread",
                 before - nothing );
    std::fflush( stdout );
    ::_exit( 0 ); // the models go with the process
}

} // namespace

int main()
{
    std::printf( "dispatch bench: %u cores, sizeof(Dispatcher) %zu, a line %zu\n",
                 std::thread::hardware_concurrency(), sizeof( Dispatcher ),
                 sizeof( detail::Lane ) );
    memory();
    straight();
    through_it();
    return 0;
}
