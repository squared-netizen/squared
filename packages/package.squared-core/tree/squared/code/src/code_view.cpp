module sq.code;

import sq.app;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.term;
import std;

namespace sq::code
{

namespace
{

/// Drawn past a line a folded run follows: a midline ellipsis.
constexpr char32_t fold_mark = U'\u22EF';
// A line going on past the view's edge, unwrapped: these at that edge (Vim's
// `listchars` extends and precedes).
constexpr char32_t more_right_mark = U'\u203A';
constexpr char32_t more_left_mark = U'\u2039';
/// Further than this a finger moves, and it scrolls instead of tapping.
constexpr float slop = 12.0F;
/// A fling slows by e each this many seconds (as Android's scrollers do, about).
constexpr double fling_time = 0.325;
/// Slower than this, in logical units a second, a fling has stopped.
constexpr float fling_stop = 20.0F;
/// Only the last of a drag's moves count for the fling: those this recent.
constexpr double fling_window = 0.1;
/// Lines between the marks of what a line starts inside (`CodeView::Marks`).
/// Past the most, a file is lexed only `lex_back` lines above the view (a
/// jump to its end would lex it all at once): a block comment begun further
/// up is not seen there (clangd's colours, when it says, have no such edge).
constexpr std::size_t lex_back = 200;
constexpr std::size_t mark_every = 128;
constexpr std::size_t most_marked_lines = 100'000;

[[nodiscard]] graphics::Color color_of( const gui::CodeStyle &style, TokenKind kind ) noexcept
{
    switch( kind ) {
        case TokenKind::keyword:
            return style.keyword;
        case TokenKind::type:
            return style.type;
        case TokenKind::string:
            return style.string;
        case TokenKind::number:
            return style.number;
        case TokenKind::comment:
            return style.comment;
        case TokenKind::preprocessor:
            return style.preprocessor;
        case TokenKind::function:
            return style.function;
        case TokenKind::text:
            break;
    }
    return style.text;
}

/// Held this long without moving, a finger selects the word under it.
constexpr double long_press = 0.5;
/// Between the gutter's edges and its numbers, and the text's left, in cells.
constexpr float gutter_pad = 1.0F;

[[nodiscard]] std::size_t digits( std::size_t n ) noexcept
{
    std::size_t count = 1;
    while( n >= 10 ) {
        n /= 10;
        ++count;
    }
    return count;
}

/// The code point at `at` in `text`, and its length; U+FFFD for a bad byte.
[[nodiscard]] std::pair<char32_t, std::size_t> decode( std::string_view text,
                                                       std::size_t at ) noexcept
{
    const auto byte = [&]( std::size_t i ) { return static_cast<unsigned char>( text[i] ); };
    const unsigned char lead = byte( at );
    if( lead < 0x80U ) {
        return { lead, 1 };
    }
    std::size_t length = 0;
    char32_t code = 0;
    if( ( lead & 0xE0U ) == 0xC0U ) {
        length = 2;
        code = lead & 0x1FU;
    } else if( ( lead & 0xF0U ) == 0xE0U ) {
        length = 3;
        code = lead & 0x0FU;
    } else if( ( lead & 0xF8U ) == 0xF0U ) {
        length = 4;
        code = lead & 0x07U;
    } else {
        return { U'�', 1 };
    }
    if( at + length > text.size() ) {
        return { U'�', 1 };
    }
    for( std::size_t i = 1; i < length; ++i ) {
        if( ( byte( at + i ) & 0xC0U ) != 0x80U ) {
            return { U'�', 1 };
        }
        code = ( code << 6U ) | ( byte( at + i ) & 0x3FU );
    }
    return { code, length };
}

/// The column after `code`, drawn at `column`: a tab, to the next multiple of
/// `tab`; a wide character (CJK, most emoji), two cells on; a combining mark,
/// none (not drawn); the rest, one. The terminal's widths, so the two agree.
[[nodiscard]] std::size_t column_after( char32_t code, std::size_t column,
                                        std::size_t tab ) noexcept
{
    if( code == U'\t' ) {
        return column + tab - ( column % tab );
    }
    return column + static_cast<std::size_t>( term::detail::char_width( code ) );
}

/// Each character of `line` in columns [`from`, `to`): `visit( code, column, byte )`.
/// Tabs move to the next multiple of `tab`; spaces, tabs and combining marks
/// are not visited. Returns the line's width in columns, as far as it was walked.
template<typename Visit>
std::size_t each_glyph( std::string_view line, std::size_t from, std::size_t to, std::size_t tab,
                        const Visit &visit )
{
    std::size_t column = 0;
    std::size_t at = 0;
    while( at < line.size() && column < to ) {
        const auto [code, length] = decode( line, at );
        at += length;
        const std::size_t next = column_after( code, column, tab );
        if( code != U'\t' && code != U' ' && next > column && column >= from ) {
            visit( code, column, at - length );
        }
        column = next;
    }
    return column;
}

/// The column (tabs expanded) byte `at` of `line` is drawn at.
[[nodiscard]] std::size_t column_of( std::string_view line, std::size_t at,
                                     std::size_t tab ) noexcept
{
    std::size_t column = 0;
    std::size_t i = 0;
    while( i < line.size() && i < at ) {
        const auto [code, length] = decode( line, i );
        i += length;
        column = column_after( code, column, tab );
    }
    return column;
}

/// The byte of `line` nearest column `wanted` (a character's start).
[[nodiscard]] std::size_t byte_at( std::string_view line, std::size_t wanted,
                                   std::size_t tab ) noexcept
{
    std::size_t column = 0;
    std::size_t i = 0;
    while( i < line.size() ) {
        const auto [code, length] = decode( line, i );
        const std::size_t next = column_after( code, column, tab );
        if( wanted < next ) {
            // Nearer this character's end: after it.
            return ( wanted - column ) * 2 >= ( next - column ) ? i + length : i;
        }
        column = next;
        i += length;
    }
    return line.size();
}

[[nodiscard]] std::size_t previous_char( std::string_view line, std::size_t at ) noexcept
{
    if( at == 0 ) {
        return 0;
    }
    --at;
    while( at > 0 && ( static_cast<unsigned char>( line[at] ) & 0xC0U ) == 0x80U ) {
        --at;
    }
    return at;
}

[[nodiscard]] std::size_t next_char( std::string_view line, std::size_t at ) noexcept
{
    return at >= line.size() ? line.size() : at + decode( line, at ).second;
}

/// The columns of `line`'s leading blanks (tabs expanded).
[[nodiscard]] std::size_t indent_of( std::string_view line, std::size_t tab ) noexcept
{
    std::size_t column = 0;
    for( const char c : line ) {
        if( c == ' ' ) {
            ++column;
        } else if( c == '\t' ) {
            column += tab - ( column % tab );
        } else {
            return column;
        }
    }
    return std::string_view::npos; // a blank line: its neighbours' guides go through it
}

/// `text` with its line endings as the text keeps them: "\r\n", and a '\r'
/// alone (an old Mac's), each one '\n'.
[[nodiscard]] std::string lines_ended( std::string_view text )
{
    std::string out;
    out.reserve( text.size() );
    std::size_t i = 0;
    while( i < text.size() ) {
        if( text[i] != '\r' ) {
            out.push_back( text[i] );
            ++i;
            continue;
        }
        out.push_back( '\n' );
        i += i + 1 < text.size() && text[i + 1] == '\n' ? 2 : 1;
    }
    return out;
}

/// What a word move stops at: blanks (0), a word's characters (1: letters,
/// digits, '_', and every byte of a character past ASCII), the rest (2).
[[nodiscard]] int word_kind( char c ) noexcept
{
    const auto byte = static_cast<unsigned char>( c );
    if( c == ' ' || c == '\t' ) {
        return 0;
    }
    if( byte >= 0x80U || c == '_' || ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'z' ) ||
        ( c >= 'A' && c <= 'Z' ) ) {
        return 1;
    }
    return 2;
}

/// Ctrl+Right's stop from `at`: past blanks, then past the word (or run of
/// other characters) there; at a line's end, the next line's start.
[[nodiscard]] gui::TextPosition word_after( const gui::TextModel &model,
                                            gui::TextPosition at ) noexcept
{
    const std::string_view line = model.line( at.line );
    if( at.column >= line.size() ) {
        return at.line + 1 < model.line_count() ? gui::TextPosition{ at.line + 1, 0 } : at;
    }
    std::size_t i = at.column;
    while( i < line.size() && word_kind( line[i] ) == 0 ) {
        ++i;
    }
    if( i < line.size() ) {
        const int kind = word_kind( line[i] );
        while( i < line.size() && word_kind( line[i] ) == kind ) {
            ++i;
        }
    }
    return { at.line, i };
}

/// Ctrl+Left's stop from `at`: back past blanks, then to the start of the
/// word (or run) there; at a line's start, the line before's end.
[[nodiscard]] gui::TextPosition word_before( const gui::TextModel &model,
                                             gui::TextPosition at ) noexcept
{
    if( at.column == 0 ) {
        return at.line > 0 ? gui::TextPosition{ at.line - 1, model.line( at.line - 1 ).size() }
                           : at;
    }
    const std::string_view line = model.line( at.line );
    std::size_t i = std::min( at.column, line.size() );
    while( i > 0 && word_kind( line[i - 1] ) == 0 ) {
        --i;
    }
    if( i > 0 ) {
        const int kind = word_kind( line[i - 1] );
        while( i > 0 && word_kind( line[i - 1] ) == kind ) {
            --i;
        }
    }
    return { at.line, i };
}

/// The closer `opener` pairs with, auto closed: brackets and quotes; else '\0'.
[[nodiscard]] char closing_of( char opener ) noexcept
{
    switch( opener ) {
        case '(':
            return ')';
        case '[':
            return ']';
        case '{':
            return '}';
        case '"':
        case '\'':
        case '`':
            return opener;
        default:
            return '\0';
    }
}

} // namespace

void CodeView::set_text( EditText *text ) noexcept
{
    end_snippet(); // its stops were the old text's
    set_model( text );
    text_ = text;
}

void CodeView::set_model( const gui::TextModel *model ) noexcept
{
    model_ = model;
    text_ = nullptr;
    caret_ = anchor_ = {};
    bar_wanted_ = false;
    goal_.reset();
    composition_.clear();
    current_ = 0;
    scroll_x_ = scroll_y_ = 0.0F;
    velocity_x_ = velocity_y_ = 0.0F;
    widest_ = 0;
    lexed_ = {};
    marks_ = {};
    invalidate_layout();
}

void CodeView::set_glyphs( CodeGlyphs *glyphs, float pixels_per_unit ) noexcept
{
    glyphs_ = glyphs;
    if( std::isfinite( pixels_per_unit ) && pixels_per_unit > 0.0F ) {
        pixels_per_unit_ = pixels_per_unit;
    }
    prepared_ = 0;
    invalidate_layout();
}

void CodeView::set_font_size( float units ) noexcept
{
    if( std::isfinite( units ) && units > 0.0F ) {
        font_size_ = units;
        prepared_ = 0;
        invalidate_layout();
    }
}

