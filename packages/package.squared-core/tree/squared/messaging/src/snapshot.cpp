module sq.messaging;

import std;

namespace sq::messaging
{

// ---- the model's end: naming, filling, publishing ------------------------------------------

detail::SnapshotChannel *Telegraph::snapshot_named( Name name, bool add ) noexcept
{
    // The model's thread is the only one that adds, so its own count needs
    // no ordering; the release below is for the UI.
    const std::uint32_t count = lane_.snapshots_count.load( std::memory_order_relaxed );
    for( std::uint32_t i = 0; i < count; ++i ) {
        if( lane_.snapshot_names[i] == name ) {
            return &lane_.snapshot_channels[i];
        }
    }
    if( !add || count == telegraph_size::snapshots ) {
        return nullptr;
    }
    lane_.snapshot_names[count] = name;
    lane_.snapshots_count.store( count + 1, std::memory_order_release );
    return &lane_.snapshot_channels[count];
}

std::span<std::byte> Telegraph::snapshot( const SnapshotKey &key, std::size_t bytes )
{
    detail::SnapshotChannel *channel = snapshot_named( key.name(), true );
    if( channel == nullptr ) {
        return {};
    }
    return channel->back( bytes );
}

bool Telegraph::publish( const SnapshotKey &key, std::size_t bytes ) noexcept
{
    detail::SnapshotChannel *channel = snapshot_named( key.name(), false );
    if( channel == nullptr ) {
        return false;
    }
    channel->publish( bytes );
    wake_ui();
    return true;
}

// ---- the UI's end: the newest ---------------------------------------------------------------

std::optional<SnapshotView> TelegraphUi::snapshot( const SnapshotKey &key ) noexcept
{
    note( key );
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane == nullptr ) {
            continue;
        }
        const std::uint32_t count = lane->snapshots_count.load( std::memory_order_acquire );
        for( std::uint32_t i = 0; i < count; ++i ) {
            if( lane->snapshot_names[i] == key.name() ) {
                return lane->snapshot_channels[i].latest();
            }
        }
    }
    return std::nullopt;
}

} // namespace sq::messaging
