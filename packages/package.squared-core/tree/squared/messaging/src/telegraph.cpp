module;

#include <assert.h>
#include <errno.h>
#include <poll.h>

module sq.messaging;

import std;

namespace sq::messaging
{

namespace
{

// Rows and their view counts travel as floats: exact up to 2^24.
[[maybe_unused]] constexpr std::uint32_t exact_rows = 1U << 24;

} // namespace

// ---- the model's end --------------------------------------------------------------------

bool Telegraph::watch( int fd ) noexcept
{
    if( fd < 0 || !lane_.reads ) {
        return false;
    }
    for( std::size_t i = 0; i < lane_.watched_count; ++i ) {
        if( lane_.watched[i] == fd ) {
            return true;
        }
    }
    if( lane_.watched_count == telegraph_size::watches ) {
        return false;
    }
    lane_.watched[lane_.watched_count] = fd;
    lane_.watched_ready[lane_.watched_count] = false;
    ++lane_.watched_count;
    return true;
}

void Telegraph::unwatch( int fd ) noexcept
{
    for( std::size_t i = 0; i < lane_.watched_count; ++i ) {
        if( lane_.watched[i] == fd ) {
            const std::size_t last = lane_.watched_count - 1;
            lane_.watched[i] = lane_.watched[last];
            lane_.watched_ready[i] = lane_.watched_ready[last];
            lane_.watched_count = static_cast<std::uint32_t>( last );
            return;
        }
    }
}

std::size_t Telegraph::watching() const noexcept
{
    return lane_.watched_count;
}

void Telegraph::sleep( int timeout_ms ) noexcept
{
    const std::size_t count = lane_.watched_count;
    if( count == 0 ) {
        if( timeout_ms != 0 ) {
            lane_.model_wake.wait( timeout_ms );
        }
        lane_.model_wake.clear();
        return;
    }
    // The wake first, then the watched; a descriptor of -1 (no wake) poll skips.
    std::array<pollfd, telegraph_size::watches + 1> fds{};
    fds[0] = { lane_.model_wake.fd(), POLLIN, 0 };
    for( std::size_t i = 0; i < count; ++i ) {
        fds[i + 1] = { lane_.watched[i], POLLIN, 0 };
    }
    // nfds_t is 32 bits on bionic; count is at most TELEGRAPH_WATCHES (16).
    while( ::poll( fds.data(), static_cast<nfds_t>( count + 1 ), timeout_ms ) < 0 &&
           errno == EINTR ) {
    }
    for( std::size_t i = 0; i < count; ++i ) {
        // Readable, closed (POLLHUP) or failed: `readable` finds out which.
        if( fds[i + 1].revents != 0 ) {
            lane_.watched_ready[i] = true;
        }
    }
    lane_.model_wake.clear();
}

void Telegraph::look_at_watched() noexcept
{
    const std::size_t count = lane_.watched_count;
    if( count == 0 ) {
        return;
    }
    std::array<pollfd, telegraph_size::watches> fds{};
    for( std::size_t i = 0; i < count; ++i ) {
        fds[i] = { lane_.watched[i], POLLIN, 0 };
    }
    while( ::poll( fds.data(), static_cast<nfds_t>( count ), 0 ) < 0 && errno == EINTR ) {
    }
    for( std::size_t i = 0; i < count; ++i ) {
        if( fds[i].revents != 0 ) {
            lane_.watched_ready[i] = true;
        }
    }
}

void Telegraph::tick_every( std::uint32_t milliseconds ) noexcept
{
    lane_.tick_ms = milliseconds;
}

std::uint32_t Telegraph::tick_interval() const noexcept
{
    return lane_.tick_ms;
}

std::uint32_t Telegraph::pending() const noexcept
{
    return lane_.pending_count;
}

bool Telegraph::quitting() const noexcept
{
    return lane_.quitting;
}

void Telegraph::mark_quitting() noexcept
{
    lane_.quitting = true;
}

// How the two threads wake each other, with no wakeup lost. The sleeper
// sets its flag, fences, then looks for work, and sleeps only if there is
// none; the other side sends, fences, then reads the flag, and signals if it
// is set. With a seq_cst fence on each side, one of the two sees the other:
// the sleeper sees the work, or the sender sees the flag. A sender takes the
// flag (exchange) as it signals, so a burst of sends costs one system call.

RingResult Telegraph::push_to_ui( const Telegram &telegram,
                                  std::span<const std::byte> data ) noexcept
{
    const RingResult result = lane_.to_ui.push( telegram, data );
    // A quick look with no fence: idle() and the waits fence and look again,
    // so a UI that fell asleep a moment ago is woken at the turn's end.
    if( result == RingResult::sent ) {
        wake_ui();
    }
    return result;
}

void Telegraph::wake_ui() noexcept
{
    if( dispatcher_.ui_sleeping_.load( std::memory_order_relaxed ) &&
        dispatcher_.ui_sleeping_.exchange( false, std::memory_order_relaxed ) ) {
        dispatcher_.ui_wake_.signal();
    }
}

void Telegraph::count_full() noexcept
{
    lane_.full.fetch_add( 1, std::memory_order_relaxed );
}

// The model's count, for the UI to read (relaxed: figures, not a handshake).
void Telegraph::publish_held() noexcept
{
    const std::uint32_t held = lane_.pending_count;
    lane_.held_now.store( held, std::memory_order_relaxed );
    if( held > lane_.held_highest.load( std::memory_order_relaxed ) ) {
        lane_.held_highest.store( held, std::memory_order_relaxed );
    }
}

// No screen takes what the UI is told, and none may for hours: the model
// takes it back off the ring itself. Its states it keeps, the latest of each,
// for the next screen; the events were for who saw them. False when a screen
// is there, or nothing came off.
bool Telegraph::make_room_unseen() noexcept
{
    if( !dispatcher_.ui_away_.load( std::memory_order_acquire ) ) {
        return false;
    }
    // The ring has one reader: the UI, or while it is away who holds this.
    const std::scoped_lock hold_reader( dispatcher_.away_mutex_ );
    if( !dispatcher_.ui_away_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    bool made = false;
    while( const auto received = lane_.to_ui.front() ) {
        const Telegram &telegram = received->telegram;
        // One held back already is newer than what the ring has of it.
        const bool keep =
            telegram.verb() == Verb::state &&
            ( lane_.held == nullptr || lane_.held->values.bindings( telegram.address() ) == 0 );
        if( keep && hold( telegram, received->data ) == SendResult::full ) {
            break;
        }
        lane_.to_ui.pop();
        made = true;
    }
    return made;
}

template<typename F>
bool Telegraph::wait_for_room( F attempt ) noexcept
{
    if( make_room_unseen() && attempt() ) {
        return true;
    }
    if( dispatcher_.ui_away_.load( std::memory_order_relaxed ) ) {
        return false; // no one to wait for
    }
    // Inline, the UI cannot drain while the model waits: `full` at once.
    if( !lane_.threaded || telegraph_size::wait_ms == 0 ) {
        return false;
    }
    using Clock = std::chrono::steady_clock;
    lane_.waits.fetch_add( 1, std::memory_order_relaxed );
    const Clock::time_point deadline =
        Clock::now() + std::chrono::milliseconds( telegraph_size::wait_ms );
    bool done = false;
    for( ;; ) {
        lane_.model_waiting.store( true, std::memory_order_relaxed );
        std::atomic_thread_fence( std::memory_order_seq_cst );
        wake_ui(); // room frees only when the UI drains
        done = attempt();
        // Quit ends the wait: the UI is going, and may not drain again.
        const std::uint32_t signals = lane_.signals.load( std::memory_order_relaxed );
        const bool quit = ( signals & detail::Lane::quit_bit ) != 0;
        const Clock::duration left = deadline - Clock::now();
        if( done || quit || left <= Clock::duration::zero() ) {
            break;
        }
        const auto milliseconds = std::chrono::ceil<std::chrono::milliseconds>( left ).count();
        lane_.model_wake.wait( static_cast<int>( milliseconds ) );
        lane_.model_wake.clear();
    }
    lane_.model_waiting.store( false, std::memory_order_relaxed );
    return done;
}

void Telegraph::idle( int timeout_ms ) noexcept
{
    if( lane_.pending_count != 0 ) {
        flush();
    }
    const std::uint32_t held = lane_.pending_count;
    lane_.model_sleeping.store( true, std::memory_order_relaxed );
    if( held != 0 ) {
        lane_.model_waiting.store( true, std::memory_order_relaxed );
    }
    std::atomic_thread_fence( std::memory_order_seq_cst );
    wake_ui(); // for everything this turn sent
    bool work = lane_.to_model.front().has_value() || !here().empty() ||
                lane_.signals.load( std::memory_order_relaxed ) != 0;
    if( !work && held != 0 ) {
        flush(); // the UI drained since the first try
        work = lane_.pending_count < held;
    }
    // With work waiting, only a look at the watched descriptors: a model
    // kept busy by the UI still hears from them.
    if( !work ) {
        sleep( timeout_ms );
    } else if( lane_.watched_count != 0 ) {
        sleep( 0 );
    }
    lane_.model_sleeping.store( false, std::memory_order_relaxed );
    lane_.model_waiting.store( false, std::memory_order_relaxed );
}

SendResult Telegraph::send_state( const Telegram &telegram,
                                  std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, station(), telegram, data ) ) {
        return SendResult::blocked;
    }
    const SendResult told = tell_models( route, telegram, data );
    SendResult result = try_state( telegram, data );
    if( result == SendResult::full ) {
        // Every held-back entry holds a state still to send: wait for the UI.
        const auto attempt = [&] {
            result = try_state( telegram, data );
            return result != SendResult::full;
        };
        if( !wait_for_room( attempt ) ) {
            count_full();
        }
    }
    return told == SendResult::sent ? result : told;
}