void CodeView::set_tab_width( std::uint8_t columns ) noexcept
{
    tab_width_ = std::max<std::uint8_t>( 1, columns );
    invalidate_layout();
}

void CodeView::set_style( std::string style )
{
    style_ = std::move( style );
}

void CodeView::set_current_line( std::size_t line ) noexcept
{
    current_ = std::min( line, lines() - 1 );
    reveal_ = true;
    invalidate_layout();
}

void CodeView::set_caret( gui::TextPosition at ) noexcept
{
    caret_ = text_ != nullptr ? text_->clamp( at ) : gui::TextPosition{};
    anchor_ = caret_;
    closers_.clear();
    bar_wanted_ = false;
    current_ = caret_.line;
    reveal_ = true;
    invalidate_layout();
}

void CodeView::changed( gui::TextPosition caret )
{
    set_caret( caret );
    goal_.reset();
    if( changed_ != nullptr ) {
        changed_( changed_context_, *this );
    }
}

void CodeView::insert( std::string_view text )
{
    if( sink_ != nullptr && !text.empty() ) {
        static_cast<void>( sink_->text( text, {} ) ); // the editor that owns the text puts it in
        return;
    }
    if( !editable() || text.empty() ) {
        return;
    }
    changed( type_over( text ) );
}

bool CodeView::put_snippet( const Snippet &snippet, std::size_t typed )
{
    if( !editable() || sink_ != nullptr || text_ == nullptr ) {
        return false;
    }
    end_snippet();
    const gui::TextPosition at = caret_;
    const std::string_view line = text_->line( at.line );
    const std::size_t indent_end = std::min( line.find_first_not_of( " \t" ), line.size() );
    const std::string_view indent = line.substr( 0, indent_end );
    // Its text, each line after the first at this line's indent; each of its
    // bytes' place in that text, for the stops.
    std::string text;
    std::vector<std::size_t> moved( snippet.text.size() + 1, 0 );
    for( std::size_t k = 0; k < snippet.text.size(); ++k ) {
        moved[k] = text.size();
        text += snippet.text[k];
        if( snippet.text[k] == '\n' ) {
            text += indent;
        }
    }
    moved[snippet.text.size()] = text.size();
    const gui::TextPosition start{ at.line, at.column - std::min( typed, at.column ) };
    const auto place = [&]( std::size_t offset ) {
        gui::TextPosition p = start;
        for( std::size_t k = 0; k < offset; ++k ) {
            if( text[k] == '\n' ) {
                ++p.line;
                p.column = 0;
            } else {
                ++p.column;
            }
        }
        return p;
    };
    anchor_ = start;
    caret_ = at;
    changed( type_over( text ) );
    for( const SnippetStop &stop : snippet.stops ) {
        stops_.push_back( { text_->add_mark( place( moved[stop.begin] ) ),
                            text_->add_mark( place( moved[stop.end] ), true ) } );
    }
    stop_at_ = 0;
    select_stop();
    if( stops_.size() == 1 ) {
        end_snippet(); // only its end: nothing to visit
    }
    return true;
}

void CodeView::select_stop()
{
    if( stop_at_ >= stops_.size() || text_ == nullptr ) {
        return;
    }
    const gui::TextPosition from = text_->mark( stops_[stop_at_].begin );
    const gui::TextPosition to = text_->mark( stops_[stop_at_].end );
    if( from == to ) {
        set_caret( from );
    } else {
        select( from, to );
    }
    request_frame();
}

bool CodeView::next_stop()
{
    if( stops_.empty() ) {
        return false;
    }
    if( stop_at_ + 1 < stops_.size() ) {
        ++stop_at_;
    }
    select_stop();
    if( stop_at_ + 1 == stops_.size() ) {
        end_snippet(); // the last stop ($0): the form is done
        return false;
    }
    return true;
}

bool CodeView::previous_stop()
{
    if( stops_.empty() || stop_at_ == 0 ) {
        return false;
    }
    --stop_at_;
    select_stop();
    return true;
}

void CodeView::end_snippet() noexcept
{
    stops_.clear();
    stop_at_ = 0;
    if( text_ != nullptr ) {
        text_->clear_marks();
    }
}

void CodeView::show_cursor( gui::TextPosition caret,
                            std::optional<gui::TextPosition> anchor ) noexcept
{
    if( text_ == nullptr || ( touch_selected_ && ( dragging_ != 0 || pressed_long_ ) ) ) {
        return; // a finger is still making the selection: the view's, until it lets go
    }
    caret_ = text_->clamp( caret );
    anchor_ = anchor ? text_->clamp( *anchor ) : caret_;
    closers_.clear();
    current_ = caret_.line;
    // A selection made by touch, told back as the editor's (Vim's visual
    // mode): the bar stays over it. A cursor with none, on its way there,
    // hides the bar until it comes.
    bar_wanted_ = touch_selected_ && anchor.has_value() && dragging_ == 0 && !pressed_long_;
    reveal_ = true;
    invalidate_layout();
}

void CodeView::move_to( gui::TextPosition at, bool extend ) noexcept
{
    const gui::TextPosition anchor = anchor_;
    set_caret( at );
    if( extend ) {
        anchor_ = anchor;
    }
}

void CodeView::select( gui::TextPosition from, gui::TextPosition to ) noexcept
{
    if( text_ == nullptr ) {
        return;
    }
    set_caret( to );
    anchor_ = text_->clamp( from );
    bar_wanted_ = has_selection();
}

void CodeView::select_all() noexcept
{
    if( text_ == nullptr ) {
        return;
    }
    const std::size_t last = text_->line_count() - 1;
    select( {}, { last, text_->line( last ).size() } );
    tell_sink_selected();
}

void CodeView::tell_sink_selected()
{
    if( sink_ == nullptr ) {
        return;
    }
    touch_selected_ = has_selection();
    sink_->selected( std::min( anchor_, caret_ ), std::max( anchor_, caret_ ) );
}

std::string CodeView::selected_text() const
{
    return text_ != nullptr && has_selection() ? text_->range( anchor_, caret_ ) : std::string();
}

bool CodeView::erase_selection()
{
    if( !editable() || !has_selection() || sink_ != nullptr ) {
        return false;
    }
    const gui::TextPosition from = std::min( anchor_, caret_ );
    text_->erase( anchor_, caret_ );
    caret_ = anchor_ = from;
    return true;
}

gui::TextPosition CodeView::type_over( std::string_view text )
{
    if( !has_selection() ) {
        return text_->insert( caret_, text );
    }
    const gui::TextPosition end = text_->replace_range( anchor_, caret_, text );
    caret_ = anchor_ = end;
    return end;
}

bool CodeView::copy()
{
    if( clipboard_ == nullptr || !has_selection() ) {
        return false;
    }
    const bool copied = clipboard_->set_text( selected_text() );
    bar_wanted_ = false;
    if( touch_selected_ && sink_ != nullptr ) {
        // Copied: the selection ends, the cursor where it began (as Vim's y).
        touch_selected_ = false;
        const gui::TextPosition from = std::min( anchor_, caret_ );
        sink_->selected( from, from );
    }
    return copied;
}

bool CodeView::cut()
{
    if( !editable() || !copy() ) {
        return false;
    }
    if( sink_ != nullptr ) {
        touch_selected_ = false;
        return sink_->cut(); // the editor that owns the text takes it out
    }
    static_cast<void>( erase_selection() );
    changed( caret_ );
    return true;
}

bool CodeView::paste()
{
    if( !editable() || clipboard_ == nullptr ) {
        return false;
    }
    std::string text( clipboard_->text( {} ), '\0' );
    text.resize( clipboard_->text( text ) );
    text = lines_ended( text );
    bar_wanted_ = false;
    touch_selected_ = false; // pasted over it (Vim's visual mode) or at the cursor
    if( text.empty() ) {
        return false;
    }
    insert( text );
    return true;
}

bool CodeView::bar_shown() const noexcept
{
    return bar_wanted_ && !finger_ && editable();
}

gui::TextPosition CodeView::position_at( float x, float y ) const noexcept
{
    if( model_ == nullptr ) {
        return {};
    }
    const float row = ( y + scroll_y_ ) / line_h_;
    const float column = ( x - gutter_ + scroll_x_ ) / cell_w_;
    const auto cell = static_cast<std::size_t>( std::max( 0.0F, std::round( column ) ) );
    if( !mapped() ) {
        const auto line =
            std::min( static_cast<std::size_t>( std::max( 0.0F, row ) ), lines() - 1 );
        return { line, byte_at( model_->line( line ), cell, tab_width_ ) };
    }
    // The row's line, and the column that row starts at; a row that goes on
    // in the next one ends a cell short (its end is the next one's start).
    const std::size_t at =
        std::min( static_cast<std::size_t>( std::max( 0.0F, row ) ), rows() - 1 );
    const std::size_t line = line_of_row( at );
    if( !wrapping() ) {
        return { line, byte_at( model_->line( line ), cell, tab_width_ ) };
    }
    const std::size_t columns = wrap_columns();
    const std::size_t k = at - row_of( line );
    const bool last = at + 1 == row_of( line + 1 );
    const std::size_t in_row = std::min( cell, last ? columns : columns - 1 );
    return { line, byte_at( model_->line( line ), ( k * columns ) + in_row, tab_width_ ) };
}

void CodeView::select_word( gui::TextPosition at ) noexcept
{
    if( text_ == nullptr ) {
        return;
    }
    const std::string_view line = text_->line( at.line );
    const auto word = []( char c ) {
        const auto u = static_cast<unsigned char>( c );
        return u >= 0x80U || std::isalnum( u ) != 0 || c == '_';
    };
    std::size_t from = std::min( at.column, line.size() );
    std::size_t to = from;
    while( from > 0 && word( line[from - 1] ) ) {
        --from;
    }
    while( to < line.size() && word( line[to] ) ) {
        ++to;
    }
    if( from == to && to < line.size() ) {
        to = next_char( line, to ); // not in a word: the character there
    }
    select( { at.line, from }, { at.line, to } );
    bar_wanted_ = true; // Paste, at least, with nothing to select
}

std::pair<float, float> CodeView::handle_at( gui::TextPosition at ) const noexcept
{
    const auto [row, column] = place( at );
    const float x = gutter_ - scroll_x_ + ( static_cast<float>( column ) * cell_w_ );
    const float y = ( static_cast<float>( row + 1 ) * line_h_ ) - scroll_y_;
    return { x, y };
}

void CodeView::make_bar()
{
    auto bar = std::make_unique<gui::Table>();
    const auto add = [&]( std::string label, auto then ) -> gui::Widget * {
        auto button = std::make_unique<gui::Button>( std::move( label ), std::move( then ) );
        gui::Widget *const added = button.get();
        bar->add( std::move( button ) ).pad( 2.0F );
        return added;
    };
    bar_cut_ = add( "Cut", [this] { static_cast<void>( cut() ); } );
    add( "Copy", [this] { static_cast<void>( copy() ); } );
    bar_paste_ = add( "Paste", [this] { static_cast<void>( paste() ); } );
    add( "Select all", [this] { select_all(); } );
    bar->set_visible( false );
    bar_ = &static_cast<gui::Widget &>( add_actor( std::move( bar ) ) );
}

