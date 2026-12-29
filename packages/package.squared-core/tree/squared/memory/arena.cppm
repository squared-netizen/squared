export module sq.memory:arena;

import std;

export namespace sq
{

/**
 * @brief What an Arena may hold: what nothing has to be done to when it goes,
 * since an arena frees everything at once and runs no destructor. Numbers,
 * plain structs, `std::string_view`s and spans into the same arena; not a
 * `std::string`, a `std::vector` or a `std::unique_ptr`, which would leak.
 */
template<typename T>
concept ArenaValue = std::is_trivially_destructible_v<T>;

/**
 * @brief Memory for things that go together, handed out by moving a pointer
 * on and taken back all at once: a frame's, a model turn's, a level's
 * (docs/plans/frame-memory.md).
 *
 * It reserves address space once (64 MiB unless made with more or less) and
 * makes pages real as it grows into them, 64 KiB at a time, so what is never
 * reached costs no memory, and nothing it hands out ever moves. `reset`
 * takes everything back and keeps the pages for the next use; `trim` gives
 * the pages back to the system. What it hands out starts as zero, as a
 * squared struct's fields do.
 *
 * Its zero is a value: an Arena made with nothing reserves on its first use.
 * One thread uses an Arena at a time. Most code needs none of its own:
 * `sq::scratch()` is the one squared gives the UI thread for a frame and the
 * model's thread for a turn.
 *
 * @code
 * sq::Arena &arena = sq::scratch();
 * std::span<float> widths = arena.push<float>( columns );   // zeros
 * std::string_view title = arena.format( "{} of {}", page, pages );
 * @endcode
 */
class Arena final
{
    public:
        /// What an arena reserves when not told: address space, not memory.
        static constexpr std::size_t default_reserve = std::size_t{ 64 } << 20U;
        /// How much is made real at a time, and what `trim` keeps.
        static constexpr std::size_t step = std::size_t{ 64 } << 10U;

        /** @brief Reserves `default_reserve` on its first use. */
        constexpr Arena() noexcept = default;
        /** @brief Reserves `reserve` bytes (rounded up to a step) on its first use. */
        explicit constexpr Arena( std::size_t reserve ) noexcept
            : reserve_( reserve )
        {}
        ~Arena();
        Arena( const Arena & ) = delete;
        Arena &operator=( const Arena & ) = delete;
        Arena( Arena && ) = delete;
        Arena &operator=( Arena && ) = delete;

        /**
         * @brief `count` new `T`s, value-initialised (zero for plain data),
         * aligned for `T`. Empty for a count of 0.
         */
        template<ArenaValue T>
        [[nodiscard]] std::span<T> push( std::size_t count ) noexcept
        {
            if( count == 0 ) {
                return {};
            }
            T *at = static_cast<T *>( bump( count_bytes<T>( count ), alignof( T ) ) );
            std::uninitialized_value_construct_n( at, count );
            return { at, count };
        }

        /** @brief One new `T`, made from `args` (`T{}`: zero for plain data). */
        template<ArenaValue T, typename... Args>
        [[nodiscard]] T &make( Args &&...args ) noexcept
        {
            void *at = bump( sizeof( T ), alignof( T ) );
            return *std::construct_at( static_cast<T *>( at ), std::forward<Args>( args )... );
        }

        /** @brief `text`'s bytes, copied in: a view as long-lived as the arena's use. */
        [[nodiscard]] std::string_view copy( std::string_view text ) noexcept;

        /**
         * @brief The text `std::format` would make, made in the arena: a view
         * as long-lived as the arena's use, and no `std::string`.
         */
        template<typename... Args>
        [[nodiscard]] std::string_view format( std::format_string<const Args &...> how,
                                               const Args &...args ) noexcept
        {
            // Into the room already real; when it does not fit, made real
            // and formatted again (a long text, or fresh pages).
            const std::size_t room = committed_ - used_;
            char *at = reinterpret_cast<char *>( base_ ) + used_;
            const std::size_t size = static_cast<std::size_t>(
                std::format_to_n( at, static_cast<std::ptrdiff_t>( room ), how, args... ).size );
            if( size == 0 ) {
                return {};
            }
            if( size > room ) {
                at = static_cast<char *>( bump( size, 1 ) );
                static_cast<void>( std::format_to( at, how, args... ) );
            } else {
                used_ += size;
                peak_ = std::max( peak_, used_ );
            }
            return { at, size };
        }

