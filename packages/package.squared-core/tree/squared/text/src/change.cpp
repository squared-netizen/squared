// sq.text's changes (change.cppm says what each call gives).

module sq.text;

import std;

namespace sq::text
{

namespace
{

[[nodiscard]] std::uint32_t narrow( std::uint64_t n ) noexcept
{
    return static_cast<std::uint32_t>(
        std::min<std::uint64_t>( n, std::numeric_limits<std::uint32_t>::max() ) );
}

/// Each non-empty match of `pattern` in `subject` (at `base` in the whole text), as changes.
PatternResult<void> plan_in( std::string_view subject, std::uint64_t base, const Pattern &pattern,
                             const Replacement &with, const PatternLimits &limits,
                             std::vector<TextChange> &out )
{
    for( std::size_t at = 0; at <= subject.size(); ) {
        auto m = pattern.find( subject, at, limits );
        if( !m.has_value() ) {
            return std::unexpected( m.error() );
        }
        if( !m->has_value() ) {
            break;
        }
        const PatternMatch &found = **m;
        if( found.end == found.begin ) {
            at = found.end +
                 ( found.end < subject.size() ? decode_utf8( subject, found.end ).second : 1 );
            continue;
        }
        TextChange change{ .begin = base + found.begin, .end = base + found.end, .text = {} };
        if( auto made = with.expand( subject, found, change.text ); !made.has_value() ) {
            return std::unexpected( made.error() );
        }
        out.push_back( std::move( change ) );
        at = found.end;
    }
    return {};
}

/// `changes` in order, not overlapping, inside `size` bytes: or the error that says which is not.
ChangeResult<void> check_changes( std::uint64_t size, std::span<const TextChange> changes )
{
    std::uint64_t done = 0;
    for( const TextChange &c : changes ) {
        if( c.begin < done || c.end < c.begin ) {
            return std::unexpected(
                ChangeError{ ChangeErrorCode::Overlapping, 0, narrow( c.begin ) } );
        }
        if( c.end > size ) {
            return std::unexpected(
                ChangeError{ ChangeErrorCode::OutOfRange, 0, narrow( c.begin ) } );
        }
        done = c.end;
    }
    return {};
}

/// `text` with `changes` (checked) made.
std::string made_with( std::string_view text, std::span<const TextChange> changes )
{
    std::uint64_t grows = 0;
    for( const TextChange &c : changes ) {
        grows += c.text.size();
    }
    std::string made;
    made.reserve( text.size() + grows );
    std::uint64_t done = 0;
    for( const TextChange &c : changes ) {
        made.append( text.substr( done, c.begin - done ) );
        made += c.text;
        done = c.end;
    }
    made.append( text.substr( done ) );
    return made;
}

} // namespace

TextStamp stamp_of( std::string_view text ) noexcept
{
    std::uint64_t hash = 14695981039346656037ULL;
    for( const char c : text ) {
        hash = ( hash ^ static_cast<unsigned char>( c ) ) * 1099511628211ULL;
    }
    return { .size = text.size(), .hash = hash };
}

PatternResult<std::vector<TextChange>> plan_changes( std::string_view text, const Pattern &pattern,
                                                     const Replacement &with, PlanOptions options )
{
    std::vector<TextChange> changes;
    if( options.whole ) {
        if( auto done = plan_in( text, 0, pattern, with, options.limits, changes );
            !done.has_value() ) {
            return std::unexpected( done.error() );
        }
        return changes;
    }
    for( std::size_t from = 0; from <= text.size(); ) {
        const std::size_t nl = text.find( '\n', from );
        const std::size_t to = nl == std::string_view::npos ? text.size() : nl;
        if( auto done = plan_in( text.substr( from, to - from ), from, pattern, with,
                                 options.limits, changes );
            !done.has_value() ) {
            return std::unexpected( done.error() );
        }
        if( nl == std::string_view::npos ) {
            break;
        }
        from = nl + 1;
    }
    return changes;
}

ChangeResult<std::string> apply_changes( std::string_view text, const TextStamp &planned_for,
                                         std::span<const TextChange> changes )
{
    if( stamp_of( text ) != planned_for ) {
        return std::unexpected( ChangeError{ ChangeErrorCode::Changed, 0, 0 } );
    }
    if( auto checked = check_changes( text.size(), changes ); !checked.has_value() ) {
        return std::unexpected( checked.error() );
    }
    return made_with( text, changes );
}

ChangeResult<std::vector<TextChange>> compose_changes( std::string_view text,
                                                       std::span<const TextChange> earlier,
                                                       std::span<const TextChange> later )
{
    if( auto checked = check_changes( text.size(), earlier ); !checked.has_value() ) {
        return std::unexpected( checked.error() );
    }
    // The text between: where `later` was planned. Each earlier change's
    // place there, and how much the text before it grew (or shrank).
    const std::string between = made_with( text, earlier );
    if( auto checked = check_changes( between.size(), later ); !checked.has_value() ) {
        return std::unexpected( checked.error() );
    }
    struct Span
    {
            std::uint64_t begin = 0; ///< in `between`
            std::uint64_t end = 0;
            std::int64_t grew = 0; ///< how much an earlier change grew the text
            const TextChange *later = nullptr;
    };
    std::vector<Span> spans;
    spans.reserve( earlier.size() + later.size() );
    std::int64_t shift = 0;
    for( const TextChange &c : earlier ) {
        const auto begin =
            static_cast<std::uint64_t>( static_cast<std::int64_t>( c.begin ) + shift );
        const std::int64_t grew = static_cast<std::int64_t>( c.text.size() ) -
                                  static_cast<std::int64_t>( c.end - c.begin );
        spans.push_back( { .begin = begin, .end = begin + c.text.size(), .grew = grew } );
        shift += grew;
    }
    for( const TextChange &c : later ) {
        spans.push_back( { .begin = c.begin, .end = c.end, .later = &c } );
    }
    // In order through `between`; an earlier change before a later one at the same place.
    std::ranges::stable_sort( spans,
                              []( const Span &a, const Span &b ) { return a.begin < b.begin; } );

    std::vector<TextChange> composed;
    std::int64_t before = 0; // the shift of every earlier change ended before the cluster
    for( std::size_t i = 0; i < spans.size(); ) {
        // A cluster: spans that overlap or meet, so each change in it keeps
        // to its place in `text`.
        const std::uint64_t begin = spans[i].begin;
        std::uint64_t end = spans[i].end;
        std::int64_t grew = 0;
        std::size_t j = i;
        for( ; j < spans.size() && ( j == i || spans[j].begin <= end ); ++j ) {
            end = std::max( end, spans[j].end );
            grew += spans[j].later == nullptr ? spans[j].grew : 0;
        }
        TextChange change{
            .begin = static_cast<std::uint64_t>( static_cast<std::int64_t>( begin ) - before ),
            .end = static_cast<std::uint64_t>( static_cast<std::int64_t>( end ) - before - grew ),
            .text = {}
        };
        // What the cluster's place in `between` becomes, later changes made in it.
        std::uint64_t at = begin;
        for( std::size_t k = i; k < j; ++k ) {
            if( const TextChange *l = spans[k].later ) {
                change.text.append( between, at, l->begin - at );
                change.text += l->text;
                at = l->end;
            }
        }
        change.text.append( between, at, end - at );
        if( change.end != change.begin || !change.text.empty() ) {
            composed.push_back( std::move( change ) );
        }
        before += grew;
        i = j;
    }
    return composed;
}

} // namespace sq::text