bool CodeView::undo()
{
    if( !editable() || sink_ != nullptr ) {
        return false;
    }
    const std::optional<gui::TextPosition> at = text_->undo();
    if( at ) {
        changed( *at );
    }
    return at.has_value();
}

bool CodeView::redo()
{
    if( !editable() || sink_ != nullptr ) {
        return false;
    }
    const std::optional<gui::TextPosition> at = text_->redo();
    if( at ) {
        changed( *at );
    }
    return at.has_value();
}

void CodeView::new_line()
{
    // Over the selection, if any: its first line's indent, the bracket
    // before it and the one after it. One undo step, the closer's line too.
    const gui::TextPosition from = std::min( anchor_, caret_ );
    const gui::TextPosition to = std::max( anchor_, caret_ );
    const std::string_view line = text_->line( from.line );
    std::string_view indent = line.substr( 0, line.find_first_not_of( " \t" ) );
    indent = indent.substr( 0, std::min( indent.size(), from.column ) );
    // One level more after an opening bracket (or a colon, as Python's
    // blocks); a tab when the line is indented with tabs (an unindented
    // one: as set_indent_tabs has it), else spaces.
    const std::string_view before = line.substr( 0, from.column );
    const std::size_t last = before.find_last_not_of( " \t" );
    const char opener = last == std::string_view::npos ? '\0' : before[last];
    const bool deeper = opener == '{' || opener == '[' || opener == '(' || opener == ':';
    const bool tabbed = indent.empty() ? indent_tabs_ : indent.front() == '\t';
    const std::string unit = tabbed ? std::string( "\t" ) : std::string( tab_width_, ' ' );
    std::string typed = "\n" + std::string( indent ) + ( deeper ? unit : std::string() );
    const gui::TextPosition inside{ from.line + 1, typed.size() - 1 };
    // Between a pair ({|}): the closer on a line of its own, at the old indent.
    const std::string_view after = text_->line( to.line );
    const char closer = to.column < after.size() ? after[to.column] : '\0';
    if( deeper && ( ( opener == '{' && closer == '}' ) || ( opener == '[' && closer == ']' ) ||
                    ( opener == '(' && closer == ')' ) ) ) {
        typed += "\n" + std::string( indent );
    }
    static_cast<void>( type_over( typed ) );
    changed( inside );
}

void CodeView::move_lines( std::ptrdiff_t lines, bool extend )
{
    const std::size_t tab = tab_width_;
    if( mapped() ) {
        // By rows (hidden lines have none): to the column in the row it was moved from.
        const auto [row, column] = place( caret_ );
        if( !goal_ ) {
            goal_ = column;
        }
        const auto target = static_cast<std::size_t>(
            std::clamp<std::ptrdiff_t>( static_cast<std::ptrdiff_t>( row ) + lines, 0,
                                        static_cast<std::ptrdiff_t>( rows() ) - 1 ) );
        const std::size_t line = line_of_row( target );
        const std::size_t columns =
            wrapping() ? wrap_columns() : std::numeric_limits<std::size_t>::max();
        const std::size_t k = target - row_of( line );
        const bool last = target + 1 == row_of( line + 1 );
        const std::size_t in_row = std::min( *goal_, last ? columns : columns - 1 );
        const std::optional<std::size_t> goal = goal_;
        move_to( { line, byte_at( text_->line( line ), ( k * columns ) + in_row, tab ) }, extend );
        goal_ = goal;
        return;
    }
    if( !goal_ ) {
        goal_ = column_of( text_->line( caret_.line ), caret_.column, tab );
    }
    const auto line = static_cast<std::size_t>(
        std::clamp<std::ptrdiff_t>( static_cast<std::ptrdiff_t>( caret_.line ) + lines, 0,
                                    static_cast<std::ptrdiff_t>( this->lines() ) - 1 ) );
    const std::optional<std::size_t> goal = goal_;
    move_to( { line, byte_at( text_->line( line ), *goal, tab ) }, extend );
    goal_ = goal;
}

void CodeView::set_diagnostics( std::span<const LspDiagnostic> diagnostics )
{
    diagnostics_.assign( diagnostics.begin(), diagnostics.end() );
    // By line, the worst first: the gutter's mark is the worst's.
    std::ranges::sort( diagnostics_, []( const LspDiagnostic &a, const LspDiagnostic &b ) {
        return a.from.line != b.from.line ? a.from.line < b.from.line : a.severity < b.severity;
    } );
}

void CodeView::set_breakpoints( std::span<const std::uint32_t> lines )
{
    breakpoints_.assign( lines.begin(), lines.end() );
    std::ranges::sort( breakpoints_ );
    const auto repeats = std::ranges::unique( breakpoints_ );
    breakpoints_.erase( repeats.begin(), repeats.end() );
}

std::pair<float, float> CodeView::caret_point() const noexcept
{
    return handle_at( caret_ );
}

void CodeView::set_scroll( float x, float y ) noexcept
{
    scroll_x_ = x;
    scroll_y_ = y;
    clamp_scroll();
}

void CodeView::show_top_line( std::size_t line ) noexcept
{
    top_wanted_ = line;
    velocity_x_ = 0.0F;
    velocity_y_ = 0.0F;
    invalidate_layout();
}

std::size_t CodeView::top_line() const noexcept
{
    if( top_wanted_ ) {
        return std::min( *top_wanted_, lines() - 1 );
    }
    if( line_h_ <= 0.0F ) {
        return 0;
    }
    const auto row = static_cast<std::size_t>(
        std::ceil( std::max( 0.0F, scroll_y_ ) / line_h_ - ( 1.0F / 64.0F ) ) );
    const std::size_t line = line_of_row( row );
    // A wrapped line begun above the view: the next is the first whole one.
    return row_of( line ) < row && line + 1 < lines() ? line + 1 : line;
}

std::size_t CodeView::rows_shown() const noexcept
{
    return line_h_ > 0.0F ? static_cast<std::size_t>( std::max( 0.0F, height() ) / line_h_ ) : 0;
}

std::size_t CodeView::columns_shown() const noexcept
{
    return cell_w_ > 0.0F
               ? static_cast<std::size_t>( std::max( 0.0F, width() - gutter_ ) / cell_w_ )
               : 0;
}

std::size_t CodeView::lines() const noexcept
{
    return model_ == nullptr ? 1 : std::max<std::size_t>( 1, model_->line_count() );
}

std::pair<std::size_t, std::size_t> CodeView::rows_in_view() const noexcept
{
    const std::size_t all = rows();
    const auto first =
        std::min( static_cast<std::size_t>( std::max( 0.0F, scroll_y_ / line_h_ ) ), all );
    const auto shown = static_cast<std::size_t>( height() / line_h_ ) + 2;
    return { first, std::min( all, first + shown ) };
}

std::pair<std::size_t, std::size_t> CodeView::in_view() const noexcept
{
    const auto [first, last] = rows_in_view();
    if( first >= last ) {
        return { 0, 0 };
    }
    return { line_of_row( first ), line_of_row( last - 1 ) + 1 };
}

void CodeView::set_wrap( bool on ) noexcept
{
    if( wrap_ == on ) {
        return;
    }
    wrap_ = on;
    scroll_x_ = 0.0F;
    goal_.reset();
    reveal_ = true;
    invalidate_layout();
}

bool CodeView::wrapping() const noexcept
{
    return wrap_ && model_ != nullptr && model_->line_count() <= most_wrapped_lines;
}

std::size_t CodeView::wrap_columns() const noexcept
{
    const float across = std::max( 0.0F, width() - gutter_ ) / cell_w_;
    return std::max<std::size_t>( 4, static_cast<std::size_t>( across ) ) - 1;
}

bool CodeView::folding() const noexcept
{
    return model_ != nullptr && ( told_ ? !told_folds_.empty() : depth_ != all_depths );
}

void CodeView::input_event( gui::InputEvent &event )
{
    if( event.type == gui::InputType::navigation && ( editable() || sink_ != nullptr ) ) {
        event.handle();
        event.stop();
        return;
    }
    gui::Widget::input_event( event );
}

void CodeView::set_key_sink( KeySink *sink ) noexcept
{
    if( sink_ == sink ) {
        return;
    }
    sink_ = sink;
    // Another editor: its folds are not this one's.
    if( told_ ) {
        told_ = false;
        told_folds_.clear();
        ++opened_changes_;
        invalidate_layout();
    }
}

void CodeView::tell_folds( std::vector<Fold> closed ) noexcept
{
    if( told_ && closed == told_folds_ ) {
        return;
    }
    told_ = true;
    told_folds_ = std::move( closed );
    opened_.clear();
    ++opened_changes_;
    invalidate_layout();
}

void CodeView::find_depths() const
{
    const std::size_t count = lines();
    const std::size_t tab = tab_width_;
    if( depthed_.model == model_ && depthed_.version == model_->version() && depthed_.tab == tab &&
        depthed_.language == language_ && depths_.size() == count ) {
        return;
    }
    depthed_ = { .model = model_, .version = model_->version(), .tab = tab, .language = language_ };
    line_depths( language_, *model_, tab, depths_ );
    depths_.resize( count, 0 );
}

std::vector<CodeView::Fold> CodeView::depth_folds() const
{
    std::vector<Fold> runs;
    if( model_ == nullptr || depth_ == all_depths ) {
        return runs;
    }
    find_depths();
    // As count_rows folds them: each run deeper than the depth, after a line
    // that is not. The first line is never in one.
    for( std::size_t i = 1; i < depths_.size(); ++i ) {
        if( depths_[i] <= depth_ ) {
            continue;
        }
        if( depths_[i - 1] <= depth_ ) {
            runs.push_back( { .head = static_cast<std::uint32_t>( i - 1 ), .lines = 0 } );
        }
        ++runs.back().lines;
    }
    return runs;
}

void CodeView::set_depth( std::size_t depth ) noexcept
{
    if( depth_ == depth ) {
        return;
    }
    depth_ = depth;
    opened_.clear();
    ++opened_changes_;
    goal_.reset();
    reveal_ = true;
    invalidate_layout();
}

