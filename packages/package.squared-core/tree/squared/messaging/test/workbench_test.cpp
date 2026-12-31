// Work off the model's thread (Telegraph::work): the answer told on the
// model's own thread, whole however long; a Job dropped, or given a new one,
// returning at once while its program runs on, its answer never told; four
// jobs at once and no more, however many are asked for; jobs in_order one
// after another beside others that are not; `finish`, which nothing stops,
// a Dispatcher that ends included; a part of a Composite told as itself; a
// model's own helpers; a model that ends with work under way; no threads at
// all, for a test; and no thread left a second after the last job.
//
// Run under ThreadSanitizer on desktop Linux before each package. Every wait
// has a timeout.

#include <dirent.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>

import sq.messaging;
import sq.term;
import std;

using namespace sq::messaging;
using namespace std::chrono_literals;

namespace
{

#define CHECK( condition )                                                                         \
    do {                                                                                           \
        if( !( condition ) ) {                                                                     \
            std::fprintf( stderr, "workbench_test.cpp:%d: %s\n", __LINE__, #condition );           \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using Clock = std::chrono::steady_clock;

namespace names
{
inline constexpr Key<std::int64_t, do_> go{ "bench.go" };
inline constexpr Key<void, do_> drop{ "bench.drop" };
inline constexpr Key<std::int64_t, state> answer{ "bench.answer" };
inline constexpr Key<std::int64_t, state> dropped_in{ "bench.dropped_in" };
inline constexpr Key<std::string_view, state> order{ "bench.order" };
inline constexpr Key<void, do_> other_go{ "other.go" };
inline constexpr Key<bool, state> other_told{ "other.told" };
} // namespace names

[[nodiscard]] bool is( const Received &received, Name name ) noexcept
{
    return received.telegram.address().name == name;
}

template<typename F>
[[nodiscard]] bool wait_for( TelegraphUi &ui, F ready, std::chrono::milliseconds most = 5s )
{
    const auto end = Clock::now() + most;
    while( Clock::now() < end ) {
        static_cast<void>( ui.drain() );
        if( ready() ) {
            return true;
        }
        if( ui.ready_to_sleep() ) {
            pollfd fd{ ui.wake_fd(), POLLIN, 0 };
            static_cast<void>( ::poll( &fd, 1, 20 ) );
        }
        ui.woke();
    }
    return false;
}

template<typename M, typename... Args>
[[nodiscard]] std::unique_ptr<Harness<M>> launch( Dispatcher &dispatcher, Args &&...args )
{
    const auto lane = dispatcher.open( detail::goes_by<M>(), detail::settings_of<M>() );
    CHECK( lane.has_value() );
    return std::make_unique<Harness<M>>( dispatcher, **lane, std::forward<Args>( args )... );
}

/// How many threads this process has.
[[nodiscard]] int threads()
{
    int count = 0;
    DIR *directory = ::opendir( "/proc/self/task" );
    while( const dirent *entry = ::readdir( directory ) ) {
        count += entry->d_name[0] != '.' ? 1 : 0;
    }
    ::closedir( directory );
    return count;
}

// --- an answer, whole, on the model's thread ----------------------------------

struct Reader
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            const auto size = static_cast<std::size_t>( received.telegram.as_integer() );
            const auto here = std::this_thread::get_id();
            CHECK( !reading_.running() );
            reading_ = t.work(
                *this,
                [size, here] {
                    CHECK( std::this_thread::get_id() != here );
                    return std::string( size, 'x' );
                },
                [here]( Reader &me, Telegraph &telegraph, std::string text ) {
                    CHECK( std::this_thread::get_id() == here && !me.reading_.running() );
                    CHECK( text.find_first_not_of( 'x' ) == std::string::npos );
                    static_cast<void>( telegraph.state(
                        names::answer, static_cast<std::int64_t>( text.size() ) ) );
                } );
            CHECK( reading_.running() );
        }

    private:
        Job reading_;
};

void an_answer_whole()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    const auto reader = launch<Reader>( *dispatcher );
    for( const std::int64_t size : { 1, 100'000, 5'000'000 } ) {
        CHECK( ui.do_( names::go, size ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::answer ) == size; } ) );
    }
    CHECK( ui.work_stats().done == 3 && ui.work_stats().running == 0 );
    std::puts( "an answer of any size, whole, on the model's own thread" );
}

// --- dropped -------------------------------------------------------------------

// Runs a program for a minute; `drop` lets it go.
struct Waiter
{
        static constexpr auto takes = names_of( names::go, names::drop );
        explicit Waiter( std::atomic<int> *ended ) noexcept
            : ended_( ended )
        {}
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::drop.name() ) ) {
                const auto from = Clock::now();
                running_.drop();
                CHECK( !running_.running() );
                const auto took =
                    std::chrono::duration_cast<std::chrono::microseconds>( Clock::now() - from );
                static_cast<void>( t.state( names::dropped_in, took.count() ) );
                return;
            }
            running_ = t.work(
                *this,
                [ended = ended_]( const std::stop_token &stop ) {
                    const std::array<std::string_view, 1> arguments{ "60" };
                    const auto ran =
                        sq::term::run_to_end( { .program = "sleep", .arguments = arguments },
                                              { .timeout_ms = 60'000 }, stop );
                    CHECK( ran.has_value() && ran->cut_short );
                    ended->fetch_add( 1 );
                    return 1;
                },
                []( Waiter & /*me*/, Telegraph & /*t*/, int /*ran*/ ) {
                    CHECK( false && "a dropped job's answer is told" );
                } );
            static_cast<void>( t.state( names::answer, received.telegram.as_integer() ) );
        }

    private:
        Job running_;
        std::atomic<int> *ended_;
};

