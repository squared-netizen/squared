module sq.data;

import std;

namespace sq::data
{

namespace
{

enum class Shape : std::uint8_t { bad, cut, null, boolean, integer, real, text, array, map, ext };

/// A value's head: what it is, where what it holds begins, and how much.
struct Head
{
        Shape shape = Shape::bad;
        std::size_t body = 0; ///< bytes of the head itself
        /// Bytes after the head (a string's, a number's), or values (an
        /// array's; a map's, keys and values both).
        std::uint64_t holds = 0;
};

[[nodiscard]] unsigned byte_at( std::string_view bytes, std::size_t at ) noexcept
{
    return static_cast<unsigned char>( bytes[at] );
}

[[nodiscard]] std::uint64_t big( std::string_view bytes, std::size_t at, std::size_t n ) noexcept
{
    std::uint64_t out = 0;
    for( std::size_t i = 0; i < n; ++i ) {
        out = ( out << 8U ) | byte_at( bytes, at + i );
    }
    return out;
}

[[nodiscard]] Head head_of( std::string_view bytes ) noexcept
{
    if( bytes.empty() ) {
        return { .shape = Shape::cut };
    }
    const unsigned head = byte_at( bytes, 0 );
    // A length of `n` bytes after the first.
    const auto sized = [&]( Shape shape, std::size_t n, std::uint64_t more = 0,
                            std::uint64_t times = 1 ) -> Head {
        if( bytes.size() < 1 + n ) {
            return { .shape = Shape::cut };
        }
        return { .shape = shape, .body = 1 + n, .holds = ( big( bytes, 1, n ) * times ) + more };
    };
    if( head <= 0x7FU || head >= 0xE0U ) {
        return { .shape = Shape::integer, .body = 1 };
    }
    if( ( head & 0xE0U ) == 0xA0U ) {
        return { .shape = Shape::text, .body = 1, .holds = head & 0x1FU };
    }
    if( ( head & 0xF0U ) == 0x90U ) {
        return { .shape = Shape::array, .body = 1, .holds = head & 0x0FU };
    }
    if( ( head & 0xF0U ) == 0x80U ) {
        return { .shape = Shape::map, .body = 1, .holds = std::uint64_t{ head & 0x0FU } * 2U };
    }
    switch( head ) {
        case 0xC0U:
            return { .shape = Shape::null, .body = 1 };
        case 0xC2U:
        case 0xC3U:
            return { .shape = Shape::boolean, .body = 1 };
        case 0xC4U: // bin 8, 16, 32: as a string's
        case 0xC5U:
        case 0xC6U:
            return sized( Shape::text, std::size_t{ 1 } << ( head - 0xC4U ) );
        case 0xC7U: // ext 8, 16, 32: the type's byte, then its own
        case 0xC8U:
        case 0xC9U:
            return sized( Shape::ext, std::size_t{ 1 } << ( head - 0xC7U ), 1 );
        case 0xCAU:
            return { .shape = Shape::real, .body = 1, .holds = 4 };
        case 0xCBU:
            return { .shape = Shape::real, .body = 1, .holds = 8 };
        case 0xCCU:
        case 0xCDU:
        case 0xCEU:
        case 0xCFU:
            return { .shape = Shape::integer, .body = 1, .holds = 1U << ( head - 0xCCU ) };
        case 0xD0U:
        case 0xD1U:
        case 0xD2U:
        case 0xD3U:
            return { .shape = Shape::integer, .body = 1, .holds = 1U << ( head - 0xD0U ) };
        case 0xD4U: // fixext 1, 2, 4, 8, 16
        case 0xD5U:
        case 0xD6U:
        case 0xD7U:
        case 0xD8U:
            return { .shape = Shape::ext, .body = 1, .holds = 1U + ( 1U << ( head - 0xD4U ) ) };
        case 0xD9U:
        case 0xDAU:
        case 0xDBU:
            return sized( Shape::text, std::size_t{ 1 } << ( head - 0xD9U ) );
        case 0xDCU:
        case 0xDDU:
            return sized( Shape::array, std::size_t{ 2 } << ( head - 0xDCU ) );
        case 0xDEU:
        case 0xDFU:
            return sized( Shape::map, std::size_t{ 2 } << ( head - 0xDEU ), 0, 2 );
        default: // 0xC1: never used
            return {};
    }
}

[[nodiscard]] bool holds_values( Shape shape ) noexcept
{
    return shape == Shape::array || shape == Shape::map;
}

/// Past one value of `bytes`, checked before (view_msgpack).
[[nodiscard]] std::string_view past( std::string_view bytes ) noexcept
{
    std::uint64_t values = 1;
    while( values > 0 ) {
        const Head head = head_of( bytes );
        bytes.remove_prefix( std::min<std::size_t>(
            bytes.size(),
            head.body +
                ( holds_values( head.shape ) ? 0 : static_cast<std::size_t>( head.holds ) ) ) );
        values += ( holds_values( head.shape ) ? head.holds : 0 ) - 1;
        if( bytes.empty() ) {
            break;
        }
    }
    return bytes;
}

/// Checks one value and what it holds, `at` moved past it; None when it is whole.
[[nodiscard]] JsonErrorCode check( std::string_view bytes, std::size_t &at, std::size_t depth,
                                   std::size_t most_depth ) noexcept
{
    if( depth > most_depth ) {
        return JsonErrorCode::NestingTooDeep;
    }
    const Head head = head_of( bytes.substr( at ) );
    if( head.shape == Shape::bad ) {
        return JsonErrorCode::Syntax;
    }
    // Each value held takes a byte at least: a count past the bytes is cut short.
    if( head.shape == Shape::cut || head.holds > bytes.size() - at - head.body ) {
        return JsonErrorCode::Truncated;
    }
    at += head.body;
    if( !holds_values( head.shape ) ) {
        at += static_cast<std::size_t>( head.holds );
        return JsonErrorCode::None;
    }
    for( std::uint64_t i = 0; i < head.holds; ++i ) {
        if( const JsonErrorCode wrong = check( bytes, at, depth + 1, most_depth );
            wrong != JsonErrorCode::None ) {
            return wrong;
        }
    }
    return JsonErrorCode::None;
}

} // namespace

/// Makes the views: only of bytes checked.
struct MsgpackViews
{
        [[nodiscard]] static MsgpackView of( std::string_view bytes ) noexcept
        {
            return MsgpackView( bytes );
        }
};

errors::Result<MsgpackSeen, JsonErrorCode> view_msgpack( std::string_view bytes,
                                                         const JsonParseOptions &options ) noexcept
{
    const std::string_view within = bytes.substr( 0, options.maximum_bytes );
    std::size_t at = 0;
    JsonErrorCode wrong = check( within, at, 0, options.maximum_depth );
    if( wrong == JsonErrorCode::Truncated && within.size() < bytes.size() ) {
        wrong = JsonErrorCode::InputTooLarge; // because of the limit, not because more are coming
    }
    if( wrong != JsonErrorCode::None ) {
        return std::unexpected(
            JsonError{ .code = wrong,
                       .at = static_cast<std::uint32_t>( std::min<std::size_t>(
                           at, std::numeric_limits<std::uint32_t>::max() ) ) } );
    }
    return MsgpackSeen{ .value = MsgpackViews::of( within.substr( 0, at ) ), .used = at };
}

std::optional<std::int64_t> MsgpackView::integer() const noexcept
{
    std::string_view bytes = bytes_;
    Head head = head_of( bytes );
    while( head.shape == Shape::ext ) {
        // A handle (nvim's Buffer, Window, Tabpage): an integer, msgpack
        // inside, after the type's byte.
        bytes = bytes.substr( head.body + 1, static_cast<std::size_t>( head.holds ) - 1 );
        head = head_of( bytes );
        if( head.body + head.holds != bytes.size() ) {
            return std::nullopt;
        }
    }
    if( head.shape != Shape::integer ) {
        return std::nullopt;
    }
    const unsigned first = byte_at( bytes, 0 );
    if( head.holds == 0 ) {
        return static_cast<std::int8_t>( first );
    }
    const auto n = static_cast<std::size_t>( head.holds );
    const std::uint64_t bits = big( bytes, 1, n );
    if( first <= 0xCFU ) { // unsigned
        return bits <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() )
                   ? std::optional( static_cast<std::int64_t>( bits ) )
                   : std::nullopt;
    }
    // Signed: its top bit carried up.
    const auto shift = static_cast<unsigned>( ( 8 - n ) * 8 );
    return static_cast<std::int64_t>( bits << shift ) >> shift;
}

