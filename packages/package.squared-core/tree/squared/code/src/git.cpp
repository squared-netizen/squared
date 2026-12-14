module sq.code;

import std;

namespace sq::code
{

namespace
{

/** The next `separator`-ended piece of `text` from `at` (to the end when none), `at` moved past it. */
[[nodiscard]] std::string_view next_piece( std::string_view text, std::size_t &at, char separator )
{
    if( at >= text.size() ) {
        at = text.size() + 1;
        return {};
    }
    const std::size_t end = std::min( text.find( separator, at ), text.size() );
    const std::string_view piece = text.substr( at, end - at );
    at = end + 1;
    return piece;
}

/** `record` without its first `fields` space-separated fields: the path that follows them. */
[[nodiscard]] std::string_view after_fields( std::string_view record, int fields )
{
    std::size_t at = 0;
    for( int i = 0; i < fields; ++i ) {
        at = record.find( ' ', at );
        if( at == std::string_view::npos ) {
            return {};
        }
        ++at;
    }
    return record.substr( at );
}

[[nodiscard]] std::uint32_t number_of( std::string_view text )
{
    std::uint32_t n = 0;
    static_cast<void>( std::from_chars( text.data(), text.data() + text.size(), n ) );
    return n;
}

void read_branch( std::string_view line, GitStatus &status )
{
    const auto value = [&line]( std::string_view key ) -> std::optional<std::string_view> {
        if( !line.starts_with( key ) ) {
            return std::nullopt;
        }
        return line.substr( key.size() );
    };
    if( const auto oid = value( "# branch.oid " ) ) {
        status.commit = *oid == "(initial)" ? std::string() : std::string( *oid );
    } else if( const auto head = value( "# branch.head " ) ) {
        status.branch = *head == "(detached)" ? std::string() : std::string( *head );
    } else if( const auto upstream = value( "# branch.upstream " ) ) {
        status.upstream = std::string( *upstream );
    } else if( const auto ab = value( "# branch.ab " ) ) { // +A -B
        const std::size_t space = ab->find( ' ' );
        if( space != std::string_view::npos && ab->starts_with( '+' ) &&
            ab->substr( space + 1 ).starts_with( '-' ) ) {
            status.ahead = number_of( ab->substr( 1, space - 1 ) );
            status.behind = number_of( ab->substr( space + 2 ) );
        }
    }
}

} // namespace

GitStatus read_git_status( std::string_view output )
{
    GitStatus status;
    std::size_t at = 0;
    while( at <= output.size() ) {
        const std::string_view record = next_piece( output, at, '\0' );
        if( record.empty() ) {
            continue;
        }
        const char kind = record.front();
        const auto letters = [&record]( GitChange &change ) {
            change.staged = record[2];
            change.unstaged = record[3];
        };
        if( kind == '#' ) {
            read_branch( record, status );
        } else if( ( kind == '1' || kind == '2' || kind == 'u' ) && record.size() > 4 ) {
            // 1 XY sub mH mI mW hH hI path; 2 ... X<score> path, then from;
            // u XY sub m1 m2 m3 mW h1 h2 h3 path.
            GitChange change;
            letters( change );
            const int fields = kind == '1' ? 8 : kind == '2' ? 9 : 10;
            change.path = std::string( after_fields( record, fields ) );
            if( kind == '2' ) {
                change.kind = GitChangeKind::renamed;
                change.from = std::string( next_piece( output, at, '\0' ) );
            } else if( kind == 'u' ) {
                change.kind = GitChangeKind::unmerged;
            }
            if( !change.path.empty() ) {
                status.changes.push_back( std::move( change ) );
            }
        } else if( ( kind == '?' || kind == '!' ) && record.size() > 2 ) {
            status.changes.push_back(
                { .path = std::string( record.substr( 2 ) ),
                  .from = {},
                  .staged = kind,
                  .unstaged = kind,
                  .kind = kind == '?' ? GitChangeKind::untracked : GitChangeKind::ignored } );
        }
    }
    return status;
}

std::vector<GitCommit> read_git_log( std::string_view output )
{
    std::vector<GitCommit> commits;
    std::size_t at = 0;
    while( at <= output.size() ) {
        std::string_view record = next_piece( output, at, '\x1e' );
        while( !record.empty() && ( record.front() == '\n' || record.front() == '\r' ) ) {
            record.remove_prefix( 1 ); // git puts a line end between records
        }
        if( record.empty() ) {
            continue;
        }
        std::size_t field = 0;
        GitCommit commit;
        commit.hash = std::string( next_piece( record, field, '\x1f' ) );
        commit.short_hash = std::string( next_piece( record, field, '\x1f' ) );
        commit.author = std::string( next_piece( record, field, '\x1f' ) );
        const std::string_view time = next_piece( record, field, '\x1f' );
        static_cast<void>( std::from_chars( time.data(), time.data() + time.size(), commit.time ) );
        commit.subject = std::string( next_piece( record, field, '\x1f' ) );
        if( !commit.hash.empty() ) {
            commits.push_back( std::move( commit ) );
        }
    }
    return commits;
}

} // namespace sq::code
