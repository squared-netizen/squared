module sq.code;

import sq.files;
import std;

namespace sq::code
{

namespace
{

/// The line that starts at `from` in `text`: up to its '\n' (or the end), no '\r'.
[[nodiscard]] std::string_view line_at( std::string_view text, std::size_t from ) noexcept
{
    if( from >= text.size() ) {
        return {};
    }
    const std::size_t end = text.find( '\n', from );
    std::string_view line = text.substr( from, end == std::string_view::npos ? end : end - from );
    if( !line.empty() && line.back() == '\r' ) {
        line.remove_suffix( 1 );
    }
    return line;
}

/// Where the line after the one starting at `from` starts; past the end when none.
[[nodiscard]] std::size_t next_start( std::string_view text, std::size_t from ) noexcept
{
    const std::size_t end = text.find( '\n', from );
    return end == std::string_view::npos ? text.size() + 1 : end + 1;
}

} // namespace

MappedText::MappedText()
    : starts_( std::make_unique<std::size_t[]>( 1 ) )
{
    marks_.store( 1, std::memory_order_release );
    indexed_.store( true, std::memory_order_release );
}

MappedText::MappedText( files::MappedFile file )
    : file_( std::move( file ) )
{
    const std::span<const std::byte> bytes = file_.bytes();
    text_ = { reinterpret_cast<const char *>( bytes.data() ), bytes.size() };
    find_lines();
}

void MappedText::find_lines()
{
    // A file of n bytes has n + 1 lines at most: one mark each 64 of them.
    const std::size_t most = ( text_.size() / lines_per_mark ) + 2;
    // Not cleared: the pages are the system's only as the marks reach them.
    starts_ = std::make_unique_for_overwrite<std::size_t[]>( most );
    starts_[0] = 0;
    marks_.store( 1, std::memory_order_release );
    if( text_.empty() ) {
        indexed_.store( true, std::memory_order_release );
        return;
    }
    indexer_ = std::jthread( [this]( const std::stop_token &stop ) { index( stop ); } );
}

MappedText::MappedText( files::MappedFile file, const KnownLines &known )
{
    const std::size_t want = known.lines == 0 ? 0 : ( ( known.lines - 1 ) / lines_per_mark ) + 1;
    const bool fits = known.lines > 0 && known.marks.size() == want && known.marks.front() == 0 &&
                      known.marks.back() <= file.bytes().size();
    file_ = std::move( file );
    const std::span<const std::byte> bytes = file_.bytes();
    text_ = { reinterpret_cast<const char *>( bytes.data() ), bytes.size() };
    if( !fits ) {
        find_lines(); // not the file's: found as any file's lines are
        return;
    }
    starts_ = std::make_unique_for_overwrite<std::size_t[]>( known.marks.size() );
    std::ranges::copy( known.marks, starts_.get() );
    marks_.store( known.marks.size(), std::memory_order_release );
    longest_.store( known.longest, std::memory_order_relaxed );
    lines_.store( known.lines, std::memory_order_release );
    indexed_.store( true, std::memory_order_release );
}

MappedText::~MappedText() = default;

void MappedText::index( const std::stop_token &stop ) noexcept
{
    // Lines are told in batches: often enough that a view shows the top
    // straight away, seldom enough that the atomics cost nothing.
    constexpr std::size_t batch = 4096;
    std::size_t line = 0;
    std::size_t start = 0;
    std::size_t longest = 0;
    std::size_t marks = 1;
    std::size_t told = 0;
    while( true ) {
        const std::size_t end = text_.find( '\n', start );
        if( end == std::string_view::npos ) {
            longest = std::max( longest, text_.size() - start );
            break;
        }
        longest = std::max( longest, end - start );
        ++line;
        start = end + 1;
        if( line % lines_per_mark == 0 ) {
            starts_[marks++] = start;
        }
        if( line - told >= batch ) {
            // The marks first, then the count that lets them be read.
            marks_.store( marks, std::memory_order_release );
            longest_.store( longest, std::memory_order_relaxed );
            lines_.store( line, std::memory_order_release );
            told = line;
            if( stop.stop_requested() ) {
                return;
            }
        }
    }
    // The last line: after the last '\n' (empty when the file ends with one).
    marks_.store( marks, std::memory_order_release );
    longest_.store( longest, std::memory_order_relaxed );
    lines_.store( line + 1, std::memory_order_release );
    indexed_.store( true, std::memory_order_release );
    indexed_.notify_all();
}

std::size_t MappedText::line_count() const noexcept
{
    return lines_.load( std::memory_order_acquire );
}

std::string_view MappedText::line( std::size_t index ) const noexcept
{
    if( index >= line_count() ) {
        return {};
    }
    // From the cached line when it is before this one and nearer than a
    // mark; else from the mark.
    const std::size_t mark = index / lines_per_mark;
    std::size_t at = mark * lines_per_mark;
    std::size_t start = starts_[mark];
    if( cached_line_ <= index && cached_line_ > at ) {
        at = cached_line_;
        start = cached_start_;
    }
    while( at < index ) {
        start = next_start( text_, start );
        ++at;
    }
    cached_line_ = at;
    cached_start_ = start;
    return line_at( text_, start );
}

std::uint64_t MappedText::version() const noexcept
{
    return ( static_cast<std::uint64_t>( line_count() ) * 2U ) + ( indexed() ? 1U : 0U );
}

bool MappedText::indexed() const noexcept
{
    return indexed_.load( std::memory_order_acquire );
}

std::size_t MappedText::longest() const noexcept
{
    return longest_.load( std::memory_order_relaxed );
}

void MappedText::wait() const noexcept
{
    indexed_.wait( false, std::memory_order_acquire );
}

} // namespace sq::code
