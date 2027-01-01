// Parcels (ParcelKey): a struct of the app's own, one that only moves, from
// the UI to a model on its thread, from a model to a screen, between two
// models and between two parts of one; each opened once, in the order sent;
// one sent while no one takes its name waiting for who does next, a screen
// made again or a model launched later; refused and given back past 32, and
// when the name is blocked; to a model with a loop of its own; and a sender
// and a taker that comes and goes at the same moment, none lost.
//
// Run under ThreadSanitizer on desktop Linux before each package. Every wait
// has a timeout.

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>

import sq.messaging;
import std;

using namespace sq::messaging;
using namespace std::chrono_literals;

namespace
{

#define CHECK( condition )                                                                         \
    do {                                                                                           \
        if( !( condition ) ) {                                                                     \
            std::fprintf( stderr, "parcel_test.cpp:%d: %s\n", __LINE__, #condition );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using Clock = std::chrono::steady_clock;

/// One that only moves, with more in it than a telegram's text may have.
struct Plan
{
        std::unique_ptr<int> number;
        std::string text;
};

[[nodiscard]] Plan plan_of( int number )
{
    return { std::make_unique<int>( number ), std::string( 100'000, 'x' ) };
}

namespace names
{
inline constexpr ParcelKey<Plan> ask{ "plan.ask" };
inline constexpr ParcelKey<Plan> made{ "plan.made" };
inline constexpr ParcelKey<Plan> between{ "plan.between" };
inline constexpr Key<void, do_> go{ "plan.go" };
} // namespace names

/// The stage's part: what it was asked, as a screen would be told.
struct Screen
{
        std::vector<int> got;
        void asked( const Received &received )
        {
            if( auto plan = unpack( received, names::made ) ) {
                CHECK( plan->text.size() == 100'000 );
                got.push_back( *plan->number );
            }
            CHECK( !unpack( received, names::ask ) ); // not that one
        }
};

template<typename H, typename F>
[[nodiscard]] bool wait_for( TelegraphUi &ui, H &handler, F ready )
{
    const auto end = Clock::now() + 5s;
    while( Clock::now() < end ) {
        static_cast<void>( ui.drain( handler ) );
        if( ready() ) {
            return true;
        }
        if( ui.ready_to_sleep() ) {
            pollfd fd{ ui.wake_fd(), POLLIN, 0 };
            static_cast<void>( ::poll( &fd, 1, 1000 ) );
        }
        ui.woke();
    }
    return false;
}

/// Sends back what it is asked, twice the number.
struct Planner
{
        static constexpr auto takes = names_of( names::ask, names::go );
        void receive( Telegraph &t, const Received &received )
        {
            if( auto plan = unpack( received, names::ask ) ) {
                CHECK( received.from == 0 );
                *plan->number *= 2;
                const SendResult sent = t.send( names::made, std::move( *plan ) );
                CHECK( sent == SendResult::sent || sent == SendResult::pending );
            }
        }
};

void there_and_back()
{
    Dispatcher dispatcher;
    auto planner = dispatcher.launch<Planner>();
    CHECK( planner.has_value() );
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    CHECK( ui.take( names::made.name() ) );
    for( int i = 1; i <= 20; ++i ) {
        CHECK( ui.send( names::ask, plan_of( i ) ) == SendResult::sent );
    }
    CHECK( wait_for( ui, screen, [&] { return screen.got.size() == 20; } ) );
    for( int i = 1; i <= 20; ++i ) {
        CHECK( screen.got[static_cast<std::size_t>( i - 1 )] == 2 * i );
    }
}

// Android makes the window again: what the model said meanwhile is there.
void waits_for_a_screen()
{
    Dispatcher dispatcher;
    auto planner = dispatcher.launch<Planner>();
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    CHECK( ui.send( names::ask, plan_of( 3 ) ) == SendResult::sent );
    CHECK( ui.send( names::ask, plan_of( 4 ) ) == SendResult::sent );
    std::this_thread::sleep_for( 50ms );
    static_cast<void>( ui.drain( screen ) );
    CHECK( screen.got.empty() );
    CHECK( ui.take( names::made.name() ) );
    CHECK( wait_for( ui, screen, [&] { return screen.got.size() == 2; } ) );
    CHECK( screen.got == ( std::vector<int>{ 6, 8 } ) );
    ui.drop( names::made.name() );
    CHECK( ui.send( names::ask, plan_of( 5 ) ) == SendResult::sent );
    std::this_thread::sleep_for( 50ms );
    static_cast<void>( ui.drain( screen ) );
    CHECK( screen.got.size() == 2 );
    CHECK( ui.take( names::made.name() ) );
    CHECK( wait_for( ui, screen, [&] { return screen.got.size() == 3; } ) );
}

// Sent before its model is there, and past what may wait.
void waits_for_a_model()
{
    Dispatcher dispatcher;
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    for( int i = 0; i < 32; ++i ) {
        CHECK( ui.send( names::ask, plan_of( i ) ) == SendResult::pending );
    }
    Plan late = plan_of( 99 );
    CHECK( ui.send( names::ask, std::move( late ) ) == SendResult::full );
    CHECK( late.number != nullptr && *late.number == 99 && late.text.size() == 100'000 );
    CHECK( ui.take( names::made.name() ) );
    auto planner = dispatcher.launch<Planner>( on_ui_thread );
    CHECK( planner.has_value() );
    static_cast<void>( ( *planner )->turn() );
    static_cast<void>( ui.drain( screen ) );
    CHECK( screen.got.size() == 32 && screen.got.back() == 62 );

    CHECK( dispatcher.block( names::ask.name() ) );
    CHECK( ui.send( names::ask, std::move( late ) ) == SendResult::blocked );
    CHECK( *late.number == 99 );
    CHECK( dispatcher.allow( names::ask.name() ) );
    CHECK( ui.send( names::ask, std::move( late ) ) == SendResult::sent );
}

/// Two parts, and a model beside them, each passing it on.
struct First
{
        static constexpr auto takes = names_of( names::go );
        void receive( Telegraph &t, const Received & )
        {
            CHECK( t.send( names::ask, plan_of( 7 ) ) == SendResult::sent );
        }
};
struct Second
{
        static constexpr auto takes = names_of( names::ask );
        void receive( Telegraph &t, const Received &received )
        {
            auto plan = unpack( received, names::ask );
            CHECK( plan && *plan->number == 7 && received.from != 0 );
            ++*plan->number;
            CHECK( t.send( names::between, std::move( *plan ) ) == SendResult::sent );
        }
};
/// A loop of its own.
struct Loop
{
        static constexpr auto takes = names_of( names::between );
        void main_loop( Telegraph &t )
        {
            while( const auto received = t.next() ) {
                if( auto plan = unpack( *received, names::between ) ) {
                    ++*plan->number;
                    static_cast<void>( t.send( names::made, std::move( *plan ) ) );
                }
            }
        }
};

void between_models()
{
    Dispatcher dispatcher;
    auto loop = dispatcher.launch<Loop>();
    auto parts = dispatcher.launch<Composite<First, Second>>();
    CHECK( loop.has_value() && parts.has_value() );
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    CHECK( ui.take( names::made.name() ) );
    for( std::size_t i = 1; i <= 5; ++i ) {
        static_cast<void>( ui.do_( names::go ) );
        CHECK( wait_for( ui, screen, [&] { return screen.got.size() == i; } ) );
        CHECK( screen.got.back() == 9 );
    }
}

/// A model with no `takes`: it has the rest, but not what it sends itself.
struct Only
{
        int mine = 0;
        void receive( Telegraph &t, const Received &received )
        {
            CHECK( !unpack( received, names::made ) );
            if( auto plan = unpack( received, names::ask ) ) {
                CHECK( t.send( names::made, std::move( *plan ) ) == SendResult::pending );
            }
        }
};

void the_rest()
{
    Dispatcher dispatcher;
    auto only = dispatcher.launch<Only>( on_ui_thread );
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    CHECK( ui.send( names::ask, plan_of( 1 ) ) == SendResult::sent );
    static_cast<void>( ( *only )->turn() );
    static_cast<void>( ( *only )->turn() );
    CHECK( ui.take( names::made.name() ) );
    static_cast<void>( ui.drain( screen ) );
    CHECK( screen.got == std::vector<int>{ 1 } );
}

// The screen comes and goes as they are sent: each comes once, in order.
void none_lost()
{
    Dispatcher dispatcher;
    auto planner = dispatcher.launch<Planner>();
    TelegraphUi &ui = dispatcher.ui();
    Screen screen;
    int sent = 0;
    const auto end = Clock::now() + 10s;
    bool there = false;
    while( screen.got.size() < 2000 && Clock::now() < end ) {
        if( std::cmp_less( screen.got.size() + 20, sent ) || sent == 2000 ) {
            if( !there ) {
                there = ui.take( names::made.name() );
                CHECK( there );
            }
        } else {
            CHECK( ui.send( names::ask, { std::make_unique<int>( sent ),
                                          std::string( 100'000, 'y' ) } ) == SendResult::sent );
            ++sent;
            if( sent % 7 == 0 && there ) {
                ui.drop( names::made.name() );
                there = false;
            }
        }
        static_cast<void>( ui.drain( screen ) );
    }
    CHECK( screen.got.size() == 2000 );
    for( std::size_t i = 0; i < screen.got.size(); ++i ) {
        CHECK( std::cmp_equal( screen.got[i], 2 * i ) );
    }
}

} // namespace

int main()
{
    there_and_back();
    waits_for_a_screen();
    waits_for_a_model();
    between_models();
    the_rest();
    none_lost();
    std::printf( "parcel_test: all passed\n" );
    return 0;
}