SendResult Telegraph::try_state( const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept
{
    if( lane_.pending_count != 0 ) {
        flush();
    }
    // An address with a value held back takes this one there too, so the
    // latest is the one that arrives. Any other address may go first:
    // between addresses, the order of states does not matter.
    if( lane_.pending_count == 0 || lane_.held->values.bindings( telegram.address() ) == 0 ) {
        const RingResult result = push_to_ui( telegram, data );
        if( result == RingResult::sent ) {
            return SendResult::sent;
        }
        if( result == RingResult::too_large ) {
            return SendResult::too_large;
        }
    }
    return hold( telegram, data );
}

SendResult Telegraph::hold( const Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    if( lane_.held == nullptr ) {
        lane_.held = std::make_unique<detail::Lane::Held>();
    }
    const Address address = telegram.address();
    const bool fresh = lane_.held->values.bindings( address ) == 0;
    // Bound, so the table never evicts it before it is sent.
    if( fresh && !lane_.held->values.bind( address ) ) {
        return SendResult::full; // every entry holds a state still to send: send_state waits
    }
    const CacheResult stored = lane_.held->values.store( telegram, data );
    if( stored != CacheResult::stored ) {
        if( fresh ) {
            lane_.held->values.unbind( address );
        }
        return stored == CacheResult::too_large ? SendResult::too_large : SendResult::full;
    }
    if( fresh ) {
        ++lane_.pending_count;
        publish_held();
    }
    return SendResult::pending;
}

SendResult Telegraph::send_event( const Telegram &telegram,
                                  std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, station(), telegram, data ) ) {
        return SendResult::blocked;
    }
    const SendResult told = tell_models( route, telegram, data );
    const SendResult shown = event_to_ui( telegram, data );
    return told == SendResult::sent ? shown : told;
}

SendResult Telegraph::event_to_ui( const Telegram &telegram,
                                   std::span<const std::byte> data ) noexcept
{
    SendResult result = try_event( telegram, data );
    if( result == SendResult::full ) {
        const auto attempt = [&] {
            result = try_event( telegram, data );
            return result != SendResult::full;
        };
        if( !wait_for_room( attempt ) ) {
            count_full();
        }
    }
    return result;
}

