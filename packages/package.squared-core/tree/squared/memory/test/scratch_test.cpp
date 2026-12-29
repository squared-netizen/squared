// sq.memory: the scratch. The UI thread's is the one a thread without a
// ScratchThread gets; reset_scratch takes back a turn; trim_scratch has each
// thread give its pages back at its next reset; a ScratchThread gives its
// thread scratch of its own, and gives it back when it ends.

#include <stdio.h>

import sq.memory;

import std;

namespace
{

int failures = 0;

#define CHECK( condition )                                                                         \
    do {                                                                                           \
        if( !( condition ) ) {                                                                     \
            std::println( stderr, "{}:{}: CHECK failed: {}", __FILE__, __LINE__, #condition );     \
            ++failures;                                                                            \
        }                                                                                          \
    } while( false )

} // namespace

int main()
{
    // This thread is the UI's: the first to reset it.
    sq::reset_scratch();
    sq::Arena &ui = sq::scratch();
    CHECK( &ui == &sq::scratch() );
    std::string_view line = ui.format( "frame {}", 1 );
    CHECK( line == "frame 1" && ui.used() > 0 );
    sq::reset_scratch();
    CHECK( ui.used() == 0 );

    // trim_scratch: this thread gives its pages back at its next reset.
    static_cast<void>( ui.push<std::byte>( 4 * sq::Arena::step ) );
    CHECK( ui.committed() == 4 * sq::Arena::step );
    sq::reset_scratch();
    CHECK( ui.committed() == 4 * sq::Arena::step ); // no trim asked
    sq::trim_scratch();
    sq::reset_scratch();
    CHECK( ui.committed() == sq::Arena::step );

    // A thread with a ScratchThread has its own, and turns of its own.
    std::atomic<bool> own{ false };
    std::atomic<bool> claimed{ false };
    std::atomic<bool> reset{ false };
    std::atomic<std::size_t> committed_after{ 1 };
    std::thread model( [&]() noexcept {
        const sq::ScratchThread thread;
        claimed = thread.claimed();
        sq::Arena &mine = sq::scratch();
        own = &mine != &ui;
        static_cast<void>( mine.push<int>( 10 ) );
        sq::reset_scratch();
        reset = mine.used() == 0;
        committed_after = mine.committed();
    } );
    model.join();
    CHECK( claimed && own && reset );
    CHECK( committed_after == sq::Arena::step );
    // The UI's was not touched meanwhile.
    CHECK( ui.used() == 0 );

    // Its slot is free again once it ends: as many threads as there are
    // slots, one after another, each gets one.
    for( std::size_t i = 0; i < sq::scratch_threads * 2; ++i ) {
        bool got = false;
        std::thread t( [&got]() noexcept {
            const sq::ScratchThread thread;
            got = thread.claimed();
        } );
        t.join();
        CHECK( got );
    }

    // At once: the slots, then one too many.
    {
        std::array<std::optional<sq::ScratchThread>, 1> here{};
        here[0].emplace();
        CHECK( here[0]->claimed() );
        std::atomic<std::size_t> waiting{ 0 };
        std::atomic<bool> go{ false };
        std::atomic<std::size_t> got{ 0 };
        std::vector<std::thread> threads;
        for( std::size_t i = 0; i < sq::scratch_threads; ++i ) {
            threads.emplace_back( [&]() noexcept {
                const sq::ScratchThread thread;
                if( thread.claimed() ) {
                    ++got;
                }
                ++waiting;
                while( !go ) {
                    std::this_thread::yield();
                }
            } );
        }
        while( waiting < sq::scratch_threads ) {
            std::this_thread::yield();
        }
        go = true;
        for( std::thread &t : threads ) {
            t.join();
        }
        // One slot was this thread's: the rest got one, one went without.
        CHECK( got == sq::scratch_threads - 1 );
    }

    if( failures != 0 ) {
        std::println( stderr, "scratch_test: {} failed", failures );
        return 1;
    }
    std::println( "scratch_test: ok" );
    return 0;
}
