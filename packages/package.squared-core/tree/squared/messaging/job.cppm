export module sq.messaging:job;

export import :name;
import std;

export namespace sq::messaging
{

class Telegraph;

/** @brief How much a workbench has done and has to do (`TelegraphUi::work_stats`). */
struct WorkStats
{
        std::uint32_t running = 0; ///< jobs being done now
        std::uint32_t waiting = 0; ///< jobs that wait for a thread, or for the one before them
        std::uint32_t threads = 0; ///< threads it has now: none while it has no work
        std::uint32_t done = 0;    ///< jobs done since the app started, dropped ones left out
        std::uint32_t most = 0;    ///< how many it does at once
};

/** @brief Jobs of one name are done one after another (`in_order`). */
struct InOrder
{
        std::uint64_t id = 0;
};

/**
 * @brief For `Telegraph::work`: this job and every other `in_order` of the
 * same `name`, any model's, are done one after another, in the order they
 * were asked for: two git commands in one repository, say. `name` is any
 * text, a path too.
 */
[[nodiscard]] constexpr InOrder in_order( std::string_view name ) noexcept
{
    return { name_hash( name ) };
}

/** @brief The tag `finish` is one of. */
struct Finish
{};

/**
 * @brief For `Telegraph::work`: a job that must not stop half way, a file
 * written or a refactoring applied. `work` then gives no `Job`: nothing
 * stops it, and its answer is always told. An app that quits waits for it,
 * up to three seconds.
 */
inline constexpr Finish finish{};

namespace detail
{

/// One job, from `Telegraph::work` until its answer is told. Whoever still
/// needs it shares it: the model's `Job`, the workbench, the model's address.
class Task
{
    public:
        Task() noexcept = default;
        Task( const Task & ) = delete;
        Task &operator=( const Task & ) = delete;
        Task( Task && ) = delete;
        Task &operator=( Task && ) = delete;
        virtual ~Task() = default;

        /// The work itself, on a helper's thread; its answer is kept here.
        virtual void run( const std::stop_token &stop ) noexcept = 0;
        /// The answer to the model, on the model's thread.
        virtual void tell( Telegraph &telegraph ) noexcept = 0;

        std::stop_source stop;
        std::uint64_t order = 0;         ///< in_order's; 0: none
        std::uint32_t launch = 0;        ///< which model had the address (Station)
        std::uint8_t part = 0;           ///< the part of a Composite that asked
        bool finishes = false;           ///< `finish`: nothing stops it
        std::atomic<bool> over{ false }; ///< told, or dropped: nothing more comes of it
        /// Where its answer is left, for the model to find.
        void *address = nullptr;
        void ( *leave )( void *address, std::shared_ptr<Task> task ) noexcept = nullptr;
};

/**
 * @brief Threads that do jobs: made as work comes, at most `most`, and gone
 * a quarter of a second after there is none. The dispatcher has one, the
 * workbench; a model whose settings say `helpers` has one of its own.
 */
class Helpers final
{
    public:
        Helpers( std::string_view name, std::uint32_t most );
        Helpers( const Helpers & ) = delete;
        Helpers &operator=( const Helpers & ) = delete;
        Helpers( Helpers && ) = delete;
        Helpers &operator=( Helpers && ) = delete;
        /// Asks every job to stop but those that finish, and waits for these,
        /// up to three seconds. No answer is told any more.
        ~Helpers();

        /// Any thread. With `most` 0 it is done here and now.
        void add( const std::shared_ptr<Task> &task ) noexcept;
        /// The answer is not wanted: at once, whatever the job is doing.
        void drop( const std::shared_ptr<Task> &task ) noexcept;
        /// How many jobs at once from now on; 0: each where it is asked for.
        void at_once( std::uint32_t most ) noexcept;
        [[nodiscard]] WorkStats stats() const noexcept;

    private:
        // Shared with its threads: one whose job does not heed the stop may
        // outlive this.
        struct State;
        static void serve( const std::shared_ptr<State> &state ) noexcept;
        static void finished( State &state, const std::shared_ptr<Task> &task ) noexcept;
        std::shared_ptr<State> state_;
};

} // namespace detail

/**
 * @brief Work a model has asked for (`Telegraph::work`): the model keeps it
 * as a member for as long as it wants the answer.
 *
 * Dropped, or given a new one, it asks the work to stop and returns at once,
 * and the answer is never told. `running()` is true from the asking until
 * the answer is told.
 */
class [[nodiscard(
    "dropped at once, the work is stopped: keep it, or ask with sq::messaging::finish" )]] Job final
{
    public:
        Job() noexcept = default;
        Job( Job &&other ) noexcept = default;
        Job &operator=( Job &&other ) noexcept
        {
            if( this != &other ) {
                drop();
                task_ = std::move( other.task_ );
                helpers_ = std::exchange( other.helpers_, nullptr );
            }
            return *this;
        }
        Job( const Job & ) = delete;
        Job &operator=( const Job & ) = delete;
        ~Job() { drop(); }

        /** @brief Whether the answer is still to come. */
        [[nodiscard]] bool running() const noexcept
        {
            return task_ != nullptr && !task_->over.load( std::memory_order_relaxed );
        }

        /** @brief Ask the work to stop, and forget it: its answer is never told. */
        void drop() noexcept
        {
            if( running() ) {
                helpers_->drop( task_ );
            }
            task_.reset();
        }

    private:
        friend class Telegraph;
        Job( std::shared_ptr<detail::Task> task, detail::Helpers &helpers ) noexcept
            : task_( std::move( task ) )
            , helpers_( &helpers )
        {}

        std::shared_ptr<detail::Task> task_;
        detail::Helpers *helpers_ = nullptr; // outlives the model, and its members
};

} // namespace sq::messaging