void CodeView::count_rows() const
{
    const bool wrapped = wrapping();
    const bool folded = folding();
    const std::size_t columns = wrapped ? wrap_columns() : 0;
    const std::size_t count = lines();
    const std::size_t tab = tab_width_;
    const std::size_t depth = folded ? depth_ : all_depths;
    if( counted_.model == model_ && counted_.version == model_->version() &&
        counted_.lines == count && counted_.columns == columns && counted_.tab == tab &&
        counted_.depth == depth && counted_.opened == opened_changes_ &&
        counted_.language == language_ && row_starts_.size() == count + 1 ) {
        return;
    }
    // Another text, or lines come or gone: what was opened folds again (its
    // heads may have moved).
    if( counted_.model != model_ || counted_.lines != count ) {
        opened_.clear();
    }
    counted_ = { .model = model_,
                 .version = model_->version(),
                 .lines = count,
                 .columns = columns,
                 .tab = tab,
                 .depth = depth,
                 .opened = opened_changes_,
                 .language = language_ };
    if( folded && !told_ ) {
        find_depths();
    }
    folds_.clear();
    // The sink's folds: kept to the lines there are (its news of lines and
    // of folds can come apart by a frame).
    std::size_t next_told = 0;
    std::size_t told_end = 0; // one past the last line the told run in hand hides
    row_starts_.resize( count + 1 );
    std::uint32_t row = 0;
    bool hiding = false;
    for( std::size_t i = 0; i < count; ++i ) {
        row_starts_[i] = row;
        if( told_ ) {
            if( i < told_end ) {
                ++folds_.back().lines;
                continue;
            }
            while( next_told < told_folds_.size() && told_folds_[next_told].head < i ) {
                ++next_told; // inside one before, or out of order: left
            }
            if( next_told < told_folds_.size() && told_folds_[next_told].head == i &&
                told_folds_[next_told].lines > 0 ) {
                folds_.push_back( { .head = static_cast<std::uint32_t>( i ), .lines = 0 } );
                told_end = std::min( count, i + 1 + told_folds_[next_told].lines );
                ++next_told;
            }
        }
        // Deeper than shown, after a line that is not: a run starts, folded
        // after that line unless it was opened. The first line is never hidden.
        else if( folded && i > 0 && depths_[i] > depth ) {
            if( depths_[i - 1] <= depth ) {
                const auto head = static_cast<std::uint32_t>( i - 1 );
                hiding = !std::ranges::binary_search( opened_, head );
                if( hiding ) {
                    folds_.push_back( { .head = head, .lines = 0 } );
                }
            }
            if( hiding ) {
                ++folds_.back().lines;
                continue;
            }
        } else {
            hiding = false;
        }
        std::size_t taken = 1;
        if( wrapped ) {
            const std::string_view line = model_->line( i );
            // Most lines fit, tabs and all, without walking them.
            std::size_t wide = 0;
            if( line.size() * tab > columns ) {
                wide = column_of( line, line.size(), tab );
            }
            taken = wide <= columns ? 1 : ( wide + columns - 1 ) / columns;
        }
        row += static_cast<std::uint32_t>(
            std::min<std::size_t>( taken, std::numeric_limits<std::uint32_t>::max() - row ) );
    }
    row_starts_[count] = row;
}

std::size_t CodeView::rows() const noexcept
{
    if( !mapped() ) {
        return lines();
    }
    count_rows();
    return std::max<std::size_t>( 1, row_starts_.back() );
}

std::size_t CodeView::row_of( std::size_t line ) const noexcept
{
    if( !mapped() ) {
        return line;
    }
    count_rows();
    return row_starts_[std::min( line, row_starts_.size() - 1 )];
}

std::size_t CodeView::line_of_row( std::size_t row ) const noexcept
{
    if( !mapped() ) {
        return std::min( row, lines() - 1 );
    }
    count_rows();
    // The last line that starts at or before `row` (past any hidden ones,
    // which start where the next shown line does).
    const auto after = std::ranges::upper_bound( row_starts_.begin(), row_starts_.end() - 1,
                                                 static_cast<std::uint32_t>( row ) );
    return after == row_starts_.begin()
               ? 0
               : static_cast<std::size_t>( after - row_starts_.begin() ) - 1;
}

const CodeView::Fold *CodeView::fold_after( std::size_t head ) const noexcept
{
    if( !folding() ) {
        return nullptr;
    }
    count_rows();
    const auto at = std::ranges::lower_bound( folds_, head, {}, &Fold::head );
    return at != folds_.end() && at->head == head ? &*at : nullptr;
}

bool CodeView::hidden( std::size_t line ) const noexcept
{
    if( !folding() ) {
        return false;
    }
    count_rows();
    // The last run that starts before `line`: hiding it, if `line` is in it.
    const auto after = std::ranges::upper_bound(
        folds_, line, std::less<>{}, []( const Fold &f ) -> std::size_t { return f.head; } );
    if( after == folds_.begin() ) {
        return false;
    }
    const Fold &fold = *( after - 1 );
    return line > fold.head && line <= static_cast<std::size_t>( fold.head ) + fold.lines;
}

void CodeView::open_fold( std::size_t head ) noexcept
{
    if( fold_after( head ) == nullptr ) {
        return;
    }
    if( told_ ) {
        if( sink_ != nullptr ) {
            static_cast<void>( sink_->fold_opened( head ) ); // the sink's to open
        }
        return;
    }
    const auto key = static_cast<std::uint32_t>( head );
    opened_.insert( std::ranges::upper_bound( opened_, key ), key );
    ++opened_changes_;
    invalidate_layout();
}

void CodeView::open_around( std::size_t line ) noexcept
{
    if( !hidden( line ) ) {
        return;
    }
    const auto after = std::ranges::upper_bound(
        folds_, line, std::less<>{}, []( const Fold &f ) -> std::size_t { return f.head; } );
    open_fold( ( after - 1 )->head );
    reveal_ = true;
}

bool CodeView::tap_fold( float x, float y ) noexcept
{
    if( !folding() || model_ == nullptr || x < gutter_ ) {
        return false;
    }
    const auto row = std::min(
        static_cast<std::size_t>( std::max( 0.0F, ( y + scroll_y_ ) / line_h_ ) ), rows() - 1 );
    const std::size_t line = line_of_row( row );
    if( fold_after( line ) == nullptr || row + 1 != row_of( line + 1 ) ) {
        return false; // not a fold's head, or not its last row
    }
    // On the marker: past the line's text, in the row that ends it.
    const auto [end_row, end_column] = place( { line, model_->line( line ).size() } );
    const float column = ( x - gutter_ + ( wrapping() ? 0.0F : scroll_x_ ) ) / cell_w_;
    if( end_row != row || column < static_cast<float>( end_column ) ) {
        return false;
    }
    if( told_ ) {
        return sink_ != nullptr && sink_->fold_opened( line );
    }
    open_fold( line );
    return true;
}

std::pair<std::size_t, std::size_t> CodeView::place( gui::TextPosition at ) const noexcept
{
    if( model_ == nullptr ) {
        return { 0, 0 };
    }
    const std::size_t line = std::min( at.line, lines() - 1 );
    const std::size_t column = column_of( model_->line( line ), at.column, tab_width_ );
    if( !mapped() ) {
        return { line, column };
    }
    const std::size_t first = row_of( line );
    const std::size_t taken = row_of( line + 1 ) - first;
    if( taken == 0 ) {
        return { first, 0 }; // hidden: where the next shown line is
    }
    if( !wrapping() ) {
        return { first, column };
    }
    // At a row's end (the line's own): kept on that row, not the next.
    const std::size_t columns = wrap_columns();
    const std::size_t k = std::min( column / columns, taken - 1 );
    return { first + k, column - ( k * columns ) };
}

void CodeView::clamp_scroll() noexcept
{
    const float tall = static_cast<float>( rows() ) * line_h_;
    // The last line may come up to the top: room to read the end.
    const float most_y = std::max( 0.0F, tall - line_h_ );
    const float text_width = std::max( 0.0F, width() - gutter_ );
    const float wide = static_cast<float>( widest_ + 1 ) * cell_w_;
    const float most_x = wrapping() ? 0.0F : std::max( 0.0F, wide - text_width );
    const float y = std::clamp( scroll_y_, 0.0F, most_y );
    const float x = std::clamp( scroll_x_, 0.0F, most_x );
    if( y != scroll_y_ ) {
        velocity_y_ = 0.0F;
    }
    if( x != scroll_x_ ) {
        velocity_x_ = 0.0F;
    }
    scroll_x_ = x;
    scroll_y_ = y;
}

void CodeView::reveal() noexcept
{
    // The caret's row when it is on the current line, else the line's first.
    const std::size_t row =
        model_ != nullptr && caret_.line == current_ ? place( caret_ ).first : row_of( current_ );
    const float top = static_cast<float>( row ) * line_h_;
    if( top < scroll_y_ ) {
        scroll_y_ = top;
    } else if( top + line_h_ > scroll_y_ + height() ) {
        scroll_y_ = top + line_h_ - height();
    }
    // The caret, on that line, brought into view across too, with a few
    // cells beside it to read (room made to scroll to them before the line
    // is drawn).
    if( model_ == nullptr || caret_.line != current_ || wrapping() ) {
        return;
    }
    const std::size_t column = column_of( model_->line( caret_.line ), caret_.column, tab_width_ );
    widest_ = std::max( widest_, column + 5 );
    const float text_width = std::max( 0.0F, width() - gutter_ );
    const float margin = std::min( 4.0F * cell_w_, text_width / 4.0F );
    const float left = static_cast<float>( column ) * cell_w_;
    // Only when it is out of view, so a tap near an edge does not scroll.
    if( left < scroll_x_ ) {
        scroll_x_ = std::max( 0.0F, left - margin );
    } else if( left + cell_w_ > scroll_x_ + text_width ) {
        scroll_x_ = left + cell_w_ + margin - text_width;
    }
}

void CodeView::size_cells() noexcept
{
    cell_w_ = base_w_ * zoom_;
    line_h_ = base_h_ * zoom_;
    gutter_ = static_cast<float>( std::max<std::size_t>( 3, digits( lines() ) ) ) * cell_w_ +
              ( 2.0F * gutter_pad * cell_w_ );
}

void CodeView::anchor( float column, float row, float x, float y ) noexcept
{
    scroll_x_ = ( column * cell_w_ ) - ( x - gutter_ );
    scroll_y_ = ( row * line_h_ ) - y;
    clamp_scroll();
}

bool CodeView::pinch( const gui::PinchEvent &event )
{
    if( !enabled() || model_ == nullptr ) {
        return false;
    }
    switch( event.phase ) {
        case gui::PinchPhase::begin:
            velocity_x_ = velocity_y_ = 0.0F;
            finger_.reset(); // the first finger's drag is the pinch's now
            zoom_ = 1.0F;
            pinch_column_ = ( event.x - gutter_ + scroll_x_ ) / cell_w_;
            pinch_row_ = ( event.y + scroll_y_ ) / line_h_;
            return true;
        case gui::PinchPhase::change:
            // Drawn bigger or smaller from the glyphs it has: no new font
            // until the fingers lift, so it follows them every frame.
            zoom_ = std::clamp( event.scale, least_font / font_size_, most_font / font_size_ );
            size_cells();
            anchor( pinch_column_, pinch_row_, event.x, event.y );
            return true;
        case gui::PinchPhase::end: {
            const float size = std::clamp( font_size_ * zoom_, least_font, most_font );
            zoom_ = 1.0F;
            pinch_x_ = event.x;
            pinch_y_ = event.y;
            reanchor_ = true;
            if( size != font_size_ ) {
                set_font_size( size );
                if( zoomed_ != nullptr ) {
                    zoomed_( zoomed_context_, size );
                }
            }
            invalidate_layout();
            return true;
        }
    }
    return false;
}

gui::Size CodeView::preferred_size( gui::Painter &, const gui::Skin & ) const
{
    return { cell_w_ * 40.0F, line_h_ * 10.0F };
}