SendResult Telegraph::try_event( const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept
{
    // An event never overtakes the states sent before it.
    if( lane_.pending_count != 0 && !flush() ) {
        return SendResult::full;
    }
    switch( push_to_ui( telegram, data ) ) {
        case RingResult::sent:
            return SendResult::sent;
        case RingResult::too_large:
            return SendResult::too_large;
        case RingResult::full:
            break;
    }
    return SendResult::full;
}

bool Telegraph::flush() noexcept
{
    std::uint32_t from = 0;
    while( lane_.pending_count != 0 ) {
        const auto held = lane_.held->values.bound_from( from );
        if( !held ) {
            assert( false && "a pending count with nothing bound" );
            lane_.pending_count = 0;
            publish_held();
            break;
        }
        if( held->value ) {
            const RingResult result = push_to_ui( held->value->telegram, held->value->data );
            if( result == RingResult::full ) {
                return false;
            }
        }
        lane_.held->values.unbind( held->address );
        --lane_.pending_count;
        publish_held();
        from = held->entry + 1;
    }
    return true;
}

// ---- to other models ---------------------------------------------------------------------------

namespace
{

[[nodiscard]] SendResult said( detail::PostResult result ) noexcept
{
    switch( result ) {
        case detail::PostResult::sent:
            return SendResult::sent;
        case detail::PostResult::late:
            return SendResult::pending;
        case detail::PostResult::full:
            return SendResult::full;
        case detail::PostResult::too_large:
            return SendResult::too_large;
        case detail::PostResult::nobody:
            break;
    }
    return SendResult::nobody;
}

} // namespace

SendResult Telegraph::tell_models( detail::Route route, const Telegram &telegram,
                                   std::span<const std::byte> data ) noexcept
{
    unsigned hearers = route.hearers();
    if( !lane_.parts ) {
        hearers &= ~( 1U << station() ); // what it says itself is no news to it
    }
    if( hearers == 0 ) {
        return SendResult::sent;
    }
    const Telegram marked =
        detail::PostMark{ .station = station(), .part = lane_.part }.on( telegram );
    SendResult worst = SendResult::sent;
    while( hearers != 0 ) {
        const auto at = static_cast<std::size_t>( std::countr_zero( hearers ) );
        hearers &= hearers - 1;
        const SendResult result = said( dispatcher_.stations_[at].leave( marked, data ) );
        // One that has just ended is no failure; one with no room is.
        if( result == SendResult::full || result == SendResult::too_large ) {
            count_full();
            worst = result;
        }
    }
    return worst;
}

DoResult Telegraph::ask( const Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, station(), telegram, data ) ) {
        return { SendResult::blocked, 0 };
    }
    const bool stage = route.is( detail::Route::stage );
    std::uint8_t taker = route.taker();
    if( taker == 0 && !stage ) {
        taker = dispatcher_.rest_.load( std::memory_order_relaxed );
        if( taker == 0 ) {
            return { SendResult::nobody, 0 };
        }
    }
    // 1 to 65,535, then round again: 0 means none.
    lane_.correlation = static_cast<std::uint16_t>( lane_.correlation + 1 );
    if( lane_.correlation == 0 ) {
        lane_.correlation = 1;
    }
    const detail::PostMark mark{ .station = station(), .part = lane_.part };
    const Telegram marked = mark.on( telegram.with_correlation( lane_.correlation ) );
    SendResult result = SendResult::full;
    if( !stage ) {
        result = said( dispatcher_.stations_[taker].leave( marked, data,
                                                           route.is( detail::Route::express ) ) );
    } else if( const RingResult pushed = push_to_ui( marked, data ); pushed != RingResult::full ) {
        result = pushed == RingResult::sent ? SendResult::sent : SendResult::too_large;
    }
    if( result != SendResult::sent ) {
        if( result == SendResult::full ) {
            count_full();
        }
        return { result, 0 };
    }
    return { result, lane_.correlation };
}

SendResult Telegraph::send_answer( const Received &request, const Telegram &telegram,
                                   std::span<const std::byte> data ) noexcept
{
    const Telegram answer = telegram.with_correlation( request.telegram.correlation() );
    if( request.from == 0 ) {
        return event_to_ui( answer, data );
    }
    const detail::PostMark mark{ .station = station(), .part = request.part, .answer = true };
    const SendResult result =
        said( dispatcher_.stations_[request.from].leave( mark.on( answer ), data ) );
    if( result == SendResult::full ) {
        count_full();
    }
    return result;
}

std::size_t Telegraph::send_to_all( const Tag &tag, const Telegram &telegram,
                                    std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, station(), telegram, data ) ) {
        return 0;
    }
    unsigned with = dispatcher_.directory_.find( Name::from_id( tag.id ) ).hearers();
    if( !lane_.parts ) {
        with &= ~( 1U << station() );
    }
    const detail::PostMark mark{ .station = station(), .part = lane_.part };
    return dispatcher_.leave_with( with, mark.on( telegram.with_correlation( tag.brief() ) ),
                                   data );
}

std::size_t Telegraph::find( const Tag &tag ) const noexcept
{
    const unsigned with = dispatcher_.directory_.find( Name::from_id( tag.id ) ).hearers();
    return static_cast<std::size_t>( std::popcount( with ) );
}

bool Telegraph::take_name( Name name )
{
    // Its own from the start, or another part's: nothing changes hands.
    if( const int part = part_taking( name ); part >= 0 ) {
        return part == lane_.part;
    }
    if( dispatcher_.directory_.find( name ).taker() == station() ) {
        return !lane_.parts;
    }
    if( !dispatcher_.directory_.take( name, station() ) ) {
        return false;
    }
    lane_.taken.push_back( { name, lane_.part } );
    here().look_for_parcels(); // one may wait for who takes it
    return true;
}

void Telegraph::drop_name( Name name ) noexcept
{
    const auto mine = [&]( const detail::Lane::Taken &taken ) {
        return taken.name == name && taken.part == lane_.part;
    };
    if( std::erase_if( lane_.taken, mine ) != 0 ) {
        dispatcher_.directory_.drop( name, station() );
    }
}

bool Telegraph::is_taken( Name name ) const noexcept
{
    const detail::Route route = dispatcher_.directory_.find( name );
    return route.taker() != 0 || route.is( detail::Route::stage );
}

int Telegraph::part_taking( Name name ) const noexcept
{
    for( const detail::Lane::Taken &taken : lane_.taken ) {
        if( taken.name == name ) {
            return taken.part;
        }
    }
    return -1;
}

namespace
{

/// A request as it travels: the kind, a line end, and what to do it with.
[[nodiscard]] std::string packed_request( std::string_view kind, std::string_view what )
{
    assert( !kind.contains( '\n' ) && "a kind is one line" );
    std::string text( kind );
    text += '\n';
    text += what;
    return text;
}

[[nodiscard]] Telegram request_to( Name provider, std::string_view text ) noexcept
{
    return Telegram::data( Verb::do_, { provider, 0 }, ValueType::text,
                           { 0, static_cast<std::uint32_t>( text.size() ) } );
}

} // namespace

DoResult Telegraph::request( const Service &service, std::string_view kind, std::string_view what )
{
    const Name provider = dispatcher_.provider_of( service, kind );
    if( provider == Name{} ) {
        if( lane_.person ) {
            dispatcher_.no_provider( service, kind );
        }
        return { SendResult::nobody, 0 };
    }
    const std::string text = packed_request( kind, what );
    return ask( request_to( provider, text ), std::as_bytes( std::span( text ) ) );
}

DoResult TelegraphUi::request( const Service &service, std::string_view kind,
                               std::string_view what )
{
    const Name provider = dispatcher_.provider_of( service, kind );
    if( provider == Name{} ) {
        ++dispatcher_.nobody_;
        dispatcher_.no_provider( service, kind );
        return { SendResult::nobody, 0 };
    }
    const std::string text = packed_request( kind, what );
    return send_request( request_to( provider, text ), std::as_bytes( std::span( text ) ) );
}

void Telegraph::as_part( std::size_t part ) noexcept
{
    lane_.part = static_cast<std::uint8_t>( part );
}

std::uint8_t Telegraph::station() const noexcept
{
    return lane_.station;
}

detail::Station &Telegraph::here() const noexcept
{
    return dispatcher_.stations_[lane_.station];
}

// ---- jobs ---------------------------------------------------------------------------------------

detail::Helpers &Telegraph::start_work( const std::shared_ptr<detail::Task> &task ) noexcept
{
    task->part = lane_.part;
    task->launch = here().launch();
    task->address = &here();
    task->leave = []( void *address, std::shared_ptr<detail::Task> done ) noexcept {
        static_cast<detail::Station *>( address )->leave( std::move( done ) );
    };
    if( lane_.settings.helpers != 0 && lane_.helpers == nullptr ) {
        lane_.helpers = std::make_unique<detail::Helpers>( "helper", lane_.settings.helpers );
    }
    detail::Helpers &helpers = lane_.helpers != nullptr ? *lane_.helpers : dispatcher_.workbench_;
    helpers.add( task );
    return helpers;
}

