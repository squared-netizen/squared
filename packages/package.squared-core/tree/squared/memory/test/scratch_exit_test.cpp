// A thread still using its scratch as the process ends keeps it: exit()
// destroys statics while other threads run, and once unmapped the scratch
// under a model that was still in its turn.

import sq.memory;
import std;

namespace
{

/// Made first, so destroyed last: gives the thread time after every other
/// static of the program has gone.
struct Late final
{
        ~Late() { std::this_thread::sleep_for( std::chrono::milliseconds{ 100 } ); }
};
Late late;

} // namespace

int main()
{
    std::atomic<bool> started{ false };
    std::thread( [&started] {
        const sq::ScratchThread mine;
        for( std::uint64_t turn = 0;; ++turn ) {
            sq::reset_scratch();
            static_cast<void>( sq::scratch().format( "turn {}", turn ) );
            if( turn == 0 ) {
                started = true;
                started.notify_one();
            }
        }
    } ).detach();
    started.wait( false );
    std::println( "scratch_exit_test: ends with a thread in its turn" );
    return 0;
}
