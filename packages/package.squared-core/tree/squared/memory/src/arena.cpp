module;

#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

module sq.memory;

import std;

namespace sq
{

namespace
{

constexpr std::size_t round_up( std::size_t value, std::size_t to ) noexcept
{
    return value > std::numeric_limits<std::size_t>::max() - ( to - 1 )
               ? 0
               : ( value + to - 1 ) / to * to;
}

/// Out of room, or the system refused the pages: as `operator new` failing,
/// the end of the process, said first.
[[noreturn]] void out_of_room( const char *why, std::size_t bytes ) noexcept
{
    std::fprintf( stderr, "sq::Arena: %s (%zu bytes)\n", why,
                  bytes ); // NOLINT(cppcoreguidelines-pro-type-vararg)
    std::abort();
}

} // namespace

Arena::~Arena()
{
    if( base_ != nullptr ) {
        ::munmap( base_, reserve_ );
    }
}

void *Arena::grow_into( std::size_t bytes, std::size_t align ) noexcept
{
    if( base_ == nullptr ) {
        const std::size_t want = reserve_ == 0 ? default_reserve : reserve_;
        const std::size_t reserve = std::max( round_up( want, step ), step );
        // Address space, no access: no memory until committed.
        void *at = ::mmap( nullptr, reserve, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
                           -1, 0 );
        if( at == MAP_FAILED ) {
            out_of_room( "address space refused", reserve );
        }
        base_ = static_cast<std::byte *>( at );
        reserve_ = reserve;
    }
    const std::size_t start = round_up( used_, align );
    const std::size_t end = start + bytes;
    if( start < used_ || end < start || end > reserve_ ) {
        out_of_room( "past its reserve", bytes );
    }
    if( end > committed_ ) {
        const std::size_t now = std::min( round_up( end, step ), reserve_ );
        if( ::mprotect( base_ + committed_, now - committed_, PROT_READ | PROT_WRITE ) != 0 ) {
            out_of_room( "pages refused", now - committed_ );
        }
        committed_ = now;
    }
    used_ = end;
    peak_ = std::max( peak_, used_ );
    return base_ + start;
}

std::string_view Arena::copy( std::string_view text ) noexcept
{
    if( text.empty() ) {
        return {};
    }
    auto *at = static_cast<char *>( bump( text.size(), 1 ) );
    std::memcpy( at, text.data(), text.size() );
    return { at, text.size() };
}

void Arena::release() noexcept
{
    if( base_ != nullptr ) {
        ::munmap( base_, reserve_ );
    }
    base_ = nullptr;
    used_ = 0;
    peak_ = 0;
    committed_ = 0;
}

void Arena::trim() noexcept
{
    if( base_ == nullptr ) {
        return;
    }
    const std::size_t keep = std::max( round_up( used_, step ), step );
    if( committed_ <= keep ) {
        return;
    }
    // Their contents dropped (zero when touched again), then no access, so
    // the next growth commits them as fresh pages.
    static_cast<void>( ::madvise( base_ + keep, committed_ - keep, MADV_DONTNEED ) );
    static_cast<void>( ::mprotect( base_ + keep, committed_ - keep, PROT_NONE ) );
    committed_ = keep;
}

} // namespace sq
