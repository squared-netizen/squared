export module sq.messaging:src.lane;

export import :job;
export import :model_list;
export import :name;
export import :src.snapshot_channel;
export import :src.telegraph_config;
export import :src.wake;
export import :telegram_ring;
export import :value_cache;
import std;

export namespace sq::messaging
{

/**
 * @brief What a model's harness is made with, for an expert: a model says it
 * as `static constexpr sq::messaging::HarnessSettings harness{ .ring = 64, .data = 2048 };`.
 *
 * The defaults suit any model. A model that says little needs less: 64
 * telegrams and 2 KB each way is 8 KB in place of 32.
 */
struct HarnessSettings
{
        /** @brief Telegrams each way between the model and the UI: a power of two. */
        std::uint32_t ring = telegraph_size::ring;
        /** @brief Bytes of text and uid lists each way: a power of two. A quarter is the longest text. */
        std::uint32_t data = telegraph_size::data;
        /**
         * @brief Threads of the model's own for its `Telegraph::work`, at most
         * this many at once. 0, the default: its work goes to the app's
         * workbench. They have no address and never see the model: they are
         * given a job, and hand back its answer.
         */
        std::uint32_t helpers = 0;
        /**
         * @brief The model ends as its app's window closes for good, or as the
         * Console stops the app. false, the default: it goes on, while the
         * notification that can end it shows (`App::keep_running`).
         */
        bool ends_with_app = false;
};

namespace detail
{

/**
 * @brief The line between one model and the UI, with what the model keeps
 * for it. One for each harness, made as it is launched and gone when it
 * ends. Each member says whose it is; the UI and the model's thread share
 * the rings, the snapshots and the atomics.
 */
struct Lane final
{
        explicit Lane( const HarnessSettings &settings, std::uint8_t at );
        Lane( const Lane & ) = delete;
        Lane &operator=( const Lane & ) = delete;
        Lane( Lane && ) = delete;
        Lane &operator=( Lane && ) = delete;
        ~Lane() = default;

        static constexpr std::uint32_t low_memory_bit = 1;
        static constexpr std::uint32_t background_bit = 2;
        static constexpr std::uint32_t foreground_bit = 4;
        static constexpr std::uint32_t quit_bit = 8;

        /// States held back for want of room, the latest of each address:
        /// made the first time one is (the model's).
        struct Held final
        {
                Held() noexcept;
                std::array<std::byte, telegraph_size::pending * 32> entries{};
                std::array<std::byte, ValueCache::index_bytes( telegraph_size::pending )> index{};
                std::array<std::byte, telegraph_size::pending_text> text{};
                ValueCache values;
        };

        /// A virtualized list and the rows its view holds (the model's).
        struct List final
        {
                List( Name rows, ListSource source, std::span<std::uint32_t> scratch ) noexcept;
                std::array<std::uint32_t, telegraph_size::list_view> window{};
                ModelList list;
                Name view_name;
                std::uint8_t part = 0; ///< the Composite's part whose list it is
        };

        const HarnessSettings settings;
        std::string_view type; ///< the model's, for the tools
        /// The model's own, when its settings ask for them; else the workbench's.
        std::unique_ptr<Helpers> helpers;

        /// What the model says to the UI, as the UI's handler gets it: an ask
        /// (`do`, `set`) with who asked, any other as it is.
        [[nodiscard]] Received asked( const Received &received ) const noexcept;

        /// A name a part of the model took while running (`Telegraph::take`).
        struct Taken final
        {
                Name name;
                std::uint8_t part = 0;
        };
        std::vector<Taken> taken;

        /// The stage said what the model is doing now: a person began it.
        bool person = false;        // the model's
        const std::uint8_t station; ///< its number at the dispatcher, 1 to 15

        // Storage first: the rings below are made over it.
        std::unique_ptr<std::byte[]> storage;
        TelegramRing to_model;
        TelegramRing to_ui;

        std::unique_ptr<Held> held;                                     // the model's
        std::array<std::unique_ptr<List>, telegraph_size::lists> lists; // the model's
        std::unique_ptr<std::uint32_t[]> list_scratch;                  // the model's

        // Snapshots: the model names them (snapshots_count published last,
        // so the UI never reads a name half made); each channel's buffers
        // are the heap's, grown by the model.
        std::array<SnapshotChannel, telegraph_size::snapshots> snapshot_channels{};
        std::array<Name, telegraph_size::snapshots> snapshot_names{};
        std::atomic<std::uint32_t> snapshots_count{ 0 };

        // Signals, written by the UI and taken by the model.
        std::atomic<std::uint32_t> signals{ 0 };
        std::atomic<std::uint64_t> elapsed{ 0 };
        std::atomic<bool> visible{ true };

        // Who sleeps, for the others to wake (see Telegraph::idle()).
        std::atomic<bool> model_sleeping{ false }; // until something is sent to it
        std::atomic<bool> model_waiting{ false };  // until the UI drains
        Wake model_wake;

        // The model's figures, read by the UI.
        std::atomic<std::uint32_t> waits{ 0 };
        std::atomic<std::uint32_t> full{ 0 };
        std::atomic<std::uint32_t> held_now{ 0 };
        std::atomic<std::uint32_t> held_highest{ 0 };
        std::atomic<std::uint32_t> lists_count{ 0 };

