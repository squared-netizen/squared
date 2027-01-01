export module sq.messaging:telegraph;

export import :address;
export import :job;
export import :key;
export import :list_window;
export import :model_list;
export import :name_table;
export import :parcel;
export import :service;
export import :snapshot_key;
export import :snapshot_view;
export import :src.directory;
export import :src.lane;
export import :src.pack;
export import :src.snapshot_channel;
export import :src.telegraph_config;
export import :src.wake;
export import :tag;
export import :telegram;
export import :telegram_ring;
export import :value_cache;
import std;

export namespace sq::messaging
{

class Dispatcher;
class TelegraphLine;
template<typename M>
class Harness;
template<typename... Parts>
class Composite;

/** @brief What a send did. */
enum class SendResult : std::uint8_t {
    /** In the ring. */
    sent,
    /**
     * A `state` held back, the ring being full: it goes when room frees, the
     * latest value of its address. Or a parcel no one takes yet: it waits.
     */
    pending,
    /** No room now; nothing was sent. */
    full,
    /** The text or uid list is over a quarter of the data ring: it can never be sent. */
    too_large,
    /** No model takes that name; nothing was sent. */
    nobody,
    /** The dispatcher was told to let it through no more (`Dispatcher::block`). */
    blocked,
};

/**
 * @brief How often the model found no room toward the UI: the `telegraph`
 * command shows these, so a model that outpaces its UI is seen.
 */
struct WaitStats
{
        /** Times the model waited for the UI to drain (on its own thread only). */
        std::uint32_t waits = 0;
        /** Sends refused `full`: after the wait on its own thread, at once inline. */
        std::uint32_t full = 0;
};

/**
 * @brief The model's side, as the UI may read it (the `telegraph` command):
 * states held back now and at most, and lists declared.
 */
struct ModelStats
{
        /** The model's type, as it was launched; empty for a line of its own (a test's). */
        std::string_view type;
        std::uint32_t held = 0;
        std::uint32_t highest_held = 0;
        std::uint32_t lists = 0;
};

/** @brief Which way a telegram crossed, for a tap. */
enum class TapDirection : std::uint8_t {
    /** Sent by the UI: `set`, `do`, a list's `view`. */
    to_model,
    /** Taken by the UI's `drain`: `state`, `event`. */
    to_ui,
};

/**
 * @brief Called with each telegram the UI sends and each it drains, and its
 * value's bytes: for `text` and `uids` the telegram's `DataRef` is
 * `{ 0, data.size() }`, so `write_telegram` takes the two as they come. On
 * the UI thread. The dev tools' tap (console::TelegraphTools) writes them as
 * lines.
 */
using Tap = void ( * )( void *context, TapDirection direction, const Telegram &telegram,
                        std::span<const std::byte> data ) noexcept;

/** @brief What a `do_` did, and the correlation the answering `event` will carry. */
struct DoResult
{
        SendResult result = SendResult::full;
        std::uint16_t correlation = 0;
};

namespace detail
{

template<typename K>
using key_type = std::remove_cvref_t<K>;

/// What reading a key gives: its value type, or nothing.
template<typename K>
using value_of = std::optional<typename key_type<K>::value_type>;

} // namespace detail

namespace detail
{

/// Whether `told` can be given what the job answers (nothing, for void).
template<typename Told, typename Asker, typename Answer>
struct Tellable : std::is_invocable<Told &, Asker &, Telegraph &, Answer &&>
{};
template<typename Told, typename Asker>
struct Tellable<Told, Asker, void> : std::is_invocable<Told &, Asker &, Telegraph &>
{};

template<typename How>
concept WorkOption = std::same_as<How, InOrder> || std::same_as<How, Finish>;

} // namespace detail

/**
 * @brief The model's end of the Telegraph: what a model sees, on its thread.
 *
 * It says what is so (`state`, `event`) to the UI and to every model that
 * hears that name, asks the one model that takes a name (`do_`, `set`),
 * declares virtualized lists, and runs the model's side of a turn
 * (`deliver`): lifecycle signals, held-back states, then every telegram from
 * the UI and from other models. A sending mistake (a wrong type, a verb the
 * key does not carry, a missing or extra uid) does not compile.
 *
 * Models know keys, never each other. A model never waits for another: with
 * no room there, `full` comes back at once.
 */
class Telegraph final
{
    public:
        Telegraph( const Telegraph & ) = delete;
        Telegraph &operator=( const Telegraph & ) = delete;
        Telegraph( Telegraph && ) = delete;
        Telegraph &operator=( Telegraph && ) = delete;
        ~Telegraph() = default;

        /**
         * @brief `state <key> <value>`. When the ring is full it is held
         * back, coalesced: `pending`. When the held-back table is full too,
         * the model's thread waits up to `TELEGRAPH_WAIT_MS` for the UI to
         * drain, then `full`.
         */
        template<typename K, typename V>
            requires sendable<K, Verb::state, V> && ( !detail::key_type<K>::takes_uid )
        SendResult state( const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::state, { key.name(), 0 }, value );
            return send_state( packed.telegram, packed.data );
        }

