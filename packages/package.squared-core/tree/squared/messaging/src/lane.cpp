module;

#include <assert.h>

module sq.messaging;

import std;

namespace sq::messaging::detail
{

namespace
{

/// States that wait beside a full queue, an address each: past this many the
/// sender is told `full`.
constexpr std::size_t most_late = 256;

constexpr std::size_t slot_bytes = 32;

[[nodiscard]] std::size_t ring_bytes( const HarnessSettings &settings ) noexcept
{
    return ( std::size_t{ settings.ring } * slot_bytes ) + settings.data;
}

[[nodiscard]] Received read( const Received &left ) noexcept
{
    const PostMark mark = PostMark::of( left.telegram );
    return { .telegram = PostMark::without( left.telegram ),
             .data = left.data,
             .from = mark.station,
             .part = mark.part,
             .answer = mark.answer };
}

} // namespace

// ---- the line between a model and the UI ----------------------------------------------------

Lane::Held::Held() noexcept
    : values( entries, index, text )
{}

Lane::List::List( Name rows, ListSource source, std::span<std::uint32_t> scratch ) noexcept
    : list( rows, source, window, scratch )
    , view_name( Name::from_id( name_hash( ".view", rows.id ) ) )
{}

Lane::Lane( const HarnessSettings &with, std::uint8_t at )
    : settings( with )
    , station( at )
    , storage( std::make_unique<std::byte[]>( 2 * ring_bytes( with ) ) )
    , to_model( { storage.get(), with.ring * slot_bytes },
                { storage.get() + ( with.ring * slot_bytes ), with.data } )
    , to_ui( { storage.get() + ring_bytes( with ), with.ring * slot_bytes },
             { storage.get() + ring_bytes( with ) + ( with.ring * slot_bytes ), with.data } )
{
    assert( std::has_single_bit( with.ring ) && with.ring >= 2 &&
            std::has_single_bit( with.data ) && with.data >= 16 &&
            "HarnessSettings: powers of two, 2 telegrams and 16 bytes or more" );
}

// ---- where other models leave telegrams -----------------------------------------------------

Station::Inbox::Inbox() noexcept
    : ring( slots, data )
{}

void Station::open( Lane &lane ) noexcept
{
    const std::scoped_lock hold( senders_ );
    lane_ = &lane;
    ++launch_;
}

void Station::close() noexcept
{
    // The model has ended: its thread reads here no more. What its jobs
    // answered goes once the lock is let go of.
    std::vector<std::shared_ptr<Task>> untold;
    const std::scoped_lock hold( senders_ );
    lane_ = nullptr;
    inbox_.store( nullptr, std::memory_order_relaxed );
    made_.reset();
    std::vector<Late>().swap( late_ );
    any_late_.store( false, std::memory_order_relaxed );
    untold.swap( done_ );
    any_done_.store( false, std::memory_order_relaxed );
}

void Station::leave( std::shared_ptr<Task> task ) noexcept
{
    const std::scoped_lock hold( senders_ );
    if( lane_ == nullptr || task->launch != launch_ ) {
        return; // the model that asked has ended
    }
    done_.push_back( std::move( task ) );
    any_done_.store( true, std::memory_order_relaxed );
    wake();
}

std::shared_ptr<Task> Station::take_done() noexcept
{
    if( !any_done_.load( std::memory_order_acquire ) ) {
        return nullptr;
    }
    const std::scoped_lock hold( senders_ );
    std::shared_ptr<Task> task = std::move( done_.front() );
    done_.erase( done_.begin() );
    any_done_.store( !done_.empty(), std::memory_order_relaxed );
    return task;
}

void Station::wake() noexcept
{
    // As the UI wakes a model (telegraph.cpp): one of the two sees the other.
    std::atomic_thread_fence( std::memory_order_seq_cst );
    if( lane_->model_sleeping.load( std::memory_order_relaxed ) &&
        lane_->model_sleeping.exchange( false, std::memory_order_relaxed ) ) {
        lane_->model_wake.signal();
    }
}

PostResult Station::leave( const Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    const std::scoped_lock hold( senders_ );
    if( lane_ == nullptr ) {
        return PostResult::nobody;
    }
    if( made_ == nullptr ) {
        made_ = std::make_unique<Inbox>();
        inbox_.store( made_.get(), std::memory_order_release );
    }
    const bool state = telegram.verb() == Verb::state;
    // An address with a state that waits takes this one there too, so the
    // latest is the one that arrives last.
    const auto same = [&]( const Late &late ) {
        return late.telegram.address() == telegram.address();
    };
    const auto waiting =
        state && !late_.empty() ? std::ranges::find_if( late_, same ) : late_.end();
    PostResult result = PostResult::late;
    if( waiting != late_.end() ) {
        waiting->telegram = telegram;
        waiting->data.assign( data.begin(), data.end() );
    } else if( !late_.empty() ) {
        // Behind what waits already: nothing overtakes a state.
        if( !state || late_.size() == most_late ) {
            return PostResult::full;
        }
        late_.push_back( { telegram, { data.begin(), data.end() } } );
    } else {
        switch( made_->ring.push( telegram, data ) ) {
            case RingResult::sent:
                result = PostResult::sent;
                break;
            case RingResult::too_large:
                return PostResult::too_large;
            case RingResult::full:
                if( !state ) {
                    return PostResult::full;
                }
                late_.push_back( { telegram, { data.begin(), data.end() } } );
                any_late_.store( true, std::memory_order_relaxed );
                break;
        }
    }
    wake();
    return result;
}

std::optional<Received> Station::front() const noexcept
{
    const Inbox *inbox = inbox_.load( std::memory_order_acquire );
    if( inbox == nullptr ) {
        return std::nullopt;
    }
    const std::optional<Received> left = inbox->ring.front();
    return left ? std::optional<Received>( read( *left ) ) : std::nullopt;
}

void Station::pop() noexcept
{
    inbox_.load( std::memory_order_relaxed )->ring.pop();
}

std::optional<Received> Station::take_late( std::vector<std::byte> &text ) noexcept
{
    if( !any_late_.load( std::memory_order_acquire ) ) {
        return std::nullopt;
    }
    const std::scoped_lock hold( senders_ );
    // What was sent before it waited goes first.
    if( late_.empty() || made_->ring.front().has_value() ) {
        return std::nullopt;
    }
    const Telegram telegram = late_.front().telegram;
    text = std::move( late_.front().data );
    late_.erase( late_.begin() );
    any_late_.store( !late_.empty(), std::memory_order_relaxed );
    return read( { .telegram = telegram, .data = text } );
}

bool Station::empty() const noexcept
{
    const Inbox *inbox = inbox_.load( std::memory_order_acquire );
    return ( inbox == nullptr || !inbox->ring.front().has_value() ) &&
           !any_late_.load( std::memory_order_acquire ) &&
           !any_done_.load( std::memory_order_acquire );
}

} // namespace sq::messaging::detail
