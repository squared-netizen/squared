// Several models and one dispatcher (Dispatcher, Harness, Composite). One
// scene of three models run four ways: each on a thread of its own, all
// parts of one Composite, two and one, and with no threads; what each saw is
// the same, since a model knows keys and never another model. Then what the
// dispatcher promises: one taker for a name, and a second refused with
// nothing changed; `nobody` for a name no model takes; an answer to who
// asked alone; a model never told what it said itself; a full queue said
// `full`, its states kept to the latest, and nothing overtaking them; a slow
// model that holds up only itself; telegrams from many threads, none lost
// and each sender's in order; a list's view to the model that has the list;
// a main_loop; models that end while others send to them.
//
// Run under ThreadSanitizer on desktop Linux before each package (Android's
// clang ships no ThreadSanitizer runtime). Every wait has a timeout.

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>

import sq.messaging;
import std;

using namespace sq::messaging;
using namespace std::chrono_literals;

namespace
{

#define CHECK( condition )                                                                         \
    do {                                                                                           \
        if( !( condition ) ) {                                                                     \
            std::fprintf( stderr, "dispatcher_test.cpp:%d: %s\n", __LINE__, #condition );          \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

namespace names
{
// The scene: a workspace is opened, git reads it, a log keeps what happens.
inline constexpr Key<std::string_view, do_> open{ "workspace.open" };
inline constexpr Key<std::string_view, event> opened{ "workspace.opened" };
inline constexpr Key<std::int64_t, state> changes{ "git.changes" };
inline constexpr Key<std::int64_t, do_> count_files{ "files.count" };
inline constexpr Key<std::int64_t, event> counted{ "files.counted" };
inline constexpr Key<std::string_view, set> note{ "log.note" };
inline constexpr Key<void, do_> report{ "log.report" };
inline constexpr Key<std::string_view, state> log{ "log.text" };

inline constexpr Key<std::int64_t, set | do_> number{ "test.number" };
inline constexpr Key<std::int64_t, state> level{ "test.level" };
inline constexpr Key<std::int64_t, state, with_uid> levels{ "test.levels" };
inline constexpr Key<std::int64_t, event> mark{ "test.mark" };
inline constexpr Key<std::int64_t, do_> go{ "test.go" };
inline constexpr Key<std::int64_t, state> done{ "test.done" };
inline constexpr Key<void, do_> nothing{ "test.nothing" };
inline constexpr Key<std::string_view, state, with_uid> rows_a{ "a.rows" };
inline constexpr Key<std::string_view, state, with_uid> rows_b{ "b.rows" };
} // namespace names

[[nodiscard]] bool is( const Received &received, Name name ) noexcept
{
    return received.telegram.address().name == name;
}

// Sleeps on the UI's wake as a looper would, drains, until `ready`.
template<typename F>
[[nodiscard]] bool wait_for( TelegraphUi &ui, F ready, std::chrono::milliseconds most = 5s )
{
    const auto end = std::chrono::steady_clock::now() + most;
    while( std::chrono::steady_clock::now() < end ) {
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

// --- the scene ------------------------------------------------------------

struct Workspaces
{
        static constexpr auto takes = names_of( names::open, names::count_files );

        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::open.name() ) ) {
                const std::string_view path = received.as_text();
                files_ = static_cast<std::int64_t>( path.size() );
                CHECK( t.event( names::opened, path ) == SendResult::sent );
            } else if( is( received, names::count_files.name() ) ) {
                // Answered to git alone: the log hears `counted` never.
                CHECK( t.answer( received, names::counted,
                                 files_ * received.telegram.as_integer() ) == SendResult::sent );
            }
        }
        std::int64_t files_ = 0;
};

struct Git
{
        static constexpr std::array<Name, 0> takes{};
        static constexpr auto hears = names_of( names::opened );

        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::opened.name() ) ) {
                const DoResult asked = t.do_( names::count_files, std::int64_t{ 3 } );
                CHECK( asked.result == SendResult::sent && asked.correlation != 0 );
                asked_ = asked.correlation;
            } else if( is( received, names::counted.name() ) ) {
                CHECK( received.answer && received.telegram.correlation() == asked_ );
                CHECK( t.state( names::changes, received.telegram.as_integer() ) ==
                       SendResult::sent );
                CHECK( t.set( names::note, std::string_view( "git is ready" ) ) ==
                       SendResult::sent );
            }
        }
        std::uint16_t asked_ = 0;
};

struct Log
{
        static constexpr auto takes = names_of( names::note, names::report );
        static constexpr auto hears = names_of( names::opened, names::changes, names::counted );

        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::opened.name() ) ) {
                text_ += "opened " + std::string( received.as_text() ) + "; ";
            } else if( is( received, names::changes.name() ) ) {
                text_ += std::to_string( received.telegram.as_integer() ) + " changes; ";
            } else if( is( received, names::counted.name() ) ) {
                text_ += "an answer that is git's; ";
            } else if( is( received, names::note.name() ) ) {
                text_ += std::string( received.as_text() ) + "; ";
                CHECK( t.state( names::log, std::string_view( text_ ) ) == SendResult::sent );
            }
        }
        std::string text_;
};

// The harness of `M` at `dispatcher`, on its own thread or on this one.
template<typename M, typename... Args>
[[nodiscard]] std::unique_ptr<Harness<M>> launch( Dispatcher &dispatcher, Args &&...args )
{
    auto model = dispatcher.launch<M>( std::forward<Args>( args )... );
    CHECK( model.has_value() );
    return std::move( *model );
}

