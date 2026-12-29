export module sq.memory:arena_text;

export import :arena;
import std;

export namespace sq
{

/**
 * @brief Text made a piece at a time in an arena, the way `std::string`'s
 * `+=` makes it: for a message built from parts and then sent, with no heap
 * block and no regrowth. Most often in the turn's scratch:
 *
 * @code
 * sq::ArenaText out( sq::scratch() );
 * out += "#date\n";
 * out.format( "{}\t{}\n", date, turn );
 * put_text( telegraph, keys::info, out ); // a std::string_view of it
 * @endcode
 *
 * While nothing else is pushed into the arena between two pieces, each lands
 * right after the last and nothing is copied. When something was, the text
 * so far moves to the arena's top and goes on there (one copy). It lasts as
 * long as what the arena holds: in the scratch, until the turn ends.
 */
class ArenaText final
{
    public:
        explicit ArenaText( Arena &arena ) noexcept
            : arena_( &arena )
        {}

        ArenaText &operator+=( std::string_view piece ) noexcept
        {
            joined( arena_->copy( piece ) );
            return *this;
        }
        ArenaText &operator+=( char c ) noexcept { return *this += std::string_view( &c, 1 ); }

        /** @brief What `std::format` would make of `args`, added at the end. */
        template<typename... Args>
        ArenaText &format( std::format_string<const Args &...> how, const Args &...args ) noexcept
        {
            joined( arena_->format( how, args... ) );
            return *this;
        }

        [[nodiscard]] std::string_view view() const noexcept { return { data_, size_ }; }
        // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions): passed where a view is taken
        operator std::string_view() const noexcept { return view(); }
        [[nodiscard]] std::size_t size() const noexcept { return size_; }
        [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    private:
        void joined( std::string_view piece ) noexcept
        {
            if( piece.empty() ) {
                return;
            }
            if( size_ == 0 ) {
                data_ = piece.data();
                size_ = piece.size();
                return;
            }
            if( data_ + size_ == piece.data() ) {
                size_ += piece.size();
                return;
            }
            // Something came between: the text and the piece together, at the top.
            const std::span<char> whole = arena_->push<char>( size_ + piece.size() );
            std::ranges::copy( view(), whole.begin() );
            std::ranges::copy( piece, whole.begin() + static_cast<std::ptrdiff_t>( size_ ) );
            data_ = whole.data();
            size_ = whole.size();
        }

        Arena *arena_;
        const char *data_ = nullptr;
        std::size_t size_ = 0;
};

} // namespace sq
