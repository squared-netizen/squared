module sq.gui;

import std;

namespace sq::gui
{

namespace
{

/// The undo steps kept; the oldest go first.
constexpr std::size_t undo_kept = 256;

} // namespace

TextBuffer::TextBuffer( std::string_view text )
{
    set_text( text );
}

std::string_view TextBuffer::line( std::size_t index ) const noexcept
{
    return index < lines_.size() ? std::string_view( lines_[index] ) : std::string_view{};
}

std::string TextBuffer::text() const
{
    std::string out;
    for( std::size_t i = 0; i < lines_.size(); ++i ) {
        if( i > 0 ) {
            out += '\n';
        }
        out += lines_[i];
    }
    return out;
}

void TextBuffer::set_text( std::string_view text )
{
    lines_.clear();
    lines_.emplace_back();
    static_cast<void>( put( {}, text ) );
    undo_.clear();
    redo_.clear();
    ++version_;
}

TextPosition TextBuffer::clamp( TextPosition at ) const noexcept
{
    at.line = std::min( at.line, lines_.size() - 1 );
    at.column = std::min( at.column, lines_[at.line].size() );
    return at;
}

TextPosition TextBuffer::end() const noexcept
{
    return { lines_.size() - 1, lines_.back().size() };
}

TextPosition TextBuffer::after( TextPosition at, std::string_view text ) const noexcept
{
    const auto breaks = static_cast<std::size_t>( std::ranges::count( text, '\n' ) );
    if( breaks == 0 ) {
        return { at.line, at.column + text.size() };
    }
    return { at.line + breaks, text.size() - text.rfind( '\n' ) - 1 };
}

TextPosition TextBuffer::put( TextPosition at, std::string_view text )
{
    at = clamp( at );
    std::string &line = lines_[at.line];
    const std::string tail = line.substr( at.column );
    line.erase( at.column );
    std::size_t row = at.line;
    std::string_view rest = text;
    for( std::size_t cut = rest.find( '\n' ); cut != std::string_view::npos;
         cut = rest.find( '\n' ) ) {
        lines_[row] += rest.substr( 0, cut );
        rest.remove_prefix( cut + 1 );
        lines_.insert( lines_.begin() + static_cast<std::ptrdiff_t>( row ) + 1, std::string{} );
        ++row;
    }
    lines_[row] += rest;
    const TextPosition end_at{ row, lines_[row].size() };
    lines_[row] += tail;
    ++version_;
    return end_at;
}

void TextBuffer::take( TextPosition from, TextPosition to )
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( from == to ) {
        return;
    }
    const std::string tail = lines_[to.line].substr( to.column );
    lines_[from.line].erase( from.column );
    lines_[from.line] += tail;
    lines_.erase( lines_.begin() + static_cast<std::ptrdiff_t>( from.line ) + 1,
                  lines_.begin() + static_cast<std::ptrdiff_t>( to.line ) + 1 );
    ++version_;
}

std::string TextBuffer::range( TextPosition from, TextPosition to ) const
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( from.line == to.line ) {
        return lines_[from.line].substr( from.column, to.column - from.column );
    }
    std::string out = lines_[from.line].substr( from.column );
    for( std::size_t i = from.line + 1; i < to.line; ++i ) {
        out += '\n';
        out += lines_[i];
    }
    out += '\n';
    out += lines_[to.line].substr( 0, to.column );
    return out;
}

TextPosition TextBuffer::insert( TextPosition at, std::string_view text )
{
    at = clamp( at );
    if( text.empty() ) {
        return at;
    }
    redo_.clear();
    undo_.push_back( { at, {}, std::string( text ) } );
    if( undo_.size() > undo_kept ) {
        undo_.erase( undo_.begin() );
    }
    return put( at, text );
}

void TextBuffer::erase( TextPosition from, TextPosition to )
{
    from = clamp( from );
    to = clamp( to );
    if( to < from ) {
        std::swap( from, to );
    }
    if( from == to ) {
        return;
    }
    redo_.clear();
    undo_.push_back( { from, range( from, to ), {} } );
    if( undo_.size() > undo_kept ) {
        undo_.erase( undo_.begin() );
    }
    take( from, to );
}

std::optional<TextPosition> TextBuffer::undo()
{
    if( undo_.empty() ) {
        return std::nullopt;
    }
    Edit edit = std::move( undo_.back() );
    undo_.pop_back();
    take( edit.at, after( edit.at, edit.inserted ) );
    const TextPosition caret = put( edit.at, edit.removed );
    redo_.push_back( std::move( edit ) );
    return caret;
}

std::optional<TextPosition> TextBuffer::redo()
{
    if( redo_.empty() ) {
        return std::nullopt;
    }
    Edit edit = std::move( redo_.back() );
    redo_.pop_back();
    take( edit.at, after( edit.at, edit.removed ) );
    const TextPosition caret = put( edit.at, edit.inserted );
    undo_.push_back( std::move( edit ) );
    return caret;
}

} // namespace sq::gui