void scene( const char *how, TelegraphUi &ui, const std::function<void()> &turn )
{
    CHECK( ui.do_( names::open, std::string_view( "~/squared" ) ).result == SendResult::sent );
    CHECK( wait_for( ui, [&] {
        turn();
        return ui.value( names::log ).has_value();
    } ) );
    const std::optional<std::string_view> log = ui.value( names::log );
    CHECK( log == "opened ~/squared; 27 changes; git is ready; " );
    CHECK( ui.value( names::changes ) == 27 );
    CHECK( ui.sent_to_nobody() == 0 );
    std::printf( "the scene, %s: the same\n", how );
}

void the_scene_four_ways()
{
    const auto none = [] {};
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        const auto a = launch<Workspaces>( *dispatcher );
        const auto b = launch<Git>( *dispatcher );
        const auto c = launch<Log>( *dispatcher );
        CHECK( dispatcher->models() == 3 && dispatcher->ui().models() == 3 );
        CHECK( dispatcher->ui().model_stats( 1 ).type.ends_with( "Git" ) );
        scene( "three threads", dispatcher->ui(), none );
    }
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        const auto all = launch<Composite<Workspaces, Git, Log>>( *dispatcher );
        CHECK( dispatcher->models() == 1 );
        scene( "one Composite", dispatcher->ui(), none );
    }
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        const auto two = launch<Composite<Git, Log>>( *dispatcher );
        const auto one = launch<Workspaces>( *dispatcher );
        scene( "a Composite and a model", dispatcher->ui(), none );
    }
    {
        const auto dispatcher = std::make_unique<Dispatcher>();
        const auto a = launch<Workspaces>( *dispatcher, on_ui_thread );
        const auto b = launch<Git>( *dispatcher, on_ui_thread );
        const auto c = launch<Log>( *dispatcher, on_ui_thread );
        scene( "no threads", dispatcher->ui(), [&] {
            static_cast<void>( a->turn() );
            static_cast<void>( b->turn() );
            static_cast<void>( c->turn() );
        } );
    }
}

// --- who takes a name -------------------------------------------------------

struct Taker
{
        static constexpr auto takes = names_of( names::number );
        void receive( Telegraph & /*t*/, const Received &received ) noexcept
        {
            sum += received.telegram.as_integer();
        }
        std::int64_t sum = 0;
};
struct Rest
{
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept {}
};

void one_taker_for_a_name()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    CHECK( ui.set( names::number, std::int64_t{ 1 } ) == SendResult::nobody );
    CHECK( ui.sent_to_nobody() == 1 );
    {
        const auto taker = launch<Taker>( *dispatcher, on_ui_thread );
        CHECK( ui.set( names::number, std::int64_t{ 1 } ) == SendResult::sent );
        using Why = LaunchRefusal::Why;
        const auto second = dispatcher->open( detail::goes_by<Taker>() );
        CHECK( !second && second.error().why == Why::name_taken );
        CHECK( second.error().name == names::number.name() );
        // A name of its own beside a taken one: neither is its.
        const std::array both{ names::nothing.name(), names::number.name() };
        CHECK( !dispatcher->open( { .takes = both,
                                    .hears = {},
                                    .rest = false,
                                    .provides = {},
                                    .tags = {},
                                    .type = {} } ) );
        CHECK( ui.do_( names::nothing ).result == SendResult::nobody );
        CHECK( dispatcher->models() == 1 );

        const auto rest = launch<Rest>( *dispatcher, on_ui_thread );
        CHECK( ui.do_( names::nothing ).result == SendResult::sent );
        const auto other = dispatcher->open( detail::goes_by<Rest>() );
        CHECK( !other && other.error().why == Why::rest_taken );
        CHECK( taker->turn() == 1 && rest->turn() == 1 );

        std::vector<detail::Lane *> lanes;
        while( const auto lane = dispatcher->open( {} ) ) {
            lanes.push_back( *lane );
        }
        CHECK( dispatcher->models() == Dispatcher::most_models );
        const auto last = dispatcher->open( {} );
        CHECK( !last && last.error().why == Why::too_many_models );
        for( detail::Lane *lane : lanes ) {
            dispatcher->close( *lane );
        }
    }
    CHECK( dispatcher->models() == 0 );
    CHECK( ui.set( names::number, std::int64_t{ 1 } ) == SendResult::nobody ); // its names are free
    const auto again = launch<Taker>( *dispatcher, on_ui_thread );
    CHECK( ui.set( names::number, std::int64_t{ 1 } ) == SendResult::sent );

    // More names than the table holds: refused, and the names it had are free.
    std::vector<Name> many;
    for( std::uint32_t i = 1; i <= telegraph_size::routes; ++i ) {
        many.push_back( Name::from_id( i * 7919 ) );
    }
    const auto full = dispatcher->open(
        { .takes = many, .hears = {}, .rest = false, .provides = {}, .tags = {}, .type = {} } );
    CHECK( !full && full.error().why == LaunchRefusal::Why::too_many_names );
    const std::array<Name, 1> first{ many.front() };
    const auto one = dispatcher->open(
        { .takes = first, .hears = {}, .rest = false, .provides = {}, .tags = {}, .type = {} } );
    CHECK( one.has_value() );
    dispatcher->close( **one );
    std::puts( "one taker for a name; a refusal changes nothing; nobody is said" );
}

