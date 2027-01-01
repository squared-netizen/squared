export module sq.messaging:tag;

export import :name;
import std;

export namespace sq::messaging
{

/**
 * @brief A word for what a model is, beside the names it goes by: `tools`,
 * `caches`. A model or a part says its own, and anyone may send to all that
 * have one, or look them up, knowing none of them:
 *
 *     inline constexpr sq::messaging::Tag caches{ "caches" };
 *     static constexpr auto tags = sq::messaging::tags_of( caches );
 *     t.to_all( caches, memory_short );
 */
struct Tag
{
        std::uint64_t id = 0;
        const char *text = "";

        /** @brief A literal: a name as an address has (`tools`, `editor.code`), checked as it compiles. */
        template<std::size_t Length>
        explicit consteval Tag( const char ( &word )[Length] ) noexcept
            : id( name_hash( std::string_view( word, Length - 1 ), tag_seed ) )
            , text( word )
        {
            if( !valid_name( std::string_view( word, Length - 1 ) ) ) {
                detail::not_a_valid_name();
            }
        }

        /** @brief A tag read at run time, the Console's: `word` is not kept. */
        [[nodiscard]] static constexpr Tag of( std::string_view word ) noexcept
        {
            return Tag( name_hash( word, tag_seed ) );
        }

        /** @brief What travels with a telegram sent to all with the tag: never 0. */
        [[nodiscard]] constexpr std::uint16_t brief() const noexcept
        {
            const auto folded = static_cast<std::uint16_t>( id ^ ( id >> 16U ) ^ ( id >> 32U ) );
            return folded == 0 ? std::uint16_t{ 1 } : folded;
        }

        friend constexpr bool operator==( const Tag &a, const Tag &b ) noexcept
        {
            return a.id == b.id;
        }

    private:
        // Tags and names are looked up in one table: no tag is a name.
        static constexpr std::uint64_t tag_seed = 0x9E3779B97F4A7C15ULL;
        explicit constexpr Tag( std::uint64_t hash ) noexcept
            : id( hash )
        {}
};

/** @brief A model's tags, for its `tags`. */
template<typename... T>
    requires( std::same_as<T, Tag> && ... )
[[nodiscard]] consteval std::array<Tag, sizeof...( T )> tags_of( const T &...tags ) noexcept
{
    return { tags... };
}

} // namespace sq::messaging
