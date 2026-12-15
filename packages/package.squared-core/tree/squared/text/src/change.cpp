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
    std::uint64_t done = 0;
    std::uint64_t grows = 0;
    for( const TextChange &c : changes ) {
        if( c.begin < done || c.end < c.begin ) {
            return std::unexpected(
                ChangeError{ ChangeErrorCode::Overlapping, 0, narrow( c.begin ) } );
        }
        if( c.end > text.size() ) {
            return std::unexpected(
                ChangeError{ ChangeErrorCode::OutOfRange, 0, narrow( c.begin ) } );
        }
        done = c.end;
        grows += c.text.size();
    }
    std::string made;
    made.reserve( text.size() + grows );
    done = 0;
    for( const TextChange &c : changes ) {
        made.append( text.substr( done, c.begin - done ) );
        made += c.text;
        done = c.end;
    }
    made.append( text.substr( done ) );
    return made;
}

} // namespace sq::text
