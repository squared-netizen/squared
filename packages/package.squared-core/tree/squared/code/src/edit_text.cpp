module;

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

module sq.code;

import sq.files;
import sq.gui;
import std;

namespace sq::code
{

using gui::TextPosition;

EditText::EditText()
    : file_( std::make_unique<MappedText>() )
{
    settle();
}

EditText::EditText( std::unique_ptr<MappedText> file )
    : file_( file != nullptr ? std::move( file ) : std::make_unique<MappedText>() )
{
    if( file_->indexed() ) {
        settle();
    }
}

void EditText::settle() noexcept
{
    segments_ = { { .typed = false, .start = 0, .count = file_->line_count() } };
    ends_ = { file_->line_count() };
    settled_ = true;
}

bool EditText::ready() const noexcept
{
    return settled_ || file_->indexed();
}

std::size_t EditText::line_count() const noexcept
{
    return settled_ ? ends_.back() : file_->line_count();
}

std::uint64_t EditText::version() const noexcept
{
    return file_->version() + ( changes_ * 2U );
}

std::size_t EditText::unchanged_lines( std::uint64_t since ) const noexcept
{
    // Once ready the file's part stays; each edit adds 2.
    const std::uint64_t base = file_->version();
    if( !ready() || since < base || ( since - base ) % 2U != 0 ) {
        return 0;
    }
    const std::uint64_t then = ( since - base ) / 2U;
    if( then > changes_ || changes_ - then > recent_edits ) {
        return 0;
    }
    std::size_t same = line_count();
    for( std::uint64_t n = then; n < changes_; ++n ) {
        same = std::min( same, recent_[static_cast<std::size_t>( n % recent_edits )] );
    }
    return same;
}

std::pair<std::size_t, std::size_t> EditText::find( std::size_t index ) const noexcept
{
    const auto at = std::upper_bound( ends_.begin(), ends_.end(), index );
    const auto segment = static_cast<std::size_t>( at - ends_.begin() );
    const std::size_t begins = segment == 0 ? 0 : ends_[segment - 1];
    return { segment, index - begins };
}

std::string_view EditText::line( std::size_t index ) const noexcept
{
    if( !settled_ ) {
        return file_->line( index );
    }
    if( index >= line_count() ) {
        return {};
    }
    const auto [segment, offset] = find( index );
    const Segment &s = segments_[segment];
    return s.typed ? std::string_view( typed_[s.start + offset] ) : file_->line( s.start + offset );
}

void EditText::sum( std::size_t from ) noexcept
{
    ends_.resize( segments_.size() );
    std::size_t total = from == 0 ? 0 : ends_[from - 1];
    for( std::size_t i = from; i < segments_.size(); ++i ) {
        total += segments_[i].count;
        ends_[i] = total;
    }
}

void EditText::replace( std::size_t first, std::size_t count, std::vector<std::string> lines )
{
    // One typed line for another (a key typed, nvim's line sent back): in
    // place, so typing in a line keeps one copy of it, not one a key.
    if( count == 1 && lines.size() == 1 && first < line_count() ) {
        const auto [segment, offset] = find( first );
        if( const Segment &s = segments_[segment]; s.typed ) {
            typed_[s.start + offset] = std::move( lines.front() );
            changed( first );
            return;
        }
    }
    // The segments cut at `first` and at `first + count`; those between go,
    // the typed lines go in between.
    const auto cut = [this]( std::size_t at ) -> std::size_t {
        if( at >= line_count() ) {
            return segments_.size();
        }
        const auto [segment, offset] = find( at );
        if( offset == 0 ) {
            return segment;
        }
        Segment &s = segments_[segment];
        const Segment rest{ .typed = s.typed,
                            .start = s.start + offset,
                            .count = s.count - offset };
        s.count = offset;
        segments_.insert( segments_.begin() + static_cast<std::ptrdiff_t>( segment ) + 1, rest );
        sum( segment );
        return segment + 1;
    };
    const std::size_t from = cut( first );
    const std::size_t to = cut( first + count );
    segments_.erase( segments_.begin() + static_cast<std::ptrdiff_t>( from ),
                     segments_.begin() + static_cast<std::ptrdiff_t>( to ) );
    if( !lines.empty() ) {
        const Segment added{ .typed = true, .start = typed_.size(), .count = lines.size() };
        for( std::string &l : lines ) {
            typed_.push_back( std::move( l ) );
        }
        // Typed straight after typed lines: one segment, so typing line by
        // line does not grow the run.
        if( from > 0 && segments_[from - 1].typed &&
            segments_[from - 1].start + segments_[from - 1].count == added.start ) {
            segments_[from - 1].count += added.count;
        } else {
            segments_.insert( segments_.begin() + static_cast<std::ptrdiff_t>( from ), added );
        }
    }
    if( segments_.empty() ) {
        typed_.emplace_back();
        segments_.push_back( { .typed = true, .start = typed_.size() - 1, .count = 1 } );
    }
    sum( from == 0 ? 0 : from - 1 );
    changed( first );
}

void EditText::replace_lines( std::size_t first, std::size_t count, std::vector<std::string> lines )
{
    if( !ready() ) {
        return;
    }
    if( !settled_ ) {
        settle();
    }
    const std::size_t total = line_count();
    first = std::min( first, total );
    count = std::min( count, total - first );
    // The lines that are as they were, at either end, are left as they are:
    // a reload nvim sends whole, or a line rewritten to itself, changes only
    // what changed (nothing kept twice, and the text not marked modified).
    std::size_t same_front = 0;
    while( same_front < count && same_front < lines.size() &&
           line( first + same_front ) == lines[same_front] ) {
        ++same_front;
    }
    std::size_t same_back = 0;
    while( same_back < count - same_front && same_back < lines.size() - same_front &&
           line( first + count - 1 - same_back ) == lines[lines.size() - 1 - same_back] ) {
        ++same_back;
    }
    if( same_front == count && same_front == lines.size() ) {
        return; // every line as it was
    }
    lines.erase( lines.end() - static_cast<std::ptrdiff_t>( same_back ), lines.end() );
    lines.erase( lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>( same_front ) );
    first += same_front;
    count -= same_front + same_back;
    // As an edit is told: the range as it was, and the text that took its
    // place, line breaks and all.
    const auto end_of = [this]( std::size_t l ) { return TextPosition{ l, line( l ).size() }; };
    std::string joined;
    for( std::size_t i = 0; i < lines.size(); ++i ) {
        joined += ( i > 0 ? "\n" : "" ) + lines[i];
    }
    TextPosition from{ first, 0 };
    TextPosition to = from;
    std::string text;
    if( count == 0 ) {
        // Lines put in: before `first`, or after the last.
        if( first < total ) {
            text = joined + "\n";
        } else {
            from = to = end_of( total - 1 );
            text = "\n" + joined;
        }
    } else if( !lines.empty() ) {
        to = end_of( first + count - 1 );
        text = joined;
    } else if( first + count < total ) {
        to = { first + count, 0 }; // lines taken out, their breaks with them
    } else if( first > 0 ) {
        from = end_of( first - 1 );
        to = end_of( total - 1 );
    } else {
        to = end_of( total - 1 ); // all of it: one empty line left
    }
    replace( first, count, std::move( lines ) );
    ++outside_;
    told( from, to, text );
}

std::size_t EditText::add_mark( TextPosition at, bool after )
{
    marks_.push_back( { clamp( at ), after } );
    return marks_.size() - 1;
}

void EditText::told( TextPosition from, TextPosition to, std::string_view text )
{
    if( !marks_.empty() ) {
        const TextPosition end = after( from, text ); // where the new text ends
        for( Mark &m : marks_ ) {
            if( m.at < from || ( m.at == from && from == to && !m.after ) ) {
                continue; // before it, or a start the text goes after
            }
            if( m.at < to ) {
                m.at = from; // its text taken out
            } else if( m.at.line == to.line ) {
                m.at = { end.line, end.column + ( m.at.column - to.column ) };
            } else {
                m.at.line = m.at.line + end.line - to.line;
            }
        }
    }
    if( edited_ ) {
        edited_( from, to, text );
    }
}

TextPosition EditText::clamp( TextPosition at ) const noexcept
{
    at.line = std::min( at.line, line_count() - 1 );
    const std::string_view text = line( at.line );
    at.column = std::min( at.column, text.size() );
    while( at.column > 0 && at.column < text.size() &&
           ( static_cast<unsigned char>( text[at.column] ) & 0xC0U ) == 0x80U ) {
        --at.column;
    }
    return at;
}

TextPosition EditText::after( TextPosition at, std::string_view text ) const noexcept
{
    const std::size_t breaks = static_cast<std::size_t>( std::ranges::count( text, '\n' ) );
    if( breaks == 0 ) {
        return { at.line, at.column + text.size() };
    }
    return { at.line + breaks, text.size() - text.rfind( '\n' ) - 1 };
}

std::string *EditText::typed_line( std::size_t index ) noexcept
{
    const auto [segment, offset] = find( index );
    const Segment &s = segments_[segment];
    return s.typed ? &typed_[s.start + offset] : nullptr;
}

TextPosition EditText::put( TextPosition at, std::string_view text )
{
    if( text.find( '\n' ) == std::string_view::npos ) {
        // A key typed in a line typed in before: put in where the line is.
        if( std::string *typed = typed_line( at.line ); typed != nullptr ) {
            typed->insert( at.column, text );
            changed( at.line );
            told( at, at, text );
            return after( at, text );
        }
    }
    const std::string_view here = line( at.line );
    const std::string head( here.substr( 0, at.column ) );
    const std::string tail( here.substr( at.column ) );
    std::vector<std::string> lines;
    std::size_t start = 0;
    while( true ) {
        const std::size_t end = text.find( '\n', start );
        lines.emplace_back(
            text.substr( start, end == std::string_view::npos ? end : end - start ) );
        if( end == std::string_view::npos ) {
            break;
        }
        start = end + 1;
    }
    lines.front().insert( 0, head );
    lines.back() += tail;
    replace( at.line, 1, std::move( lines ) );
    told( at, at, text );
    return after( at, text );
}

void EditText::take( TextPosition from, TextPosition to )
{
    if( from.line == to.line ) {
        if( std::string *typed = typed_line( from.line ); typed != nullptr ) {
            typed->erase( from.column, to.column - from.column );
            changed( from.line );
            told( from, to, {} );
            return;
        }
    }
    std::string joined( line( from.line ).substr( 0, from.column ) );
    joined += line( to.line ).substr( to.column );
    std::vector<std::string> lines;
    lines.push_back( std::move( joined ) );
    replace( from.line, to.line - from.line + 1, std::move( lines ) );
    told( from, to, {} );
}

std::optional<TextPosition> EditText::replace_all( std::span<const TextEdit> edits )
{
    if( edits.empty() || !ready() ) {
        return std::nullopt;
    }
    std::vector<TextEdit> sorted( edits.begin(), edits.end() );
    for( TextEdit &edit : sorted ) {
        edit.from = clamp( edit.from );
        edit.to = clamp( edit.to );
        if( edit.to < edit.from ) {
            std::swap( edit.from, edit.to );
        }
    }
    std::ranges::stable_sort(
        sorted, []( const TextEdit &a, const TextEdit &b ) { return a.from < b.from; } );
    for( std::size_t i = 1; i < sorted.size(); ++i ) {
        if( sorted[i].from < sorted[i - 1].to ) {
            return std::nullopt;
        }
    }
    // The span they cover, rebuilt with each edit in it: one replace.
    const TextPosition low = sorted.front().from;
    const TextPosition high = sorted.back().to;
    const std::string old = range( low, high );
    std::vector<std::size_t> starts{ 0 };
    for( std::size_t i = 0; i < old.size(); ++i ) {
        if( old[i] == '\n' ) {
            starts.push_back( i + 1 );
        }
    }
    const auto offset = [&]( TextPosition at ) {
        const std::size_t row = at.line - low.line;
        return starts[row] + ( row == 0 ? at.column - low.column : at.column );
    };
    std::string made;
    std::size_t done = 0;
    for( const TextEdit &edit : sorted ) {
        const std::size_t at = offset( edit.from );
        made.append( old, done, at - done );
        made += edit.text;
        done = offset( edit.to );
    }
    made.append( old, done );
    if( made == old ) {
        return high;
    }
    return replace_range( low, high, made );
}

std::string EditText::range( TextPosition from, TextPosition to ) const
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( from.line == to.line ) {
        return std::string( line( from.line ).substr( from.column, to.column - from.column ) );
    }
    std::string out( line( from.line ).substr( from.column ) );
    for( std::size_t i = from.line + 1; i < to.line; ++i ) {
        out += '\n';
        out += line( i );
    }
    out += '\n';
    out += line( to.line ).substr( 0, to.column );
    return out;
}