void dropped_at_once()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    std::atomic<int> ended{ 0 };
    {
        const auto waiter = launch<Waiter>( *dispatcher, &ended );
        CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.work_stats().running == 1; } ) );
        std::this_thread::sleep_for( 30ms ); // the program is up
        CHECK( ui.do_( names::drop ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::dropped_in ).has_value(); } ) );
        CHECK( ui.value( names::dropped_in ) < 1000 );
        std::printf( "dropped in %lld us, its program still running\n",
                     static_cast<long long>( *ui.value( names::dropped_in ) ) );
        CHECK( wait_for( ui, [&] { return ended.load() == 1; } ) ); // and soon it is not

        // A new one in its place drops the one before; the model's end, the last.
        for( const std::int64_t i : { 2, 3 } ) {
            CHECK( ui.do_( names::go, i ).result == SendResult::sent );
            CHECK( wait_for( ui, [&] { return ui.value( names::answer ) == i; } ) );
        }
    }
    CHECK( wait_for( ui, [&] { return ui.work_stats().running == 0; } ) );
    CHECK( ui.work_stats().done == 0 );
    std::puts( "a new job in its place, and a model that ends, drop the one before" );
}

// --- how many at once, and in order ----------------------------------------------

struct Counts
{
        std::atomic<int> now{ 0 };
        std::atomic<int> most{ 0 };
        std::atomic<int> ordered_now{ 0 };
        std::atomic<int> done{ 0 };
};

// Asks for many jobs: the odd ones in order.
struct Many
{
        static constexpr auto takes = names_of( names::go );
        explicit Many( Counts *counts ) noexcept
            : counts_( counts )
        {}
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            const auto told = []( Many &me, Telegraph &telegraph, std::int64_t i ) {
                if( i % 2 != 0 ) {
                    me.order_ += std::to_string( i ) + ' ';
                }
                if( me.counts_->done.fetch_add( 1 ) + 1 == me.asked_ ) {
                    static_cast<void>(
                        telegraph.state( names::order, std::string_view( me.order_ ) ) );
                }
            };
            asked_ = static_cast<int>( received.telegram.as_integer() );
            for( std::int64_t i = 0; i < asked_; ++i ) {
                const auto job = [counts = counts_, i] {
                    const int now = counts->now.fetch_add( 1 ) + 1;
                    int most = counts->most.load();
                    while( now > most && !counts->most.compare_exchange_weak( most, now ) ) {
                    }
                    if( i % 2 != 0 ) {
                        CHECK( counts->ordered_now.fetch_add( 1 ) == 0 );
                    }
                    std::this_thread::sleep_for( 5ms );
                    if( i % 2 != 0 ) {
                        counts->ordered_now.fetch_sub( 1 );
                    }
                    counts->now.fetch_sub( 1 );
                    return i;
                };
                if( i % 2 != 0 ) {
                    t.work( *this, job, told, in_order( "git ~/squared" ), finish );
                } else {
                    t.work( *this, job, told, finish );
                }
            }
        }

    private:
        Counts *counts_;
        std::string order_;
        int asked_ = 0;
};

void four_at_once()
{
    const int before = threads();
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    Counts counts;
    const auto many = launch<Many>( *dispatcher, &counts );
    CHECK( ui.do_( names::go, std::int64_t{ 24 } ).result == SendResult::sent );
    CHECK( wait_for( ui, [&] { return ui.value( names::order ).has_value(); } ) );
    CHECK( ui.value( names::order ) == "1 3 5 7 9 11 13 15 17 19 21 23 " );
    CHECK( counts.most.load() == 4 );
    // No thread is left once there is no work.
    CHECK( wait_for( ui, [&] { return ui.work_stats().threads == 0; }, 1s ) );
    CHECK( wait_for( ui, [&] { return threads() <= before + 1; }, 1s ) ); // the model's own
    std::puts( "24 jobs, four at once, those in order in it; then no thread is left" );

    dispatcher->workbench( 2 );
    counts.most.store( 0 );
    CHECK( ui.do_( names::go, std::int64_t{ 12 } ).result == SendResult::sent );
    CHECK( wait_for( ui, [&] { return counts.done.load() == 36; } ) );
    CHECK( counts.most.load() == 2 );
}

// --- finish ----------------------------------------------------------------------