// --- an answer of text ------------------------------------------------------

// Text travels beside its telegram, and who sent it goes with it all the same.
inline constexpr Key<std::string_view, do_> look_up{ "test.look_up" };
inline constexpr Key<std::string_view, event> found{ "test.found" };
struct Finder
{
        static constexpr auto takes = names_of( look_up );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            CHECK( received.from != 0 );
            CHECK( t.answer( received, found, received.as_text() ) == SendResult::sent );
        }
};
struct Looks
{
        static constexpr auto takes = names_of( names::go );
        explicit Looks( std::string *answer ) noexcept
            : answer_( answer )
        {}
        void receive( Telegraph &t, const Received &received )
        {
            if( received.answer ) {
                CHECK( received.telegram.correlation() == ticket_ );
                *answer_ += received.as_text();
                return;
            }
            const DoResult sent = t.do_( look_up, std::string_view( "a/long/path/to/look.up" ) );
            CHECK( sent.result == SendResult::sent );
            ticket_ = sent.correlation;
        }

    private:
        std::string *answer_;
        std::uint16_t ticket_ = 0;
};

void an_answer_of_text()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    std::string answer;
    const auto finder = launch<Finder>( *dispatcher, on_ui_thread );
    const auto looks = launch<Looks>( *dispatcher, on_ui_thread, &answer );
    CHECK( dispatcher->ui().do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
    while( finder->turn() + looks->turn() != 0 ) {
    }
    CHECK( answer == "a/long/path/to/look.up" );
}

// --- a full queue -----------------------------------------------------------

// On `go n`: says n levels, each to a uid of its own, twice; and a mark.
struct Talker
{
        static constexpr auto takes = names_of( names::go );
        static constexpr auto hears = names_of( names::level );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            CHECK( is( received, names::go.name() ) ); // never told its own level
            const auto count = static_cast<std::uint32_t>( received.telegram.as_integer() );
            for( const std::int64_t round : { 1, 2 } ) {
                for( std::uint32_t uid = 1; uid <= count; ++uid ) {
                    CHECK( t.state( names::levels, uid, round ) != SendResult::full );
                }
            }
            CHECK( t.state( names::level, std::int64_t{ 5 } ) != SendResult::full );
            // Behind the waiting states there is no way past them.
            marked = t.event( names::mark, std::int64_t{ 1 } );
            asked = t.do_( names::number, std::int64_t{ 1 } ).result;
        }
        SendResult marked = SendResult::sent;
        SendResult asked = SendResult::sent;
};
struct Hearer
{
        static constexpr auto takes = names_of( names::number );
        static constexpr auto hears = names_of( names::levels, names::mark, names::level );
        void receive( Telegraph & /*t*/, const Received &received ) noexcept
        {
            if( is( received, names::levels.name() ) ) {
                latest[received.telegram.address().uid] = received.telegram.as_integer();
                ++heard;
            } else if( is( received, names::level.name() ) ) {
                levels_before = heard;
            }
            marks += is( received, names::mark.name() ) ? 1 : 0;
        }
        std::map<std::uint32_t, std::int64_t> latest;
        int heard = 0;
        int levels_before = 0;
        int marks = 0;
};

// A model of the test's own, launched: its state can be looked at.
template<typename M>
struct Seen
{
        static constexpr auto takes = M::takes;
        static constexpr auto hears = M::hears;
        explicit Seen( M *model ) noexcept
            : model_( model )
        {}
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            model_->receive( t, received );
        }

    private:
        M *model_;
};

void a_full_queue()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    Talker talker;
    Hearer hearer;
    const auto talk = launch<Seen<Talker>>( *dispatcher, on_ui_thread, &talker );
    const auto hear = launch<Seen<Hearer>>( *dispatcher, on_ui_thread, &hearer );

    CHECK( ui.do_( names::go, std::int64_t{ 100 } ).result == SendResult::sent );
    CHECK( talk->turn() == 1 );
    CHECK( talker.marked == SendResult::full && talker.asked == SendResult::full );
    while( hear->turn() != 0 ) {
        static_cast<void>( ui.drain() );
    }
    CHECK( hearer.latest.size() == 100 );
    CHECK( std::ranges::all_of( hearer.latest, []( const auto &at ) { return at.second == 2; } ) );
    CHECK( hearer.levels_before == hearer.heard ); // the last said came last
    CHECK( hearer.marks == 0 );
    // With room again, both go.
    static_cast<void>( ui.drain() );
    CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
    CHECK( talk->turn() == 1 );
    CHECK( talker.marked == SendResult::sent && talker.asked == SendResult::sent );
    while( hear->turn() != 0 ) {
    }
    CHECK( hearer.marks == 1 );
    std::printf(
        "a full queue: %d of 200 states taken, each address's latest; nothing passed them\n",
        hearer.heard - 2 );
}

// --- a slow model -----------------------------------------------------------

struct Slow
{
        static constexpr auto takes = names_of( names::number );
        explicit Slow( std::atomic<bool> *hold ) noexcept
            : hold_( hold )
        {}
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept
        {
            const auto end = std::chrono::steady_clock::now() + 5s;
            while( hold_->load() && std::chrono::steady_clock::now() < end ) {
                std::this_thread::sleep_for( 1ms );
            }
        }