void CodeView::layout( gui::Painter &painter, const gui::Skin &skin )
{
    reduce_motion_ = skin.reduce_motion;
    const auto pixels = static_cast<std::uint16_t>(
        std::clamp( std::lround( font_size_ * pixels_per_unit_ ), 4L, 512L ) );
    if( glyphs_ != nullptr && pixels != prepared_ && glyphs_->prepare( pixels ) ) {
        prepared_ = pixels;
        const font::FontMetrics metrics = glyphs_->metrics();
        if( metrics.cell_width > 0 && metrics.cell_height > 0 ) {
            base_w_ = static_cast<float>( metrics.cell_width ) / pixels_per_unit_;
            base_h_ = static_cast<float>( metrics.cell_height ) / pixels_per_unit_;
        }
    }
    size_cells();
    current_ = std::min( current_, lines() - 1 );
    if( reanchor_ ) {
        reanchor_ = false;
        anchor( pinch_column_, pinch_row_, pinch_x_, pinch_y_ );
    }
    if( top_wanted_ ) {
        scroll_y_ = static_cast<float>( row_of( std::min( *top_wanted_, lines() - 1 ) ) ) * line_h_;
        top_wanted_.reset();
    }
    // The sink's editor keeps its cursor out of its own folds.
    if( folding() && !told_ ) {
        open_around( caret_.line );
        open_around( current_ );
    }
    if( reveal_ ) {
        reveal_ = false;
        reveal();
    }
    clamp_scroll();
    // The bar over the selection's first line (under its last when there is
    // no room above), kept inside the view.
    if( bar_ == nullptr ) {
        make_bar();
    }
    const bool shown = bar_wanted_ && finger_ == std::nullopt && editable();
    bar_->set_visible( shown );
    if( shown ) {
        // Nothing typed here (help, a list): copying only.
        const bool typed = sink_ == nullptr || sink_->keyboard_on_tap();
        if( bar_cut_ != nullptr && bar_paste_ != nullptr ) {
            bar_cut_->set_enabled( typed );
            bar_paste_->set_enabled( typed );
        }
        const gui::Size size = bar_->preferred_size( painter, skin );
        const gui::TextPosition first = std::min( anchor_, caret_ );
        const gui::TextPosition last = std::max( anchor_, caret_ );
        const auto [fx, fy] = handle_at( first );
        float top = fy - line_h_ - size.height - 4.0F;
        if( top < 0.0F ) {
            top = handle_at( last ).second + 28.0F;
        }
        const float left =
            std::clamp( fx - ( size.width * 0.5F ), 0.0F, std::max( 0.0F, width() - size.width ) );
        bar_->set_bounds( left, std::clamp( top, 0.0F, std::max( 0.0F, height() - size.height ) ),
                          size.width, size.height );
        bar_->invalidate_layout();
        bar_->validate_layout( painter, skin );
    }
}

void CodeView::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    clock_ += delta_seconds;
    // Held still: the word there selected, the bar over it.
    if( finger_ && !moved_ && !pressed_long_ && dragging_ == 0 && editable() ) {
        held_ += delta_seconds;
        if( held_ >= long_press ) {
            pressed_long_ = true;
            select_word( position_at( down_x_, down_y_ ) );
            touch_selected_ = sink_ != nullptr;
        } else {
            request_frame_in( long_press - held_ ); // held still: a frame when it is a long press
        }
    }
    if( flinging() && !finger_ ) {
        const auto step = static_cast<float>( delta_seconds );
        scroll_x_ += velocity_x_ * step;
        scroll_y_ += velocity_y_ * step;
        const auto slow = static_cast<float>( std::exp( -delta_seconds / fling_time ) );
        velocity_x_ *= slow;
        velocity_y_ *= slow;
        if( std::hypot( velocity_x_, velocity_y_ ) < fling_stop ) {
            velocity_x_ = velocity_y_ = 0.0F;
        }
        clamp_scroll();
        if( flinging() ) {
            request_frame(); // still gliding
        }
    }
}

void CodeView::paint_glyph( gui::Painter &painter, char32_t code, float left, float top,
                            graphics::Color color ) const
{
    const std::optional<font::AtlasGlyph> glyph = glyphs_->glyph( code, {} );
    if( !glyph || glyph->width == 0 || glyph->height == 0 ) {
        return;
    }
    const font::FontMetrics metrics = glyphs_->metrics();
    // The glyphs' pixels to logical units: a pinch draws them bigger.
    const float scale = pixels_per_unit_ / zoom_;
    // A glyph wider than its cells (one, or two for a wide character; an
    // icon a whole em wide) is drawn smaller to fit, about the same middle;
    // the rest as they are.
    const int room = std::max( 1, term::detail::char_width( code ) ) * metrics.cell_width;
    const float fit = glyph->advance > room
                          ? static_cast<float>( room ) / static_cast<float>( glyph->advance )
                          : 1.0F;
    const float tall = static_cast<float>( glyph->height ) * fit;
    const float middle = static_cast<float>( metrics.ascender - glyph->top ) +
                         ( static_cast<float>( glyph->height ) * 0.5F );
    const graphics::TextureRegion region( glyphs_->texture(), glyph->x, glyph->y, glyph->width,
                                          glyph->height, false );
    painter.draw_region( region,
                         { left + ( static_cast<float>( glyph->left ) * fit / scale ),
                           top + ( ( middle - ( tall * 0.5F ) ) / scale ),
                           static_cast<float>( glyph->width ) * fit / scale, tall / scale },
                         color );
}

LexState CodeView::state_at( std::size_t line ) const
{
    LexState state{};
    std::vector<TokenSpan> spans;
    const auto lex = [&]( std::size_t from, std::size_t to ) {
        for( std::size_t j = from; j < to; ++j ) {
            spans.clear();
            lex_line( language_, model_->line( j ), state, spans );
        }
    };
    if( model_->line_count() > most_marked_lines ) {
        lex( line - std::min( line, lex_back ), line );
        return state;
    }
    const std::uint64_t version = model_->version();
    if( marks_.model != model_ || marks_.language != language_ ) {
        marks_ = { .model = model_, .version = version, .language = language_, .states = {} };
    } else if( marks_.version != version ) {
        // A mark is kept while every line above it is as it was.
        const std::size_t same = model_->unchanged_lines( marks_.version );
        marks_.states.resize( std::min( marks_.states.size(), ( same / mark_every ) + 1 ) );
        marks_.version = version;
    }
    if( marks_.states.empty() ) {
        marks_.states.emplace_back(); // the first line starts in code
    }
    const std::size_t wanted = line / mark_every;
    while( marks_.states.size() <= wanted ) {
        const std::size_t from = ( marks_.states.size() - 1 ) * mark_every;
        state = marks_.states.back();
        lex( from, from + mark_every );
        marks_.states.push_back( state );
    }
    state = marks_.states[wanted];
    lex( wanted * mark_every, line );
    return state;
}

void CodeView::lex_view( std::size_t first, std::size_t last ) const
{
    const std::uint64_t version = model_->version();
    const bool same_text =
        lexed_.model == model_ && lexed_.version == version && lexed_.language == language_;
    if( same_text && lexed_.first == first && lexed_.last == last && !lexed_.starts.empty() ) {
        return;
    }
    Lexed next{ .model = model_,
                .version = version,
                .language = language_,
                .first = first,
                .last = last,
                .starts = {},
                .spans = {},
                .states = {} };
    next.starts.reserve( last - first + 1 );
    next.states.reserve( last - first + 1 );
    LexState state{};
    std::size_t i = first;
    if( same_text && !lexed_.starts.empty() && first >= lexed_.first && first < lexed_.last ) {
        // Scrolled down (or the bottom moved): the lines still in view kept.
        const std::size_t kept = std::min( last, lexed_.last );
        const auto from = static_cast<std::ptrdiff_t>( lexed_.starts[first - lexed_.first] );
        const auto to = static_cast<std::ptrdiff_t>( lexed_.starts[kept - lexed_.first] );
        next.spans.assign( lexed_.spans.begin() + from, lexed_.spans.begin() + to );
        for( ; i < kept; ++i ) {
            const std::size_t k = i - lexed_.first;
            next.starts.push_back( lexed_.starts[k] - static_cast<std::uint32_t>( from ) );
            next.states.push_back( lexed_.states[k] );
        }
        state = lexed_.states[kept - lexed_.first];
    } else {
        state = state_at( first );
    }
    for( ; i < last; ++i ) {
        next.starts.push_back( static_cast<std::uint32_t>( next.spans.size() ) );
        next.states.push_back( state );
        lex_line( language_, model_->line( i ), state, next.spans );
    }
    next.starts.push_back( static_cast<std::uint32_t>( next.spans.size() ) );
    next.states.push_back( state );
    lexed_ = std::move( next );
}