std::uint32_t Telegraph::tell_done() noexcept
{
    std::uint32_t told = 0;
    while( const std::shared_ptr<detail::Task> task = here().take_done() ) {
        // Over before it is told: `told` may ask for the next in its place.
        if( !task->over.exchange( true, std::memory_order_acq_rel ) ) {
            lane_.part = task->part;
            task->tell( *this );
            ++told;
        }
    }
    return told;
}

// ---- parcels --------------------------------------------------------------------------------

SendResult Dispatcher::post( std::unique_ptr<detail::Parcel> &parcel ) noexcept
{
    const Name name = parcel->name;
    const std::uint8_t from = parcel->from;
    if( !lets( directory_.find( name ), from, Telegram::empty( Verb::do_, { name, 0 } ), {} ) ) {
        return SendResult::blocked;
    }
    {
        const std::scoped_lock hold( parcels_mutex_ );
        const auto same = [&]( const auto &other ) { return other->name == name; };
        if( std::cmp_greater_equal( std::ranges::count_if( parcels_, same ), most_parcels ) ) {
            return SendResult::full;
        }
        parcels_.push_back( std::move( parcel ) );
    }
    // Who takes the name is looked up with the parcel there already: one that
    // takes it meanwhile finds it.
    return call_taker( name, from ) ? SendResult::sent : SendResult::pending;
}

bool Dispatcher::call_taker( Name name, std::uint8_t from ) noexcept
{
    const detail::Route route = directory_.find( name );
    if( route.is( detail::Route::stage ) ) {
        call_stage();
        return true;
    }
    std::uint8_t taker = route.taker();
    if( taker == 0 ) {
        // The model that takes the rest, but never its own.
        taker = rest_.load( std::memory_order_relaxed );
        taker = taker == from ? std::uint8_t{ 0 } : taker;
    }
    if( taker == 0 ) {
        return false;
    }
    stations_[taker].look_for_parcels();
    return true;
}

void Dispatcher::call_stage() noexcept
{
    stage_parcels_.store( true, std::memory_order_release );
    std::atomic_thread_fence( std::memory_order_seq_cst );
    if( ui_sleeping_.load( std::memory_order_relaxed ) &&
        ui_sleeping_.exchange( false, std::memory_order_relaxed ) ) {
        ui_wake_.signal();
    }
}

std::unique_ptr<detail::Parcel> Dispatcher::parcel_for( std::uint8_t station ) noexcept
{
    // Said before the look, so one that comes during it is looked for again.
    const bool look = station == 0 ? stage_parcels_.load( std::memory_order_relaxed ) &&
                                         stage_parcels_.exchange( false, std::memory_order_acq_rel )
                                   : stations_[station].parcels();
    if( !look ) {
        return nullptr;
    }
    const std::scoped_lock hold( parcels_mutex_ );
    const auto mine = [&]( const std::unique_ptr<detail::Parcel> &parcel ) {
        const detail::Route route = directory_.find( parcel->name );
        if( route.is( detail::Route::stage ) ) {
            return station == 0;
        }
        if( route.taker() != 0 ) {
            return route.taker() == station;
        }
        return station != 0 && station != parcel->from &&
               station == rest_.load( std::memory_order_relaxed );
    };
    const auto at = std::ranges::find_if( parcels_, mine );
    if( at == parcels_.end() ) {
        return nullptr;
    }
    std::unique_ptr<detail::Parcel> parcel = std::move( *at );
    parcels_.erase( at );
    // There may be more: looked for at the next call.
    if( station == 0 ) {
        stage_parcels_.store( true, std::memory_order_release );
    } else {
        stations_[station].more_parcels();
    }
    return parcel;
}

std::unique_ptr<detail::Parcel> Telegraph::next_parcel() noexcept
{
    return dispatcher_.parcel_for( lane_.station );
}

// ---- a loop of the model's own ------------------------------------------------------------------

bool Telegraph::asked_to_end() const noexcept
{
    return lane_.quitting ||
           ( lane_.signals.load( std::memory_order_relaxed ) & detail::Lane::quit_bit ) != 0;
}

std::optional<Received> Telegraph::next() noexcept
{
    assert( between_ != nullptr && "next() is for a model's main_loop" );
    if( holding_ == Holding::from_ui ) {
        pop_from_ui();
    } else if( holding_ == Holding::from_model ) {
        here().pop();
    } else if( holding_ == Holding::express ) {
        here().pop_express();
    }
    holding_ = Holding::nothing;
    parcel_.reset();
    lane_.person = false;
    for( ;; ) {
        const int timeout_ms = between_( harness_, *this );
        if( quitting() ) {
            return std::nullopt;
        }
        flush();
        tell_done();
        if( express_run_ < 16 ) {
            if( const auto received = here().front_express() ) {
                ++express_run_;
                holding_ = Holding::express;
                lane_.person = received->from == 0;
                return received;
            }
        }
        express_run_ = 0;
        while( const auto received = next_from_ui() ) {
            if( !answer_view( *received ) ) {
                holding_ = Holding::from_ui;
                lane_.person = true;
                return received;
            }
            pop_from_ui();
        }
        if( const auto received = here().front() ) {
            holding_ = Holding::from_model;
            return received;
        }
        if( const auto received = here().take_late( late_text_ ) ) {
            return received;
        }
        parcel_ = next_parcel();
        if( parcel_ != nullptr ) {
            holding_ = Holding::parcel;
            lane_.person = parcel_->from == 0;
            return detail::received_of( *parcel_ );
        }
        idle( timeout_ms );
    }
}

// ---- lists ---------------------------------------------------------------------------------------

ListOutput Telegraph::output() noexcept
{
    return { this, []( void *context, const Telegram &telegram ) noexcept {
                auto *self = static_cast<Telegraph *>( context );
                static_cast<void>( self->send_state( telegram, {} ) );
            } };
}

ModelList *Telegraph::list_named( Name rows ) noexcept
{
    for( const auto &made : lane_.lists ) {
        if( made != nullptr && made->list.name() == rows ) {
            return &made->list;
        }
    }
    return nullptr;
}

bool Telegraph::add_list( Name rows, ListSource source ) noexcept
{
    if( list_named( rows ) != nullptr ) {
        return false;
    }
    const auto empty = []( const auto &made ) { return made == nullptr; };
    const auto free = std::ranges::find_if( lane_.lists, empty );
    if( free == lane_.lists.end() ) {
        return false;
    }
    if( lane_.list_scratch == nullptr ) {
        lane_.list_scratch = std::make_unique<std::uint32_t[]>( telegraph_size::list_view );
    }
    const std::span<std::uint32_t> scratch( lane_.list_scratch.get(), telegraph_size::list_view );
    *free = std::make_unique<detail::Lane::List>( rows, source, scratch );
    ( *free )->part = lane_.part;
    lane_.lists_count.fetch_add( 1, std::memory_order_relaxed );
    dispatcher_.has_list( ( *free )->view_name, station() );
    ( *free )->list.start( output() );
    return true;
}