TextPosition EditText::insert( TextPosition at, std::string_view text )
{
    at = clamp( at );
    if( !ready() || text.empty() ) {
        return at;
    }
    if( !settled_ ) {
        settle();
    }
    const TextPosition end = put( at, text );
    // Typed on from where the last insert (or typing over) ended, on its
    // line: one step, a word (and the space before it) at a time.
    Edit *last = last_open();
    const bool one_line = text.find( '\n' ) == std::string_view::npos;
    const bool new_word = ( text.front() == ' ' || text.front() == '\t' ) && last != nullptr &&
                          !last->inserted.empty() && last->inserted.back() != ' ' &&
                          last->inserted.back() != '\t';
    if( last != nullptr && !last->inserted.empty() && one_line && !new_word &&
        last->inserted.find( '\n' ) == std::string::npos &&
        after( last->at, last->inserted ) == at ) {
        last->inserted.append( text );
    } else {
        keep( { .at = at, .removed = {}, .inserted = std::string( text ), .id = ++next_id_ } );
    }
    redo_.clear();
    return end;
}

void EditText::erase( TextPosition from, TextPosition to )
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( !ready() || from == to ) {
        return;
    }
    if( !settled_ ) {
        settle();
    }
    std::string removed = range( from, to );
    take( from, to );
    // Erased on back from where the last erase began, on its line (Backspace
    // held, or pressed again): one step.
    Edit *last = last_open();
    if( last != nullptr && last->inserted.empty() && from.line == to.line && last->at == to &&
        last->removed.find( '\n' ) == std::string::npos ) {
        last->removed.insert( 0, removed );
        last->at = from;
    } else {
        keep( { .at = from, .removed = std::move( removed ), .inserted = {}, .id = ++next_id_ } );
    }
    redo_.clear();
}