    private:
        std::atomic<bool> *hold_;
};
// Asks the slow one, and says it is done with each `go`.
struct Quick
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            static_cast<void>( t.do_( names::number, std::int64_t{ 1 } ) );
            static_cast<void>( t.state( names::done, received.telegram.as_integer() ) );
        }
};

void a_slow_model_holds_up_itself()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    std::atomic<bool> hold{ true };
    const auto slow = launch<Slow>( *dispatcher, &hold );
    const auto quick = launch<Quick>( *dispatcher );
    // More than the slow one's queue holds: the rest is `full`, at once.
    const auto rounds = static_cast<std::int64_t>( telegraph_size::inbox * 3 );
    const auto from = std::chrono::steady_clock::now();
    for( std::int64_t i = 1; i <= rounds; ++i ) {
        CHECK( ui.do_( names::go, i ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::done ) == i; } ) );
    }
    const auto took = std::chrono::steady_clock::now() - from;
    CHECK( took < 4s && hold.load() );
    CHECK( ui.wait_stats( 1 ).full != 0 );
    hold.store( false );
    std::puts( "a slow model holds up only itself" );
}

// --- many senders -----------------------------------------------------------

constexpr std::int64_t each = 20'000;

struct Counter // hears every sender's marks, in each one's order
{
        static constexpr auto takes = names_of( names::number );
        static constexpr auto hears = names_of( names::level );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::level.name() ) ) {
                last_level_ = std::max( last_level_, received.telegram.as_integer() );
                return;
            }
            std::int64_t &last = last_[received.from];
            CHECK( received.telegram.as_integer() == last + 1 );
            last = received.telegram.as_integer();
            if( ++count_ == 3 * each ) {
                static_cast<void>( t.state( names::done, count_ ) );
            }
        }
        std::array<std::int64_t, 16> last_{};
        std::int64_t count_ = 0;
        std::int64_t last_level_ = 0;
};

template<int N>
struct Sender
{
        static constexpr std::array<Name, 0> takes{};
        void start( Telegraph &t ) noexcept
        {
            for( std::int64_t i = 1; i <= each; ++i ) {
                while( t.do_( names::number, i ).result == SendResult::full ) {
                    std::this_thread::yield();
                }
                if( i % 8 == 0 ) {
                    static_cast<void>( t.state( names::level, i ) );
                }
            }
        }
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept {}
};

void many_senders()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    const auto counter = launch<Counter>( *dispatcher );
    const auto a = launch<Sender<1>>( *dispatcher );
    const auto b = launch<Sender<2>>( *dispatcher );
    const auto c = launch<Sender<3>>( *dispatcher );
    CHECK( wait_for( ui, [&] { return ui.value( names::done ) == 3 * each; }, 60s ) );
    CHECK( wait_for( ui, [&] { return ui.value( names::level ) == each; } ) );
    std::printf(
        "%lld telegrams from three threads to a fourth: none lost, each sender's in order\n",
        static_cast<long long>( 3 * each ) );
}

// --- lists ------------------------------------------------------------------

struct Rows
{
        const Key<std::string_view, state, with_uid> *key;
        std::string_view text;
        [[nodiscard]] std::uint32_t count() const noexcept { return 40; }
        [[nodiscard]] std::uint32_t uid_at( std::uint32_t row ) const noexcept { return row + 1; }
        void publish( Telegraph &t, std::uint32_t uid ) noexcept
        {
            static_cast<void>( t.state( *key, uid, text ) );
        }
};
struct ListA
{
        static constexpr std::array<Name, 0> takes{};
        void start( Telegraph &t ) noexcept { CHECK( t.list( names::rows_a, rows_ ) ); }
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept
        {
            CHECK( false );
        }
        Rows rows_{ .key = &names::rows_a, .text = "a" };
};
struct ListB
{
        static constexpr std::array<Name, 0> takes{};
        void start( Telegraph &t ) noexcept { CHECK( t.list( names::rows_b, rows_ ) ); }
        void receive( Telegraph & /*t*/, const Received & /*received*/ ) noexcept
        {
            CHECK( false );
        }
        Rows rows_{ .key = &names::rows_b, .text = "b" };
};

void lists_of_several_models()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    const auto a = launch<ListA>( *dispatcher );
    const auto b = launch<ListB>( *dispatcher );
    // Asked at once, perhaps before a list is declared: sent again until told.
    CHECK( wait_for( ui, [&] {
        static_cast<void>( ui.view( names::rows_b, { .first = 0, .rows = 5 } ) );
        static_cast<void>( ui.view( names::rows_a, { .first = 10, .rows = 5 } ) );
        return ui.value( names::rows_a, 11U ) == "a" && ui.value( names::rows_b, 1U ) == "b";
    } ) );
    CHECK( !ui.value( names::rows_a, 1U ).has_value() );
    std::puts( "lists: each view to the model that has the list" );
}

// --- a loop of its own ------------------------------------------------------

