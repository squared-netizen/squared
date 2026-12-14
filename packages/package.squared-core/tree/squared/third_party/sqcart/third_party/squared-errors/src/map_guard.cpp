// The guard on mapped files: a table of watched ranges, and a SIGBUS handler
// that swaps a page of zeros in for a page the file no longer has.
// Everything the handler touches is a lock-free atomic or a system call.

module;

#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>

module sq.errors;

import std;

namespace sq::errors
{
namespace
{

/// A watched mapping. `size` is written last (release) and read first
/// (acquire): 0 means free, or not ready yet.
struct Slot
{
        std::atomic<std::uintptr_t> begin{ 0 };
        std::atomic<std::size_t> size{ 0 };
        std::atomic<bool> taken{ false };
        std::atomic<bool> cut{ false };
};

std::array<Slot, MapGuard::most> g_slots{};
std::once_flag g_install;
std::uintptr_t g_page = 4096; // set once, before the handler is
struct sigaction g_previous = {};

/** @brief Give `signal` to the handler there before ours, as it would have had it. */
void hand_on( int signal, siginfo_t *info, void *context ) noexcept
{
    if( ( g_previous.sa_flags & SA_SIGINFO ) != 0 && g_previous.sa_sigaction != nullptr ) {
        g_previous.sa_sigaction( signal, info, context );
        return;
    }
    if( g_previous.sa_handler == SIG_DFL || g_previous.sa_handler == SIG_IGN ) {
        // The system's own way: a fault happens again on return and ends the
        // process with its usual report; a signal that was sent is sent again.
        static_cast<void>( ::signal( signal, SIG_DFL ) );
        if( info == nullptr || info->si_code <= 0 ) {
            static_cast<void>( ::raise( signal ) );
        }
        return;
    }
    g_previous.sa_handler( signal );
}

void on_bus( int signal, siginfo_t *info, void *context )
{
    if( recover_fault( signal, info ) ) {
        return;
    }
    hand_on( signal, info, context );
}

void install() noexcept
{
    const long page = ::sysconf( _SC_PAGESIZE );
    if( page > 0 ) {
        g_page = static_cast<std::uintptr_t>( page );
    }
    struct sigaction action = {};
    action.sa_sigaction = on_bus;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset( &action.sa_mask );
    static_cast<void>( ::sigaction( SIGBUS, &action, &g_previous ) );
}

} // namespace

bool recover_fault( int signal, const void *info ) noexcept
{
    if( signal != SIGBUS || info == nullptr ) {
        return false;
    }
    const auto *fault = static_cast<const siginfo_t *>( info );
    if( fault->si_code != BUS_ADRERR ) {
        return false;
    }
    const auto address = reinterpret_cast<std::uintptr_t>( fault->si_addr );
    for( Slot &slot : g_slots ) {
        const std::size_t size = slot.size.load( std::memory_order_acquire );
        const std::uintptr_t begin = slot.begin.load( std::memory_order_relaxed );
        if( size == 0 || address < begin || address - begin >= size ) {
            continue;
        }
        const int saved = errno;
        // NOLINTNEXTLINE(performance-no-int-to-ptr): the page the fault is in
        void *page = reinterpret_cast<void *>( address & ~( g_page - 1 ) );
        const bool swapped = ::mmap( page, g_page, PROT_READ,
                                     MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0 ) != MAP_FAILED;
        errno = saved;
        if( !swapped ) {
            return false;
        }
        slot.cut.store( true, std::memory_order_relaxed );
        return true;
    }
    return false;
}

MapGuard::MapGuard( const void *data, std::size_t size ) noexcept
{
    if( data == nullptr || size == 0 ) {
        return;
    }
    std::call_once( g_install, install );
    for( std::size_t i = 0; i < g_slots.size(); ++i ) {
        Slot &slot = g_slots[i];
        bool taken = false;
        if( slot.taken.compare_exchange_strong( taken, true, std::memory_order_acq_rel ) ) {
            slot.cut.store( false, std::memory_order_relaxed );
            slot.begin.store( reinterpret_cast<std::uintptr_t>( data ), std::memory_order_relaxed );
            slot.size.store( size, std::memory_order_release );
            slot_ = static_cast<std::int32_t>( i );
            return;
        }
    }
}

MapGuard::~MapGuard()
{
    reset();
}

MapGuard::MapGuard( MapGuard &&other ) noexcept
    : slot_( std::exchange( other.slot_, -1 ) )
{}

MapGuard &MapGuard::operator=( MapGuard &&other ) noexcept
{
    if( this != &other ) {
        reset();
        slot_ = std::exchange( other.slot_, -1 );
    }
    return *this;
}

bool MapGuard::cut_short() const noexcept
{
    return slot_ >= 0 &&
           g_slots[static_cast<std::size_t>( slot_ )].cut.load( std::memory_order_relaxed );
}

void MapGuard::reset() noexcept
{
    if( slot_ < 0 ) {
        return;
    }
    Slot &slot = g_slots[static_cast<std::size_t>( slot_ )];
    slot.size.store( 0, std::memory_order_release );
    slot.taken.store( false, std::memory_order_release );
    slot_ = -1;
}

} // namespace sq::errors