TextPosition EditText::replace_range( TextPosition from, TextPosition to, std::string_view text )
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( from == to ) {
        return insert( from, text );
    }
    if( text.empty() ) {
        erase( from, to );
        return from;
    }
    if( !ready() ) {
        return from;
    }
    if( !settled_ ) {
        settle();
    }
    std::string removed = range( from, to );
    take( from, to );
    const TextPosition end = put( from, text );
    keep( { .at = from,
            .removed = std::move( removed ),
            .inserted = std::string( text ),
            .id = ++next_id_ } );
    redo_.clear();
    return end;
}

EditText::Edit *EditText::last_open() noexcept
{
    if( undo_.empty() || !redo_.empty() || undo_.back().id == saved_ ) {
        return nullptr;
    }
    return &undo_.back();
}

void EditText::keep( Edit edit )
{
    // Past this many steps the oldest is let go of: what it changed stays,
    // it can no longer be undone.
    constexpr std::size_t most_steps = 4096;
    if( undo_.size() >= most_steps ) {
        floor_ = undo_.front().id;
        undo_.erase( undo_.begin() );
    }
    undo_.push_back( std::move( edit ) );
}

std::optional<TextPosition> EditText::undo()
{
    if( undo_.empty() ) {
        return std::nullopt;
    }
    Edit edit = std::move( undo_.back() );
    undo_.pop_back();
    if( !edit.inserted.empty() ) {
        take( edit.at, after( edit.at, edit.inserted ) );
    }
    TextPosition caret = edit.at;
    if( !edit.removed.empty() ) {
        caret = put( edit.at, edit.removed );
    }
    redo_.push_back( std::move( edit ) );
    return caret;
}

