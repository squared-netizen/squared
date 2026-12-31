export module sq.messaging:src.directory;

export import :name;
export import :src.telegraph_config;
import std;

export namespace sq::messaging::detail
{

/**
 * @brief Who a name is for, in one word: the one model that takes it (its
 * station, 1 to 15; 0: none) and every model that hears it.
 */
struct Route final
{
        /// Bits 0 to 15: a hearer each, by station. Bits 16 to 19: the taker.
        /// Then what the dispatcher was told of the name (`Dispatcher::express`,
        /// `block`, `log`), and whether a screen or widget takes it.
        std::uint64_t word = 0;

        static constexpr std::uint64_t express = std::uint64_t{ 1 } << 20U;
        static constexpr std::uint64_t blocked = std::uint64_t{ 1 } << 21U;
        static constexpr std::uint64_t logged = std::uint64_t{ 1 } << 22U;
        static constexpr std::uint64_t stage = std::uint64_t{ 1 } << 23U;

        [[nodiscard]] constexpr bool is( std::uint64_t flag ) const noexcept
        {
            return ( word & flag ) != 0;
        }

        [[nodiscard]] constexpr std::uint8_t taker() const noexcept
        {
            return static_cast<std::uint8_t>( ( word >> 16U ) & 0xFU );
        }
        [[nodiscard]] constexpr std::uint16_t hearers() const noexcept
        {
            return static_cast<std::uint16_t>( word & 0xFFFFU );
        }
};

/**
 * @brief The dispatcher's table of names: a sender on any thread looks a
 * name up with no lock and no wait.
 *
 * Open addressing over a fixed table (`TELEGRAPH_ROUTES` entries of 16
 * bytes), made when the first model is launched. An entry never moves once
 * it is there, and what it says is one word, so a change is one store.
 * Those who change it take turns.
 */
class Directory final
{
    public:
        Directory() = default;
        Directory( const Directory & ) = delete;
        Directory &operator=( const Directory & ) = delete;
        Directory( Directory && ) = delete;
        Directory &operator=( Directory && ) = delete;
        ~Directory() = default;

        /** @brief Make the table: before any other thread reads it. */
        void make();

        /** @brief Who `name` is for; no one when it is not there. */
        [[nodiscard]] Route find( Name name ) const noexcept;

        /**
         * @brief `station` takes `name` from now on. False when another
         * already does, or the table is full.
         */
        [[nodiscard]] bool take( Name name, std::uint8_t station ) noexcept;

        /** @brief `station` takes `name` no longer; nothing when it did not. */
        void drop( Name name, std::uint8_t station ) noexcept;

        /** @brief The stage takes `name` (true: unless another does), or no longer. */
        [[nodiscard]] bool take_for_stage( Name name ) noexcept;
        void drop_for_stage( Name name ) noexcept;

        /** @brief One of `Route`'s flags on or off for `name`. False when the table is full. */
        [[nodiscard]] bool mark( Name name, std::uint64_t flag, bool on ) noexcept;

        /** @brief Every name there is, and who it is for: `f( Name, Route )`. For the tools. */
        template<typename F>
        void each( const F &f ) const
        {
            for( std::size_t i = 0; slots_ != nullptr && i < telegraph_size::routes; ++i ) {
                const std::uint64_t id = slots_[i].name.load( std::memory_order_acquire );
                if( id != 0 ) {
                    f( Name::from_id( id ),
                       Route{ slots_[i].route.load( std::memory_order_relaxed ) } );
                }
            }
        }

        /** @brief `station` hears `name` from now on. False when the table is full. */
        [[nodiscard]] bool hear( Name name, std::uint8_t station ) noexcept;

        /** @brief `station` is in no name any more: its model has ended. */
        void forget( std::uint8_t station ) noexcept;

        /** @brief How many names it has, and how many it may have. */
        [[nodiscard]] std::size_t size() const noexcept;
        [[nodiscard]] static std::size_t most() noexcept;

    private:
        struct Slot
        {
                std::atomic<std::uint64_t> name{ 0 };
                std::atomic<std::uint64_t> route{ 0 };
        };

        // The writers' lock is held. The entry, made if need be; nullptr: full.
        [[nodiscard]] Slot *slot_for( Name name ) noexcept;

        std::unique_ptr<Slot[]> slots_;
        std::mutex writers_;
        std::atomic<std::uint32_t> size_{ 0 };
};

} // namespace sq::messaging::detail