struct Looper
{
        static constexpr auto takes = names_of( names::go, names::number );
        explicit Looper( std::atomic<int> *saved, std::string *thread ) noexcept
            : saved_( saved )
            , thread_( thread )
        {}
        void main_loop( Telegraph &t ) noexcept
        {
            std::array<char, 17> name{};
            ::prctl( PR_GET_NAME, name.data() );
            *thread_ = name.data();
            std::int64_t sum = 0;
            while( const auto received = t.next() ) {
                sum += received->telegram.as_integer();
                static_cast<void>( t.state( names::done, sum ) );
            }
        }
        void background( Telegraph & /*t*/ ) noexcept { saved_->fetch_add( 1 ); }
        void tick( Telegraph &t, double /*seconds*/ ) noexcept
        {
            static_cast<void>( t.state( names::level, ++ticks_ ) );
        }
        void start( Telegraph &t ) noexcept { t.tick_every( 5 ); }

    private:
        std::atomic<int> *saved_;
        std::string *thread_;
        std::int64_t ticks_ = 0;
};

void a_loop_of_its_own()
{
    static_assert( LoopModel<Looper> && !TelegraphModel<Looper> );
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    std::atomic<int> saved{ 0 };
    std::string thread;
    {
        const auto looper = launch<Looper>( *dispatcher, &saved, &thread );
        for( int i = 1; i <= 100; ++i ) {
            CHECK( ui.set( names::number, std::int64_t{ i } ) == SendResult::sent );
        }
        CHECK( wait_for( ui, [&] { return ui.value( names::done ) == 5050; } ) );
        // Its other hooks are called between telegrams, and asleep.
        CHECK( wait_for( ui, [&] { return ui.value( names::level ).value_or( 0 ) >= 3; } ) );
        ui.background();
        CHECK( wait_for( ui, [&] { return saved.load() == 1; } ) );
        ui.foreground( 5 );
    }
    CHECK( saved.load() == 2 ); // and as it ends
    CHECK( thread == "Looper" );
    std::puts( "a loop of its own: every telegram, its ticks, its saves, and an end" );
}

// --- models that end while others send ------------------------------------------

struct Nag
{
        static constexpr auto takes = names_of( names::go );
        explicit Nag( std::atomic<bool> *stop ) noexcept
            : stop_( stop )
        {}
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( received.answer ) {
                return;
            }
            while( !stop_->load() && !t.asked_to_end() ) {
                const SendResult asked = t.do_( names::number, std::int64_t{ 1 } ).result;
                CHECK( asked == SendResult::sent || asked == SendResult::full ||
                       asked == SendResult::nobody );
                static_cast<void>( t.event( names::mark, std::int64_t{ 1 } ) );
            }
            static_cast<void>( t.state( names::done, received.telegram.as_integer() ) );
        }

    private:
        std::atomic<bool> *stop_;
};
struct Brief
{
        static constexpr auto takes = names_of( names::number );
        static constexpr auto hears = names_of( names::mark );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            static_cast<void>( t.answer( received, names::counted, std::int64_t{ 1 } ) );
        }
};

// ---- tags, services, and what the dispatcher is told (1.85.0) -------------------------------

inline constexpr Tag slow_ones{ "slow" };
inline constexpr Tag caches{ "caches" };
inline constexpr Service show{ "test.show" };
inline constexpr Key<std::int64_t, do_> slow{ "slow.step" };
inline constexpr Key<std::int64_t, do_> urgent{ "slow.urgent" };
inline constexpr Key<std::int64_t, event> trim{ "all.trim" };
inline constexpr Key<std::string_view, event> shown{ "test.shown" };

// Writes down what it was given, in order.
struct Steps
{
        static constexpr auto takes = names_of( slow, urgent );
        static constexpr auto tags = tags_of( slow_ones, caches );
        explicit Steps( std::vector<std::string> *order ) noexcept
            : order_( order )
        {}
        void receive( Telegraph & /*t*/, const Received &received )
        {
            const std::string number = std::to_string( received.telegram.as_integer() );
            order_->push_back( ( is( received, urgent.name() ) ? "urgent "
                                 : is( received, trim.name() ) ? "trim "
                                                               : "slow " ) +
                               number );
        }

    private:
        std::vector<std::string> *order_;
};

// Shows .md files, and asks for things to be shown.
struct Pages
{
        static constexpr auto takes = names_of( names::go );
        static constexpr auto provides = services( show.kind( ".md" ) );
        static constexpr auto tags = tags_of( caches );
        explicit Pages( std::vector<std::string> *said ) noexcept
            : said_( said )
        {}
        void receive( Telegraph &t, const Received &received )
        {
            if( const auto asked = request_of( received, show ) ) {
                said_->push_back( "pages: " + std::string( asked->kind ) + " " +
                                  std::string( asked->what ) );
                CHECK( t.answer( received, shown, asked->what ) == SendResult::sent );
            } else if( is( received, trim.name() ) ) {
                said_->push_back( "pages: trim" );
            }
        }

    private:
        std::vector<std::string> *said_;
};

struct AsksToShow
{
        static constexpr auto takes = names_of( names::number );
        static constexpr auto hears = names_of( shown );
        AsksToShow( std::vector<std::string> *said, std::vector<SendResult> *results ) noexcept
            : said_( said )
            , results_( results )
        {}
        void receive( Telegraph &t, const Received &received )
        {
            if( received.answer ) {
                said_->push_back( "answered " + std::string( received.as_text() ) );
                return;
            }
            constexpr std::array<std::string_view, 3> kinds{ ".md", ".png", "" };
            const auto kind = kinds[static_cast<std::size_t>( received.telegram.as_integer() )];
            results_->push_back( t.request( show, kind, "/a/b" ).result );
        }