        /**
         * @brief `span` with `more` new `T`s (zero) after it: in place when it
         * is the newest thing pushed, else a copy, the old one left as it
         * was. For a list that grows as it is made.
         */
        template<ArenaValue T>
        [[nodiscard]] std::span<T> grow( std::span<T> span, std::size_t more ) noexcept
        {
            if( more == 0 ) {
                return span;
            }
            if( span.empty() ) {
                return push<T>( more );
            }
            auto *end = reinterpret_cast<std::byte *>( span.data() + span.size() );
            if( end == base_ + used_ ) {
                static_cast<void>( bump( count_bytes<T>( more ), 1 ) );
                std::uninitialized_value_construct_n( span.data() + span.size(), more );
                return { span.data(), span.size() + more };
            }
            std::span<T> longer = push<T>( span.size() + more );
            std::copy( span.begin(), span.end(), longer.begin() );
            return longer;
        }

        /**
         * @brief Everything pushed after this point, taken back when it ends:
         * for work inside a frame that would otherwise keep what it made to
         * the frame's end. Return nothing made inside one: it is gone.
         *
         * @code
         * {
         *     const sq::Arena::Scope working = arena.scope();
         *     std::span<float> sizes = arena.push<float>( rows );
         *     ...
         * } // sizes is gone
         * @endcode
         */
        class [[nodiscard]] Scope final
        {
            public:
                explicit Scope( Arena &arena ) noexcept
                    : arena_( arena )
                    , mark_( arena.used_ )
                {}
                ~Scope() { arena_.rewind( mark_ ); }
                Scope( const Scope & ) = delete;
                Scope &operator=( const Scope & ) = delete;
                Scope( Scope && ) = delete;
                Scope &operator=( Scope && ) = delete;

            private:
                Arena &arena_;
                std::size_t mark_;
        };
        [[nodiscard]] Scope scope() noexcept { return Scope{ *this }; }

        /** @brief Take back everything: the pages are kept for the next use. */
        void reset() noexcept
        {
            used_ = 0;
            peak_ = 0;
        }

        /**
         * @brief Give back to the system the pages past what is in use (at
         * least one step is kept): on low memory, or when the app goes to the
         * background. They read as zero when made real again.
         */
        void trim() noexcept;

        /** @brief Give back everything, the reserve too: as an Arena just made. */
        void release() noexcept;

        /** @brief Bytes handed out since the last reset (alignment included). */
        [[nodiscard]] std::size_t used() const noexcept { return used_; }
        /** @brief The most `used()` has been since the last reset. */
        [[nodiscard]] std::size_t peak() const noexcept { return std::max( peak_, used_ ); }
        /** @brief Bytes made real: what the arena costs in memory now. */
        [[nodiscard]] std::size_t committed() const noexcept { return committed_; }
        /** @brief Address space reserved (0 until the first use). */
        [[nodiscard]] std::size_t reserved() const noexcept
        {
            return base_ != nullptr ? reserve_ : 0;
        }

    private:
        template<typename T>
        [[nodiscard]] static constexpr std::size_t count_bytes( std::size_t count ) noexcept
        {
            constexpr std::size_t most = std::numeric_limits<std::size_t>::max() / sizeof( T );
            return count <= most ? count * sizeof( T ) : std::numeric_limits<std::size_t>::max();
        }

        /** @brief `bytes` at the next `align`ed place: never null (out of room ends the process). */
        [[nodiscard]] void *bump( std::size_t bytes, std::size_t align ) noexcept
        {
            // The common case inline: room already real.
            const std::size_t start = ( used_ + align - 1 ) & ~( align - 1 );
            if( start >= used_ && bytes <= committed_ - std::min( start, committed_ ) &&
                base_ != nullptr ) {
                used_ = start + bytes;
                peak_ = std::max( peak_, used_ );
                return base_ + start;
            }
            return grow_into( bytes, align );
        }
        [[nodiscard]] void *grow_into( std::size_t bytes, std::size_t align ) noexcept;
        void rewind( std::size_t mark ) noexcept
        {
            peak_ = std::max( peak_, used_ );
            used_ = mark;
        }

        std::byte *base_ = nullptr;
        std::size_t used_ = 0;
        std::size_t peak_ = 0;
        std::size_t committed_ = 0;
        /// Asked for (0: the default) until the first use; then what was reserved.
        std::size_t reserve_ = 0;
};

} // namespace sq
