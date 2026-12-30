module;

#include <assert.h>
#include <pthread.h>

module sq.memory;

import std;

namespace sq
{

namespace
{

/// One thread's scratch, and when it last trimmed.
struct Turns final
{
        Arena arena;
        std::uint32_t trimmed_at = 0;
};

// Constant-initialised: no arena reserves anything before its first push.
// The UI thread's scratch is the one any thread without a ScratchThread
// gets; its owner is the first such thread to reset it (the UI's first
// frame), so a debug build can stop another from using it.
// Never destroyed: a thread may still be in its turn as the process ends, and
// the system takes the pages back then anyway. (sqIDE's CI, 2026-12-30: a
// model wrote its text into a scratch that exit() had unmapped.)
[[clang::no_destroy]] Turns g_ui;
std::atomic<pthread_t> g_ui_owner{};

struct Slot final
{
        std::atomic<pthread_t> owner{};
        Turns turns;
};
[[clang::no_destroy]] std::array<Slot, scratch_threads> g_slots{};
std::atomic<std::uint32_t> g_claimed{ 0 };

/// Bumped by trim_scratch(); each thread trims when it has not seen the latest.
std::atomic<std::uint32_t> g_trim{ 0 };

Turns &mine() noexcept
{
    if( g_claimed.load( std::memory_order_acquire ) != 0 ) {
        const pthread_t me = ::pthread_self();
        for( Slot &slot : g_slots ) {
            if( ::pthread_equal( slot.owner.load( std::memory_order_relaxed ), me ) != 0 ) {
                return slot.turns;
            }
        }
    }
    return g_ui;
}

} // namespace

Arena &scratch() noexcept
{
    Turns &turns = mine();
#ifndef NDEBUG
    if( &turns == &g_ui ) {
        const pthread_t owner = g_ui_owner.load( std::memory_order_relaxed );
        assert( ( owner == pthread_t{} || ::pthread_equal( owner, ::pthread_self() ) != 0 ) &&
                "sq::scratch() off the UI thread: give the thread a ScratchThread, or an Arena" );
    }
#endif
    return turns.arena;
}

void reset_scratch() noexcept
{
    Turns &turns = mine();
    if( &turns == &g_ui ) {
        pthread_t none{};
        static_cast<void>( g_ui_owner.compare_exchange_strong( none, ::pthread_self(),
                                                               std::memory_order_relaxed ) );
    }
    turns.arena.reset();
    const std::uint32_t asked = g_trim.load( std::memory_order_relaxed );
    if( turns.trimmed_at != asked ) {
        turns.trimmed_at = asked;
        turns.arena.trim();
    }
}

void trim_scratch() noexcept
{
    g_trim.fetch_add( 1, std::memory_order_relaxed );
}

ScratchThread::ScratchThread() noexcept
{
    const pthread_t me = ::pthread_self();
    for( std::size_t index = 0; index < g_slots.size(); ++index ) {
        pthread_t none{};
        if( g_slots[index].owner.compare_exchange_strong( none, me, std::memory_order_acq_rel ) ) {
            slot_ = index;
            g_slots[index].turns.trimmed_at = g_trim.load( std::memory_order_relaxed );
            g_claimed.fetch_add( 1, std::memory_order_release );
            return;
        }
    }
}

ScratchThread::~ScratchThread()
{
    if( !claimed() ) {
        return;
    }
    Slot &slot = g_slots[slot_];
    slot.turns.arena.release();
    g_claimed.fetch_sub( 1, std::memory_order_release );
    slot.owner.store( pthread_t{}, std::memory_order_release );
}

} // namespace sq
