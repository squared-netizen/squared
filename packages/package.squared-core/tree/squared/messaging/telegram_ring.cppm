export module sq.messaging:telegram_ring;

export import :parcel;
export import :telegram;
import std;

export namespace sq::messaging
{

/** @brief What `TelegramRing::push` did. */
enum class RingResult : std::uint8_t {
    /** In the ring; the consumer will see it. */
    sent,
    /** No room now, in the slots or the data ring; nothing was written. Try later. */
    full,
    /** The text or uid list is larger than a quarter of the data ring: it can never be sent. */
    too_large,
};

/** @brief A telegram at the front of a ring, with its text or uid list. */
struct Received
{
        Telegram telegram;
        /** The value's bytes, for `text` and `uids`, valid until `pop()`; otherwise empty. */
        std::span<const std::byte> data;
        /** Who sent it: 0 for the stage, or another model's station (see `Telegraph::answer`). */
        std::uint8_t from = 0;
        /** Which part of a `Composite` said it, or asked for it. */
        std::uint8_t part = 0;
        /** Another model's answer to a `do` of this one's. */
        bool answer = false;
        /** Sent to everyone with a tag (`to_all`): the tag's short form (`Tag::brief`); 0: it was not. */
        std::uint16_t tag = 0;
        /** A parcel, in place of a value: `unpack` opens it. */
        detail::Parcel *parcel = nullptr;

        /**
         * @brief It without its bytes, to keep: for an `answer` later, once
         * work is done or the person has chosen.
         */
        [[nodiscard]] Received to_answer() const noexcept
        {
            Received kept = *this;
            kept.data = {};
            kept.parcel = nullptr;
            return kept;
        }

        /** @brief Its text, of a `text` telegram (`data` as characters; good for as long). */
        [[nodiscard]] std::string_view as_text() const noexcept
        {
            return { reinterpret_cast<const char *>( data.data() ), data.size() };
        }
};

/** @brief What a parcel of `key` holds, moved out of it; nothing when `received` is none of `key`'s. */
template<typename T>
[[nodiscard]] std::optional<T> unpack( const Received &received, const ParcelKey<T> &key )
{
    detail::Parcel *parcel = received.parcel;
    if( parcel == nullptr || parcel->name != key.name() ||
        parcel->type != &detail::parcel_type<T> ) {
        return std::nullopt;
    }
    return std::optional<T>( std::move( static_cast<detail::ParcelOf<T> *>( parcel )->value ) );
}

/** @brief The value of `telegram`, as a key's type; nothing when it holds another. Text: a view of `data`. */
template<typename T>
[[nodiscard]] std::optional<T> value_of( const Telegram &t,
                                         std::span<const std::byte> data ) noexcept
{
    using Uids = std::span<const std::uint32_t>;
    static_assert( !std::is_same_v<T, Uids>, "a uid list is read from its bytes, 4 a uid" );
    static_assert( !std::is_same_v<T, void>, "a key with no value has nothing to read" );
    if constexpr( std::is_same_v<T, bool> ) {
        return t.type() == ValueType::boolean ? std::optional<T>( t.as_boolean() ) : std::nullopt;
    } else if constexpr( std::is_same_v<T, std::int64_t> ) {
        return t.type() == ValueType::integer ? std::optional<T>( t.as_integer() ) : std::nullopt;
    } else if constexpr( std::is_same_v<T, double> ) {
        return t.type() == ValueType::number ? std::optional<T>( t.as_number() ) : std::nullopt;
    } else if constexpr( std::is_same_v<T, std::string_view> ) {
        if( t.type() != ValueType::text ) {
            return std::nullopt;
        }
        return std::string_view( reinterpret_cast<const char *>( data.data() ), data.size() );
    } else {
        constexpr std::size_t n = std::tuple_size_v<T>; // std::array<float, 2..4>
        if( float_count( t.type() ) != n ) {
            return std::nullopt;
        }
        const std::array<float, 4> all = t.as_floats();
        T floats{};
        std::ranges::copy_n( all.begin(), n, floats.begin() );
        return floats;
    }
}

/** @brief What `received` says, as a key's type; nothing when it is another. */
template<typename T>
[[nodiscard]] std::optional<T> value_of( const Received &received ) noexcept
{
    return value_of<T>( received.telegram, received.data );
}

/** @brief How full a ring has been, for sizing it (the Console's `telegraph` command). */
struct RingStats
{
        std::uint32_t slots = 0;
        std::uint32_t data_bytes = 0;
        /** The most telegrams waiting at once, seen as each was pushed. */
        std::uint32_t highest_slots = 0;
        /** The most data bytes held at once, the skipped end of the ring included. */
        std::uint32_t highest_data = 0;
};

/**
 * @brief One direction of the Telegraph: telegrams from one thread to one
 * other, in order, with no lock and no allocation.
 *
 * Exactly one thread pushes and exactly one thread reads. A text or uid list
 * is copied into the ring's data ring by `push`, and the telegram that
 * arrives says where; it stays there until the telegram is popped. Over
 * storage its owner gives it, sized at init.
 *
 * Neither side ever waits: a full ring says so (`RingResult::full`), and an
 * empty one has no `front()`. Waking a consumer that sleeps is its owner's
 * business.
 */
class TelegramRing final
{
    public:
        /**
         * @brief A ring over `slots` (32 bytes a telegram) and `data` (text and
         * uid lists). Both sizes are powers of two: at least 2 telegrams, and
         * the data at least 16 bytes, or empty for a ring that carries no
         * text. Asserted; the storage needs no alignment.
         */
        TelegramRing( std::span<std::byte> slots, std::span<std::byte> data ) noexcept;

