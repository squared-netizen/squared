module sq.messaging;

import sq.memory;

import std;

namespace sq::messaging::detail
{

namespace
{

/// A thread with nothing to do stays this long: jobs come in twos and threes,
/// and a thread costs 27 microseconds to start and 13 KB to keep.
constexpr std::chrono::milliseconds linger{ 250 };
/// How long an app that ends waits for jobs that must finish.
constexpr std::chrono::seconds patience{ 3 };

} // namespace

struct Helpers::State final
{
        std::mutex mutex;
        std::condition_variable came; // work, or the end
        std::condition_variable left; // a job done
        std::array<char, 16> name{};
        std::deque<std::shared_ptr<Task>> waiting; // in the order asked for
        std::vector<std::shared_ptr<Task>> running;
        std::uint32_t most = 0;
        std::uint32_t threads = 0;
        std::uint32_t idle = 0;
        std::uint32_t done = 0;
        bool ending = false;

        // The first that waits for no other: taken out, and running. `mutex` held.
        [[nodiscard]] std::shared_ptr<Task> next()
        {
            const auto free = [this]( const std::shared_ptr<Task> &task ) {
                const auto same = [&]( const std::shared_ptr<Task> &other ) {
                    return other->order == task->order;
                };
                return task->order == 0 || std::ranges::none_of( running, same );
            };
            const auto at = std::ranges::find_if( waiting, free );
            if( at == waiting.end() ) {
                return nullptr;
            }
            std::shared_ptr<Task> task = std::move( *at );
            waiting.erase( at );
            running.push_back( task );
            return task;
        }
};

Helpers::Helpers( std::string_view name, std::uint32_t most )
    : state_( std::make_shared<State>() )
{
    std::copy_n( name.begin(), std::min( name.size(), state_->name.size() - 1 ),
                 state_->name.begin() );
    state_->most = most;
}

Helpers::~Helpers()
{
    std::vector<std::shared_ptr<Task>> stopped; // asked, and let go of, with no lock held
    {
        std::unique_lock hold( state_->mutex );
        state_->ending = true;
        const auto stops = []( const std::shared_ptr<Task> &task ) { return !task->finishes; };
        std::ranges::copy_if( state_->running, std::back_inserter( stopped ), stops );
        std::ranges::copy_if( state_->waiting, std::back_inserter( stopped ), stops );
        std::erase_if( state_->waiting, stops );
    }
    for( const std::shared_ptr<Task> &task : stopped ) {
        task->stop.request_stop();
    }
    state_->came.notify_all();
    std::unique_lock hold( state_->mutex );
    const auto finished = [this] {
        const auto must = []( const std::shared_ptr<Task> &task ) { return task->finishes; };
        return state_->waiting.empty() && std::ranges::none_of( state_->running, must );
    };
    static_cast<void>( state_->left.wait_for( hold, patience, finished ) );
}

void Helpers::add( const std::shared_ptr<Task> &task ) noexcept
{
    bool here = false; // no threads: here and now
    bool start = false;
    {
        const std::scoped_lock hold( state_->mutex );
        here = state_->most == 0;
        if( here ) {
            state_->running.push_back( task );
        } else {
            state_->waiting.push_back( task );
            start = state_->waiting.size() > state_->idle && state_->threads < state_->most;
            state_->threads += start ? 1 : 0;
        }
    }
    if( here ) {
        task->run( task->stop.get_token() );
        const std::scoped_lock hold( state_->mutex );
        finished( *state_, task );
    } else if( start ) {
        std::thread( [state = state_] { serve( state ); } ).detach();
    } else {
        state_->came.notify_one();
    }
}

// `mutex` held: so an answer is never left at an address that is gone, since
// ~Helpers takes it first.
void Helpers::finished( State &state, const std::shared_ptr<Task> &task ) noexcept
{
    std::erase( state.running, task );
    if( !state.ending && !task->over.load( std::memory_order_acquire ) ) {
        ++state.done;
        task->leave( task->address, task );
    }
    state.left.notify_all();
}

void Helpers::serve( const std::shared_ptr<State> &state ) noexcept
{
    name_this_thread( state->name.data() );
    const ScratchThread scratch;
    std::unique_lock hold( state->mutex );
    for( ;; ) {
        if( std::shared_ptr<Task> task = state->next() ) {
            hold.unlock();
            reset_scratch();
            task->run( task->stop.get_token() );
            hold.lock();
            finished( *state, task );
            // What the job held goes with no lock held.
            hold.unlock();
            task.reset();
            hold.lock();
            continue;
        }
        if( state->ending || state->threads > state->most ) {
            break;
        }
        ++state->idle;
        const std::cv_status how = state->came.wait_for( hold, linger );
        --state->idle;
        if( how == std::cv_status::timeout && state->waiting.empty() ) {
            break;
        }
    }
    --state->threads;
}

void Helpers::drop( const std::shared_ptr<Task> &task ) noexcept
{
    task->over.store( true, std::memory_order_release );
    task->stop.request_stop();
    // One that has not started never does, and what it holds is let go of.
    std::shared_ptr<Task> never;
    const std::scoped_lock hold( state_->mutex );
    const auto at = std::ranges::find( state_->waiting, task );
    if( at != state_->waiting.end() ) {
        never = std::move( *at );
        state_->waiting.erase( at );
    }
}

void Helpers::at_once( std::uint32_t most ) noexcept
{
    const std::scoped_lock hold( state_->mutex );
    state_->most = most;
    state_->came.notify_all(); // those past it go
}

WorkStats Helpers::stats() const noexcept
{
    const std::scoped_lock hold( state_->mutex );
    WorkStats stats;
    stats.running = static_cast<std::uint32_t>( state_->running.size() );
    stats.waiting = static_cast<std::uint32_t>( state_->waiting.size() );
    stats.threads = state_->threads;
    stats.done = state_->done;
    stats.most = state_->most;
    return stats;
}

} // namespace sq::messaging::detail
