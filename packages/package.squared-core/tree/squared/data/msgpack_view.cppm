// A msgpack value read where its bytes are, with nothing copied and nothing
// allocated: for a message read once and let go of (nvim's redraws, a key
// typed in Code brings several). What is kept, or passed on, is a JsonValue
// (read_msgpack).
//
//   if( const auto whole = sq::data::view_msgpack( bytes ); whole.has_value() ) {
//       for( const sq::data::MsgpackView event : whole->value.array().value_or( {} ) ) { ... }
//   }
//
// The bytes stay where they are while a view of them is used.
export module sq.data:msgpack_view;

export import :json_value;
export import :src.json_error;
export import :src.json_parse_options;
import std;

export namespace sq::data
{

class MsgpackArray;

/** @brief One msgpack value in some bytes: 16 bytes, copied as they are. */
class MsgpackView final
{
    public:
        /** @brief Null. */
        MsgpackView() noexcept = default;

        /** @brief A whole number, signed or not (nvim's handles too); none for anything else. */
        [[nodiscard]] std::optional<std::int64_t> integer() const noexcept;
        [[nodiscard]] std::optional<bool> boolean() const noexcept;
        /** @brief A string's bytes, where they are. */
        [[nodiscard]] std::optional<std::string_view> text() const noexcept;
        [[nodiscard]] std::optional<MsgpackArray> array() const noexcept;
        [[nodiscard]] bool is_map() const noexcept;
        /** @brief A map's value under the string `key`; none when it has none, or is no map. */
        [[nodiscard]] std::optional<MsgpackView> find( std::string_view key ) const noexcept;
        /** @brief A copy to keep, as read_msgpack reads it. */
        [[nodiscard]] JsonValue value() const;

    private:
        friend class MsgpackArray;
        friend struct MsgpackViews;
        explicit MsgpackView( std::string_view bytes ) noexcept
            : bytes_( bytes )
        {}
        /// From the value's first byte, to the end of what holds it.
        std::string_view bytes_{ "\xC0", 1 };
};

/** @brief An array's values in order. `[i]` walks to it: loop over a long one. */
class MsgpackArray final
{
    public:
        class Iterator
        {
            public:
                using difference_type = std::ptrdiff_t;
                using value_type = MsgpackView;

                Iterator() noexcept = default;
                [[nodiscard]] MsgpackView operator*() const noexcept
                {
                    return MsgpackView( rest_ );
                }
                Iterator &operator++() noexcept;
                Iterator operator++( int ) noexcept
                {
                    Iterator was = *this;
                    ++*this;
                    return was;
                }
                [[nodiscard]] bool operator==( std::default_sentinel_t ) const noexcept
                {
                    return left_ == 0;
                }

            private:
                friend class MsgpackArray;
                Iterator( std::string_view rest, std::size_t left ) noexcept
                    : rest_( rest )
                    , left_( left )
                {}
                std::string_view rest_;
                std::size_t left_ = 0;
        };

        MsgpackArray() noexcept = default;
        [[nodiscard]] std::size_t size() const noexcept { return count_; }
        [[nodiscard]] bool empty() const noexcept { return count_ == 0; }
        [[nodiscard]] Iterator begin() const noexcept { return { values_, count_ }; }
        [[nodiscard]] std::default_sentinel_t end() const noexcept { return {}; }
        /** @brief Value `index`: null past the end. */
        [[nodiscard]] MsgpackView operator[]( std::size_t index ) const noexcept;

    private:
        friend class MsgpackView;
        MsgpackArray( std::string_view values, std::size_t count ) noexcept
            : values_( values )
            , count_( count )
        {}
        std::string_view values_;
        std::size_t count_ = 0;
};

/** @brief One value seen at the front of some bytes. */
struct MsgpackSeen
{
        MsgpackView value;
        /// How many bytes the value takes.
        std::size_t used{ 0 };
};

/**
 * @brief The first msgpack value in `bytes`, checked to its end (every part
 * whole and of a kind msgpack has), so what is read from the view is there.
 * @param options `maximum_bytes` and `maximum_depth`, as read_msgpack's; a
 *        map that repeats a key is not looked for (find() gives the first).
 * @return The value and the bytes it took; Truncated when `bytes` end inside it.
 */
[[nodiscard]] errors::Result<MsgpackSeen, JsonErrorCode>
view_msgpack( std::string_view bytes, const JsonParseOptions &options = {} ) noexcept;

} // namespace sq::data