void CodeView::paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const
{
    const gui::CodeStyle &style = skin.code_style( style_ );
    const gui::Rectangle whole{ x, y, width(), height() };
    painter.push_clip( whole );
    painter.fill_rectangle( whole, style.background );
    painter.fill_rectangle( { x, y, gutter_, height() }, style.gutter );
    if( model_ == nullptr || glyphs_ == nullptr || prepared_ == 0 ) {
        painter.pop_clip();
        return;
    }

    const auto [first, last] = in_view();
    const auto [first_row, last_row] = rows_in_view();
    const float text_left = x + gutter_;
    const float left = text_left - scroll_x_;
    const auto first_column = static_cast<std::size_t>( std::max( 0.0F, scroll_x_ / cell_w_ ) );
    const std::size_t columns = static_cast<std::size_t>( ( width() - gutter_ ) / cell_w_ ) + 2;
    const std::size_t tab = tab_width_;
    const bool wrapped = wrapping();
    const std::size_t wrap = wrapped ? wrap_columns() : 0;
    // A row's top; a line's top is its first row's.
    const auto top_of_row = [&]( std::size_t row ) {
        return y + ( static_cast<float>( row ) * line_h_ ) - scroll_y_;
    };
    const auto top_of = [&]( std::size_t i ) { return top_of_row( row_of( i ) ); };
    // Each row in view: `visit( row, line, from, to )`, its line's columns
    // [`from`, `to`) on it (without wrap: the columns in view), drawn
    // `from` cells left of where they would be unwrapped.
    const auto each_row = [&]( const auto &visit ) {
        if( first_row >= last_row ) {
            return;
        }
        std::size_t line = line_of_row( first_row );
        std::size_t start = row_of( line );
        std::size_t next = row_of( line + 1 );
        for( std::size_t row = first_row; row < last_row; ++row ) {
            while( row >= next && line + 1 < lines() ) {
                ++line;
                start = next;
                next = row_of( line + 1 );
            }
            if( wrapped ) {
                const std::size_t k = row - start;
                visit( row, line, k * wrap,
                       row + 1 == next ? std::numeric_limits<std::size_t>::max()
                                       : ( k + 1 ) * wrap );
            } else {
                visit( row, line, first_column, first_column + columns );
            }
        }
    };
    // Where a column of a row is drawn: unwrapped, as scrolled; wrapped, from the row's start.
    const auto column_x = [&]( std::size_t column, std::size_t from ) {
        return wrapped ? text_left + ( static_cast<float>( column - from ) * cell_w_ )
                       : left + ( static_cast<float>( column ) * cell_w_ );
    };

    // Every glyph in view rendered first (again, if the atlas started again
    // part way), then sent up once, then drawn.
    for( int pass = 0; pass < 2; ++pass ) {
        const std::uint32_t generation = glyphs_->generation();
        each_row( [&]( std::size_t row, std::size_t i, std::size_t from, std::size_t to ) {
            const std::string_view line = model_->line( i );
            const std::size_t wide =
                each_glyph( line, from, to, tab, [&]( char32_t code, std::size_t, std::size_t ) {
                    static_cast<void>( glyphs_->glyph( code, {} ) );
                } );
            // Walked only as far as the view: a line going on past it is
            // taken as wide as its bytes (about its columns), not walked.
            if( !wrapped ) {
                widest_ = std::max( widest_, wide < to ? wide : line.size() );
            }
            if( row == row_of( i ) ) {
                for( const char digit : std::to_string( i + 1 ) ) {
                    static_cast<void>( glyphs_->glyph( static_cast<char32_t>( digit ), {} ) );
                }
            }
            if( const Fold *fold = fold_after( i );
                fold != nullptr && row + 1 == row_of( i + 1 ) ) {
                static_cast<void>( glyphs_->glyph( fold_mark, {} ) );
                for( const char digit : std::to_string( fold->lines ) ) {
                    static_cast<void>( glyphs_->glyph( static_cast<char32_t>( digit ), {} ) );
                }
            }
        } );
        for( std::size_t at = 0; at < composition_.size(); ) {
            const auto [code, length] = decode( composition_, at );
            static_cast<void>( glyphs_->glyph( code, {} ) );
            at += length;
        }
        if( !wrapped ) {
            static_cast<void>( glyphs_->glyph( more_right_mark, {} ) );
            static_cast<void>( glyphs_->glyph( more_left_mark, {} ) );
        }
        if( glyphs_->generation() == generation ) {
            break;
        }
    }
    glyphs_->upload();

    // The current line's band, across the text and the gutter.
    if( current_ >= first && current_ < last ) {
        const auto taken = static_cast<float>( row_of( current_ + 1 ) - row_of( current_ ) );
        painter.fill_rectangle( { x, top_of( current_ ), width(), taken * line_h_ },
                                style.current_line );
    }
    // The line a debugger stopped at: its own band, over that one.
    if( execution_ >= first && execution_ < last ) {
        const auto taken = static_cast<float>( row_of( execution_ + 1 ) - row_of( execution_ ) );
        painter.fill_rectangle( { x, top_of( execution_ ), width(), taken * line_h_ },
                                style.execution_line );
    }

    // The text, clipped clear of the gutter: the selection, the guides, then the glyphs.
    painter.push_clip( { text_left, y, std::max( 0.0F, width() - gutter_ ), height() } );
    if( has_selection() ) {
        const gui::TextPosition from = std::min( anchor_, caret_ );
        const gui::TextPosition to = std::max( anchor_, caret_ );
        each_row(
            [&]( std::size_t row, std::size_t i, std::size_t from_column, std::size_t to_column ) {
                if( i < from.line || i > to.line ) {
                    return;
                }
                const std::string_view line = model_->line( i );
                std::size_t start = i == from.line ? column_of( line, from.column, tab ) : 0;
                // A line selected through its end: its break too, a cell of it.
                std::size_t stop = i == to.line ? column_of( line, to.column, tab )
                                                : column_of( line, line.size(), tab ) + 1;
                if( wrapped ) {
                    start = std::max( start, from_column );
                    stop = std::min( stop, to_column );
                    if( stop <= start ) {
                        return;
                    }
                }
                painter.fill_rectangle(
                    { column_x( start, from_column ), top_of_row( row ),
                      static_cast<float>( stop - std::min( start, stop ) ) * cell_w_, line_h_ },
                    style.selection );
            } );
    }
    const float rule = std::max( 1.0F / pixels_per_unit_, 1.0F );
    std::size_t carried = 0; // a blank line's guides: the line above's
    lex_view( first, last );
    each_row( [&]( std::size_t row, std::size_t i, std::size_t from, std::size_t to ) {
        const std::string_view line = model_->line( i );
        const float top = top_of_row( row );
        // The indent's guides, on a line's first row.
        if( row == row_of( i ) ) {
            std::size_t indent = indent_of( line, tab );
            if( indent == std::string_view::npos ) {
                indent = carried;
            } else {
                carried = indent;
            }
            for( std::size_t level = 0; level < indent && level < to; level += tab ) {
                painter.fill_rectangle( { column_x( level, from ), top, rule, line_h_ },
                                        style.indent_guide );
            }
        }
        // Its colours: the lexer's spans, in order, walked with the glyphs.
        const std::size_t k = i - first;
        const std::span<const TokenSpan> spans =
            std::span<const TokenSpan>( lexed_.spans )
                .subspan( lexed_.starts[k], lexed_.starts[k + 1] - lexed_.starts[k] );
        std::size_t next = 0;
        each_glyph( line, from, to, tab,
                    [&]( char32_t code, std::size_t column, std::size_t byte ) {
                        while( next < spans.size() && spans[next].end <= byte ) {
                            ++next;
                        }
                        const bool in = next < spans.size() && spans[next].begin <= byte;
                        paint_glyph( painter, code, column_x( column, from ), top,
                                     in ? color_of( style, spans[next].kind ) : style.text );
                    } );
        // A folded run after the line: "⋯ n" past its end, on its last row.
        if( const Fold *fold = fold_after( i ); fold != nullptr && row + 1 == row_of( i + 1 ) ) {
            float at = column_x( column_of( line, line.size(), tab ) + 1, from );
            paint_glyph( painter, fold_mark, at, top, style.line_number );
            at += 2.0F * cell_w_;
            for( const char digit : std::to_string( fold->lines ) ) {
                paint_glyph( painter, static_cast<char32_t>( digit ), at, top, style.line_number );
                at += cell_w_;
            }
        }
    } );
    // The problems, underlined: from their start to their end (a cell at least).
    const auto severity_color = [&]( std::uint8_t severity ) {
        return severity == 1 ? style.error : severity == 2 ? style.warning : style.note;
    };
    if( !diagnostics_.empty() ) {
        each_row( [&]( std::size_t row, std::size_t i, std::size_t from, std::size_t to ) {
            for( const LspDiagnostic &d : diagnostics_ ) {
                if( i < d.from.line || i > d.to.line ) {
                    continue;
                }
                const std::string_view line = model_->line( i );
                std::size_t start = i == d.from.line ? column_of( line, d.from.column, tab ) : 0;
                std::size_t stop = i == d.to.line ? column_of( line, d.to.column, tab )
                                                  : column_of( line, line.size(), tab );
                stop = std::max( stop, start + 1 );
                if( wrapped ) {
                    start = std::max( start, from );
                    stop = std::min( stop, to );
                    if( stop <= start ) {
                        continue;
                    }
                }
                painter.fill_rectangle(
                    { column_x( start, from ), top_of_row( row ) + line_h_ - ( 2.0F * rule ),
                      static_cast<float>( stop - start ) * cell_w_, 2.0F * rule },
                    severity_color( d.severity ) );
            }
        } );
    }
    // The caret (what is being composed at it, underlined, then the bar).
    const auto [caret_row, caret_column] = place( caret_ );
    if( focused_ && editable() && caret_row >= first_row && caret_row < last_row ) {
        float at = column_x( caret_column, 0 );
        const float top = top_of_row( caret_row );
        if( !composition_.empty() ) {
            const float start = at;
            for( std::size_t k = 0; k < composition_.size(); ) {
                const auto [code, length] = decode( composition_, k );
                paint_glyph( painter, code, at, top, style.caret );
                at += static_cast<float>( term::detail::char_width( code ) ) * cell_w_;
                k += length;
            }
            painter.fill_rectangle( { start, top + line_h_ - rule, at - start, rule },
                                    style.caret );
        }
        if( !ghost_.empty() && composition_.empty() && !has_selection() ) {
            // Faint, in the look's ghost colour: what a key would put in here.
            const graphics::Color faint = style.ghost;
            float ghost_at = at;
            for( std::size_t k = 0; k < ghost_.size(); ) {
                const auto [code, length] = decode( ghost_, k );
                paint_glyph( painter, code, ghost_at, top, faint );
                ghost_at += static_cast<float>( term::detail::char_width( code ) ) * cell_w_;
                k += length;
            }
        }
        if( shape_ == CaretShape::block ) {
            // A cell, see-through, its character showing through it.
            graphics::Color block = style.caret;
            block.alpha *= 0.55F;
            painter.fill_rectangle( { at, top, cell_w_, line_h_ }, block );
        } else if( shape_ == CaretShape::underline ) {
            painter.fill_rectangle( { at, top + line_h_ - ( 2.0F * rule ), cell_w_, 2.0F * rule },
                                    style.caret );
        } else if( !has_selection() ) {
            painter.fill_rectangle( { at, top, std::max( rule, cell_w_ * 0.15F ), line_h_ },
                                    style.caret );
        }
    }
    // Unwrapped, a line with more past either edge: a mark in the edge's cell,
    // over what is under it, so a long line never just runs off unseen.
    if( !wrapped ) {
        const float text_width = width() - gutter_;
        const auto edge = static_cast<std::size_t>( ( scroll_x_ + text_width ) / cell_w_ );
        const auto hidden_left = static_cast<std::size_t>( scroll_x_ / cell_w_ );
        // How far past the edge to look for a character (spaces draw nothing).
        constexpr std::size_t look_past = 64;
        each_row( [&]( std::size_t row, std::size_t i, std::size_t, std::size_t ) {
            const std::string_view line = model_->line( i );
            const float top = top_of_row( row );
            bool right = false;
            static_cast<void>(
                each_glyph( line, edge, edge + look_past, tab,
                            [&]( char32_t, std::size_t, std::size_t ) { right = true; } ) );
            bool left_more = false;
            if( hidden_left > 0 ) {
                static_cast<void>(
                    each_glyph( line, 0, hidden_left, tab,
                                [&]( char32_t, std::size_t, std::size_t ) { left_more = true; } ) );
            }
            if( right ) {
                const float at = text_left + text_width - cell_w_;
                painter.fill_rectangle( { at, top, cell_w_, line_h_ }, style.background );
                paint_glyph( painter, more_right_mark, at, top, style.line_number );
            }
            if( left_more ) {
                painter.fill_rectangle( { text_left, top, cell_w_, line_h_ }, style.background );
                paint_glyph( painter, more_left_mark, text_left, top, style.line_number );
            }
        } );
    }
    // The selection's handles: a square under each end, for a finger to drag.
    // With a key sink, only over a touch selection (Vim's own visual mode,
    // made with keys, has none).
    if( has_selection() && editable() && ( sink_ == nullptr || touch_selected_ ) ) {
        const float size = std::max( 10.0F, line_h_ * 0.6F );
        for( const gui::TextPosition end : { anchor_, caret_ } ) {
            const std::size_t row = place( end ).first;
            if( row < first_row || row >= last_row ) {
                continue;
            }
            const auto [hx, hy] = handle_at( end );
            painter.fill_rectangle( { x + hx - ( size * 0.5F ), y + hy, size, size }, style.caret );
        }
    }
    painter.pop_clip();

    // A problem's line: a mark at the gutter's left edge, the worst's colour.
    std::size_t marked = std::numeric_limits<std::size_t>::max();
    for( const LspDiagnostic &d : diagnostics_ ) {
        if( d.from.line == marked || d.from.line < first || d.from.line >= last ||
            row_of( d.from.line ) < first_row ||
            row_of( d.from.line + 1 ) == row_of( d.from.line ) ) {
            continue;
        }
        marked = d.from.line;
        const float mark_w = std::max( 3.0F, cell_w_ * 0.4F );
        painter.fill_rectangle( { x, top_of( d.from.line ), mark_w, line_h_ },
                                severity_color( d.severity ) );
        // A line whose problem has a fix: a small plus beside the mark, in
        // the gutter's left pad (nothing else is drawn there).
        if( std::ranges::any_of( diagnostics_, [&]( const LspDiagnostic &other ) {
                return other.from.line == d.from.line && !other.fixes.empty();
            } ) ) {
            const float arm = std::max( 3.0F, ( cell_w_ - mark_w ) * 0.6F );
            const float thick = std::max( 1.0F, rule * 1.5F );
            const float cx = x + mark_w + ( ( cell_w_ - mark_w ) * 0.5F );
            const float cy = top_of( d.from.line ) + ( line_h_ * 0.5F );
            painter.fill_rectangle( { cx - ( arm * 0.5F ), cy - ( thick * 0.5F ), arm, thick },
                                    severity_color( d.severity ) );
            painter.fill_rectangle( { cx - ( thick * 0.5F ), cy - ( arm * 0.5F ), thick, arm },
                                    severity_color( d.severity ) );
        }
    }
    // The line numbers, right-aligned in the gutter: they do not scroll across.
    // A breakpoint's on its colour, as wide as the numbers, in the code's ground.
    const float numbers_right = x + gutter_ - ( gutter_pad * cell_w_ );
    const float mark_left = x + std::max( 3.0F, cell_w_ * 0.4F ) + ( 0.5F * cell_w_ );
    auto breakpoint = std::ranges::lower_bound( breakpoints_, first );
    for( std::size_t i = first; i < last; ++i ) {
        if( row_of( i ) < first_row || row_of( i + 1 ) == row_of( i ) ) {
            continue; // its first row above the view, or hidden
        }
        while( breakpoint != breakpoints_.end() && *breakpoint < i ) {
            ++breakpoint;
        }
        const bool marked_here = breakpoint != breakpoints_.end() && *breakpoint == i;
        if( marked_here ) {
            painter.fill_rectangle( { mark_left, top_of( i ) + rule,
                                      numbers_right + ( 0.5F * cell_w_ ) - mark_left,
                                      line_h_ - ( 2.0F * rule ) },
                                    style.breakpoint );
        }
        const std::string number = std::to_string( i + 1 );
        float at = numbers_right - ( static_cast<float>( number.size() ) * cell_w_ );
        for( const char digit : number ) {
            paint_glyph( painter, static_cast<char32_t>( digit ), at, top_of( i ),
                         marked_here     ? style.background
                         : i == current_ ? style.current_number
                                         : style.line_number );
            at += cell_w_;
        }
    }
    painter.pop_clip();
}