void Telegraph::changed_list( Name rows ) noexcept
{
    if( ModelList *list = list_named( rows ) ) {
        list->changed( output() );
    }
}

void Telegraph::changed_item( Name rows, std::uint32_t uid ) noexcept
{
    if( ModelList *list = list_named( rows ) ) {
        list->changed( uid, output() );
    }
}

bool Telegraph::answer_view( const Received &received ) noexcept
{
    const Telegram &t = received.telegram;
    if( t.verb() != Verb::do_ || t.type() != ValueType::vec2 ) {
        return false;
    }
    for( const auto &made : lane_.lists ) {
        if( made != nullptr && made->view_name == t.address().name ) {
            const std::array<float, 4> rows = t.as_floats();
            const auto first = static_cast<std::uint32_t>( rows[0] );
            const auto last = static_cast<std::uint32_t>( rows[1] );
            lane_.part = made->part; // what it sends is that part's
            made->list.view( first, last, output() );
            return true;
        }
    }
    return detail::PostMark::of( t ).answer; // asked of every model (push_view)
}

Telegraph::Signals Telegraph::take_signals() noexcept
{
    const std::uint32_t bits = lane_.signals.exchange( 0, std::memory_order_acq_rel );
    Signals signals;
    signals.low_memory = ( bits & detail::Lane::low_memory_bit ) != 0;
    signals.background = ( bits & detail::Lane::background_bit ) != 0;
    signals.foreground = ( bits & detail::Lane::foreground_bit ) != 0;
    signals.quit = ( bits & detail::Lane::quit_bit ) != 0;
    signals.visible = lane_.visible.load( std::memory_order_acquire );
    signals.elapsed = lane_.elapsed.load( std::memory_order_acquire );
    return signals;
}

std::optional<Received> Telegraph::next_from_ui() const noexcept
{
    return lane_.to_model.front();
}

void Telegraph::pop_from_ui() noexcept
{
    lane_.to_model.pop();
}

// ---- the UI's end --------------------------------------------------------------------------

void TelegraphUi::wake_model( detail::Lane &lane, bool sleeping, bool waiting ) noexcept
{
    std::atomic_thread_fence( std::memory_order_seq_cst );
    const auto take = []( std::atomic<bool> &flag ) noexcept {
        return flag.load( std::memory_order_relaxed ) &&
               flag.exchange( false, std::memory_order_relaxed );
    };
    const bool woken = sleeping && take( lane.model_sleeping );
    if( woken || ( waiting && take( lane.model_waiting ) ) ) {
        lane.model_wake.signal();
    }
}

SendResult TelegraphUi::push( const Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, 0, telegram, data ) ) {
        return SendResult::blocked;
    }
    if( route.is( detail::Route::stage ) ) {
        // A widget's own: told at the next drain, as from a model.
        dispatcher_.own_.push_back( { telegram, { data.begin(), data.end() } } );
        return SendResult::sent;
    }
    detail::Lane *lane = dispatcher_.taker_of( route );
    if( lane == nullptr ) {
        ++dispatcher_.nobody_;
        return SendResult::nobody;
    }
    const SendResult result =
        route.is( detail::Route::express )
            ? said( dispatcher_.stations_[lane->station].leave( telegram, data, true ) )
            : push_to( *lane, telegram, data );
    if( result == SendResult::sent && dispatcher_.tap_ != nullptr ) {
        tapped( TapDirection::to_model, telegram, data );
    }
    return result;
}

SendResult TelegraphUi::push_to( detail::Lane &lane, const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept
{
    switch( lane.to_model.push( telegram, data ) ) {
        case RingResult::sent:
            wake_model( lane, true, false );
            return SendResult::sent;
        case RingResult::too_large:
            return SendResult::too_large;
        case RingResult::full:
            break;
    }
    return SendResult::full;
}

// A list says it is there from its model's thread, so the first views of a
// screen built at once may come before it has. Each model is asked then: one
// knows the list, and to the others it is a name they do not take.
SendResult TelegraphUi::push_view( const Telegram &telegram ) noexcept
{
    const std::uint8_t taker = dispatcher_.directory_.find( telegram.address().name ).taker();
    if( taker != 0 || dispatcher_.count_ == 1 ) {
        return push( telegram, {} );
    }
    // To each, marked: a model that has no such list drops it (answer_view).
    const Telegram asked = detail::PostMark{ .answer = true }.on( telegram );
    SendResult result = SendResult::nobody;
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr ) {
            const SendResult sent = push_to( *lane, asked, {} );
            result = result == SendResult::full ? result : sent;
        }
    }
    if( result == SendResult::sent && dispatcher_.tap_ != nullptr ) {
        tapped( TapDirection::to_model, telegram, {} );
    }
    return result;
}

DoResult TelegraphUi::send_request( const Telegram &telegram,
                                    std::span<const std::byte> data ) noexcept
{
    // 1 to 65,535, then round again: 0 means none.
    std::uint16_t next = static_cast<std::uint16_t>( dispatcher_.correlation_ + 1 );
    if( next == 0 ) {
        next = 1;
    }
    const SendResult result = push( telegram.with_correlation( next ), data );
    if( result != SendResult::sent ) {
        return { result, 0 };
    }
    dispatcher_.correlation_ = next;
    return { result, next };
}

SendResult TelegraphUi::view( Name rows, std::string_view text, RowSpan span ) noexcept
{
    if( dispatcher_.names_ != nullptr && !text.empty() ) {
        note_list( rows, text );
    }
    return send_view( rows, span );
}

SendResult TelegraphUi::reset_view( Name rows, std::string_view text ) noexcept
{
    if( dispatcher_.names_ != nullptr && !text.empty() ) {
        note_list( rows, text );
    }
    const Name view = Name::from_id( name_hash( ".view", rows.id ) );
    const std::array<float, 2> nothing{ 1.0F, 0.0F }; // last before first
    return push_view( Telegram::floats( Verb::do_, { view, 0 }, nothing ) );
}

SendResult TelegraphUi::send_view( Name rows, RowSpan span ) noexcept
{
    assert( span.rows != 0 && span.last() < exact_rows && "rows travel as floats" );
    const Name view = Name::from_id( name_hash( ".view", rows.id ) );
    const std::array<float, 2> first_last{ static_cast<float>( span.first ),
                                           static_cast<float>( span.last() ) };
    return push_view( Telegram::floats( Verb::do_, { view, 0 }, first_last ) );
}

SendResult TelegraphUi::send( const Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    const ValueType type = telegram.type();
    const bool with_data = type == ValueType::text || type == ValueType::uids;
    return push( telegram,
                 with_data ? data.subspan( telegram.as_data().offset, telegram.as_data().length )
                           : std::span<const std::byte>{} );
}