        TelegramRing( const TelegramRing & ) = delete;
        TelegramRing &operator=( const TelegramRing & ) = delete;
        TelegramRing( TelegramRing && ) = delete;
        TelegramRing &operator=( TelegramRing && ) = delete;
        ~TelegramRing() = default;

        // ---- the producer's thread ----

        /**
         * @brief Send `telegram`. A `text` or `uids` telegram takes its value
         * from `data` (its own `DataRef` is replaced by where the bytes went);
         * any other type takes no data. A uid list is 4 bytes a uid.
         */
        [[nodiscard]] RingResult push( const Telegram &telegram,
                                       std::span<const std::byte> data = {} ) noexcept;

        // ---- the consumer's thread ----

        /** @brief The oldest telegram not yet popped; nothing when the ring is empty. */
        [[nodiscard]] std::optional<Received> front() const noexcept;

        /** @brief Done with the front telegram and its data. The ring must not be empty. */
        void pop() noexcept;

        // ---- either thread ----

        /** @brief The ring's sizes and the highest fill so far. */
        [[nodiscard]] RingStats stats() const noexcept;

    private:
        [[nodiscard]] Telegram read_slot( std::uint32_t counter ) const noexcept;
        void write_slot( std::uint32_t counter, const Telegram &telegram ) noexcept;
        [[nodiscard]] std::uint32_t slot_capacity() const noexcept { return slot_mask_ + 1; }
        [[nodiscard]] std::uint32_t data_capacity() const noexcept
        {
            return data_.empty() ? 0 : data_mask_ + 1;
        }

        // Read-only after construction: shared by both threads.
        std::span<std::byte> slots_;
        std::span<std::byte> data_;
        std::uint32_t slot_mask_ = 0;
        std::uint32_t data_mask_ = 0;

        // Written by the producer. Free-running counters: an index is the
        // counter masked by the capacity, which divides 2^32, so wrapping is
        // harmless. Apart from the consumer's line, so the two threads do
        // not take one cache line from each other at every telegram.
        struct alignas( 64 ) Producer
        {
                std::atomic<std::uint32_t> head{ 0 };
                std::uint32_t data_head = 0;
                std::atomic<std::uint32_t> highest_slots{ 0 };
                std::atomic<std::uint32_t> highest_data{ 0 };
        };
        // Written by the consumer.
        struct alignas( 64 ) Consumer
        {
                std::atomic<std::uint32_t> tail{ 0 };
                std::atomic<std::uint32_t> data_tail{ 0 };
        };
        Producer producer_;
        Consumer consumer_;
};

static_assert( sizeof( TelegramRing ) == 192 );

} // namespace sq::messaging