bool CodeView::pointer_event( const gui::PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    const auto sample = [&] {
        samples_[sampled_ % samples_.size()] = { clock_, event.x, event.y };
        ++sampled_;
    };
    switch( event.action ) {
        case gui::PointerAction::down: {
            if( !contains( event.x, event.y ) ) {
                return false;
            }
            finger_ = event.pointer_id;
            down_x_ = event.x;
            down_y_ = event.y;
            down_scroll_x_ = scroll_x_;
            down_scroll_y_ = scroll_y_;
            moved_ = false;
            held_ = 0.0;
            pressed_long_ = false;
            dragging_ = 0;
            velocity_x_ = velocity_y_ = 0.0F; // a finger down stops a fling
            sampled_ = 0;
            sample();
            // On a selection's handle: that end is dragged. With a key sink
            // (Vim keys), only a touch selection's: visual mode made with
            // keys draws no handles, and a drag there scrolls.
            if( has_selection() && ( sink_ == nullptr || touch_selected_ ) ) {
                const float reach = std::max( 24.0F, line_h_ );
                const auto near = [&]( gui::TextPosition at ) {
                    const auto [hx, hy] = handle_at( at );
                    return std::abs( event.x - hx ) < reach && event.y > hy - line_h_ &&
                           event.y < hy + reach;
                };
                dragging_ = near( caret_ ) ? 2 : near( anchor_ ) ? 1 : 0;
            }
            return true;
        }
        case gui::PointerAction::move:
            if( finger_ != event.pointer_id ) {
                return false;
            }
            if( std::abs( event.x - down_x_ ) > slop || std::abs( event.y - down_y_ ) > slop ) {
                moved_ = true;
            }
            if( dragging_ != 0 || ( pressed_long_ && editable() ) ) {
                // A handle, or a held finger, moves its end of the selection
                // (the handle sits under the line: the finger is above it).
                const gui::TextPosition at =
                    position_at( event.x, event.y - ( dragging_ != 0 ? line_h_ * 0.5F : 0.0F ) );
                if( dragging_ == 1 ) {
                    anchor_ = text_->clamp( at );
                } else {
                    const gui::TextPosition anchor = anchor_;
                    caret_ = text_->clamp( at );
                    anchor_ = anchor;
                    current_ = caret_.line;
                }
                bar_wanted_ = false;
                invalidate_layout();
            } else if( moved_ ) {
                set_scroll( down_scroll_x_ - ( event.x - down_x_ ),
                            down_scroll_y_ - ( event.y - down_y_ ) );
            }
            sample();
            return true;
        case gui::PointerAction::up: {
            if( finger_ != event.pointer_id ) {
                return false;
            }
            finger_.reset();
            if( dragging_ != 0 || pressed_long_ ) {
                dragging_ = 0;
                pressed_long_ = false;
                bar_wanted_ = editable(); // the bar again, over the selection
                tell_sink_selected();     // the editor's selection now (Vim's visual mode)
                invalidate_layout();
                return true;
            }
            if( !moved_ ) {
                if( tap_fold( event.x, event.y ) ) {
                    return true;
                }
                const gui::TextPosition at = position_at( event.x, event.y );
                if( event.x < gutter_ && diagnostic_tapped_ != nullptr &&
                    std::ranges::any_of(
                        diagnostics_,
                        [&]( const LspDiagnostic &d ) { return d.from.line == at.line; } ) ) {
                    diagnostic_tapped_( diagnostic_context_, *this, at.line );
                    return true;
                }
                if( event.x < gutter_ && gutter_tapped_ != nullptr ) {
                    gutter_tapped_( gutter_context_, *this, at.line );
                    return true;
                }
                // The keyboard comes with a tap on text that is typed into,
                // not a scroll (keyboard_on_focus), nor a link or a list's
                // entry (the sink's keyboard_on_tap).
                if( editable() && ( sink_ == nullptr || sink_->keyboard_on_tap() ) ) {
                    if( gui::TextInputHost *host = gui::text_input_host_of( *this ) ) {
                        host->show_keyboard( true );
                    }
                }
                if( sink_ != nullptr && touch_selected_ ) {
                    // A tap ends a touch selection: the cursor there, out of
                    // visual mode (not a link followed).
                    touch_selected_ = false;
                    bar_wanted_ = false;
                    sink_->selected( at, at );
                } else if( sink_ != nullptr ) {
                    sink_->tapped( at );
                } else if( editable() ) {
                    // The caret at the nearest character's edge.
                    set_caret( at );
                    goal_.reset();
                } else {
                    set_current_line( at.line );
                }
                return true;
            }
            // The fling: how fast the finger went over its last moves.
            sample();
            const std::size_t kept = std::min( sampled_, samples_.size() );
            const Sample &newest = samples_[( sampled_ - 1 ) % samples_.size()];
            const Sample *oldest = &newest;
            for( std::size_t k = 1; k < kept; ++k ) {
                const Sample &s = samples_[( sampled_ - 1 - k ) % samples_.size()];
                if( newest.at - s.at > fling_window ) {
                    break;
                }
                oldest = &s;
            }
            const auto span = static_cast<float>( newest.at - oldest->at );
            if( span > 0.0F && !reduce_motion_ ) { // motion reduced: it stops where it lifts
                velocity_x_ = -( newest.x - oldest->x ) / span;
                velocity_y_ = -( newest.y - oldest->y ) / span;
                if( std::hypot( velocity_x_, velocity_y_ ) < fling_stop ) {
                    velocity_x_ = velocity_y_ = 0.0F;
                }
            }
            return true;
        }
        case gui::PointerAction::cancel:
            finger_.reset();
            dragging_ = 0;
            return false;
    }
    return false;
}