    private:
        std::vector<std::string> *said_;
        std::vector<SendResult> *results_;
};

void the_express_line()
{
    Dispatcher dispatcher;
    std::vector<std::string> order;
    const auto model = launch<Steps>( dispatcher, on_ui_thread, &order );
    TelegraphUi &ui = dispatcher.ui();
    CHECK( dispatcher.express( urgent.name() ) );
    for( std::int64_t i = 0; i < 200; ++i ) {
        CHECK( ui.do_( slow, i ).result == SendResult::sent );
    }
    CHECK( ui.do_( urgent, std::int64_t{ 1 } ).result == SendResult::sent );
    while( model->turn() != 0 ) {
    }
    CHECK( order.size() == 201 && order[0] == "urgent 1" && order[1] == "slow 0" );

    // A stream of them does not keep the others out: after 16, one of those.
    order.clear();
    CHECK( ui.do_( slow, std::int64_t{ 7 } ).result == SendResult::sent );
    for( std::int64_t i = 0; i < 32; ++i ) {
        CHECK( ui.do_( urgent, i ).result == SendResult::sent );
    }
    CHECK( ui.do_( urgent, std::int64_t{ 32 } ).result == SendResult::full ); // and says when full
    while( model->turn() != 0 ) {
    }
    CHECK( order.size() == 33 && order[15] == "urgent 15" && order[16] == "slow 7" );

    // Told otherwise: in its turn.
    order.clear();
    CHECK( dispatcher.express( urgent.name(), false ) );
    CHECK( ui.do_( slow, std::int64_t{ 1 } ).result == SendResult::sent );
    CHECK( ui.do_( urgent, std::int64_t{ 2 } ).result == SendResult::sent );
    while( model->turn() != 0 ) {
    }
    CHECK( ( order == std::vector<std::string>{ "slow 1", "urgent 2" } ) );
}

void blocked_and_logged()
{
    Dispatcher dispatcher;
    std::vector<std::string> order;
    const auto model = launch<Steps>( dispatcher, on_ui_thread, &order );
    TelegraphUi &ui = dispatcher.ui();
    CHECK( dispatcher.log( slow.name() ) );
    CHECK( ui.do_( slow, std::int64_t{ 1 } ).result == SendResult::sent );
    CHECK( dispatcher.block( slow.name() ) );
    CHECK( ui.do_( slow, std::int64_t{ 2 } ).result == SendResult::blocked );
    CHECK( ui.do_( urgent, std::int64_t{ 3 } ).result == SendResult::sent ); // another name
    const std::vector<Traffic> traffic = dispatcher.take_traffic();
    CHECK( traffic.size() == 2 && !traffic[0].blocked && traffic[1].blocked );
    CHECK( traffic[1].telegram.as_integer() == 2 && traffic[1].from == 0 );
    CHECK( dispatcher.take_traffic().empty() );
    CHECK( dispatcher.allow( slow.name() ) && dispatcher.quiet( slow.name() ) );
    // By a tag: every name its models take.
    CHECK( dispatcher.block( slow_ones ) == 2 );
    CHECK( ui.do_( urgent, std::int64_t{ 4 } ).result == SendResult::blocked );
    CHECK( dispatcher.allow( slow_ones ) == 2 );
    CHECK( ui.do_( slow, std::int64_t{ 5 } ).result == SendResult::sent );
    CHECK( dispatcher.take_traffic().empty() );
    while( model->turn() != 0 ) {
    }
    CHECK( ( order == std::vector<std::string>{ "slow 1", "urgent 3", "slow 5" } ) );
}

void to_all_with_a_tag()
{
    Dispatcher dispatcher;
    std::vector<std::string> order;
    std::vector<std::string> said;
    const auto steps = launch<Steps>( dispatcher, on_ui_thread, &order );
    CHECK( dispatcher.ui().to_all( caches, trim, std::int64_t{ 1 } ) == 1 );
    const auto pages = launch<Pages>( dispatcher, on_ui_thread, &said );
    CHECK( dispatcher.ui().to_all( caches, trim, std::int64_t{ 2 } ) == 2 );
    CHECK( dispatcher.ui().to_all( Tag( "nobody" ), trim, std::int64_t{ 3 } ) == 0 );
    while( steps->turn() + pages->turn() != 0 ) {
    }
    CHECK( ( order == std::vector<std::string>{ "trim 1", "trim 2" } ) );
    CHECK( ( said == std::vector<std::string>{ "pages: trim" } ) );
    CHECK( dispatcher.find( caches ).size() == 2 && dispatcher.find( slow_ones ).size() == 1 );
}