struct Writer
{
        static constexpr auto takes = names_of( names::go );
        explicit Writer( std::atomic<int> *written ) noexcept
            : written_( written )
        {}
        void receive( Telegraph &t, const Received & /*received*/ ) noexcept
        {
            t.work(
                *this,
                [written = written_]( const std::stop_token &stop ) {
                    std::this_thread::sleep_for( 100ms );
                    CHECK( !stop.stop_requested() );
                    written->fetch_add( 1 );
                },
                []( Writer & /*me*/, Telegraph & /*t*/ ) {}, finish );
            static_cast<void>( t.state( names::answer, std::int64_t{ 1 } ) );
        }

    private:
        std::atomic<int> *written_;
};

void finished_in_any_case()
{
    std::atomic<int> written{ 0 };
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        TelegraphUi &ui = dispatcher->ui();
        const auto writer = launch<Writer>( *dispatcher, &written );
        for( int i = 0; i < 6; ++i ) { // two wait for a thread
            CHECK( ui.do_( names::go, std::int64_t{ i } ).result == SendResult::sent );
        }
        CHECK( wait_for( ui, [&] { return ui.value( names::answer ) == 1; } ) );
        CHECK( wait_for( ui, [&] { return ui.work_stats().running == 4; } ) );
    }
    CHECK( written.load() == 6 );
    std::puts( "finish: every one done, though the model and the app have ended" );
}

// --- a part of a Composite, and helpers of its own -----------------------------------

struct OtherPart
{
        static constexpr auto takes = names_of( names::other_go );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( received.answer ) {
                // The answer to what `told` asked came to this part.
                static_cast<void>( t.state( names::other_told, true ) );
                return;
            }
            job_ = t.work(
                *this, [] { return 7; },
                []( OtherPart & /*me*/, Telegraph &telegraph, int /*seven*/ ) {
                    CHECK( telegraph.do_( names::go, std::int64_t{ 1 } ).result ==
                           SendResult::sent );
                } );
        }

    private:
        Job job_;
};
struct FirstPart
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            CHECK( !received.answer );
            static_cast<void>( t.answer( received, answered, std::int64_t{ 1 } ) );
        }
        static constexpr Key<std::int64_t, event> answered{ "bench.answered" };
};

struct WithHelper
{
        static constexpr auto takes = names_of( names::go );
        static constexpr HarnessSettings harness{ .ring = 64, .data = 1024, .helpers = 1 };
        void receive( Telegraph &t, const Received & /*received*/ ) noexcept
        {
            for( int i = 0; i < 20; ++i ) {
                t.work(
                    *this, [i] { return i; },
                    []( WithHelper &me, Telegraph &telegraph, int number ) {
                        CHECK( number == me.next_++ ); // one helper: in the order asked
                        if( number == 19 ) {
                            static_cast<void>(
                                telegraph.state( names::answer, std::int64_t{ 20 } ) );
                        }
                    },
                    finish );
            }
        }

    private:
        int next_ = 0;
};

void parts_and_helpers()
{
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        TelegraphUi &ui = dispatcher->ui();
        const auto both = launch<Composite<FirstPart, OtherPart>>( *dispatcher );
        CHECK( ui.do_( names::other_go ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::other_told ) == true; } ) );
    }
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    const auto model = launch<WithHelper>( *dispatcher );
    CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
    CHECK( wait_for( ui, [&] { return ui.value( names::answer ) == 20; } ) );
    CHECK( ui.work_stats().done == 0 ); // none of it on the workbench
    std::puts( "a part is told as itself; a model with a helper of its own" );
}

// --- ends, and no threads --------------------------------------------------------------

struct Brief
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received & /*received*/ ) noexcept
        {
            for( Job &job : jobs_ ) {
                job = t.work(
                    *this, [] { return std::string( 1000, 'y' ); },
                    []( Brief &me, Telegraph & /*t*/, const std::string &text ) {
                        me.sum_ += text.size();
                    } );
            }
        }

    private:
        std::array<Job, 3> jobs_;
        std::size_t sum_ = 0;
};

void ends_with_work_under_way()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    for( int i = 0; i < 300; ++i ) {
        const auto brief = launch<Brief>( *dispatcher );
        static_cast<void>( ui.do_( names::go, std::int64_t{ i } ) );
        if( i % 3 == 0 ) {
            std::this_thread::sleep_for( 200us );
        }
    }
    std::puts( "300 models ended with their work under way" );
}

void with_no_threads()
{
    const int before = threads();
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    dispatcher->workbench( 0 );
    std::atomic<int> written{ 0 };
    const auto writer = launch<Writer>( *dispatcher, on_ui_thread, &written );
    CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
    CHECK( writer->turn() == 2 && written.load() == 1 ); // the telegram, and the answer
    CHECK( threads() <= before );
    std::puts( "no threads: the job where it is asked for, its answer the same turn" );
}

} // namespace

int main()
{
    std::setvbuf( stdout, nullptr, _IONBF, 0 );
    an_answer_whole();
    dropped_at_once();
    four_at_once();
    finished_in_any_case();
    parts_and_helpers();
    ends_with_work_under_way();
    with_no_threads();
    std::printf( "workbench_test: ok (sizeof(Job) %zu)\n", sizeof( Job ) );
    return 0;
}