std::optional<TextPosition> EditText::redo()
{
    if( redo_.empty() ) {
        return std::nullopt;
    }
    Edit edit = std::move( redo_.back() );
    redo_.pop_back();
    if( !edit.removed.empty() ) {
        take( edit.at, after( edit.at, edit.removed ) );
    }
    TextPosition caret = edit.at;
    if( !edit.inserted.empty() ) {
        caret = put( edit.at, edit.inserted );
    }
    undo_.push_back( std::move( edit ) );
    return caret;
}

namespace
{

/** @brief A file descriptor, closed on every path out of the scope. */
struct Descriptor
{
        int fd = -1;
        explicit Descriptor( int value ) noexcept
            : fd( value )
        {}
        Descriptor( const Descriptor & ) = delete;
        Descriptor &operator=( const Descriptor & ) = delete;
        Descriptor( Descriptor && ) = delete;
        Descriptor &operator=( Descriptor && ) = delete;
        ~Descriptor()
        {
            if( fd >= 0 ) {
                static_cast<void>( ::close( fd ) );
            }
        }
};

/** @brief All of `bytes` written to `fd` (a short write or EINTR goes on). */
[[nodiscard]] bool write_all( int fd, std::string_view bytes ) noexcept
{
    while( !bytes.empty() ) {
        const ::ssize_t wrote = ::write( fd, bytes.data(), bytes.size() );
        if( wrote < 0 ) {
            if( errno == EINTR ) {
                continue;
            }
            return false;
        }
        bytes.remove_prefix( static_cast<std::size_t>( wrote ) );
    }
    return true;
}

/** @brief What a failed system call says, for `why`. */
[[nodiscard]] std::string said( const std::string &what )
{
    return what + ": " + std::strerror( errno );
}

} // namespace