void services_of_an_app()
{
    using Why = LaunchRefusal::Why;
    Dispatcher dispatcher;
    TelegraphUi &ui = dispatcher.ui();
    std::vector<std::string> said;
    std::vector<SendResult> results;
    const auto asker = launch<AsksToShow>( dispatcher, on_ui_thread, &said, &results );
    const auto run = [&]( const auto &...models ) {
        while( ( asker->turn() + ... + models->turn() ) != 0 ) {
        }
    };
    // No one provides it: said to who asked, and kept for the stage, since the
    // stage's telegram began it.
    CHECK( ui.do_( names::number, std::int64_t{ 0 } ).result == SendResult::sent );
    run();
    CHECK( results.back() == SendResult::nobody );
    const auto missing = ui.take_missing();
    CHECK( missing && missing->service == "test.show" && missing->kind == ".md" );
    CHECK( !ui.take_missing() );

    auto pages = launch<Pages>( dispatcher, on_ui_thread, &said );
    CHECK( ui.do_( names::number, std::int64_t{ 0 } ).result == SendResult::sent );
    run( pages );
    CHECK( results.back() == SendResult::sent );
    CHECK( ( said == std::vector<std::string>{ "pages: .md /a/b", "answered /a/b" } ) );
    CHECK( ui.do_( names::number, std::int64_t{ 1 } ).result == SendResult::sent ); // .png
    run( pages );
    CHECK( results.back() == SendResult::nobody && ui.take_missing()->kind == ".png" );

    // A second provider of the same is refused, whoever it is, with nothing changed.
    ModelNames second;
    static constexpr auto same = services( show.kind( ".md" ) );
    second.provides = same;
    const auto refused = dispatcher.open( second );
    CHECK( !refused && refused.error().why == Why::name_taken );
    CHECK( !ui.provide( show.kind( ".md" ) ) );
    CHECK( dispatcher.providers().size() == 1 );

    // The stage does for any kind; the very kind still goes to Pages.
    CHECK( ui.provide( show ) );
    said.clear();
    CHECK( ui.do_( names::number, std::int64_t{ 0 } ).result == SendResult::sent );
    CHECK( ui.do_( names::number, std::int64_t{ 1 } ).result == SendResult::sent );
    run( pages );
    struct Asks
    {
            void asked( const Received &received )
            {
                const auto request = request_of( received, show );
                CHECK( request && request->kind == ".png" && request->what == "/a/b" );
                later = received.to_answer();
            }
            std::optional<Received> later;
    } stage;
    static_cast<void>( ui.drain( stage ) );
    CHECK( ui.answer( *stage.later, shown, std::string_view( "stage" ) ) == SendResult::sent );
    run( pages );
    CHECK( ( said ==
             std::vector<std::string>{ "pages: .md /a/b", "answered /a/b", "answered stage" } ) );
    const std::vector<Provider> all = dispatcher.providers();
    CHECK( all.size() == 2 && all[0].by.contains( "Pages" ) && all[1].by == "the stage" );
    CHECK( all[0].kind == ".md" && all[1].kind.empty() );

    // A provider that ends gives its services back.
    pages.reset();
    CHECK( dispatcher.providers().size() == 1 );
    CHECK( ui.do_( names::number, std::int64_t{ 0 } ).result == SendResult::sent );
    run();
    CHECK( results.back() == SendResult::sent ); // to the one for any
}

// Three threads ask a fourth for its service, while the UI tells the
// dispatcher to log, block and hurry what they use: each ask is answered, or
// was refused and says so.
struct Printer
{
        static constexpr auto takes = names_of( names::nothing );
        static constexpr auto provides = services( show );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( const auto asked = request_of( received, show ) ) {
                static_cast<void>( t.answer( received, shown, asked->what ) );
            }
        }
};
template<int N>
struct Asking
{
        static constexpr std::array takes{ Name::from_id( 4000 + N ) };
        static constexpr std::int64_t rounds = 2000;
        explicit Asking( std::atomic<std::int64_t> *settled ) noexcept
            : settled_( settled )
        {}
        void receive( Telegraph &t, const Received & /*received*/ ) noexcept
        {
            for( ; asked_ < rounds; ) {
                ++asked_;
                if( t.request( show, ".txt", "/a/path/of/some/length" ).result ==
                    SendResult::sent ) {
                    return; // its answer brings the next
                }
                settled_->fetch_add( 1 ); // refused: blocked, or its queue full
            }
        }
        std::int64_t asked_ = 0;
        std::atomic<std::int64_t> *settled_;
};

void services_across_threads()
{
    Dispatcher dispatcher;
    TelegraphUi &ui = dispatcher.ui();
    std::atomic<std::int64_t> refused{ 0 };
    const auto printer = launch<Printer>( dispatcher );
    const auto a = launch<Asking<1>>( dispatcher, &refused );
    const auto b = launch<Asking<2>>( dispatcher, &refused );
    const auto c = launch<Asking<3>>( dispatcher, &refused );
    for( const std::uint64_t id : { 4001U, 4002U, 4003U } ) {
        const Telegram go = Telegram::integer( Verb::do_, { Name::from_id( id ), 0 }, 1 );
        CHECK( ui.send( go, {} ) == SendResult::sent );
    }
    std::size_t logged = 0;
    for( int i = 0; i < 300; ++i ) {
        CHECK( dispatcher.log( show.name() ) );
        CHECK( dispatcher.express( show.name(), i % 2 == 0 ) );
        CHECK( i % 5 != 0 || dispatcher.block( show.name() ) );
        std::this_thread::sleep_for( 50us );
        CHECK( dispatcher.allow( show.name() ) );
        logged += dispatcher.take_traffic().size();
        static_cast<void>( ui.drain() );
    }
    CHECK( logged != 0 );
    std::printf( "services across threads: %zu asks logged, %lld refused\n", logged,
                 static_cast<long long>( refused.load() ) );
}