std::optional<bool> MsgpackView::boolean() const noexcept
{
    return head_of( bytes_ ).shape == Shape::boolean
               ? std::optional( byte_at( bytes_, 0 ) == 0xC3U )
               : std::nullopt;
}

std::optional<std::string_view> MsgpackView::text() const noexcept
{
    const Head head = head_of( bytes_ );
    return head.shape == Shape::text
               ? std::optional( bytes_.substr( head.body, static_cast<std::size_t>( head.holds ) ) )
               : std::nullopt;
}

std::optional<MsgpackArray> MsgpackView::array() const noexcept
{
    const Head head = head_of( bytes_ );
    if( head.shape != Shape::array ) {
        return std::nullopt;
    }
    return MsgpackArray( bytes_.substr( head.body ), static_cast<std::size_t>( head.holds ) );
}

bool MsgpackView::is_map() const noexcept
{
    return head_of( bytes_ ).shape == Shape::map;
}

std::optional<MsgpackView> MsgpackView::find( std::string_view key ) const noexcept
{
    const Head head = head_of( bytes_ );
    if( head.shape != Shape::map ) {
        return std::nullopt;
    }
    std::string_view rest = bytes_.substr( head.body );
    for( std::uint64_t i = 0; i < head.holds; i += 2 ) {
        const bool here = MsgpackView( rest ).text() == key;
        rest = past( rest );
        if( here ) {
            return MsgpackView( rest );
        }
        rest = past( rest );
    }
    return std::nullopt;
}

JsonValue MsgpackView::value() const
{
    JsonParseOptions options;
    options.maximum_bytes = std::numeric_limits<std::size_t>::max();
    options.maximum_depth = std::numeric_limits<std::size_t>::max(); // checked when it was seen
    MsgpackReadResult read = read_msgpack( bytes_, options );
    return read.has_value() ? std::move( read->value ) : JsonValue();
}

MsgpackArray::Iterator &MsgpackArray::Iterator::operator++() noexcept
{
    rest_ = past( rest_ );
    --left_;
    return *this;
}

MsgpackView MsgpackArray::operator[]( std::size_t index ) const noexcept
{
    if( index >= count_ ) {
        return {};
    }
    std::string_view rest = values_;
    for( std::size_t i = 0; i < index; ++i ) {
        rest = past( rest );
    }
    return MsgpackView( rest );
}

} // namespace sq::data