void TelegraphUi::tapped( TapDirection direction, const Telegram &telegram,
                          std::span<const std::byte> data ) const noexcept
{
    const ValueType type = telegram.type();
    if( type != ValueType::text && type != ValueType::uids ) {
        dispatcher_.tap_( dispatcher_.tap_context_, direction, telegram, {} );
        return;
    }
    // Where the bytes are, as the tap sees them: all of `data`, from 0.
    const auto length = static_cast<std::uint32_t>( data.size() );
    const Telegram rebased =
        Telegram::data( telegram.verb(), telegram.address(), type, DataRef{ 0, length } );
    const Telegram tapped = rebased.with_correlation( telegram.correlation() );
    dispatcher_.tap_( dispatcher_.tap_context_, direction, tapped, data );
}

void TelegraphUi::set_tap( Tap tap, void *context ) noexcept
{
    dispatcher_.tap_ = tap;
    dispatcher_.tap_context_ = tap == nullptr ? nullptr : context;
}

void TelegraphUi::set_names( NameTable *names ) noexcept
{
    dispatcher_.names_ = names;
}

const NameTable *TelegraphUi::names() const noexcept
{
    return dispatcher_.names_;
}

void TelegraphUi::note_name( Name name, std::string_view text ) const noexcept
{
    // A lookup when it is known (every frame, for a screen's values), an
    // insertion the first time. A full table or a collision is left as it is:
    // the name then shows as # and hex.
    if( dispatcher_.names_->text( name ).empty() ) {
        static_cast<void>( dispatcher_.names_->add( text ) );
    }
}

void TelegraphUi::note_list( Name rows, std::string_view text ) const noexcept
{
    note_name( rows, text );
    std::array<char, 128> joined{};
    constexpr std::array<std::string_view, 2> suffixes = { ".view", ".count" };
    for( const std::string_view suffix : suffixes ) {
        if( text.size() + suffix.size() > joined.size() ) {
            return;
        }
        std::copy( text.begin(), text.end(), joined.begin() );
        std::copy( suffix.begin(), suffix.end(),
                   joined.begin() + static_cast<std::ptrdiff_t>( text.size() ) );
        const std::string_view whole( joined.data(), text.size() + suffix.size() );
        note_name( Name::from_id( name_hash( suffix, rows.id ) ), whole );
    }
}

std::uint32_t TelegraphUi::drain() noexcept
{
    struct NoEvents
    {};
    NoEvents none;
    return drain( none );
}

void TelegraphUi::take_state( const Received &received ) noexcept
{
    // A value the cache cannot keep is counted there (the `telegraph` command).
    static_cast<void>( dispatcher_.cache_.store( received.telegram, received.data ) );
}

std::optional<CachedValue> TelegraphUi::find( Address address ) const noexcept
{
    return dispatcher_.cache_.find( address );
}

bool TelegraphUi::bind( Address address ) noexcept
{
    return dispatcher_.cache_.bind( address );
}

void TelegraphUi::unbind( Address address ) noexcept
{
    dispatcher_.cache_.unbind( address );
}

void TelegraphUi::signal_to( detail::Lane &lane, std::uint32_t bit ) noexcept
{
    lane.signals.fetch_or( bit, std::memory_order_acq_rel );
    wake_model( lane, true, true ); // waiting too: quit ends a wait for room
}

void TelegraphUi::signal( std::uint32_t bit ) noexcept
{
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr ) {
            signal_to( *lane, bit );
        }
    }
}

int TelegraphUi::wake_fd() const noexcept
{
    return dispatcher_.ui_wake_.fd();
}

bool TelegraphUi::take( Name name )
{
    dispatcher_.directory_.make();
    if( !dispatcher_.directory_.take_for_stage( name ) ) {
        return false;
    }
    dispatcher_.call_stage(); // a parcel may wait for who takes it
    return true;
}

void TelegraphUi::drop( Name name ) noexcept
{
    dispatcher_.directory_.drop_for_stage( name );
    std::erase_if( dispatcher_.provided_, [&]( const Dispatcher::Provided &provided ) {
        return provided.station == 0 && provided.what.name == name;
    } );
}

bool TelegraphUi::provide( const ServiceKind &service )
{
    if( !take( service.name ) ) {
        return false;
    }
    dispatcher_.provided_.push_back( { service, 0 } );
    return true;
}

std::optional<TelegraphUi::Missing> TelegraphUi::take_missing() noexcept
{
    if( dispatcher_.missing_.load( std::memory_order_relaxed ) == nullptr ) {
        return std::nullopt;
    }
    const std::scoped_lock hold( dispatcher_.traffic_mutex_ );
    const char *service = dispatcher_.missing_.exchange( nullptr, std::memory_order_relaxed );
    return Missing{ service, std::move( dispatcher_.missing_kind_ ) };
}

std::size_t TelegraphUi::send_to_all( const Tag &tag, const Telegram &telegram,
                                      std::span<const std::byte> data ) noexcept
{
    const detail::Route route = dispatcher_.directory_.find( telegram.address().name );
    if( !dispatcher_.lets( route, 0, telegram, data ) ) {
        return 0;
    }
    const unsigned with = dispatcher_.directory_.find( Name::from_id( tag.id ) ).hearers();
    return dispatcher_.leave_with( with, telegram.with_correlation( tag.brief() ), data );
}

SendResult TelegraphUi::send_answer( const Received &request, const Telegram &telegram,
                                     std::span<const std::byte> data ) noexcept
{
    const Telegram answer = telegram.with_correlation( request.telegram.correlation() );
    if( request.from == 0 ) {
        dispatcher_.own_.push_back( { answer, { data.begin(), data.end() } } );
        return SendResult::sent;
    }
    const detail::PostMark mark{ .station = 0, .part = request.part, .answer = true };
    return said( dispatcher_.stations_[request.from].leave( mark.on( answer ), data ) );
}

void TelegraphUi::away( bool is ) noexcept
{
    // Taken and let go around the change: who read the rings before is done.
    const std::scoped_lock hold( dispatcher_.away_mutex_ );
    dispatcher_.ui_away_.store( is, std::memory_order_release );
}

bool TelegraphUi::is_away() const noexcept
{
    return dispatcher_.ui_away_.load( std::memory_order_relaxed );
}

bool TelegraphUi::ready_to_sleep() noexcept
{
    if( is_away() ) {
        return true; // a model may be reading the rings
    }
    if( !dispatcher_.own_.empty() ) {
        return false;
    }
    dispatcher_.ui_sleeping_.store( true, std::memory_order_relaxed );
    std::atomic_thread_fence( std::memory_order_seq_cst );
    if( dispatcher_.missing_.load( std::memory_order_relaxed ) != nullptr ||
        dispatcher_.stage_parcels_.load( std::memory_order_relaxed ) ) {
        dispatcher_.ui_sleeping_.store( false, std::memory_order_relaxed );
        return false;
    }
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr && lane->to_ui.front().has_value() ) {
            dispatcher_.ui_sleeping_.store( false, std::memory_order_relaxed );
            return false;
        }
    }
    return true;
}

