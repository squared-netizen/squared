module sq.messaging;

import std;

namespace sq::messaging::detail
{

namespace
{

constexpr std::size_t slots = telegraph_size::routes;

/// A quarter stays empty, so a search for a name that is not there is short.
constexpr std::size_t most_names = slots / 4 * 3;

constexpr std::uint64_t taker_mask = std::uint64_t{ 0xF } << 16U;

[[nodiscard]] constexpr std::size_t home( std::uint64_t id ) noexcept
{
    return static_cast<std::size_t>( ( id ^ ( id >> 32U ) ) & ( slots - 1 ) );
}

[[nodiscard]] constexpr std::uint64_t taken_by( std::uint8_t station ) noexcept
{
    return std::uint64_t{ station } << 16U;
}

} // namespace

void Directory::make()
{
    if( slots_ == nullptr ) {
        slots_ = std::make_unique<Slot[]>( slots );
    }
}

Route Directory::find( Name name ) const noexcept
{
    if( slots_ == nullptr ) {
        return {};
    }
    for( std::size_t i = home( name.id );; i = ( i + 1 ) & ( slots - 1 ) ) {
        const std::uint64_t id = slots_[i].name.load( std::memory_order_acquire );
        if( id == name.id ) {
            return { slots_[i].route.load( std::memory_order_relaxed ) };
        }
        if( id == 0 ) {
            return {};
        }
    }
}

Directory::Slot *Directory::slot_for( Name name ) noexcept
{
    if( slots_ == nullptr ) {
        return nullptr;
    }
    for( std::size_t i = home( name.id );; i = ( i + 1 ) & ( slots - 1 ) ) {
        const std::uint64_t id = slots_[i].name.load( std::memory_order_relaxed );
        if( id == name.id ) {
            return &slots_[i];
        }
        if( id == 0 ) {
            if( size_.load( std::memory_order_relaxed ) == most_names ) {
                return nullptr;
            }
            size_.fetch_add( 1, std::memory_order_relaxed );
            slots_[i].name.store( name.id, std::memory_order_release );
            return &slots_[i];
        }
    }
}

bool Directory::take( Name name, std::uint8_t station ) noexcept
{
    const std::scoped_lock hold( writers_ );
    Slot *slot = slot_for( name );
    if( slot == nullptr ) {
        return false;
    }
    const std::uint64_t now = slot->route.load( std::memory_order_relaxed );
    const std::uint64_t taker = now & taker_mask;
    if( taker != 0 || ( now & Route::stage ) != 0 ) {
        return taker == taken_by( station );
    }
    slot->route.store( now | taken_by( station ), std::memory_order_relaxed );
    return true;
}

void Directory::drop( Name name, std::uint8_t station ) noexcept
{
    const std::scoped_lock hold( writers_ );
    Slot *slot = slot_for( name );
    if( slot != nullptr &&
        ( slot->route.load( std::memory_order_relaxed ) & taker_mask ) == taken_by( station ) ) {
        slot->route.fetch_and( ~taker_mask, std::memory_order_relaxed );
    }
}

bool Directory::take_for_stage( Name name ) noexcept
{
    const std::scoped_lock hold( writers_ );
    Slot *slot = slot_for( name );
    if( slot == nullptr ||
        ( slot->route.load( std::memory_order_relaxed ) & ( taker_mask | Route::stage ) ) != 0 ) {
        return false;
    }
    slot->route.fetch_or( Route::stage, std::memory_order_relaxed );
    return true;
}

void Directory::drop_for_stage( Name name ) noexcept
{
    static_cast<void>( mark( name, Route::stage, false ) );
}

bool Directory::mark( Name name, std::uint64_t flag, bool on ) noexcept
{
    const std::scoped_lock hold( writers_ );
    Slot *slot = slot_for( name );
    if( slot == nullptr ) {
        return false;
    }
    if( on ) {
        slot->route.fetch_or( flag, std::memory_order_relaxed );
    } else {
        slot->route.fetch_and( ~flag, std::memory_order_relaxed );
    }
    return true;
}

bool Directory::hear( Name name, std::uint8_t station ) noexcept
{
    const std::scoped_lock hold( writers_ );
    Slot *slot = slot_for( name );
    if( slot == nullptr ) {
        return false;
    }
    slot->route.fetch_or( std::uint64_t{ 1 } << station, std::memory_order_relaxed );
    return true;
}

void Directory::forget( std::uint8_t station ) noexcept
{
    const std::scoped_lock hold( writers_ );
    if( slots_ == nullptr ) {
        return;
    }
    for( std::size_t i = 0; i < slots; ++i ) {
        const std::uint64_t now = slots_[i].route.load( std::memory_order_relaxed );
        std::uint64_t left = now & ~( std::uint64_t{ 1 } << station );
        if( ( left & taker_mask ) == taken_by( station ) ) {
            left &= ~taker_mask;
        }
        if( left != now ) {
            slots_[i].route.store( left, std::memory_order_relaxed );
        }
    }
}

std::size_t Directory::size() const noexcept
{
    return size_.load( std::memory_order_relaxed );
}

std::size_t Directory::most() noexcept
{
    return most_names;
}

} // namespace sq::messaging::detail