        // The model's watched descriptors, packed from the front, and
        // which of them a sleep found ready.
        std::array<int, telegraph_size::watches> watched{};
        std::array<bool, telegraph_size::watches> watched_ready{};
        std::uint32_t watched_count = 0;

        // The model's.
        std::uint32_t pending_count = 0;
        std::uint32_t tick_ms = 0;
        std::uint16_t correlation = 0; ///< of its own `do`s, to other models
        std::uint8_t part = 0;         ///< the Composite's part whose hook runs
        bool quitting = false;

        // Set by the harness before the model runs.
        bool threaded = false;
        bool has_runner = false;
        bool reads = false; ///< its model has readable()
        bool parts = false; ///< its model is a Composite: one part may hear another
};

/** @brief What a send to another model did; `SendResult`'s, which knows more. */
enum class PostResult : std::uint8_t { sent, late, full, too_large, nobody };

/**
 * @brief A model's address at the dispatcher, where other models leave it
 * telegrams. It outlives the model, so one that sends a moment too late
 * finds no one, and nothing worse.
 *
 * The models take turns at the lock, each for the length of a copy. The UI
 * takes it only as a model is launched or ends, and never to send.
 */
class Station final
{
    public:
        Station() = default;
        Station( const Station & ) = delete;
        Station &operator=( const Station & ) = delete;
        Station( Station && ) = delete;
        Station &operator=( Station && ) = delete;
        ~Station() = default;

        /** @brief The model of `lane` is here from now on, and no longer. The UI's thread. */
        void open( Lane &lane ) noexcept;
        void close() noexcept;

        /**
         * @brief Leave `telegram` (marked) for the model, and wake it. With no
         * room, the latest `state` of an address waits beside the queue
         * (`late`); anything else is `full`. `express`: in the line of its own
         * that the model looks at first.
         */
        PostResult leave( const Telegram &telegram, std::span<const std::byte> data,
                          bool express = false ) noexcept;

        // ---- the model's own thread ----

        /** @brief The oldest telegram left here, its mark read and taken off. */
        [[nodiscard]] std::optional<Received> front() const noexcept;
        void pop() noexcept;

        /** @brief The same, of the express line. */
        [[nodiscard]] std::optional<Received> front_express() const noexcept;
        void pop_express() noexcept;

        /** @brief A state that waited, once the queue is empty: the bytes it needs in `text`. */
        [[nodiscard]] std::optional<Received> take_late( std::vector<std::byte> &text ) noexcept;

        [[nodiscard]] bool empty() const noexcept;

        // ---- answers to its jobs ----

        /** @brief Which model has this address, by count: a job remembers it. The model's thread. */
        [[nodiscard]] std::uint32_t launch() const noexcept { return launch_; }
        /** @brief Any thread: leave a job done for the model that asked, and wake it. */
        void leave( std::shared_ptr<Task> task ) noexcept;
        /** @brief The model's thread: the oldest job done; nothing when there is none. */
        [[nodiscard]] std::shared_ptr<Task> take_done() noexcept;

        // ---- parcels, which the dispatcher keeps ----

        /** @brief Any thread: there may be one for the model here, which wakes to look. */
        void look_for_parcels() noexcept;
        /** @brief The model's thread: one was found, so there may be another. */
        void more_parcels() noexcept { any_parcels_.store( true, std::memory_order_release ); }
        /** @brief The model's thread: whether to look, from now on no longer. */
        [[nodiscard]] bool parcels() noexcept
        {
            return any_parcels_.load( std::memory_order_relaxed ) &&
                   any_parcels_.exchange( false, std::memory_order_acq_rel );
        }

    private:
        // `senders_` held: the model wakes, if it sleeps.
        void wake() noexcept;

        // The queue is made when the first model sends here: most models
        // hear from the UI alone.
        struct Inbox final
        {
                Inbox() noexcept;
                std::array<std::byte, telegraph_size::inbox * 32> slots{};
                std::array<std::byte, telegraph_size::data> data{};
                TelegramRing ring;
        };
        // As the first express telegram comes.
        struct Express final
        {
                Express() noexcept;
                static constexpr std::size_t telegrams = 32;
                std::array<std::byte, telegrams * 32> slots{};
                std::array<std::byte, 1024> data{};
                TelegramRing ring;
        };
        struct Late final
        {
                Telegram telegram;
                std::vector<std::byte> data;
        };

        std::mutex senders_;
        Lane *lane_ = nullptr; // senders_ held
        std::unique_ptr<Inbox> made_;
        std::atomic<Inbox *> inbox_{ nullptr };
        std::unique_ptr<Express> made_express_; // senders_ held
        std::atomic<Express *> express_{ nullptr };
        std::vector<Late> late_; // senders_ held
        std::atomic<bool> any_late_{ false };
        std::vector<std::shared_ptr<Task>> done_; // senders_ held
        std::atomic<bool> any_done_{ false };
        std::atomic<bool> any_parcels_{ false };
        std::uint32_t launch_ = 0; // changed only while no model is here
};

} // namespace detail

} // namespace sq::messaging