// Off the screen no frame takes what a model says. It waits for no one, and
// the next screen has the latest of each state.
struct Busy
{
        static constexpr auto takes = names_of( names::go );
        explicit Busy( std::atomic<std::int64_t> *took_ms ) noexcept
            : took_ms_( took_ms )
        {}
        void receive( Telegraph &t, const Received & /*received*/ ) noexcept
        {
            const auto from = std::chrono::steady_clock::now();
            for( std::int64_t i = 1; i <= 3000; ++i ) {
                static_cast<void>( t.event( names::mark, i ) );
                if( i % 3 == 0 ) {
                    CHECK( t.state( names::levels, static_cast<std::uint32_t>( i % 30 ) + 1, i ) !=
                           SendResult::full );
                }
            }
            CHECK( t.state( names::level, std::int64_t{ 7 } ) != SendResult::full );
            const auto took = std::chrono::steady_clock::now() - from;
            took_ms_->store(
                std::chrono::duration_cast<std::chrono::milliseconds>( took ).count() );
        }
        std::atomic<std::int64_t> *took_ms_;
};

void no_one_to_take_it()
{
    Dispatcher dispatcher;
    TelegraphUi &ui = dispatcher.ui();
    std::atomic<std::int64_t> took{ -1 };
    const auto busy = launch<Busy>( dispatcher, &took );
    for( int round = 0; round < 3; ++round ) {
        took = -1;
        CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
        ui.away( true );
        CHECK( ui.drain() == 0 );
        for( int i = 0; took == -1 && i < 5000; ++i ) {
            std::this_thread::sleep_for( 1ms );
        }
        CHECK( took >= 0 && took < 500 ); // 3,000 events with 100 ms each to wait: five minutes
        CHECK( ui.wait_stats( 0 ).waits == 0 );
        ui.away( false );
        CHECK( wait_for( ui, [&] { return ui.value( names::level ) == 7; } ) );
        for( std::int64_t i = 2971; i <= 3000; ++i ) {
            if( i % 3 == 0 ) {
                CHECK( wait_for( ui, [&] {
                    return ui.value( names::levels, static_cast<std::uint32_t>( i % 30 ) + 1 ) == i;
                } ) );
            }
        }
    }
    std::printf( "no one to take it: 3,000 events in %lld ms, the states kept\n",
                 static_cast<long long>( took.load() ) );
}

// Takes and drops a name while another model sends to it.
struct Comes
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received &received ) noexcept
        {
            if( is( received, names::go.name() ) ) {
                if( received.telegram.as_integer() == 1 ) {
                    CHECK( t.take( names::number ) );
                } else {
                    t.drop( names::number );
                }
                CHECK( t.state( names::level, received.telegram.as_integer() ) ==
                       SendResult::sent );
            } else {
                ++got;
            }
        }
        std::int64_t got = 0;
};

void taken_while_running()
{
    Dispatcher dispatcher;
    TelegraphUi &ui = dispatcher.ui();
    const auto comes = launch<Comes>( dispatcher );
    CHECK( ui.set( names::number, std::int64_t{ 0 } ) == SendResult::nobody );
    for( int round = 0; round < 50; ++round ) {
        CHECK( ui.do_( names::go, std::int64_t{ 1 } ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::level ) == 1; } ) );
        CHECK( !ui.take( names::number.name() ) ); // a widget cannot have it too
        CHECK( ui.set( names::number, std::int64_t{ round } ) == SendResult::sent );
        CHECK( ui.do_( names::go, std::int64_t{ 0 } ).result == SendResult::sent );
        CHECK( wait_for( ui, [&] { return ui.value( names::level ) == 0; } ) );
        CHECK( ui.take( names::number.name() ) ); // and now it can
        CHECK( ui.set( names::number, std::int64_t{ round } ) == SendResult::sent );
        static_cast<void>( ui.drain() );
        ui.drop( names::number.name() );
    }
}

void ends_while_others_send()
{
    const auto dispatcher = std::make_unique<Dispatcher>();
    TelegraphUi &ui = dispatcher->ui();
    std::atomic<bool> stop{ false };
    const auto nag = launch<Nag>( *dispatcher, &stop );
    CHECK( ui.do_( names::go, std::int64_t{ 9 } ).result == SendResult::sent );
    for( int i = 0; i < 200; ++i ) {
        const auto brief = launch<Brief>( *dispatcher );
        static_cast<void>( ui.drain() );
        std::this_thread::yield();
    }
    stop.store( true );
    CHECK( wait_for( ui, [&] { return ui.value( names::done ) == 9; } ) );
    std::puts( "200 models launched and ended while another sent to them" );
}

} // namespace

int main()
{
    std::setvbuf( stdout, nullptr, _IONBF, 0 );
    the_scene_four_ways();
    one_taker_for_a_name();
    an_answer_of_text();
    a_full_queue();
    a_slow_model_holds_up_itself();
    many_senders();
    lists_of_several_models();
    a_loop_of_its_own();
    ends_while_others_send();
    the_express_line();
    blocked_and_logged();
    to_all_with_a_tag();
    services_of_an_app();
    services_across_threads();
    no_one_to_take_it();
    taken_while_running();
    std::puts( "the express line, blocks and logs, tags, services, names taken while running" );
    std::printf(
        "dispatcher_test: ok (sizeof(Dispatcher) %zu, a model's line %zu and its rings %zu)\n",
        sizeof( Dispatcher ), sizeof( detail::Lane ),
        2 * ( telegraph_size::ring * 32 + telegraph_size::data ) );
    return 0;
}
