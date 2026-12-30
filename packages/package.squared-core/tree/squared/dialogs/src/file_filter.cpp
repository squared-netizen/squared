// The file widget's filters (file_filter.cppm says what they read).

module sq.dialogs;

import std;

namespace sq
{

namespace
{

using Clock = std::chrono::system_clock;

[[nodiscard]] std::string lower( std::string_view text )
{
    std::string out( text );
    for( char &c : out ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return out;
}

[[nodiscard]] std::filesystem::file_time_type file_time( Clock::time_point at )
{
    return std::chrono::time_point_cast<std::filesystem::file_time_type::duration>(
        std::chrono::file_clock::from_sys( at ) );
}

/// The start of the day `days` after `at`'s, in local time.
[[nodiscard]] Clock::time_point day_of( Clock::time_point at, int days )
{
    const std::time_t seconds = Clock::to_time_t( at );
    // The UI thread alone reads the time here: localtime's one buffer, copied at once.
    const std::tm *local = std::localtime( &seconds ); // NOLINT(concurrency-mt-unsafe)
    if( local == nullptr ) {
        return at;
    }
    std::tm day = *local;
    day.tm_hour = 0;
    day.tm_min = 0;
    day.tm_sec = 0;
    day.tm_mday += days;
    day.tm_isdst = -1; // the day's own: one with a clock change is not 24 hours
    return Clock::from_time_t( std::mktime( &day ) );
}

/// `2026-12-24` as noon of that day in local time; nothing when it is no day.
[[nodiscard]] std::optional<Clock::time_point> day_named( std::string_view text )
{
    if( text.size() != 10 || text[4] != '-' || text[7] != '-' ) {
        return std::nullopt;
    }
    const auto number = [text]( std::size_t at, std::size_t count ) {
        int value = 0;
        const char *const end = text.data() + at + count;
        const auto [stopped, error] = std::from_chars( text.data() + at, end, value );
        return error == std::errc() && stopped == end ? value : -1;
    };
    const std::chrono::year_month_day day{
        std::chrono::year( number( 0, 4 ) ),
        std::chrono::month( static_cast<unsigned>( std::max( number( 5, 2 ), 0 ) ) ),
        std::chrono::day( static_cast<unsigned>( std::max( number( 8, 2 ), 0 ) ) )
    };
    if( !day.ok() ) {
        return std::nullopt;
    }
    std::tm at{};
    at.tm_year = static_cast<int>( day.year() ) - 1900;
    at.tm_mon = static_cast<int>( static_cast<unsigned>( day.month() ) ) - 1;
    at.tm_mday = static_cast<int>( static_cast<unsigned>( day.day() ) );
    at.tm_hour = 12;
    at.tm_isdst = -1;
    return Clock::from_time_t( std::mktime( &at ) );
}

/// A whole number and what follows it (`10`, `k`); nothing when it starts with none.
[[nodiscard]] std::optional<std::pair<std::uint32_t, std::string>> amount( std::string_view text )
{
    std::uint32_t value = 0;
    const char *const end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars( text.data(), end, value );
    if( error != std::errc() ) {
        return std::nullopt;
    }
    return std::pair{ value, std::string( stopped, end ) };
}

/// `>`, `<` or neither (0), taken off `text`.
[[nodiscard]] char side( std::string_view &text )
{
    if( text.starts_with( '>' ) || text.starts_with( '<' ) ) {
        const char c = text.front();
        text.remove_prefix( 1 );
        return c;
    }
    return 0;
}

void read_size( FileFilter &filter, std::string_view text )
{
    const char which = side( text );
    const auto read = amount( text );
    std::uintmax_t unit = 0;
    if( read.has_value() ) {
        const std::string name = lower( read->second );
        unit = name.empty() || name == "b"   ? 1
               : name == "k" || name == "kb" ? 1024
               : name == "m" || name == "mb" ? 1024 * 1024
               : name == "g" || name == "gb" ? 1024 * 1024 * 1024
                                             : 0;
    }
    if( unit == 0 ) {
        filter.problem = "size: takes 10k, >1M or <1M";
        return;
    }
    const std::uintmax_t bytes = read->first * unit;
    if( which == '<' ) {
        filter.smaller = bytes;
    } else if( which == '>' ) {
        filter.larger = bytes;
    } else if( bytes > 0 ) {
        filter.larger = bytes - 1; // at least that
    }
}

void read_changed( FileFilter &filter, std::string_view text, Clock::time_point now )
{
    const char which = side( text );
    std::optional<Clock::time_point> day = day_named( text );
    if( lower( text ) == "today" ) {
        day = now;
    } else if( lower( text ) == "yesterday" ) {
        day = day_of( now, -1 );
    }
    if( day.has_value() ) {
        if( which != '<' ) {
            filter.since = file_time( day_of( *day, which == '>' ? 1 : 0 ) );
        }
        if( which != '>' ) {
            filter.before = file_time( day_of( *day, which == '<' ? 0 : 1 ) );
        }
        return;
    }
    const auto read = amount( text );
    std::chrono::hours unit{ 0 };
    if( read.has_value() ) {
        const std::string name = lower( read->second );
        unit = std::chrono::hours( name == "h"   ? 1
                                   : name == "d" ? 24
                                   : name == "w" ? 24 * 7
                                   : name == "m" ? 24 * 30
                                   : name == "y" ? 24 * 365
                                                 : 0 );
    }
    if( unit == std::chrono::hours{ 0 } ) {
        filter.problem = "changed: takes today, 7d, >30d or a day (2026-12-24)";
        return;
    }
    const std::filesystem::file_time_type then = file_time( now - ( unit * read->first ) );
    ( which == '>' ? filter.before : filter.since ) = then;
}

void read_extensions( FileFilter &filter, std::string_view text )
{
    for( const auto part : std::views::split( text, ',' ) ) {
        const std::string_view name( part );
        if( !name.empty() && name != "." ) {
            filter.extensions.push_back( ( name.starts_with( '.' ) ? "" : "." ) + lower( name ) );
        }
    }
    if( filter.extensions.empty() ) {
        filter.problem = "ext: takes an ending: ext:cpp,hpp";
    }
}

/// Reads `word` as a filter; false when it is none, and stays in the line.
[[nodiscard]] bool read_filter( FileFilter &filter, std::string_view word, Clock::time_point now )
{
    const std::size_t colon = word.find( ':' );
    if( colon == std::string_view::npos ) {
        return false;
    }
    const std::string_view name = word.substr( 0, colon );
    const std::string_view value = word.substr( colon + 1 );
    if( name == "ext" ) {
        read_extensions( filter, value );
    } else if( name == "size" ) {
        read_size( filter, value );
    } else if( name == "changed" ) {
        read_changed( filter, value, now );
    } else if( name == "type" ) {
        const std::string type = lower( value );
        if( type == "folder" || type == "file" ) {
            filter.folders = type == "folder";
        } else {
            filter.problem = "type: takes file or folder";
        }
    } else {
        return false;
    }
    return true;
}

} // namespace

bool FileFilter::empty() const noexcept
{
    return extensions.empty() && !folders.has_value() && !larger.has_value() &&
           !smaller.has_value() && !since.has_value() && !before.has_value() && problem.empty();
}

bool FileFilter::matches( const std::filesystem::directory_entry &entry ) const
{
    if( !problem.empty() ) {
        return false;
    }
    std::error_code error;
    const bool about_files = !extensions.empty() || larger.has_value() || smaller.has_value();
    if( folders.has_value() || about_files ) {
        const bool folder = entry.is_directory( error );
        if( folder != folders.value_or( folder ) || ( folder && about_files ) ) {
            return false;
        }
    }
    if( !extensions.empty() ) {
        const std::string name = lower( entry.path().filename().string() );
        if( std::ranges::none_of( extensions, [&name]( const std::string &ending ) {
                return name.size() > ending.size() && name.ends_with( ending );
            } ) ) {
            return false;
        }
    }
    if( larger.has_value() || smaller.has_value() ) {
        const std::uintmax_t size = entry.file_size( error );
        if( error || ( larger.has_value() && size <= *larger ) ||
            ( smaller.has_value() && size >= *smaller ) ) {
            return false;
        }
    }
    if( since.has_value() || before.has_value() ) {
        const std::filesystem::file_time_type changed = entry.last_write_time( error );
        if( error || ( since.has_value() && changed < *since ) ||
            ( before.has_value() && changed >= *before ) ) {
            return false;
        }
    }
    return true;
}

std::pair<FileFilter, std::string> file_filter( std::string_view line, Clock::time_point now )
{
    FileFilter filter;
    std::string rest;
    std::size_t at = 0;
    while( at < line.size() ) {
        // A word, to the next space outside quotes, and the spaces before it.
        std::size_t start = line.find_first_not_of( " \t\n", at );
        if( start == std::string_view::npos ) {
            start = line.size();
        }
        std::size_t end = start;
        char quote = 0;
        bool quoted = false;
        for( ; end < line.size(); ++end ) {
            const char c = line[end];
            if( quote != 0 ) {
                quote = c == quote ? '\0' : quote;
            } else if( c == '\'' || c == '"' ) {
                quote = c;
                quoted = true;
            } else if( c == ' ' || c == '\t' || c == '\n' ) {
                break;
            }
        }
        if( quoted || !read_filter( filter, line.substr( start, end - start ), now ) ) {
            rest += line.substr( at, end - at );
        }
        at = end;
    }
    return { std::move( filter ), std::move( rest ) };
}

} // namespace sq