bool CodeView::key_down( app::Key key, app::KeyModifiers modifiers )
{
    if( !enabled() || model_ == nullptr ) {
        return false;
    }
    if( sink_ != nullptr ) {
        touch_selected_ = false; // a key takes it from here (Vim's y, d, c)
        return sink_->key( key, modifiers );
    }
    if( key == app::Key::escape && snippet_active() ) {
        end_snippet(); // the form left as it is, its stops forgotten
        anchor_ = caret_;
        request_frame();
        return true;
    }
    const std::size_t last = lines() - 1;
    const auto page = static_cast<std::size_t>( std::max( 1.0F, height() / line_h_ ) - 1.0F );
    if( !editable() ) {
        switch( key ) {
            case app::Key::up:
                set_current_line( current_ - std::min<std::size_t>( current_, 1 ) );
                return true;
            case app::Key::down:
                set_current_line( std::min( last, current_ + 1 ) );
                return true;
            case app::Key::page_up:
                set_current_line( current_ - std::min( current_, page ) );
                return true;
            case app::Key::page_down:
                set_current_line( std::min( last, current_ + page ) );
                return true;
            default:
                return false;
        }
    }
    const bool extend = modifiers.shift;
    const std::string_view line = text_->line( caret_.line );
    if( modifiers.control ) {
        switch( key ) {
            case app::Key::left:
                move_to( word_before( *model_, caret_ ), extend );
                goal_.reset();
                return true;
            case app::Key::right:
                move_to( word_after( *model_, caret_ ), extend );
                goal_.reset();
                return true;
            case app::Key::home:
                move_to( {}, extend );
                goal_.reset();
                return true;
            case app::Key::end:
                move_to( { last, text_->line( last ).size() }, extend );
                goal_.reset();
                return true;
            case app::Key::backspace:
            case app::Key::delete_key: {
                if( erase_selection() ) {
                    changed( caret_ );
                    return true;
                }
                const gui::TextPosition to = key == app::Key::backspace
                                                 ? word_before( *model_, caret_ )
                                                 : word_after( *model_, caret_ );
                if( to != caret_ ) {
                    const gui::TextPosition from = std::min( to, caret_ );
                    text_->erase( from, std::max( to, caret_ ) );
                    changed( from );
                }
                return true;
            }
            default:
                break;
        }
    }
    switch( key ) {
        case app::Key::left:
            if( has_selection() && !extend ) {
                set_caret( std::min( anchor_, caret_ ) );
            } else if( caret_.column > 0 ) {
                move_to( { caret_.line, previous_char( line, caret_.column ) }, extend );
            } else if( caret_.line > 0 ) {
                move_to( { caret_.line - 1, text_->line( caret_.line - 1 ).size() }, extend );
            }
            goal_.reset();
            return true;
        case app::Key::right:
            if( has_selection() && !extend ) {
                set_caret( std::max( anchor_, caret_ ) );
            } else if( caret_.column < line.size() ) {
                move_to( { caret_.line, next_char( line, caret_.column ) }, extend );
            } else if( caret_.line < last ) {
                move_to( { caret_.line + 1, 0 }, extend );
            }
            goal_.reset();
            return true;
        case app::Key::up:
            move_lines( -1, extend );
            return true;
        case app::Key::down:
            move_lines( 1, extend );
            return true;
        case app::Key::page_up:
            move_lines( -static_cast<std::ptrdiff_t>( page ), extend );
            return true;
        case app::Key::page_down:
            move_lines( static_cast<std::ptrdiff_t>( page ), extend );
            return true;
        case app::Key::home: {
            // To the first non-blank, then to the very start (as editors do).
            const std::size_t first = std::min( line.find_first_not_of( " \t" ), line.size() );
            move_to( { caret_.line, caret_.column == first ? 0 : first }, extend );
            goal_.reset();
            return true;
        }
        case app::Key::end:
            move_to( { caret_.line, line.size() }, extend );
            goal_.reset();
            return true;
        case app::Key::enter:
            new_line();
            return true;
        case app::Key::tab:
            if( modifiers.shift || ( has_selection() && anchor_.line != caret_.line ) ) {
                indent_lines( modifiers.shift );
                return true;
            }
            insert( indent_tabs_
                        ? std::string( 1, '\t' )
                        : std::string( tab_width_ - ( column_of( line, caret_.column, tab_width_ ) %
                                                      tab_width_ ),
                                       ' ' ) );
            return true;
        case app::Key::backspace:
            if( erase_selection() ) {
                changed( caret_ );
            } else if( !closers_.empty() && closers_.back().at == caret_ && caret_.column > 0 &&
                       caret_.column < line.size() &&
                       line[caret_.column] == closers_.back().closer &&
                       closing_of( line[caret_.column - 1] ) == closers_.back().closer ) {
                // Between a pair just typed: both go.
                const gui::TextPosition from{ caret_.line, caret_.column - 1 };
                text_->erase( from, { caret_.line, caret_.column + 1 } );
                changed( from );
            } else if( caret_.column > 0 ) {
                const gui::TextPosition from{ caret_.line, previous_char( line, caret_.column ) };
                text_->erase( from, caret_ );
                changed( from );
            } else if( caret_.line > 0 ) {
                const gui::TextPosition from{ caret_.line - 1,
                                              text_->line( caret_.line - 1 ).size() };
                text_->erase( from, caret_ );
                changed( from );
            }
            return true;
        case app::Key::delete_key:
            if( erase_selection() ) {
                // what was selected is gone: told below
            } else if( caret_.column < line.size() ) {
                text_->erase( caret_, { caret_.line, next_char( line, caret_.column ) } );
            } else if( caret_.line < last ) {
                text_->erase( caret_, { caret_.line + 1, 0 } );
            } else {
                return true;
            }
            changed( caret_ );
            return true;
        default:
            return false;
    }
}

void CodeView::indent_lines( bool out )
{
    // The lines the selection is on (one ending at a line's start leaves
    // that line out), or the caret's: each a tab width in, or out by a tab
    // or up to a tab width of spaces; one undo step.
    const gui::TextPosition start = std::min( anchor_, caret_ );
    const gui::TextPosition end = std::max( anchor_, caret_ );
    const std::size_t first = start.line;
    const std::size_t last = end.line > first && end.column == 0 ? end.line - 1 : end.line;
    std::string lines;
    std::size_t caret_cut = 0;
    for( std::size_t at = first; at <= last; ++at ) {
        std::string_view line = text_->line( at );
        if( !out ) {
            if( !line.empty() && indent_tabs_ ) {
                lines.push_back( '\t' );
            } else if( !line.empty() ) {
                lines.append( tab_width_, ' ' );
            }
        } else if( !line.empty() && line.front() == '\t' ) {
            line.remove_prefix( 1 );
            caret_cut = at == caret_.line ? 1 : caret_cut;
        } else {
            const std::size_t spaces = std::min<std::size_t>(
                tab_width_, std::min( line.size(), line.find_first_not_of( ' ' ) ) );
            line.remove_prefix( spaces );
            caret_cut = at == caret_.line ? spaces : caret_cut;
        }
        lines.append( line );
        if( at < last ) {
            lines.push_back( '\n' );
        }
    }
    if( lines == text_->range( { first, 0 }, { last, text_->line( last ).size() } ) ) {
        return; // nothing to take out: no undo step for it
    }
    const bool selected = has_selection();
    const gui::TextPosition until =
        text_->replace_range( { first, 0 }, { last, text_->line( last ).size() }, lines );
    if( selected ) {
        changed( until );
        select( { first, 0 }, until );
    } else {
        // Only Shift+Tab comes here with nothing selected: the caret back by what went.
        changed( { caret_.line, caret_.column - std::min( caret_.column, caret_cut ) } );
    }
}

void CodeView::typed( std::string_view text )
{
    // The closers ahead of the caret, kept past the caret's move below.
    std::vector<Closer> closers = std::move( closers_ );
    closers_.clear();
    const gui::TextPosition at = caret_;
    const char c = text.size() == 1 ? text.front() : '\0';
    const char close = auto_close_ ? closing_of( c ) : '\0';
    const std::string_view line = text_->line( at.line );
    if( !has_selection() && !closers.empty() && closers.back().at == at &&
        closers.back().closer == c && at.column < line.size() && line[at.column] == c ) {
        closers.pop_back();
        changed( { at.line, at.column + 1 } );
        closers_ = std::move( closers );
        return;
    }
    if( close != '\0' && has_selection() &&
        ( close != c || anchor_.line == caret_.line ) ) { // quotes round one line only
        // Wrapped: the selection kept, inside the pair; one undo step.
        const gui::TextPosition from = std::min( anchor_, caret_ );
        std::string wrapped( 1, c );
        wrapped += text_->range( from, std::max( anchor_, caret_ ) );
        wrapped.push_back( close );
        const gui::TextPosition end =
            text_->replace_range( from, std::max( anchor_, caret_ ), wrapped );
        const gui::TextPosition inside{ end.line, end.column - 1 };
        changed( inside );
        select( { from.line, from.column + 1 }, inside );
        return;
    }
    if( has_selection() ) {
        insert( text );
        return;
    }
    // A pair where nothing follows but a blank, a closer or a separator,
    // and a quote not right after a word (don't), a backslash or another.
    const char next = at.column < line.size() ? line[at.column] : '\0';
    const char before = at.column > 0 ? line[at.column - 1] : '\0';
    const bool open_after = next == '\0' || next == ' ' || next == '\t' || next == ')' ||
                            next == ']' || next == '}' || next == ',' || next == ';';
    const bool quote_ok =
        close != c || ( word_kind( before ) != 1 && before != '\\' && before != c );
    const bool paired = close != '\0' && open_after && quote_ok;
    if( paired ) {
        const std::array<char, 2> pair{ c, close };
        static_cast<void>( text_->insert( at, std::string_view( pair.data(), pair.size() ) ) );
        changed( { at.line, at.column + 1 } );
    } else {
        insert( text );
        if( text.find( '\n' ) != std::string_view::npos ) {
            return; // the closers' line split: they go
        }
    }
    for( Closer &closer : closers ) {
        closer.at.column += paired ? 2 : text.size();
    }
    if( paired ) {
        closers.push_back( { .at = caret_, .closer = close } );
    }
    closers_ = std::move( closers );
}

bool CodeView::key_text( std::string_view text, app::KeyModifiers modifiers )
{
    // A form's stops: Alt and the ghost's key on, Alt and the back key back
    // (a ghost shown takes the first, below).
    if( snippet_active() && ghost_.empty() && modifiers.alt && !modifiers.control &&
        !modifiers.meta && text.size() == 1 ) {
        const char key = static_cast<char>( text[0] | 0x20 );
        if( key == ( ghost_key_ | 0x20 ) ) {
            static_cast<void>( next_stop() );
            return true;
        }
        if( key == ( back_key_ | 0x20 ) ) {
            static_cast<void>( previous_stop() );
            return true;
        }
    }
    if( !ghost_.empty() && ghost_taken_ != nullptr && enabled() && modifiers.alt &&
        !modifiers.control && !modifiers.meta && text.size() == 1 &&
        ( text[0] | 0x20 ) == ( ghost_key_ | 0x20 ) ) {
        ghost_taken_( ghost_context_, *this );
        return true;
    }
    if( sink_ != nullptr && enabled() ) {
        touch_selected_ = false;
        return sink_->text( text, modifiers );
    }
    if( !enabled() || !editable() || !modifiers.control ) {
        return false;
    }
    if( text == "z" || text == "Z" ) {
        return modifiers.shift ? redo() : undo();
    }
    if( text == "y" || text == "Y" ) {
        return redo();
    }
    if( text == "a" || text == "A" ) {
        select_all();
        return true;
    }
    if( text == "c" || text == "C" ) {
        return copy();
    }
    if( text == "x" || text == "X" ) {
        return cut();
    }
    if( text == "v" || text == "V" ) {
        return paste();
    }
    if( text == "s" || text == "S" ) {
        if( save_ != nullptr ) {
            save_( save_context_, *this );
        }
        return true;
    }
    return false;
}

bool CodeView::text_input( std::string_view text )
{
    if( sink_ != nullptr && enabled() && !text.empty() ) {
        touch_selected_ = false;
        composition_.clear();
        return sink_->text( text, {} );
    }
    if( !enabled() || !editable() || text.empty() ) {
        return false;
    }
    composition_.clear();
    if( text == "\n" || text == "\r" || text == "\r\n" ) {
        new_line();
    } else if( text.find( '\r' ) != std::string_view::npos ) {
        // A paste a keyboard typed (Android's Ctrl+V, a clipboard strip):
        // its "\r\n"s one line break each, as the view's own Paste has them.
        insert( lines_ended( text ) );
    } else {
        typed( text );
    }
    return true;
}

bool CodeView::text_editing( std::string_view text, int, int )
{
    if( !enabled() || !editable() ) {
        return false;
    }
    composition_.assign( text );
    return true;
}

void CodeView::focus_changed( bool focused )
{
    focused_ = focused;
    if( !focused ) {
        composition_.clear();
    }
}

} // namespace sq::code