void TelegraphUi::woke() noexcept
{
    dispatcher_.ui_sleeping_.store( false, std::memory_order_relaxed );
    dispatcher_.ui_wake_.clear();
}

void TelegraphUi::background() noexcept
{
    dispatcher_.visible_ = false;
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr ) {
            lane->visible.store( false, std::memory_order_release );
        }
    }
    signal( detail::Lane::background_bit );
}

void TelegraphUi::foreground( std::uint64_t elapsed_milliseconds ) noexcept
{
    dispatcher_.visible_ = true;
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr ) {
            lane->elapsed.store( elapsed_milliseconds, std::memory_order_release );
            lane->visible.store( true, std::memory_order_release );
        }
    }
    signal( detail::Lane::foreground_bit );
}

void TelegraphUi::low_memory() noexcept
{
    signal( detail::Lane::low_memory_bit );
}

void TelegraphUi::quit() noexcept
{
    signal( detail::Lane::quit_bit );
}

CacheStats TelegraphUi::cache_stats() const noexcept
{
    return dispatcher_.cache_.stats();
}

const detail::Lane *TelegraphUi::model_at( std::size_t model ) const noexcept
{
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr && model-- == 0 ) {
            return lane.get();
        }
    }
    return nullptr;
}

std::size_t TelegraphUi::models() const noexcept
{
    return dispatcher_.count_;
}

WorkStats TelegraphUi::work_stats() const noexcept
{
    return dispatcher_.workbench_.stats();
}

std::uint32_t TelegraphUi::sent_to_nobody() const noexcept
{
    return dispatcher_.nobody_;
}

RingStats TelegraphUi::to_model_stats( std::size_t model ) const noexcept
{
    const detail::Lane *lane = model_at( model );
    return lane != nullptr ? lane->to_model.stats() : RingStats{};
}

RingStats TelegraphUi::to_ui_stats( std::size_t model ) const noexcept
{
    const detail::Lane *lane = model_at( model );
    return lane != nullptr ? lane->to_ui.stats() : RingStats{};
}

ModelStats TelegraphUi::model_stats( std::size_t model ) const noexcept
{
    const detail::Lane *lane = model_at( model );
    if( lane == nullptr ) {
        return {};
    }
    ModelStats stats;
    stats.type = lane->type;
    stats.held = lane->held_now.load( std::memory_order_relaxed );
    stats.highest_held = lane->held_highest.load( std::memory_order_relaxed );
    stats.lists = lane->lists_count.load( std::memory_order_relaxed );
    return stats;
}

std::optional<BoundEntry> TelegraphUi::cached_from( std::uint32_t from ) const noexcept
{
    return dispatcher_.cache_.entry_from( from );
}

WaitStats TelegraphUi::wait_stats( std::size_t model ) const noexcept
{
    const detail::Lane *lane = model_at( model );
    if( lane == nullptr ) {
        return {};
    }
    return { lane->waits.load( std::memory_order_relaxed ),
             lane->full.load( std::memory_order_relaxed ) };
}

// ---- the dispatcher --------------------------------------------------------------------------

Dispatcher::Dispatcher() noexcept
    : cache_( cache_entries_, cache_index_, cache_text_ )
    , ui_( *this )
{}

Dispatcher::~Dispatcher()
{
    assert( std::ranges::none_of(
                lanes_, []( const auto &lane ) { return lane != nullptr && lane->threaded; } ) &&
            "a model runs on: its Harness ends before the Dispatcher" );
}

std::expected<detail::Lane *, LaunchRefusal> Dispatcher::open( const ModelNames &names,
                                                               const HarnessSettings &settings )
{
    using Why = LaunchRefusal::Why;
    std::vector<Name> taken( names.takes.begin(), names.takes.end() );
    for( const ServiceKind &provided : names.provides ) {
        taken.push_back( provided.name );
    }
    // Asked first, then done, so a refusal changes nothing.
    for( const Name name : taken ) {
        const detail::Route route = directory_.find( name );
        if( route.taker() != 0 || route.is( detail::Route::stage ) ) {
            return std::unexpected( LaunchRefusal{ Why::name_taken, name } );
        }
    }
    if( names.rest && rest_.load( std::memory_order_relaxed ) != 0 ) {
        return std::unexpected( LaunchRefusal{ Why::rest_taken, {} } );
    }
    const auto empty = []( const auto &lane ) { return lane == nullptr; };
    const auto free = std::ranges::find_if( lanes_.begin() + 1, lanes_.end(), empty );
    if( free == lanes_.end() ) {
        return std::unexpected( LaunchRefusal{ Why::too_many_models, {} } );
    }
    directory_.make();
    const auto station = static_cast<std::uint8_t>( free - lanes_.begin() );
    const auto fits = [&]( Name name, bool added ) -> std::expected<void, LaunchRefusal> {
        if( added ) {
            return {};
        }
        directory_.forget( station );
        return std::unexpected( LaunchRefusal{ Why::too_many_names, name } );
    };
    for( const Name name : taken ) {
        if( const auto fit = fits( name, directory_.take( name, station ) ); !fit ) {
            return std::unexpected( fit.error() );
        }
    }
    for( const Tag &tag : names.tags ) {
        const Name name = Name::from_id( tag.id );
        if( const auto fit = fits( name, directory_.hear( name, station ) ); !fit ) {
            return std::unexpected( fit.error() );
        }
        if( !std::ranges::contains( tags_, tag ) ) {
            tags_.push_back( tag );
        }
    }
    for( const Name name : names.hears ) {
        if( const auto fit = fits( name, directory_.hear( name, station ) ); !fit ) {
            return std::unexpected( fit.error() );
        }
    }
    *free = std::make_unique<detail::Lane>( settings, station );
    ( *free )->type = names.type;
    ( *free )->visible.store( visible_, std::memory_order_relaxed );
    stations_[station].open( **free );
    for( const ServiceKind &provided : names.provides ) {
        provided_.push_back( { provided, station } );
    }
    if( names.rest ) {
        rest_.store( station, std::memory_order_relaxed );
    }
    stations_[station].look_for_parcels(); // some may wait for who takes them
    ++count_;
    return free->get();
}

void Dispatcher::close( detail::Lane &lane ) noexcept
{
    const std::uint8_t station = lane.station;
    directory_.forget( station );
    std::erase_if( provided_, [&]( const Provided &one ) { return one.station == station; } );
    std::uint8_t rest = station;
    static_cast<void>( rest_.compare_exchange_strong( rest, 0, std::memory_order_relaxed ) );
    stations_[station].close();
    lanes_[station].reset();
    --count_;
}

void Dispatcher::quit( detail::Lane &lane ) noexcept
{
    TelegraphUi::signal_to( lane, detail::Lane::quit_bit );
}