        /** @brief `state <key>[uid] <value>`, for a key that takes a uid. */
        template<typename K, typename V>
            requires sendable<K, Verb::state, V> && detail::key_type<K>::takes_uid
        SendResult state( const K &key, std::uint32_t uid, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::state, { key.name(), uid }, value );
            return send_state( packed.telegram, packed.data );
        }

        /**
         * @brief `event <key>`, for a key with no value. Never held back:
         * with no room, the model's thread waits up to `TELEGRAPH_WAIT_MS`,
         * then `full`.
         */
        template<typename K>
            requires sendable<K, Verb::event, void> && ( !detail::key_type<K>::takes_uid )
        SendResult event( const K &key ) noexcept
        {
            return send_event( Telegram::empty( Verb::event, { key.name(), 0 } ), {} );
        }

        /** @brief `event <key> <value>`. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && ( !detail::key_type<K>::takes_uid )
        SendResult event( const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), 0 }, value );
            return send_event( packed.telegram, packed.data );
        }

        /** @brief `event <key>[uid] <value>`, for a key that takes a uid. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && detail::key_type<K>::takes_uid
        SendResult event( const K &key, std::uint32_t uid, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), uid }, value );
            return send_event( packed.telegram, packed.data );
        }

        /**
         * @brief `event <key>` answering `request` (a `do`): to who asked
         * alone, the UI or a model, with the request's correlation.
         */
        template<typename K>
            requires sendable<K, Verb::event, void> && ( !detail::key_type<K>::takes_uid )
        SendResult answer( const Received &request, const K &key ) noexcept
        {
            return send_answer( request, Telegram::empty( Verb::event, { key.name(), 0 } ), {} );
        }

        /** @brief `event <key> <value>` answering `request`. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && ( !detail::key_type<K>::takes_uid )
        SendResult answer( const Received &request, const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), 0 }, value );
            return send_answer( request, packed.telegram, packed.data );
        }

        /**
         * @brief `do <key>`: ask the model that takes it. Its `answer` comes
         * back to this model's `receive` alone, with the correlation given
         * here; `nobody` when no model takes the name.
         */
        template<typename K>
            requires sendable<K, Verb::do_, void> && ( !detail::key_type<K>::takes_uid )
        DoResult do_( const K &key ) noexcept
        {
            return ask( Telegram::empty( Verb::do_, { key.name(), 0 } ), {} );
        }

        /** @brief `do <key> <value>`, to the model that takes it. */
        template<typename K, typename V>
            requires sendable<K, Verb::do_, V> && ( !detail::key_type<K>::takes_uid )
        DoResult do_( const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::do_, { key.name(), 0 }, value );
            return ask( packed.telegram, packed.data );
        }

        /** @brief `do <key>[uid]`, to the model that takes it. */
        template<typename K>
            requires sendable<K, Verb::do_, void> && detail::key_type<K>::takes_uid
        DoResult do_( const K &key, std::uint32_t uid ) noexcept
        {
            return ask( Telegram::empty( Verb::do_, { key.name(), uid } ), {} );
        }

        /** @brief `set <key> <value>`, to the model that takes it. */
        template<typename K, typename V>
            requires sendable<K, Verb::set, V> && ( !detail::key_type<K>::takes_uid )
        SendResult set( const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::set, { key.name(), 0 }, value );
            return ask( packed.telegram, packed.data ).result;
        }

        /** @brief `set <key>[uid] <value>`, to the model that takes it. */
        template<typename K, typename V>
            requires sendable<K, Verb::set, V> && detail::key_type<K>::takes_uid
        SendResult set( const K &key, std::uint32_t uid, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::set, { key.name(), uid }, value );
            return ask( packed.telegram, packed.data ).result;
        }

        /**
         * @brief Send `what`, whole, to the screen, the widget or the model
         * that takes `key`. `pending` when no one does yet: it waits for who
         * does next. `full` past 32 waiting, or `blocked`: `what` is as it was.
         */
        template<typename T>
        SendResult send( const ParcelKey<T> &key, std::type_identity_t<T> &&what );

        /**
         * @brief `event <key>` to every model and part that has `tag`, whatever
         * it hears; not to the stage, and not to this one. How many it reached.
         */
        template<typename K>
            requires sendable<K, Verb::event, void> && ( !detail::key_type<K>::takes_uid )
        std::size_t to_all( const Tag &tag, const K &key ) noexcept
        {
            return send_to_all( tag, Telegram::empty( Verb::event, { key.name(), 0 } ), {} );
        }

        /** @brief `event <key> <value>` to every one that has `tag`. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && ( !detail::key_type<K>::takes_uid )
        std::size_t to_all( const Tag &tag, const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), 0 }, value );
            return send_to_all( tag, packed.telegram, packed.data );
        }

        /** @brief How many models have `tag`, a `Composite` counting as one. */
        [[nodiscard]] std::size_t find( const Tag &tag ) const noexcept;

        /**
         * @brief Take `key` from now on, beside the `takes` this model was
         * launched with. False when another takes it, a screen included.
         */
        template<typename K>
            requires is_key<detail::key_type<K>>
        [[nodiscard]] bool take( const K &key )
        {
            return take_name( key.name() );
        }

        /** @brief Take `key` no longer: another may. For one that `take` gave. */
        template<typename K>
            requires is_key<detail::key_type<K>>
        void drop( const K &key ) noexcept
        {
            drop_name( key.name() );
        }

        /** @brief Whether a model, a screen or a widget takes `key` now. */
        template<typename K>
            requires is_key<detail::key_type<K>>
        [[nodiscard]] bool taken( const K &key ) const noexcept
        {
            return is_taken( key.name() );
        }

        /**
         * @brief Ask for `service`, for a thing of `kind`, with `what`: to the
         * one who provides it for that kind, else to the one who does for any.
         * `nobody` when no one does. The answer is an event, as a `do`'s is.
         */
        DoResult request( const Service &service, std::string_view kind,
                          std::string_view what = {} );

        /**
         * @brief Have something long done off the model's thread, on the
         * app's workbench (or on the model's own `helpers`): a program run to
         * its end, a folder searched. `job` runs there, with a stop token or
         * with nothing; `told` runs here, in a later turn, with the model and
         * what the job answered. No lock, no flag, nothing to poll.
         *
         *     searching_ = t.work( *this,
         *         [root = root_]( const std::stop_token &stop ) { return find_all( root, stop ); },
         *         []( Files &me, Telegraph &t, Found found ) { me.show( t, found ); } );
         *
         * The `Job` is the model's to keep: dropped, or given a new one, the
         * work is asked to stop and its answer is never told. A `job` holds
         * what it needs itself, by value: it must not touch the model.
         *
         * After `told`: `in_order( name )`, and `finish` (then there is no `Job`).
         */
        template<typename Asker, typename Work, typename Told, detail::WorkOption... How>
        auto work( Asker &asker, Work job, Told told, How... how );

        /**
         * @brief A virtualized list: `rows` (a key taking a uid: the row) and
         * where its rows come from. Its count is sent at once. False when
         * `TELEGRAPH_LISTS` lists exist already, or this one does.
         */
        template<typename K, typename S>
            requires is_key<detail::key_type<K>> && detail::key_type<K>::takes_uid &&
                     ListRows<S, Telegraph>
        bool list( const K &rows, S &source ) noexcept
        {
            return add_list( rows.name(), list_source<Telegraph>( source ) );
        }

        /** @brief The list's rows changed (a sort, an insert, a removal): what changed on screen is sent. */
        template<typename K>
            requires is_key<detail::key_type<K>>
        void changed( const K &rows ) noexcept
        {
            changed_list( rows.name() );
        }

        /** @brief One item's fields changed: published again if it is on screen. */
        template<typename K>
            requires is_key<detail::key_type<K>>
        void changed( const K &rows, std::uint32_t uid ) noexcept
        {
            changed_item( rows.name(), uid );
        }

        /**
         * @brief Room for the snapshot `key`: at least `bytes`, the model's
         * to fill, then `publish`. It grows (allocates, on the model's
         * thread) only past every size asked for before. Empty when
         * `TELEGRAPH_SNAPSHOTS` other snapshots exist already.
         */
        [[nodiscard]] std::span<std::byte> snapshot( const SnapshotKey &key, std::size_t bytes );

        /**
         * @brief The first `bytes` of what `snapshot( key, ... )` gave are
         * the newest: the UI's next read of `key` takes them, whatever it
         * missed before. Wakes the UI if it sleeps. False for a key never
         * given room.
         */
        bool publish( const SnapshotKey &key, std::size_t bytes ) noexcept;

        /**
         * @brief Wake the model when `fd` has something to read (or has
         * closed): its `readable( Telegraph &, int fd )` is called in the
         * next turn, after `receive`. For a pty, a socket, a pipe; the model
         * keeps the descriptor, and unwatches it before closing it. False
         * for a model with no `readable`, a negative `fd`, or
         * `TELEGRAPH_WATCHES` watched already; true when `fd` is watched
         * already.
         */
        bool watch( int fd ) noexcept;

        /** @brief Stop watching `fd`; nothing for one not watched. */
        void unwatch( int fd ) noexcept;

        /** @brief How many descriptors are watched. */
        [[nodiscard]] std::size_t watching() const noexcept;

        /** @brief Ask for `tick` every `milliseconds` (0: no tick, the default). `ModelRunner` calls it. */
        void tick_every( std::uint32_t milliseconds ) noexcept;
        [[nodiscard]] std::uint32_t tick_interval() const noexcept;

        /** @brief Calls `model.start(*this)`, if it has one. Once, before `deliver`. */
        template<typename M>
        void start( M &model ) noexcept;

        /**
         * @brief One turn of the model's side: the lifecycle signals (low
         * memory first; background and foreground in the order that ends
         * where the app is now; quit last, after a save), then the held-back
         * states, then each telegram from the UI: a list's `view` to its
         * list, everything else to `model.receive(*this, telegram)`; then
         * those from other models. The telegrams handled.
         */
        template<typename M>
        std::uint32_t deliver( M &model ) noexcept;

        /**
         * @brief For a model with a `main_loop` of its own: the next telegram,
         * asleep until there is one. Nothing once the app is quitting: the
         * loop then ends. The telegram and its text are good until the next
         * call. Between two of them the model's other hooks are called as
         * they are for any model (`background`, `tick`, `readable`), and its
         * scratch is taken back.
         *
         *     void main_loop( Telegraph &t ) { while( const auto r = t.next() ) { step( *r ); } }
         */
        [[nodiscard]] std::optional<Received> next() noexcept;

        /**
         * @brief Whether the app has asked the model to end: for a turn that
         * computes for long, to look at now and then and leave early.
         */
        [[nodiscard]] bool asked_to_end() const noexcept;

        /**
         * @brief Calls `model.readable(*this, fd)` for each watched
         * descriptor found ready since the last call, if the model has
         * `readable`. `ModelRunner` calls it, after `deliver`.
         */
        template<typename M>
        void read_watched( M &model ) noexcept;

        /** @brief States held back, waiting for room. */
        [[nodiscard]] std::uint32_t pending() const noexcept;

        /** @brief Whether quit has been asked for: the model saved, and is to stop. */
        [[nodiscard]] bool quitting() const noexcept;

    private:
        friend class TelegraphLine;
        template<typename M>
        friend class Harness;
        template<typename... Parts>
        friend class Composite;
        Telegraph( Dispatcher &dispatcher, detail::Lane &lane ) noexcept
            : dispatcher_( dispatcher )
            , lane_( lane )
        {}

        struct Signals
        {
                bool low_memory = false;
                bool background = false;
                bool foreground = false;
                bool quit = false;
                bool visible = true; // where the app is now
                std::uint64_t elapsed = 0;
        };

        SendResult send_state( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        SendResult try_state( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        SendResult send_event( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        SendResult event_to_ui( const Telegram &telegram,
                                std::span<const std::byte> data ) noexcept;
        SendResult try_event( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        SendResult hold( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        SendResult send_answer( const Received &request, const Telegram &telegram,
                                std::span<const std::byte> data ) noexcept;
        DoResult ask( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        // To every model that hears the name: `sent`, or the worst that happened.
        SendResult tell_models( detail::Route route, const Telegram &telegram,
                                std::span<const std::byte> data ) noexcept;
        std::size_t send_to_all( const Tag &tag, const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept;
        bool take_name( Name name );
        void drop_name( Name name ) noexcept;
        [[nodiscard]] bool is_taken( Name name ) const noexcept;
        // The Composite's part that took `name` while running; none: -1.
        [[nodiscard]] int part_taking( Name name ) const noexcept;
        template<typename M>
        void lifecycle( M &model ) noexcept;
        // A Composite says which of its parts runs, so what that part says or
        // asks is known as its own.
        void as_part( std::size_t part ) noexcept;
        [[nodiscard]] std::uint8_t station() const noexcept;
        RingResult push_to_ui( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        bool flush() noexcept;
        // On the model's thread: wait for the UI to drain, `attempt` again
        // each time it does, until it succeeds (true) or the wait ends.
        template<typename F>
        bool wait_for_room( F attempt ) noexcept;
        bool make_room_unseen() noexcept;
        // On the model's thread, between turns: send what is held back, wake
        // the UI for what this turn sent, and sleep until the UI sends, a
        // lifecycle signal, room for what is held, or `timeout_ms` (-1: none).
        void idle( int timeout_ms ) noexcept;
        // Sleep on the model's wake and the watched descriptors, noting
        // which watched are ready; `timeout_ms` 0 only looks.
        void sleep( int timeout_ms ) noexcept;
        // Inline: whether a watched descriptor is ready now, without the wake.
        void look_at_watched() noexcept;
        void wake_ui() noexcept;
        void count_full() noexcept;
        void publish_held() noexcept;
        bool add_list( Name rows, ListSource source ) noexcept;
        void changed_list( Name rows ) noexcept;
        void changed_item( Name rows, std::uint32_t uid ) noexcept;
        [[nodiscard]] ModelList *list_named( Name rows ) noexcept;
        [[nodiscard]] detail::SnapshotChannel *snapshot_named( Name name, bool add ) noexcept;
        // A `do <list>.view (first last)`: answered, and true; false if not one.
        bool answer_view( const Received &received ) noexcept;
        [[nodiscard]] ListOutput output() noexcept;
        [[nodiscard]] Signals take_signals() noexcept;
        [[nodiscard]] std::optional<Received> next_from_ui() const noexcept;
        void pop_from_ui() noexcept;
        [[nodiscard]] detail::Station &here() const noexcept;
        // A job to whoever does this model's, and the answers come back.
        [[nodiscard]] detail::Helpers &
        start_work( const std::shared_ptr<detail::Task> &task ) noexcept;
        std::uint32_t tell_done() noexcept;
        // The next parcel for this model; nothing when there is none.
        [[nodiscard]] std::unique_ptr<detail::Parcel> next_parcel() noexcept;
        void mark_quitting() noexcept;

        // For next(): what the harness does between two telegrams (the hooks
        // but receive; the milliseconds until the next of its timers), and
        // which telegram the loop still holds.
        using Between = int ( * )( void *harness, Telegraph &telegraph ) noexcept;
        enum class Holding : std::uint8_t { nothing, from_ui, from_model, express, parcel };

        Dispatcher &dispatcher_;
        detail::Lane &lane_;
        Between between_ = nullptr;
        void *harness_ = nullptr;
        std::vector<std::byte> late_text_;       // of a state that waited (take_late)
        std::unique_ptr<detail::Parcel> parcel_; // the loop's, until it asks for the next
        Holding holding_ = Holding::nothing;
        std::uint8_t express_run_ = 0; // taken one after another, by next()
};

/**
 * @brief The UI's end of the Telegraph: the Stage's, on the UI thread. An
 * app reaches it through its screens, not directly.
 *
 * It sends `set` and `do` to the model that takes the name (`nobody` when
 * none does), asks lists for rows, takes what the models sent into the
 * latest-value cache (`drain`), reads values back, binds the ones on screen,
 * and passes Android's lifecycle to every model. It never waits: a full ring
 * is `full`. Each send wakes the model's thread if it sleeps; when the UI
 * sleeps itself, `wake_fd` wakes it for what a model sends.
 */
class TelegraphUi final
{
    public:
        TelegraphUi( const TelegraphUi & ) = delete;
        TelegraphUi &operator=( const TelegraphUi & ) = delete;
        TelegraphUi( TelegraphUi && ) = delete;
        TelegraphUi &operator=( TelegraphUi && ) = delete;
        ~TelegraphUi() = default;

        /** @brief `set <key> <value>`: the user changed a value. */
        template<typename K, typename V>
            requires sendable<K, Verb::set, V> && ( !detail::key_type<K>::takes_uid )
        SendResult set( const K &key, const V &value ) noexcept
        {
            note( key );
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::set, { key.name(), 0 }, value );
            return push( packed.telegram, packed.data );
        }

        /** @brief `set <key>[uid] <value>`. */
        template<typename K, typename V>
            requires sendable<K, Verb::set, V> && detail::key_type<K>::takes_uid
        SendResult set( const K &key, std::uint32_t uid, const V &value ) noexcept
        {
            note( key );
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::set, { key.name(), uid }, value );
            return push( packed.telegram, packed.data );
        }

        /** @brief `do <key>`: an intent, with no value. */
        template<typename K>
            requires sendable<K, Verb::do_, void> && ( !detail::key_type<K>::takes_uid )
        DoResult do_( const K &key ) noexcept
        {
            note( key );
            return send_request( Telegram::empty( Verb::do_, { key.name(), 0 } ), {} );
        }

        /** @brief `do <key> <value>`. */
        template<typename K, typename V>
            requires sendable<K, Verb::do_, V> && ( !detail::key_type<K>::takes_uid )
        DoResult do_( const K &key, const V &value ) noexcept
        {
            note( key );
            using T = typename detail::key_type<K>::value_type;
            return request_packed( detail::pack<T>( Verb::do_, { key.name(), 0 }, value ) );
        }

        /** @brief `do <key>[uid]`, for a key with no value that takes a uid (a row's button). */
        template<typename K>
            requires sendable<K, Verb::do_, void> && detail::key_type<K>::takes_uid
        DoResult do_( const K &key, std::uint32_t uid ) noexcept
        {
            note( key );
            return send_request( Telegram::empty( Verb::do_, { key.name(), uid } ), {} );
        }

        /** @brief `do <list>.view (first last)`: the rows a list widget shows (`ListWindow`). */
        template<typename K>
            requires is_key<detail::key_type<K>> && detail::key_type<K>::takes_uid
        SendResult view( const K &rows, RowSpan span ) noexcept;

        /**
         * @brief The same, for a list known by its name and its dotted
         * text (a layout's list node: `rows`, `layout.text( bind_text )`).
         */
        SendResult view( Name rows, std::string_view text, RowSpan span ) noexcept;

        /**
         * @brief `do <list>.view (1 0)`: a new list widget, which knows
         * nothing. The model forgets what it sent, so the next `view` is
         * answered in full, and sends the count.
         */
        SendResult reset_view( Name rows, std::string_view text ) noexcept;

        /** @brief `event <key>` to every model and part that has `tag`. How many it reached. */
        template<typename K>
            requires sendable<K, Verb::event, void> && ( !detail::key_type<K>::takes_uid )
        std::size_t to_all( const Tag &tag, const K &key ) noexcept
        {
            return send_to_all( tag, Telegram::empty( Verb::event, { key.name(), 0 } ), {} );
        }

        /** @brief `event <key> <value>` to every one that has `tag`. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && ( !detail::key_type<K>::takes_uid )
        std::size_t to_all( const Tag &tag, const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), 0 }, value );
            return send_to_all( tag, packed.telegram, packed.data );
        }

        /**
         * @brief Ask for `service`, for a thing of `kind`, with `what`: to the
         * one who provides it for that kind, else to the one who does for any.
         * `nobody` when no one does. The answer is an event, as a `do`'s is.
         */
        DoResult request( const Service &service, std::string_view kind,
                          std::string_view what = {} );

        /**
         * @brief The stage takes `name` from now on, for a screen or a widget
         * (`Stage::take`): what is sent to it comes to `drain`'s handler, its
         * `asked( received )`. False when a model or another widget does.
         */
        [[nodiscard]] bool take( Name name );
        void drop( Name name ) noexcept;
        /** @brief The stage provides `service` from now on, until its name is dropped. */
        [[nodiscard]] bool provide( const ServiceKind &service );

        /** @brief A service that a person's tap led to and no one provides. */
        struct Missing final
        {
                std::string_view service;
                std::string kind;
        };
        /** @brief One, since the last time: for the stage to say so. */
        [[nodiscard]] std::optional<Missing> take_missing() noexcept;

        /** @brief `event <key>` to who asked `request`, a model, and to it alone. */
        template<typename K>
            requires sendable<K, Verb::event, void> && ( !detail::key_type<K>::takes_uid )
        SendResult answer( const Received &request, const K &key ) noexcept
        {
            return send_answer( request, Telegram::empty( Verb::event, { key.name(), 0 } ), {} );
        }

        /** @brief `event <key> <value>` to who asked `request`. */
        template<typename K, typename V>
            requires sendable<K, Verb::event, V> && ( !detail::key_type<K>::takes_uid )
        SendResult answer( const Received &request, const K &key, const V &value ) noexcept
        {
            using T = typename detail::key_type<K>::value_type;
            const auto packed = detail::pack<T>( Verb::event, { key.name(), 0 }, value );
            return send_answer( request, packed.telegram, packed.data );
        }

        /**
         * @brief Send a telegram as it is, read from its text (a replay): its
         * text or uid list is in `data`, as `read_telegram` left it. Meant
         * for `set` and `do`; nothing checks its type against a key.
         */
        SendResult send( const Telegram &telegram, std::span<const std::byte> data ) noexcept;

        /**
         * @brief Send `what`, whole, to the model (or the screen) that takes
         * `key`. `pending` when no one does yet: it waits for who does next.
         * `full` past 32 waiting, or `blocked`: `what` is as it was.
         */
        template<typename T>
        SendResult send( const ParcelKey<T> &key, std::type_identity_t<T> &&what );

        /**
         * @brief Take what the models sent: each `state` into the cache, then
         * to `handler.state(received)` if it has one (what shows it is told
         * it changed); each `event` to `handler.event(received)` if it has
         * one; each `do` or `set` of a name the stage takes to
         * `handler.asked(received)`. At most a ring's worth from each, so one
         * frame never takes more. The telegrams taken.
         */
        template<typename H>
        std::uint32_t drain( H &handler ) noexcept;

        /** @brief `drain`, with events dropped. */
        std::uint32_t drain() noexcept;

        /** @brief The latest value at `address`, as it came. */
        [[nodiscard]] std::optional<CachedValue> find( Address address ) const noexcept;

        /** @brief The latest value of `key`, as its type (text: valid until the next `drain`). */
        template<typename K>
            requires is_key<detail::key_type<K>> && ( !detail::key_type<K>::takes_uid )
        [[nodiscard]] detail::value_of<K> value( const K &key ) const noexcept
        {
            note( key );
            return read<typename detail::key_type<K>::value_type>( find( { key.name(), 0 } ) );
        }

        /** @brief The latest value of `key` at `uid`, as its type. */
        template<typename K>
            requires is_key<detail::key_type<K>> && detail::key_type<K>::takes_uid
        [[nodiscard]] detail::value_of<K> value( const K &key, std::uint32_t uid ) const noexcept
        {
            note( key );
            return read<typename detail::key_type<K>::value_type>( find( { key.name(), uid } ) );
        }

        /**
         * @brief Where the names of keys go, for the text form: a table the
         * dev tools own (nullptr, the default, keeps none). Each key the UI
         * uses (`set`, `do_`, `view`, `value`) is added the first time, and
         * `register_names` adds others. Not owned; it must outlive its use.
         */
        void set_names( NameTable *names ) noexcept;
        [[nodiscard]] const NameTable *names() const noexcept;

        /** @brief Add each key's name, for names only the model sends. Nothing without a table. */
        template<typename... K>
            requires( is_key<detail::key_type<K>> && ... )
        void register_names( const K &...keys ) noexcept
        {
            ( note( keys ), ... );
        }

        /**
         * @brief Hand each telegram the UI sends, and each it drains, to
         * `tap` (nullptr, the default: none). One at a time.
         */
        void set_tap( Tap tap, void *context ) noexcept;

        /**
         * @brief The newest snapshot of `key` the model has published: its
         * bytes stay as they are until the next call for this key. Nothing
         * before the first publish. Never waits.
         */
        [[nodiscard]] std::optional<SnapshotView> snapshot( const SnapshotKey &key ) noexcept;

        /** @brief An actor shows `address`: its value is kept in the cache. */
        [[nodiscard]] bool bind( Address address ) noexcept;
        void unbind( Address address ) noexcept;

        /** @brief Android's lifecycle, for the model: it gets them at its next turn. */
        void background() noexcept;
        void foreground( std::uint64_t elapsed_milliseconds ) noexcept;

        /**
         * @brief No frame drains from now on (the app is off the screen), or
         * one does again. Away, a model whose ring is full waits for no one:
         * it keeps the latest of each state for the next screen, and its
         * events go to no one. `drain` takes nothing until it is back.
         */
        void away( bool is ) noexcept;
        [[nodiscard]] bool is_away() const noexcept;
        void low_memory() noexcept;
        void quit() noexcept;

        /**
         * @brief The descriptor that becomes readable when the model sends
         * while the UI sleeps: poll it beside the others (Android's looper,
         * a desktop event loop). -1 if it could not be made.
         */
        [[nodiscard]] int wake_fd() const noexcept;

        /**
         * @brief Before sleeping on `wake_fd`: false when the model has sent
         * already (drain instead). True means sleep: the next send wakes it.
         */
        [[nodiscard]] bool ready_to_sleep() noexcept;

        /** @brief After sleeping, woken or not: the model no longer wakes the UI. */
        void woke() noexcept;

        [[nodiscard]] CacheStats cache_stats() const noexcept;

        /** @brief How many models run, and each one's figures: `model` counts from 0. */
        [[nodiscard]] std::size_t models() const noexcept;
        [[nodiscard]] RingStats to_model_stats( std::size_t model = 0 ) const noexcept;
        [[nodiscard]] RingStats to_ui_stats( std::size_t model = 0 ) const noexcept;
        [[nodiscard]] WaitStats wait_stats( std::size_t model = 0 ) const noexcept;
        [[nodiscard]] ModelStats model_stats( std::size_t model = 0 ) const noexcept;

        /** @brief The app's workbench: what it does now, and has done. */
        [[nodiscard]] WorkStats work_stats() const noexcept;

        /** @brief Telegrams that no model takes, sent by the UI. */
        [[nodiscard]] std::uint32_t sent_to_nobody() const noexcept;

        /**
         * @brief A walk over every value the cache holds, as
         * `ValueCache::entry_from`: from 0, then from the last found plus 1.
         * A value's text is valid until the next `drain`.
         */
        [[nodiscard]] std::optional<BoundEntry> cached_from( std::uint32_t from ) const noexcept;

    private:
        friend class Dispatcher;
        explicit TelegraphUi( Dispatcher &dispatcher ) noexcept
            : dispatcher_( dispatcher )
        {}

        // To one model; and a list's view, to the model that has the list, or
        // to each while none has said it does.
        SendResult push_to( detail::Lane &lane, const Telegram &telegram,
                            std::span<const std::byte> data ) noexcept;
        SendResult push_view( const Telegram &telegram ) noexcept;
        std::size_t send_to_all( const Tag &tag, const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept;
        SendResult send_answer( const Received &request, const Telegram &telegram,
                                std::span<const std::byte> data ) noexcept;
        // One telegram for the stage to the handler.
        template<typename H>
        void hand( const Received &received, H &handler ) noexcept;
        SendResult push( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        DoResult send_request( const Telegram &telegram, std::span<const std::byte> data ) noexcept;
        DoResult request_packed( const detail::Packed &packed ) noexcept
        {
            return send_request( packed.telegram, packed.data );
        }
        SendResult send_view( Name rows, RowSpan span ) noexcept;
        void tapped( TapDirection direction, const Telegram &telegram,
                     std::span<const std::byte> data ) const noexcept;

        // A key's name into the table, the first time: a check in plain
        // builds, where there is no table.
        template<typename K>
        void note( const K &key ) const noexcept;
        void note_name( Name name, std::string_view text ) const noexcept;
        // A list's names: the rows, `.view` and `.count`.
        void note_list( Name rows, std::string_view text ) const noexcept;
        template<typename H>
        std::uint32_t drain_from( detail::Lane &lane, H &handler ) noexcept;
        void take_state( const Received &received ) noexcept;
        void signal( std::uint32_t bit ) noexcept;
        static void signal_to( detail::Lane &lane, std::uint32_t bit ) noexcept;
        // After the UI sent, signalled or drained: wake the model if it sleeps
        // (`sleeping`) or waits for room (`waiting`).
        static void wake_model( detail::Lane &lane, bool sleeping, bool waiting ) noexcept;
        [[nodiscard]] const detail::Lane *model_at( std::size_t model ) const noexcept;

        template<typename T>
        [[nodiscard]] static std::optional<T>
        read( const std::optional<CachedValue> &got ) noexcept;

        Dispatcher &dispatcher_;
};

/** @brief The names a model goes by, as it is launched. Each list outlives the model. */
struct ModelNames
{
        /** @brief What it takes: a `do` or a `set` goes to the one model that does. */
        std::span<const Name> takes;
        /** @brief What it hears: every `event` and `state` of these names, from any other model. */
        std::span<const Name> hears;
        /** @brief It takes what no other model does (a model that says no `takes`). */
        bool rest = false;
        /** @brief The services it provides, for any kind or for one: names it takes too. */
        std::span<const ServiceKind> provides;
        /** @brief What it is: it gets what is sent to all with one of these. */
        std::span<const Tag> tags;
        /** @brief Its type, for the tools and a refusal. */
        std::string_view type;
};

/** @brief Why a model was not launched. */
struct LaunchRefusal
{
        enum class Why : std::uint8_t {
            /** Another model takes this name. */
            name_taken,
            /** Another model takes what no other does already. */
            rest_taken,
            /** `Dispatcher::most_models` run already. */
            too_many_models,
            /** The table of names is full: raise `TELEGRAPH_ROUTES`. */
            too_many_names,
        };
        Why why = Why::name_taken;
        Name name{};
};

/** @brief A telegram the dispatcher was told to log (`Dispatcher::log`). */
struct Traffic
{
        Telegram telegram;
        std::vector<std::byte> data; ///< its text or uid list, from 0
        std::uint8_t from = 0;       ///< who sent it: 0 the stage, or a model, by its place
        bool blocked = false;        ///< it went no further
};

/** @brief A name the dispatcher knows, for the tools (`Dispatcher::dump`). */
struct NameEntry
{
        Name name;
        std::string_view taker;                ///< the model's type; "the stage"; empty: none
        std::vector<std::string_view> hearers; ///< the models' types
        bool express = false;
        bool blocked = false;
        bool logged = false;
};

/** @brief Who provides a service (`Dispatcher::providers`). */
struct Provider
{
        std::string_view service;
        std::string_view kind; ///< empty: any
        std::string_view by;   ///< the model's type, or "the stage"
};

/**
 * @brief Where every telegraph of an app meets: it knows which model takes a
 * name and which ones hear it. One for each app; the `App` has it.
 *
 * It has no thread. Who sends looks the name up in its table (a few
 * nanoseconds, no lock) and leaves the telegram with who takes it. The
 * stage's telegraph (`ui()`) is there from the start; each model's comes with
 * its `Harness`, as the app launches it.
 *
 * Kept once: the UI's cache of latest values and the table (about 31 KB at
 * the default knobs). For each model: its line to the UI (`detail::Lane`,
 * about 33 KB), and 10 KB once another model sends to it.
 */
class Dispatcher final
{
    public:
        /** @brief The most models an app runs at once, a `Composite` counting as one. */
        static constexpr std::size_t most_models = 15;

        Dispatcher() noexcept;
        Dispatcher( const Dispatcher & ) = delete;
        Dispatcher &operator=( const Dispatcher & ) = delete;
        Dispatcher( Dispatcher && ) = delete;
        Dispatcher &operator=( Dispatcher && ) = delete;
        /** Every harness has ended. */
        ~Dispatcher();

        /** @brief The stage's telegraph. */
        [[nodiscard]] TelegraphUi &ui() noexcept { return ui_; }
        [[nodiscard]] const TelegraphUi &ui() const noexcept { return ui_; }

        /**
         * @brief Launch the model `M` with no `App`: in a tool, in a test.
         * `App::launch` for the rest: made from `args` on a thread of its
         * own, or with `on_ui_thread` first on this one, where the harness's
         * `turn()` runs it. It ends with the harness, which goes before the
         * dispatcher. Refused when one of its names is taken. Nothing is
         * kept of it: that is the App's. The UI's thread.
         */
        template<typename M, typename... Args>
        [[nodiscard]] std::expected<std::unique_ptr<Harness<M>>, LaunchRefusal>
        launch( Args &&...args );

        /**
         * @brief Room for a model that goes by `names`, for its `Harness`;
         * what is sent to it from now on waits for it. Refused, with nothing
         * changed, when a name is taken. The UI's thread.
         */
        [[nodiscard]] std::expected<detail::Lane *, LaunchRefusal>
        open( const ModelNames &names, const HarnessSettings &settings = {} );

        /** @brief The model of `lane` has ended: its names are free. The UI's thread. */
        void close( detail::Lane &lane ) noexcept;

        /** @brief How many models run. */
        [[nodiscard]] std::size_t models() const noexcept { return count_; }

        /**
         * @brief How many jobs (`Telegraph::work`) the app's workbench does at
         * once: 4, until said otherwise. 0: each where it is asked for, which
         * makes a test with no threads give the same result every time.
         */
        void workbench( std::uint32_t at_once ) noexcept { workbench_.at_once( at_once ); }

        // What it may be told, by the app and the Console alone, on the UI's
        // thread: with these, one model could stop another.

        /**
         * @brief What is sent to `name` (`do`, `set`) passes what waits at its
         * model: for a key, a stop, not for a stream of them. After 16 in a
         * row one of the others gets its turn. False when the table is full.
         */
        bool express( Name name, bool on = true );

        /** @brief Nothing is sent to `name`, or said by it, until `allow`: `SendResult::blocked`. */
        bool block( Name name );
        bool allow( Name name );
        /** @brief The same for every name that a model with `tag` takes. How many names. */
        std::size_t block( const Tag &tag );
        std::size_t allow( const Tag &tag );

        /** @brief Keep what is sent with `name` for `take_traffic`, until `quiet`. */
        bool log( Name name );
        bool quiet( Name name );
        std::size_t log( const Tag &tag );
        std::size_t quiet( const Tag &tag );

        /** @brief What was logged since the last time, the oldest first: at most 256, the later ones lost. */
        [[nodiscard]] std::vector<Traffic> take_traffic();

        /** @brief The types of the models with `tag`. */
        [[nodiscard]] std::vector<std::string_view> find( const Tag &tag ) const;

        /** @brief Every name it knows, the tags left out. */
        [[nodiscard]] std::vector<NameEntry> dump() const;

        /** @brief The services this app has, and who provides each. */
        [[nodiscard]] std::vector<Provider> providers() const;

        /** @brief The model at `place` (`Traffic::from`): its type; the stage for 0. */
        [[nodiscard]] std::string_view type_at( std::uint8_t place ) const noexcept;

    private:
        friend class Telegraph;
        friend class TelegraphUi;
        template<typename M>
        friend class Harness;

        /// How many parcels of one name wait for a taker.
        static constexpr std::size_t most_parcels = 32;

        // Any thread: `parcel` on its way; left as it is when refused.
        [[nodiscard]] SendResult post( std::unique_ptr<detail::Parcel> &parcel ) noexcept;
        // The oldest parcel for `station` (0: the stage), on its own thread.
        [[nodiscard]] std::unique_ptr<detail::Parcel> parcel_for( std::uint8_t station ) noexcept;
        // Any thread: who takes `name` looks for its parcels. False: no one does.
        bool call_taker( Name name, std::uint8_t from ) noexcept;
        void call_stage() noexcept;

        // Any thread: whether `route` lets the telegram through; logged if it says so.
        [[nodiscard]] bool lets( detail::Route route, std::uint8_t from, const Telegram &telegram,
                                 std::span<const std::byte> data ) noexcept;
        // Any thread: who provides `service` for `kind`; no name: no one.
        [[nodiscard]] Name provider_of( const Service &service,
                                        std::string_view kind ) const noexcept;
        // Any thread: the person asked for `service` and no one provides it.
        void no_provider( const Service &service, std::string_view kind );
        std::size_t mark_all( const Tag &tag, std::uint64_t flag, bool on );
        // Any thread: to each of `stations`, a bit each; how many it reached.
        std::size_t leave_with( unsigned stations, const Telegram &telegram,
                                std::span<const std::byte> data ) noexcept;
        void quit( detail::Lane &lane ) noexcept;
        // Any thread: the model at `station` has a list whose view is `view`.
        void has_list( Name view, std::uint8_t station ) noexcept;
        // The UI's thread: the model that `route` leads to; nullptr: none.
        [[nodiscard]] detail::Lane *taker_of( detail::Route route ) noexcept;

        // Storage first: the cache below is made over it.
        std::array<std::byte, telegraph_size::cache * 32> cache_entries_{};
        std::array<std::byte, ValueCache::index_bytes( telegraph_size::cache )> cache_index_{};
        std::array<std::byte, telegraph_size::cache_text> cache_text_{};
        ValueCache cache_;

        detail::Directory directory_;
        // By station, 1 to 15; 0 is the stage. The lanes are the UI's thread's
        // to look through; another model reaches one by its station alone.
        std::array<std::unique_ptr<detail::Lane>, most_models + 1> lanes_;
        std::array<detail::Station, most_models + 1> stations_;
        // The model that takes what no other does; 0: none.
        std::atomic<std::uint8_t> rest_{ 0 };
        std::uint32_t count_ = 0;

        // The app is off the screen or on it, for a model launched later.
        bool visible_ = true;

        // No frame drains: a model may read its own ring to the UI, with the lock.
        std::atomic<bool> ui_away_{ false };
        std::mutex away_mutex_;

        std::atomic<bool> ui_sleeping_{ false }; // until a model sends
        Wake ui_wake_;

        // The UI's dev tools: a tap, and a name table. Both null in a plain build.
        Tap tap_ = nullptr;
        void *tap_context_ = nullptr;
        NameTable *names_ = nullptr;
        std::uint32_t nobody_ = 0;      // the UI's
        std::uint16_t correlation_ = 0; // the UI's

        // What the stage sent to a name it takes itself: told at its next drain.
        struct Own final
        {
                Telegram telegram;
                std::vector<std::byte> data;
        };
        std::vector<Own> own_;

        std::mutex parcels_mutex_;
        std::vector<std::unique_ptr<detail::Parcel>> parcels_; // parcels_mutex_ held
        std::atomic<bool> stage_parcels_{ false };             // there may be one for the stage

        std::mutex traffic_mutex_;
        std::vector<Traffic> traffic_; // traffic_mutex_ held
        std::string missing_kind_;     // the same: no_provider's, until the stage says so
        std::atomic<const char *> missing_{ nullptr }; // and its service, a literal
        struct Provided final
        {
                ServiceKind what;
                std::uint8_t station = 0; // 0: the stage
        };
        std::vector<Provided> provided_; // the UI's thread's
        std::vector<Tag> tags_;          // every tag a model has had, for dump

        TelegraphUi ui_;
        // Last, so first to go: its threads leave answers at the stations.
        detail::Helpers workbench_{ "workbench", 4 };
};

/**
 * @brief A dispatcher with one model's line open: the UI's end and the
 * model's, for a test that runs both by hand, or a `Harness` that takes it.
 */
class TelegraphLine final
{
    public:
        TelegraphLine();
        TelegraphLine( const TelegraphLine & ) = delete;
        TelegraphLine &operator=( const TelegraphLine & ) = delete;
        TelegraphLine( TelegraphLine && ) = delete;
        TelegraphLine &operator=( TelegraphLine && ) = delete;
        ~TelegraphLine() = default;

        [[nodiscard]] Telegraph &model() noexcept { return model_; }
        [[nodiscard]] TelegraphUi &ui() noexcept { return dispatcher_.ui(); }
        [[nodiscard]] const TelegraphUi &ui() const noexcept { return dispatcher_.ui(); }

    private:
        template<typename M>
        friend class Harness;

        Dispatcher dispatcher_;
        detail::Lane &lane_;
        Telegraph model_;
};

// ---- the templates, now that the dispatcher is complete --------------------------------------

namespace detail
{

/// A parcel as its taker gets it.
[[nodiscard]] inline Received received_of( Parcel &parcel ) noexcept
{
    return { .telegram = Telegram::empty( Verb::do_, { parcel.name, 0 } ),
             .data = {},
             .from = parcel.from,
             .part = parcel.part,
             .parcel = &parcel };
}

} // namespace detail

template<typename T>
SendResult Telegraph::send( const ParcelKey<T> &key, std::type_identity_t<T> &&what )
{
    std::unique_ptr<detail::Parcel> parcel =
        std::make_unique<detail::ParcelOf<T>>( key.name(), std::move( what ) );
    parcel->from = station();
    parcel->part = lane_.part;
    const SendResult result = dispatcher_.post( parcel );
    if( parcel != nullptr ) {
        what = std::move( static_cast<detail::ParcelOf<T> &>( *parcel ).value );
    }
    return result;
}

template<typename T>
SendResult TelegraphUi::send( const ParcelKey<T> &key, std::type_identity_t<T> &&what )
{
    note( key );
    std::unique_ptr<detail::Parcel> parcel =
        std::make_unique<detail::ParcelOf<T>>( key.name(), std::move( what ) );
    const SendResult result = dispatcher_.post( parcel );
    if( parcel != nullptr ) {
        what = std::move( static_cast<detail::ParcelOf<T> &>( *parcel ).value );
    }
    return result;
}

template<typename M>
void Telegraph::start( M &model ) noexcept
{
    if constexpr( requires { model.start( *this ); } ) {
        model.start( *this );
    }
}

template<typename M>
void Telegraph::lifecycle( M &model ) noexcept
{
    const Signals signals = take_signals();
    if( signals.low_memory ) {
        if constexpr( requires { model.low_memory( *this ); } ) {
            model.low_memory( *this );
        }
    }
    const auto background = [&] {
        if constexpr( requires { model.background( *this ); } ) {
            model.background( *this );
        }
    };
    const auto foreground = [&] {
        if constexpr( requires { model.foreground( *this, signals.elapsed ); } ) {
            model.foreground( *this, signals.elapsed );
        }
    };
    // Both since the last turn: the one that ends where the app is now goes last.
    if( signals.background && signals.foreground ) {
        if( signals.visible ) {
            background();
            foreground();
        } else {
            foreground();
            background();
        }
    } else if( signals.background ) {
        background();
    } else if( signals.foreground ) {
        foreground();
    }
    if( signals.quit ) {
        if( signals.visible && !signals.background ) {
            background(); // quit saves
        }
        mark_quitting();
    }
}

template<typename M>
std::uint32_t Telegraph::deliver( M &model ) noexcept
{
    lifecycle( model );
    flush();
    // At most a queue's worth of each, so neither the UI nor another model
    // keeps this one from its timers.
    std::uint32_t handled = 0;
    detail::Station &station = here();
    const auto give = [&]( const Received &received ) {
        lane_.person = received.from == 0;
        model.receive( *this, received );
        lane_.person = false;
    };
    // Before each of the others, what came by the express line: at most 16.
    const auto express = [&] {
        for( int i = 0; i < 16; ++i ) {
            const auto received = station.front_express();
            if( !received ) {
                break;
            }
            give( *received );
            station.pop_express();
            ++handled;
        }
    };
    while( handled < lane_.settings.ring ) {
        express();
        const auto received = next_from_ui();
        if( !received ) {
            break;
        }
        if( !answer_view( *received ) ) {
            give( *received );
        }
        pop_from_ui();
        ++handled;
    }
    std::uint32_t from_models = 0;
    while( from_models < telegraph_size::inbox ) {
        express();
        const auto received = station.front();
        if( !received ) {
            break;
        }
        give( *received );
        station.pop();
        ++from_models;
    }
    // Late ones once the queue is empty; bounded as well.
    while( from_models < 2 * telegraph_size::inbox ) {
        const auto received = station.take_late( late_text_ );
        if( !received ) {
            break;
        }
        give( *received );
        ++from_models;
    }
    // Parcels last, at most as many as of one name may wait.
    std::uint32_t parcels = 0;
    while( parcels < Dispatcher::most_parcels ) {
        const std::unique_ptr<detail::Parcel> parcel = next_parcel();
        if( parcel == nullptr ) {
            break;
        }
        give( detail::received_of( *parcel ) );
        ++parcels;
    }
    return handled + from_models + parcels + tell_done();
}

namespace detail
{

template<typename Asker, typename Work, typename Told>
class TaskOf final : public Task
{
        static constexpr bool stoppable = std::is_invocable_v<Work &, const std::stop_token &>;
        static_assert( stoppable || std::is_invocable_v<Work &>,
                       "a job is called with a const std::stop_token &, or with nothing" );
        using Answer =
            typename std::conditional_t<stoppable,
                                        std::invoke_result<Work &, const std::stop_token &>,
                                        std::invoke_result<Work &>>::type;
        static_assert( !std::is_reference_v<Answer>,
                       "a job answers with a value, not a reference" );
        static_assert( Tellable<Told, Asker, Answer>::value,
                       "told is called with the model, its telegraph, and what the job answers" );
        static constexpr bool answers = !std::is_void_v<Answer>;
        struct Nothing
        {};

    public:
        TaskOf( Asker &asker, Work job, Told told ) noexcept
            : asker_( asker )
            , job_( std::move( job ) )
            , told_( std::move( told ) )
        {}

        void run( const std::stop_token &token ) noexcept override
        {
            // The job goes as it is done: what it holds is not kept until
            // the model has its answer.
            Work job = std::move( *job_ );
            job_.reset();
            if constexpr( answers && stoppable ) {
                answer_.emplace( job( token ) );
            } else if constexpr( answers ) {
                answer_.emplace( job() );
            } else if constexpr( stoppable ) {
                job( token );
            } else {
                job();
            }
        }

        void tell( Telegraph &telegraph ) noexcept override
        {
            if constexpr( answers ) {
                told_( asker_, telegraph, std::move( *answer_ ) );
            } else {
                told_( asker_, telegraph );
            }
        }

    private:
        Asker &asker_;
        std::optional<Work> job_;
        Told told_;
        std::optional<std::conditional_t<answers, Answer, Nothing>> answer_;
};

} // namespace detail

template<typename Asker, typename Work, typename Told, detail::WorkOption... How>
auto Telegraph::work( Asker &asker, Work job, Told told, How... how )
{
    std::shared_ptr<detail::Task> task = std::make_shared<detail::TaskOf<Asker, Work, Told>>(
        asker, std::move( job ), std::move( told ) );
    const auto set = [&]<typename H>( H option ) {
        if constexpr( std::same_as<H, InOrder> ) {
            task->order = option.id;
        } else {
            task->finishes = true;
        }
    };
    ( set( how ), ... );
    if constexpr( ( std::same_as<How, Finish> || ... ) ) {
        static_cast<void>( start_work( task ) );
    } else {
        detail::Helpers &helpers = start_work( task );
        return Job( std::move( task ), helpers );
    }
}

template<typename M>
void Telegraph::read_watched( M &model ) noexcept
{
    if constexpr( requires { model.readable( *this, 0 ); } ) {
        // Copied first: `readable` may watch or unwatch, which reorders the table.
        std::array<int, telegraph_size::watches> ready{};
        std::size_t count = 0;
        for( std::size_t i = 0; i < lane_.watched_count; ++i ) {
            if( lane_.watched_ready[i] ) {
                lane_.watched_ready[i] = false;
                ready[count++] = lane_.watched[i];
            }
        }
        for( std::size_t i = 0; i < count; ++i ) {
            model.readable( *this, ready[i] );
        }
    }
}

template<typename K>
    requires is_key<detail::key_type<K>> && detail::key_type<K>::takes_uid
SendResult TelegraphUi::view( const K &rows, RowSpan span ) noexcept
{
    if( dispatcher_.names_ != nullptr ) {
        note_list( rows.name(), rows.text() );
    }
    return send_view( rows.name(), span );
}

template<typename K>
void TelegraphUi::note( const K &key ) const noexcept
{
    if( dispatcher_.names_ != nullptr ) {
        note_name( key.name(), key.text() );
    }
}

template<typename H>
void TelegraphUi::hand( const Received &received, H &handler ) noexcept
{
    if( received.telegram.verb() == Verb::event ) {
        if constexpr( requires { handler.event( received ); } ) {
            handler.event( received );
        }
    } else if constexpr( requires { handler.asked( received ); } ) {
        handler.asked( received );
    }
}

template<typename H>
std::uint32_t TelegraphUi::drain( H &handler ) noexcept
{
    std::uint32_t taken = 0;
    if( is_away() ) {
        return 0;
    }
    for( const Dispatcher::Own &own : std::exchange( dispatcher_.own_, {} ) ) {
        hand( { .telegram = own.telegram, .data = own.data }, handler );
        ++taken;
    }
    for( const auto &lane : dispatcher_.lanes_ ) {
        if( lane != nullptr ) {
            taken += drain_from( *lane, handler );
        }
    }
    if constexpr( requires( const Received &received ) { handler.asked( received ); } ) {
        for( std::size_t i = 0; i < Dispatcher::most_parcels; ++i ) {
            const std::unique_ptr<detail::Parcel> parcel = dispatcher_.parcel_for( 0 );
            if( parcel == nullptr ) {
                break;
            }
            handler.asked( detail::received_of( *parcel ) );
            ++taken;
        }
    }
    return taken;
}

template<typename H>
std::uint32_t TelegraphUi::drain_from( detail::Lane &lane, H &handler ) noexcept
{
    std::uint32_t taken = 0;
    while( taken < lane.settings.ring ) {
        const auto received = lane.to_ui.front();
        if( !received ) {
            break;
        }
        if( dispatcher_.tap_ != nullptr ) {
            tapped( TapDirection::to_ui, received->telegram, received->data );
        }
        if( received->telegram.verb() == Verb::state ) {
            take_state( *received );
            if constexpr( requires { handler.state( *received ); } ) {
                handler.state( *received );
            }
        } else {
            hand( lane.asked( *received ), handler );
        }
        lane.to_ui.pop();
        ++taken;
    }
    if( taken != 0 ) {
        wake_model( lane, false, true ); // room, for a model waiting for it
    }
    return taken;
}

template<typename T>
std::optional<T> TelegraphUi::read( const std::optional<CachedValue> &got ) noexcept
{
    if( !got ) {
        return std::nullopt;
    }
    return value_of<T>( got->telegram, got->data );
}

} // namespace sq::messaging