bool EditText::save( const std::string &path, std::string &why )
{
    // The ending the file had: its first line's.
    const std::string_view raw = file_->raw();
    const std::size_t first_end = raw.find( '\n' );
    const bool crlf =
        first_end != std::string_view::npos && first_end > 0 && raw[first_end - 1] == '\r';
    const std::string_view ending = crlf ? "\r\n" : "\n";

    // A symbolic link stays one: its target is what is written. A new file
    // is made as it is named.
    std::error_code error;
    std::string target = path;
    if( std::filesystem::is_symlink( path, error ) ) {
        const std::filesystem::path real = std::filesystem::canonical( path, error );
        if( error ) {
            why = path + ": its link leads nowhere (" + error.message() + ")";
            return false;
        }
        target = real.string();
    }
    // The file's permissions kept (a script stays executable); a new file's
    // are the umask's.
    struct stat was{};
    const bool existed = ::stat( target.c_str(), &was ) == 0;
    const ::mode_t mode = existed ? ( was.st_mode & 07777U ) : 0666U;

    // Written beside it, flushed to the disk, then renamed over it: the file
    // is the old one or the new one whatever happens, never half of each.
    // The rename leaves the mapping this text reads from as it was.
    const std::string beside = target + ".sqsave";
    const Descriptor out( ::open( beside.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, mode ) );
    if( out.fd < 0 ) {
        why = said( beside + " cannot be written" );
        return false;
    }
    const auto fail = [&]( const std::string &what ) {
        why = said( what );
        static_cast<void>( ::unlink( beside.c_str() ) );
        return false;
    };
    // The open's mode passed the umask; the file's own bits are wanted.
    if( existed && ::fchmod( out.fd, mode ) != 0 ) {
        return fail( beside + ": its permissions cannot be set" );
    }
    // Where the lines start as they are written: the file is read from
    // afterwards without a thread finding them again.
    MappedText::KnownLines known;
    known.marks.reserve( ( line_count() / MappedText::lines_per_mark ) + 1 );
    {
        // In blocks: one write per line would be a system call per line.
        constexpr std::size_t block = std::size_t{ 64 } << 10U;
        std::string pending;
        pending.reserve( block + 256 );
        const std::size_t count = line_count();
        std::size_t offset = 0;
        for( std::size_t i = 0; i < count; ++i ) {
            const std::string_view text = line( i );
            if( i % MappedText::lines_per_mark == 0 ) {
                known.marks.push_back( offset );
            }
            const bool last = i + 1 == count;
            // As MappedText counts it: a CRLF line's '\r' is in its length.
            known.longest =
                std::max( known.longest, text.size() + ( last ? 0 : ending.size() - 1 ) );
            offset += text.size() + ( last ? 0 : ending.size() );
            if( pending.size() + text.size() > block && !pending.empty() ) {
                if( !write_all( out.fd, pending ) ) {
                    return fail( beside + ": the disk would not take it all" );
                }
                pending.clear();
            }
            if( text.size() > block ) {
                if( !write_all( out.fd, text ) ) {
                    return fail( beside + ": the disk would not take it all" );
                }
            } else {
                pending.append( text );
            }
            if( !last ) {
                pending.append( ending );
            }
        }
        known.lines = std::max<std::size_t>( count, 1 );
        if( known.marks.empty() ) {
            known.marks.push_back( 0 );
        }
        if( !write_all( out.fd, pending ) ) {
            return fail( beside + ": the disk would not take it all" );
        }
        if( ::fsync( out.fd ) != 0 ) {
            return fail( beside + ": the disk would not keep it" );
        }
    }
    // Cut short on the disk while open: the lines not edited read as
    // zeros, and would be written so. The file stays as the disk has it.
    if( file_->cut_short() ) {
        why = target + " was cut short on the disk while open: reload it before saving";
        static_cast<void>( ::unlink( beside.c_str() ) );
        return false;
    }
    // What was written, mapped: the text reads from it from now on, so the
    // typed lines and the old file are let go of. Null when it cannot be
    // mapped: the text reads as it did.
    std::unique_ptr<MappedText> written;
    if( files::MapResult mapped = files::map_descriptor( out.fd ); mapped.has_value() ) {
        written = std::make_unique<MappedText>( std::move( *mapped ), known );
    }

    // A file with more than one hard link is written in place, so every
    // name keeps it; the text reads from the copy beside it first, as the
    // file changes under the old mapping. The copy goes once the file is
    // written and kept.
    if( existed && was.st_nlink > 1 && written != nullptr ) {
        read_from( std::move( written ) );
        const Descriptor in_place( ::open( target.c_str(), O_WRONLY | O_TRUNC | O_CLOEXEC ) );
        const std::string_view bytes = file_->raw();
        if( in_place.fd < 0 || !write_all( in_place.fd, bytes ) || ::fsync( in_place.fd ) != 0 ) {
            why = said( target ) + " (what was being saved is in " + beside + ")";
            return false;
        }
        static_cast<void>( ::unlink( beside.c_str() ) );
        mark_saved();
        return true;
    }
    if( ::rename( beside.c_str(), target.c_str() ) != 0 ) {
        why = said( target );
        static_cast<void>( ::unlink( beside.c_str() ) );
        return false;
    }
    // The rename itself kept: the folder's entry flushed too.
    const std::string folder = std::filesystem::path( target ).parent_path().string();
    if( const Descriptor dir(
            ::open( folder.empty() ? "." : folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC ) );
        dir.fd >= 0 ) {
        static_cast<void>( ::fsync( dir.fd ) );
    }
    if( written != nullptr ) {
        read_from( std::move( written ) );
    }
    mark_saved();
    return true;
}

void EditText::read_from( std::unique_ptr<MappedText> file ) noexcept
{
    // The same lines, from the file: edits keep their place, and undo its
    // steps (they hold their own text).
    file_ = std::move( file );
    settle();
    typed_ = {};
}

} // namespace sq::code
