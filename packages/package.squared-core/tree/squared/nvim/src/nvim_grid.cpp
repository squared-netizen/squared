module sq.nvim;

import std;

namespace sq::nvim
{

namespace
{

/// The most messages kept: what a strip shows is the newest few.
constexpr std::size_t most_messages = 20;

using data::JsonValue;
using Array = JsonValue::Array;

/// The most a grid's size or place can be: 16 bits, as sq.term's.
constexpr std::int64_t most = std::numeric_limits<std::uint16_t>::max();

[[nodiscard]] std::optional<std::int64_t> whole( const JsonValue &value ) noexcept
{
    if( const std::int64_t *s = value.signed_integer_if() ) {
        return *s;
    }
    if( const std::uint64_t *u = value.unsigned_integer_if() ) {
        if( *u <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
            return static_cast<std::int64_t>( *u );
        }
    }
    return std::nullopt;
}

/// Argument `i` of an event's tuple, as a whole number in [0, limit].
[[nodiscard]] std::optional<std::int64_t>
arg( const Array &args, std::size_t i, std::int64_t low = 0, std::int64_t high = most ) noexcept
{
    if( i >= args.size() ) {
        return std::nullopt;
    }
    const std::optional<std::int64_t> n = whole( args[i] );
    return n && *n >= low && *n <= high ? n : std::nullopt;
}

/// nvim's colour (0xRRGGBB); none for -1 or anything else.
[[nodiscard]] std::optional<term::Rgb> colour( const JsonValue *value ) noexcept
{
    if( value == nullptr ) {
        return std::nullopt;
    }
    const std::optional<std::int64_t> n = whole( *value );
    if( !n || *n < 0 || *n > 0xFFFFFF ) {
        return std::nullopt;
    }
    const auto v = static_cast<std::uint32_t>( *n );
    return term::Rgb{ static_cast<std::uint8_t>( v >> 16U ), static_cast<std::uint8_t>( v >> 8U ),
                      static_cast<std::uint8_t>( v ) };
}

[[nodiscard]] bool flag( const JsonValue &map, std::string_view key ) noexcept
{
    const JsonValue *v = map.find( key );
    const bool *on = v != nullptr ? v->boolean_if() : nullptr;
    return on != nullptr && *on;
}

/// A cell's text: its first scalar ("" is a wide character's tail, 0).
[[nodiscard]] char32_t first_scalar( std::string_view text ) noexcept
{
    term::detail::Utf8Decoder decoder;
    for( const char c : text ) {
        const auto step = decoder.push( static_cast<std::uint8_t>( c ) );
        if( step.step != term::detail::Utf8Decoder::Step::more ) {
            return step.code;
        }
    }
    return text.empty() ? char32_t{ 0 } : term::detail::Utf8Decoder::replacement;
}

} // namespace

void NvimGrid::apply( const JsonValue &events )
{
    const Array *list = events.array_if();
    if( list == nullptr ) {
        ++skipped_;
        return;
    }
    for( const JsonValue &event : *list ) {
        const Array *parts = event.array_if();
        const std::string *name =
            parts != nullptr && !parts->empty() ? ( *parts )[0].string_if() : nullptr;
        if( name == nullptr ) {
            ++skipped_;
            continue;
        }
        // Each event's tuples after its name: one or more calls of it.
        for( std::size_t t = 1; t < parts->size(); ++t ) {
            const Array *args = ( *parts )[t].array_if();
            if( args == nullptr ) {
                ++skipped_;
                continue;
            }
            const auto bad = [&] { ++skipped_; };
            if( *name == "grid_line" ) {
                line( *args );
            } else if( *name == "grid_resize" ) {
                const auto width = arg( *args, 1, 1 );
                const auto height = arg( *args, 2, 1 );
                width &&height ? resize( static_cast<std::uint16_t>( *width ),
                                         static_cast<std::uint16_t>( *height ) )
                               : bad();
            } else if( *name == "grid_clear" ) {
                std::ranges::fill( cells_, blank() );
                for( std::uint16_t r = 0; r < rows_; ++r ) {
                    touch( r );
                }
            } else if( *name == "grid_cursor_goto" ) {
                const auto row = arg( *args, 1 );
                const auto column = arg( *args, 2 );
                if( row && column ) {
                    touch( cursor_.row );
                    cursor_ = { static_cast<std::uint16_t>( *column ),
                                static_cast<std::uint16_t>( *row ) };
                    touch( cursor_.row );
                } else {
                    bad();
                }
            } else if( *name == "grid_scroll" ) {
                scroll( *args );
            } else if( *name == "hl_attr_define" ) {
                define( *args );
            } else if( *name == "default_colors_set" ) {
                if( const auto fg = colour( args->empty() ? nullptr : &( *args )[0] ) ) {
                    foreground_ = *fg;
                }
                if( const auto bg = colour( args->size() < 2 ? nullptr : &( *args )[1] ) ) {
                    background_ = *bg;
                }
                for( std::uint16_t r = 0; r < rows_; ++r ) {
                    touch( r ); // the default-coloured cells look different now
                }
            } else if( *name == "mode_info_set" ) {
                modes( *args );
            } else if( *name == "mode_change" ) {
                const std::string *mode = args->empty() ? nullptr : ( *args )[0].string_if();
                const auto index = arg( *args, 1, 0, std::numeric_limits<std::int64_t>::max() );
                if( mode == nullptr ) {
                    bad();
                    continue;
                }
                mode_ = *mode;
                if( index && static_cast<std::size_t>( *index ) < mode_cursors_.size() ) {
                    const ModeCursor &c = mode_cursors_[static_cast<std::size_t>( *index )];
                    shape_ = c.shape;
                    percentage_ = c.percentage;
                }
                touch( cursor_.row );
            } else if( *name == "tabline_update" ) {
                if( !tabline( *args ) ) {
                    bad();
                }
            } else if( *name == "popupmenu_show" ) {
                if( !popup_show( *args ) ) {
                    bad();
                }
            } else if( *name == "popupmenu_select" ) {
                const auto selected = args->empty() ? std::nullopt : whole( ( *args )[0] );
                if( selected ) {
                    popup_.selected = *selected;
                    ++popup_version_;
                } else {
                    bad();
                }
            } else if( *name == "popupmenu_hide" ) {
                if( popup_.shown ) {
                    popup_ = {};
                    ++popup_version_;
                }
            } else if( *name == "cmdline_show" ) {
                if( !cmdline_show( *args ) ) {
                    bad();
                }
            } else if( *name == "cmdline_pos" ) {
                const auto pos = arg( *args, 0, 0, std::numeric_limits<std::int64_t>::max() );
                const auto level = args->size() < 2 ? std::nullopt : whole( ( *args )[1] );
                if( !pos || !level ) {
                    bad();
                } else if( cmdline_.shown && *level == cmdline_.level ) {
                    cmdline_.cursor =
                        std::min( static_cast<std::size_t>( *pos ), cmdline_.text.size() );
                    ++cmdline_version_;
                }
            } else if( *name == "cmdline_hide" ) {
                const auto level = args->empty() ? std::nullopt : whole( ( *args )[0] );
                if( cmdline_.shown && ( !level || *level == cmdline_.level ) ) {
                    cmdline_ = {};
                    ++cmdline_version_;
                }
            } else if( *name == "msg_show" ) {
                if( !message_show( *args ) ) {
                    bad();
                }
            } else if( *name == "msg_history_show" ) {
                if( !message_history( *args ) ) {
                    bad();
                }
            } else if( *name == "msg_clear" ) {
                if( !messages_.empty() ) {
                    messages_.clear();
                    ++messages_version_;
                }
            } else if( *name == "msg_showmode" ) {
                if( !message_line( *args, showmode_ ) ) {
                    bad();
                }
            } else if( *name == "msg_showcmd" ) {
                if( !message_line( *args, showcmd_ ) ) {
                    bad();
                }
            } else if( *name == "msg_ruler" ) {
                if( !message_line( *args, ruler_ ) ) {
                    bad();
                }
            } else if( *name == "flush" ) {
                flushed_ = true;
            }
            // Anything else (option_set, busy_start, hl_group_set, ...): not kept.
        }
    }
}

std::span<const term::Cell> NvimGrid::row( std::uint16_t row ) const noexcept
{
    if( row >= rows_ || cells_.empty() ) {
        return {};
    }
    return std::span<const term::Cell>( cells_ ).subspan( std::size_t{ row } * columns_, columns_ );
}

std::uint32_t NvimGrid::version( std::uint16_t row ) const noexcept
{
    return row < versions_.size() ? versions_[row] : 0;
}

void NvimGrid::touch( std::uint16_t row ) noexcept
{
    if( row < versions_.size() ) {
        versions_[row] = next_version_++;
    }
}

term::Cell NvimGrid::blank() const noexcept
{
    return term::Cell{};
}

term::Cell NvimGrid::cell_of( char32_t code, std::uint64_t highlight ) const
{
    term::Cell cell;
    cell.code = code;
    const auto found = highlights_.find( highlight );
    if( highlight == 0 || found == highlights_.end() ) {
        return cell; // the defaults: their colours are the grid's
    }
    const Highlight &h = found->second;
    cell.attributes = h.attributes;
    if( h.foreground ) {
        cell.foreground = *h.foreground;
        cell.flags.default_foreground = false;
    }
    if( h.background ) {
        cell.background = *h.background;
        cell.flags.default_background = false;
    }
    return cell;
}

void NvimGrid::keep_cells( bool keep ) noexcept
{
    keep_cells_ = keep;
    if( !keep ) {
        cells_ = {};
        versions_ = {};
    }
}

void NvimGrid::resize( std::uint16_t columns, std::uint16_t rows )
{
    if( !keep_cells_ ) {
        columns_ = columns;
        rows_ = rows;
        cursor_.row = std::min<std::uint16_t>( cursor_.row, rows_ - 1 );
        cursor_.column = std::min<std::uint16_t>( cursor_.column, columns_ - 1 );
        return;
    }
    // The cells kept where they fit; nvim redraws what it needs to.
    std::vector<term::Cell> cells( std::size_t{ columns } * rows, blank() );
    for( std::uint16_t r = 0; r < std::min( rows, rows_ ); ++r ) {
        for( std::uint16_t c = 0; c < std::min( columns, columns_ ); ++c ) {
            cells[std::size_t{ r } * columns + c] = cells_[std::size_t{ r } * columns_ + c];
        }
    }
    cells_ = std::move( cells );
    columns_ = columns;
    rows_ = rows;
    versions_.assign( rows, 0 );
    for( std::uint16_t r = 0; r < rows_; ++r ) {
        touch( r );
    }
    cursor_.row = std::min<std::uint16_t>( cursor_.row, rows_ - 1 );
    cursor_.column = std::min<std::uint16_t>( cursor_.column, columns_ - 1 );
}

void NvimGrid::line( const Array &args )
{
    // [grid, row, col_start, cells, wrap]: each cell [text, hl_id?, repeat?];
    // a cell without hl_id has the one before it.
    const auto row = arg( args, 1 );
    const auto column = arg( args, 2 );
    const Array *cells = args.size() > 3 ? args[3].array_if() : nullptr;
    if( !row || !column || cells == nullptr || *row >= rows_ ) {
        ++skipped_;
        return;
    }
    if( !keep_cells_ ) {
        return; // its shape checked; nothing kept
    }
    const auto r = static_cast<std::uint16_t>( *row );
    std::size_t at = static_cast<std::size_t>( *column );
    std::uint64_t highlight = 0;
    term::Cell *out = cells_.data() + std::size_t{ r } * columns_;
    for( const JsonValue &one : *cells ) {
        const Array *cell = one.array_if();
        const std::string *text =
            cell != nullptr && !cell->empty() ? ( *cell )[0].string_if() : nullptr;
        if( text == nullptr ) {
            ++skipped_;
            break;
        }
        if( cell->size() > 1 ) {
            if( const auto id = whole( ( *cell )[1] ); id && *id >= 0 ) {
                highlight = static_cast<std::uint64_t>( *id );
            }
        }
        std::int64_t repeat = 1;
        if( cell->size() > 2 ) {
            repeat = whole( ( *cell )[2] ).value_or( 1 );
        }
        const term::Cell made = cell_of( first_scalar( *text ), highlight );
        for( std::int64_t i = 0; i < repeat && at < columns_; ++i, ++at ) {
            out[at] = made;
            if( text->empty() ) {
                // The right half of a wide character: the cell before is its head.
                out[at].flags.wide_tail = true;
                if( at > 0 ) {
                    out[at - 1].flags.wide = true;
                }
            }
        }
    }
    touch( r );
}

void NvimGrid::scroll( const Array &args )
{
    // [grid, top, bot, left, right, rows, cols]: the region [top, bot) x
    // [left, right) moves up `rows` (down when negative); what it leaves is
    // drawn again by nvim's next grid_line.
    const auto top = arg( args, 1 );
    const auto bottom = arg( args, 2 );
    const auto left = arg( args, 3 );
    const auto right = arg( args, 4 );
    const auto by = arg( args, 5, -most, most );
    if( !top || !bottom || !left || !right || !by || *bottom > rows_ || *right > columns_ ||
        *top >= *bottom || *left >= *right ) {
        ++skipped_;
        return;
    }
    if( !keep_cells_ ) {
        return;
    }
    const auto move_row = [&]( std::int64_t to, std::int64_t from ) {
        for( std::int64_t c = *left; c < *right; ++c ) {
            cells_[static_cast<std::size_t>( to ) * columns_ + static_cast<std::size_t>( c )] =
                cells_[static_cast<std::size_t>( from ) * columns_ + static_cast<std::size_t>( c )];
        }
        touch( static_cast<std::uint16_t>( to ) );
    };
    if( *by > 0 ) {
        for( std::int64_t r = *top; r + *by < *bottom; ++r ) {
            move_row( r, r + *by );
        }
    } else if( *by < 0 ) {
        for( std::int64_t r = *bottom - 1; r + *by >= *top; --r ) {
            move_row( r, r + *by );
        }
    }
}

void NvimGrid::define( const Array &args )
{
    // [id, rgb_attr, cterm_attr, info]: the RGB attributes are the ones kept.
    const auto id = arg( args, 0, 0, std::numeric_limits<std::int64_t>::max() );
    if( !id || args.size() < 2 || args[1].object_if() == nullptr ) {
        ++skipped_;
        return;
    }
    const JsonValue &map = args[1];
    Highlight h;
    h.foreground = colour( map.find( "foreground" ) );
    h.background = colour( map.find( "background" ) );
    h.attributes.bold = flag( map, "bold" );
    h.attributes.italic = flag( map, "italic" );
    h.attributes.underline = flag( map, "underline" ) || flag( map, "undercurl" ) ||
                             flag( map, "underdouble" ) || flag( map, "underdotted" ) ||
                             flag( map, "underdashed" );
    h.attributes.inverse = flag( map, "reverse" );
    h.attributes.crossed_out = flag( map, "strikethrough" );
    h.attributes.blink = flag( map, "blink" );
    h.attributes.conceal = flag( map, "conceal" );
    highlights_[static_cast<std::uint64_t>( *id )] = h;
}

void NvimGrid::modes( const Array &args )
{
    // [cursor_style_enabled, [mode_info, ...]]: each mode's cursor, by index.
    const Array *infos = args.size() > 1 ? args[1].array_if() : nullptr;
    if( infos == nullptr ) {
        ++skipped_;
        return;
    }
    mode_cursors_.clear();
    for( const JsonValue &info : *infos ) {
        ModeCursor c;
        if( const JsonValue *shape = info.find( "cursor_shape" ) ) {
            if( const std::string *s = shape->string_if() ) {
                c.shape = *s == "vertical"     ? CursorShape::vertical
                          : *s == "horizontal" ? CursorShape::horizontal
                                               : CursorShape::block;
            }
        }
        if( const JsonValue *p = info.find( "cell_percentage" ) ) {
            if( const auto n = whole( *p ); n && *n >= 1 && *n <= 100 ) {
                c.percentage = static_cast<std::uint8_t>( *n );
            }
        }
        if( c.shape == CursorShape::block ) {
            c.percentage = 100;
        }
        if( const JsonValue *n = info.find( "name" ) ) {
            if( const std::string *s = n->string_if() ) {
                c.name = *s;
            }
        }
        mode_cursors_.push_back( std::move( c ) );
    }
}

bool NvimGrid::tabline( const Array &args )
{
    // [curtab, tabs, curbuf, buffers]: the current tab, then each one's
    // {"tab": handle, "name": text}. The buffers are not kept.
    const auto current = args.empty() ? std::nullopt : whole( args[0] );
    const Array *list = args.size() < 2 ? nullptr : args[1].array_if();
    if( !current || list == nullptr ) {
        return false;
    }
    std::vector<NvimTab> tabs;
    tabs.reserve( list->size() );
    for( const JsonValue &entry : *list ) {
        const JsonValue *tab = entry.find( "tab" );
        const auto handle = tab == nullptr ? std::nullopt : whole( *tab );
        if( !handle ) {
            return false;
        }
        const JsonValue *name = entry.find( "name" );
        const std::string *text = name == nullptr ? nullptr : name->string_if();
        tabs.push_back( { .handle = *handle, .name = text == nullptr ? std::string() : *text } );
    }
    const bool same = *current == current_tab_ && tabs.size() == tabs_.size() &&
                      std::ranges::equal( tabs, tabs_, []( const NvimTab &a, const NvimTab &b ) {
                          return a.handle == b.handle && a.name == b.name;
                      } );
    if( !same ) {
        tabs_ = std::move( tabs );
        current_tab_ = *current;
        ++tabs_version_;
    }
    return true;
}

bool NvimGrid::popup_show( const Array &args )
{
    // [items, selected, row, col, grid]: each item [word, kind, menu, info].
    const Array *list = args.empty() ? nullptr : args[0].array_if();
    const auto selected = args.size() < 2 ? std::nullopt : whole( args[1] );
    const auto row = arg( args, 2 );
    const auto column = arg( args, 3 );
    if( list == nullptr || !selected || !row || !column ) {
        return false;
    }
    NvimPopup popup{ .shown = true,
                     .items = {},
                     .selected = *selected,
                     .row = static_cast<std::uint16_t>( *row ),
                     .column = static_cast<std::uint16_t>( *column ) };
    popup.items.reserve( list->size() );
    for( const JsonValue &entry : *list ) {
        const Array *parts = entry.array_if();
        if( parts == nullptr ) {
            return false;
        }
        const auto text = [parts]( std::size_t i ) {
            const std::string *s = i < parts->size() ? ( *parts )[i].string_if() : nullptr;
            return s == nullptr ? std::string() : *s;
        };
        popup.items.push_back(
            { .word = text( 0 ), .kind = text( 1 ), .menu = text( 2 ), .info = text( 3 ) } );
    }
    popup_ = std::move( popup );
    ++popup_version_;
    return true;
}

bool NvimGrid::cmdline_show( const Array &args )
{
    // [content, pos, firstc, prompt, indent, level, ...]: content the text's
    // pieces, each [highlight, text, ...].
    const Array *content = args.empty() ? nullptr : args[0].array_if();
    const auto pos = arg( args, 1, 0, std::numeric_limits<std::int64_t>::max() );
    const std::string *first = args.size() < 3 ? nullptr : args[2].string_if();
    const std::string *prompt = args.size() < 4 ? nullptr : args[3].string_if();
    const auto indent = args.size() < 5 ? std::nullopt : whole( args[4] );
    const auto level = args.size() < 6 ? std::nullopt : whole( args[5] );
    if( content == nullptr || !pos || first == nullptr || prompt == nullptr || !indent || !level ) {
        return false;
    }
    NvimCmdline line{ .shown = true,
                      .text = {},
                      .cursor = 0,
                      .first = *first,
                      .prompt = *prompt,
                      .indent = *indent,
                      .level = *level };
    for( const JsonValue &piece : *content ) {
        const Array *parts = piece.array_if();
        const std::string *text =
            parts != nullptr && parts->size() >= 2 ? ( *parts )[1].string_if() : nullptr;
        if( text == nullptr ) {
            return false;
        }
        line.text += *text;
    }
    line.cursor = std::min( static_cast<std::size_t>( *pos ), line.text.size() );
    cmdline_ = std::move( line );
    ++cmdline_version_;
    return true;
}

namespace
{

/// A message's content, [[highlight, text, ...], ...], as its text; nothing
/// when it is not that shape.
[[nodiscard]] std::optional<std::string> joined( const JsonValue &content )
{
    const Array *pieces = content.array_if();
    if( pieces == nullptr ) {
        return std::nullopt;
    }
    std::string out;
    for( const JsonValue &piece : *pieces ) {
        const Array *parts = piece.array_if();
        const std::string *text =
            parts != nullptr && parts->size() >= 2 ? ( *parts )[1].string_if() : nullptr;
        if( text == nullptr ) {
            return std::nullopt;
        }
        out += *text;
    }
    return out;
}

} // namespace

bool NvimGrid::message_show( const Array &args )
{
    // [kind, content, replace_last]
    const std::string *kind = args.empty() ? nullptr : args[0].string_if();
    const auto text = args.size() < 2 ? std::nullopt : joined( args[1] );
    const bool *replace = args.size() < 3 ? nullptr : args[2].boolean_if();
    if( kind == nullptr || !text || replace == nullptr ) {
        return false;
    }
    NvimMessage message{ .kind = *kind, .text = *text };
    if( *replace && !messages_.empty() ) {
        messages_.back() = std::move( message );
    } else {
        messages_.push_back( std::move( message ) );
        if( messages_.size() > most_messages ) {
            messages_.erase( messages_.begin() );
        }
    }
    ++messages_version_;
    return true;
}

bool NvimGrid::message_history( const Array &args )
{
    // [entries]: each [kind, content], oldest first. Shown in place of the
    // messages, the newest that fit.
    const Array *entries = args.empty() ? nullptr : args[0].array_if();
    if( entries == nullptr ) {
        return false;
    }
    std::vector<NvimMessage> shown;
    const std::size_t first = entries->size() > most_messages ? entries->size() - most_messages : 0;
    for( std::size_t i = first; i < entries->size(); ++i ) {
        const Array *entry = ( *entries )[i].array_if();
        const std::string *kind =
            entry == nullptr || entry->empty() ? nullptr : ( *entry )[0].string_if();
        const auto text =
            entry == nullptr || entry->size() < 2 ? std::nullopt : joined( ( *entry )[1] );
        if( kind == nullptr || !text ) {
            return false;
        }
        shown.push_back( { .kind = *kind, .text = *text } );
    }
    messages_ = std::move( shown );
    ++messages_version_;
    return true;
}

bool NvimGrid::message_line( const Array &args, std::string &into )
{
    // [content]: empty to hide it.
    const auto text = args.empty() ? std::nullopt : joined( args[0] );
    if( !text ) {
        return false;
    }
    if( *text != into ) {
        into = *text;
        ++messages_version_;
    }
    return true;
}

} // namespace sq::nvim