void Dispatcher::has_list( Name view, std::uint8_t station ) noexcept
{
    // With the table full, each model is asked instead (push_view).
    static_cast<void>( directory_.take( view, station ) );
}

// ---- what it may be told ------------------------------------------------------------------------

namespace
{

/// The log holds this many between two looks.
constexpr std::size_t most_traffic = 256;

} // namespace

bool Dispatcher::lets( detail::Route route, std::uint8_t from, const Telegram &telegram,
                       std::span<const std::byte> data ) noexcept
{
    using detail::Route;
    if( !route.is( Route::blocked | Route::logged ) ) {
        return true;
    }
    const bool blocked = route.is( Route::blocked );
    if( route.is( Route::logged ) ) {
        const std::scoped_lock hold( traffic_mutex_ );
        if( traffic_.size() < most_traffic ) {
            // Its text from 0, as a tap has it.
            const ValueType type = telegram.type();
            const bool with_data = type == ValueType::text || type == ValueType::uids;
            const Telegram kept =
                with_data ? Telegram::data( telegram.verb(), telegram.address(), type,
                                            { 0, static_cast<std::uint32_t>( data.size() ) } )
                                .with_correlation( telegram.correlation() )
                          : telegram;
            traffic_.push_back( { kept, { data.begin(), data.end() }, from, blocked } );
        }
    }
    return !blocked;
}

Name Dispatcher::provider_of( const Service &service, std::string_view kind ) const noexcept
{
    for( const Name name : { service.kind( kind ).name, service.name() } ) {
        const detail::Route route = directory_.find( name );
        if( route.taker() != 0 || route.is( detail::Route::stage ) ) {
            return name;
        }
    }
    return {};
}

std::size_t Dispatcher::leave_with( unsigned stations, const Telegram &telegram,
                                    std::span<const std::byte> data ) noexcept
{
    std::size_t reached = 0;
    while( stations != 0 ) {
        const auto at = static_cast<std::size_t>( std::countr_zero( stations ) );
        stations &= stations - 1;
        const detail::PostResult left = stations_[at].leave( telegram, data );
        reached += left == detail::PostResult::sent ? 1 : 0;
    }
    return reached;
}

bool Dispatcher::express( Name name, bool on )
{
    directory_.make();
    return directory_.mark( name, detail::Route::express, on );
}

bool Dispatcher::block( Name name )
{
    directory_.make();
    return directory_.mark( name, detail::Route::blocked, true );
}

bool Dispatcher::allow( Name name )
{
    directory_.make();
    return directory_.mark( name, detail::Route::blocked, false );
}

bool Dispatcher::log( Name name )
{
    directory_.make();
    return directory_.mark( name, detail::Route::logged, true );
}

bool Dispatcher::quiet( Name name )
{
    directory_.make();
    return directory_.mark( name, detail::Route::logged, false );
}

std::size_t Dispatcher::mark_all( const Tag &tag, std::uint64_t flag, bool on )
{
    const unsigned with = directory_.find( Name::from_id( tag.id ) ).hearers();
    std::vector<Name> names;
    directory_.each( [&]( Name name, detail::Route route ) {
        if( route.taker() != 0 && ( with & ( 1U << route.taker() ) ) != 0 ) {
            names.push_back( name );
        }
    } );
    for( const Name name : names ) {
        static_cast<void>( directory_.mark( name, flag, on ) );
    }
    return names.size();
}

std::size_t Dispatcher::block( const Tag &tag )
{
    return mark_all( tag, detail::Route::blocked, true );
}

std::size_t Dispatcher::allow( const Tag &tag )
{
    return mark_all( tag, detail::Route::blocked, false );
}

std::size_t Dispatcher::log( const Tag &tag )
{
    return mark_all( tag, detail::Route::logged, true );
}

std::size_t Dispatcher::quiet( const Tag &tag )
{
    return mark_all( tag, detail::Route::logged, false );
}

std::vector<Traffic> Dispatcher::take_traffic()
{
    const std::scoped_lock hold( traffic_mutex_ );
    return std::exchange( traffic_, {} );
}

std::string_view Dispatcher::type_at( std::uint8_t place ) const noexcept
{
    if( place == 0 ) {
        return "the stage";
    }
    return place < lanes_.size() && lanes_[place] != nullptr ? lanes_[place]->type
                                                             : std::string_view{};
}

std::vector<std::string_view> Dispatcher::find( const Tag &tag ) const
{
    std::vector<std::string_view> types;
    const unsigned with = directory_.find( Name::from_id( tag.id ) ).hearers();
    for( std::uint8_t place = 1; place <= most_models; ++place ) {
        if( ( with & ( 1U << place ) ) != 0 ) {
            types.push_back( type_at( place ) );
        }
    }
    return types;
}

std::vector<NameEntry> Dispatcher::dump() const
{
    std::vector<NameEntry> names;
    directory_.each( [&]( Name name, detail::Route route ) {
        const auto same = [&]( const Tag &tag ) { return tag.id == name.id; };
        if( std::ranges::any_of( tags_, same ) || route.word == 0 ) {
            return;
        }
        NameEntry entry;
        entry.name = name;
        if( route.taker() != 0 || route.is( detail::Route::stage ) ) {
            entry.taker = type_at( route.taker() );
        }
        for( std::uint8_t place = 1; place <= most_models; ++place ) {
            if( ( route.hearers() & ( 1U << place ) ) != 0 ) {
                entry.hearers.push_back( type_at( place ) );
            }
        }
        entry.express = route.is( detail::Route::express );
        entry.blocked = route.is( detail::Route::blocked );
        entry.logged = route.is( detail::Route::logged );
        names.push_back( std::move( entry ) );
    } );
    return names;
}

std::vector<Provider> Dispatcher::providers() const
{
    std::vector<Provider> all;
    all.reserve( provided_.size() );
    for( const Provided &one : provided_ ) {
        all.push_back( { one.what.service, one.what.kind, type_at( one.station ) } );
    }
    return all;
}

void Dispatcher::no_provider( const Service &service, std::string_view kind )
{
    {
        const std::scoped_lock hold( traffic_mutex_ );
        missing_kind_ = kind;
        missing_.store( service.text().data(), std::memory_order_relaxed );
    }
    if( ui_sleeping_.exchange( false, std::memory_order_seq_cst ) ) {
        ui_wake_.signal();
    }
}

detail::Lane *Dispatcher::taker_of( detail::Route route ) noexcept
{
    std::uint8_t taker = route.taker();
    if( taker == 0 ) {
        taker = rest_.load( std::memory_order_relaxed );
    }
    return lanes_[taker].get(); // 0, the stage, has none
}

// ---- a line on its own ------------------------------------------------------------------------

TelegraphLine::TelegraphLine()
    : lane_( **dispatcher_.open(
          { .takes = {}, .hears = {}, .rest = true, .provides = {}, .tags = {}, .type = {} } ) )
    , model_( dispatcher_, lane_ )
{}

} // namespace sq::messaging
