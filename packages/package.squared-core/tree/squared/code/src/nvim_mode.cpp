module sq.code;

import sq.app;
import sq.data;
import sq.gui;
import sq.nvim;
import std;

namespace sq::code
{

using data::JsonValue;

namespace
{

// Told to us on our own channel (its id given: `...`). A buffer's lines,
// as on_lines says them changed: from `first`, `old_last` lines then,
// `lines` now. The cursor: line and byte (0-based), the mode, and visual
// mode's other end.
//
// nvim's screen is the view's (`fit`): the current window takes all of it,
// the others shrink to nothing (their status lines), so a command that opens
// a window (:help, :split, :copen) has room for it, and the page keys move
// as far as the view shows.
constexpr std::string_view lua = R"lua(
local chan = ...
vim.o.winminheight = 0
vim.o.winminwidth = 0
vim.o.winheight = 999
vim.o.winwidth = 999
vim.o.helpheight = 0
vim.o.equalalways = false
vim.o.laststatus = 0
vim.o.showtabline = 0
local group = vim.api.nvim_create_augroup('sq_code', { clear = true })
local attached = {}
local function cursor()
  local at = vim.api.nvim_win_get_cursor(0)
  local mode = vim.api.nvim_get_mode().mode
  local other = vim.fn.getpos('v')
  vim.rpcnotify(chan, 'sq_cursor', at[1] - 1, at[2], mode, other[2] - 1, math.max(other[3] - 1, 0),
    vim.fn.line('w0') - 1)
end
local function attach(buf)
  if attached[buf] then return end
  attached[buf] = true
  vim.api.nvim_buf_attach(buf, false, {
    on_lines = function(_, b, _, first, old_last, new_last)
      local lines = vim.api.nvim_buf_get_lines(b, first, new_last, false)
      vim.rpcnotify(chan, 'sq_lines', vim.api.nvim_buf_get_name(b), first, old_last - first, lines)
    end,
    on_detach = function(_, b) attached[b] = nil end,
  })
end
vim.api.nvim_create_autocmd('BufEnter', { group = group, callback = function(a)
  attach(a.buf)
  vim.rpcnotify(chan, 'sq_buffer', vim.api.nvim_buf_get_name(a.buf))
  cursor()
end })
vim.api.nvim_create_autocmd({ 'CursorMoved', 'CursorMovedI', 'ModeChanged', 'WinScrolled' },
  { group = group, callback = cursor })
vim.api.nvim_create_autocmd('User', { group = group, pattern = 'SqCodeCursor', callback = cursor })
vim.api.nvim_create_autocmd('BufWritePost', { group = group, callback = function(a)
  vim.rpcnotify(chan, 'sq_written', vim.api.nvim_buf_get_name(a.buf))
end })
attach(vim.api.nvim_get_current_buf())
cursor()
)lua";

// The app's commands (`...`: our channel, then their names), each telling
// us its name when run.
constexpr std::string_view commands_lua = R"lua(
local chan, names = ...
for _, name in ipairs(names) do
  vim.api.nvim_create_user_command(name, function() vim.rpcnotify(chan, 'sq_command', name) end,
    { force = true })
end
)lua";

// Buffers closed (`...`: their paths, then whether to write their edits
// first): the paths of those that could not be written, which stay.
constexpr std::string_view close_lua = R"lua(
local paths, save = ...
local wanted = {}
for _, path in ipairs(paths) do wanted[path] = true end
local stayed = {}
for _, buf in ipairs(vim.api.nvim_list_bufs()) do
  local name = vim.api.nvim_buf_get_name(buf)
  if wanted[name] then
    local ok, err = true, nil
    if save and vim.api.nvim_buf_is_loaded(buf) and vim.bo[buf].modified then
      ok, err = pcall(vim.api.nvim_buf_call, buf, function() vim.cmd('update') end)
    end
    if ok then
      if buf == vim.api.nvim_get_current_buf() then vim.cmd('enew!') end
      pcall(vim.api.nvim_buf_delete, buf, { force = true })
    else
      local why = tostring(err)
      why = why:match('E%d+: [^\n]*') or why:match('[^\n]*')
      local said = 'Not saved: ' .. vim.fn.fnamemodify(name, ':t') .. ': ' .. why
      vim.schedule(function() vim.api.nvim_echo({ { said, 'ErrorMsg' } }, true, {}) end)
      stayed[#stayed + 1] = name
    end
  end
end
return stayed
)lua";

// A file moved on the disk (`...`: from, to): its buffer, or each under it,
// read again as the new file, its edits put back. A buffer only renamed
// (nvim_buf_set_name) would not write: E13, the file is another.
constexpr std::string_view rename_lua = R"lua(
local from, to = ...
for _, buf in ipairs(vim.api.nvim_list_bufs()) do
  local name = vim.api.nvim_buf_get_name(buf)
  local rest = nil
  if name == from then rest = ''
  elseif name:sub(1, #from + 1) == from .. '/' then rest = name:sub(#from + 1) end
  if rest ~= nil and vim.api.nvim_buf_is_loaded(buf) then
    local moved = vim.fn.bufadd(to .. rest)
    vim.fn.bufload(moved)
    vim.bo[moved].buflisted = true
    if vim.bo[buf].modified then
      vim.api.nvim_buf_set_lines(moved, 0, -1, false, vim.api.nvim_buf_get_lines(buf, 0, -1, false))
    end
    for _, win in ipairs(vim.fn.win_findbuf(buf)) do vim.api.nvim_win_set_buf(win, moved) end
    pcall(vim.api.nvim_buf_delete, buf, { force = true })
  end
end
)lua";

// The view scrolled by touch (`...`: its top line, 0-based): nvim's window
// scrolled the same way, its cursor brought inside it (as a mouse wheel
// does), so the page keys go on from what is shown.
constexpr std::string_view scroll_lua = R"lua(
local top = ...
local last = vim.api.nvim_buf_line_count(0)
top = math.min(math.max(top + 1, 1), last)
local height = vim.api.nvim_win_get_height(0)
local off = math.min(vim.fn.eval('&scrolloff'), math.floor((height - 1) / 2))
local line = vim.api.nvim_win_get_cursor(0)[1]
local low = top == 1 and 1 or top + off
local high = math.min(top + height - 1 - off, last)
line = math.min(math.max(line, low), math.max(high, low))
vim.fn.winrestview({ topline = top, lnum = line })
)lua";

// A tap (`...`: line and byte column, 0-based): nvim's cursor put there.
// In help, a tap on a link follows it, as Ctrl-] does there: a |tag| or an
// 'option' that nvim has. The cursor goes onto the link first, since Ctrl-]
// takes the keyword under it, and help's keywords are whole tags. A tag
// that isn't found is told after this notification has gone (an error
// written during one would hold nvim at a press-Enter prompt).
constexpr std::string_view tap_lua = R"lua(
local line, col = ...
local last = vim.api.nvim_buf_line_count(0)
line = math.min(line + 1, last)
vim.api.nvim_win_set_cursor(0, { line, col })
if vim.bo.buftype ~= 'help' then return end
local text = vim.api.nvim_buf_get_lines(0, line - 1, line, false)[1] or ''
local at = col + 1
local start = nil
for s, _, e in text:gmatch('()|([^|%s]+)|()') do
  if at >= s and at < e then start = s break end
end
if start == nil then
  for s, name, e in text:gmatch("()'(%l%l+)'()") do
    if at >= s and at < e and vim.fn.exists('+' .. name) == 1 then start = s break end
  end
end
if start == nil then return end
vim.api.nvim_win_set_cursor(0, { line, start })
local ok, err = pcall(vim.cmd, 'exe "normal! \\<C-]>"')
if not ok then
  local said = tostring(err):match('E%d+: [^\n]*') or tostring(err)
  vim.schedule(function() vim.api.nvim_echo({ { said, 'ErrorMsg' } }, true, {}) end)
end
)lua";

[[nodiscard]] std::int64_t integer_of( const JsonValue &value ) noexcept
{
    if( const std::int64_t *n = value.signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = value.unsigned_integer_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    return 0;
}

[[nodiscard]] std::string string_of( const JsonValue &value )
{
    const std::string *text = value.string_if();
    return text != nullptr ? *text : std::string();
}

/// Past the character at byte `column` of `line` (one past it, past the line's end).
[[nodiscard]] std::size_t past_char( std::string_view line, std::size_t column ) noexcept
{
    if( column >= line.size() ) {
        return column + 1;
    }
    ++column;
    while( column < line.size() &&
           ( static_cast<unsigned char>( line[column] ) & 0xC0U ) == 0x80U ) {
        ++column;
    }
    return column;
}

[[nodiscard]] gui::TextPosition position( std::int64_t line, std::int64_t column ) noexcept
{
    return { static_cast<std::size_t>( std::max<std::int64_t>( 0, line ) ),
             static_cast<std::size_t>( std::max<std::int64_t>( 0, column ) ) };
}

[[nodiscard]] std::string absolute( const std::string &directory, const std::string &path )
{
    if( path.empty() || path.front() == '/' ) {
        return path;
    }
    return directory + "/" + path;
}

} // namespace

std::string_view NvimMode::telling() noexcept
{
    return lua;
}

NvimMode::~NvimMode()
{
    nvim_.stop();
}

term::PtyResult NvimMode::start( const Options &options, EditText &text )
{
    nvim::NvimClient::Options o;
    o.program = options.program;
    o.arguments = options.arguments;
    o.arguments.push_back( options.path );
    o.environment = options.environment;
    o.directory = options.directory;
    if( term::PtyResult started = nvim_.start( o ); !started.has_value() ) {
        return started;
    }
    text_ = &text;
    path_ = absolute( options.directory, options.path );
    // Its cells are not drawn, so none are kept: the command line, messages
    // and the completion menu come as events of their own. The view's size
    // once it has one (`fit`).
    nvim_.grid().keep_cells( false );
    columns_ = 80;
    rows_ = 24;
    top_.reset();
    static_cast<void>( nvim_.attach(
        columns_, rows_,
        { .tabline = false, .popupmenu = true, .cmdline = true, .messages = true } ) );
    // Our channel's id first: the Lua tells it.
    channel_asked_ = nvim_.request( "nvim_get_api_info", {} );
    attached_ = false;
    return {};
}

void NvimMode::follow( std::string path, EditText &text )
{
    path_ = std::move( path );
    text_ = &text;
    top_.reset(); // another buffer: its top told anew
    if( attached_ ) {
        nvim_.notify( "nvim_exec_autocmds",
                      { JsonValue( "User" ), JsonValue( JsonValue::Object{
                                                 { "pattern", JsonValue( "SqCodeCursor" ) } } ) } );
    }
}

void NvimMode::fit( CodeView &view )
{
    const std::size_t rows = view.rows_shown();
    const std::size_t columns = view.columns_shown();
    if( rows == 0 || columns == 0 ) {
        return; // not laid out yet
    }
    // Two rows at least, so a second window has a status line and a row.
    const auto r = static_cast<std::uint16_t>( std::clamp<std::size_t>( rows, 2, 1000 ) );
    const auto c = static_cast<std::uint16_t>( std::clamp<std::size_t>( columns, 10, 1000 ) );
    if( r != rows_ || c != columns_ ) {
        rows_ = r;
        columns_ = c;
        nvim_.resize( c, r );
    }
    // Scrolled by touch and let go: nvim's window scrolled to match.
    if( attached_ && top_ && !view.held() && !view.flinging() && view.top_line() != *top_ ) {
        top_ = view.top_line();
        nvim_.notify(
            "nvim_exec_lua",
            { JsonValue( scroll_lua ),
              JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( *top_ ) ) } ) } );
    }
}

EditText *NvimMode::text_of( std::string_view name ) const noexcept
{
    if( name == path_ ) {
        return text_;
    }
    return text_for_ != nullptr && !name.empty() ? text_for_( text_for_context_, name ) : nullptr;
}

void NvimMode::command( std::string_view command )
{
    nvim_.notify( "nvim_command", { JsonValue( command ) } );
}

std::uint32_t NvimMode::evaluate( std::string_view code )
{
    return evaluate( code, {} );
}

std::uint32_t NvimMode::evaluate( std::string_view code, JsonValue::Array arguments )
{
    const std::uint32_t id = nvim_.request(
        "nvim_exec_lua", { JsonValue( code ), JsonValue( std::move( arguments ) ) } );
    evaluating_.push_back( id );
    return id;
}

std::uint32_t NvimMode::close_buffers( const std::vector<std::string> &paths, bool save )
{
    JsonValue::Array names;
    names.reserve( paths.size() );
    for( const std::string &path : paths ) {
        names.emplace_back( path );
    }
    JsonValue::Array arguments{ JsonValue( std::move( names ) ), JsonValue( save ) };
    if( !save ) {
        // Every buffer goes: nothing to answer, so nothing is kept for one.
        nvim_.notify( "nvim_exec_lua",
                      { JsonValue( close_lua ), JsonValue( std::move( arguments ) ) } );
        return 0;
    }
    return evaluate( close_lua, std::move( arguments ) );
}

void NvimMode::rename_buffers( std::string_view from, std::string_view to )
{
    nvim_.notify( "nvim_exec_lua",
                  { JsonValue( rename_lua ),
                    JsonValue( JsonValue::Array{ JsonValue( from ), JsonValue( to ) } ) } );
}

std::uint32_t NvimMode::complete( std::string_view line )
{
    return evaluate( "return vim.fn.getcompletion(..., 'cmdline')", { JsonValue( line ) } );
}

void NvimMode::run( std::string_view line )
{
    nvim_.input( "<C-\\><C-n>:" + nvim::text_keys( line ) + "<CR>" );
}

void NvimMode::define_commands( std::vector<std::string> names )
{
    command_names_ = std::move( names );
    send_commands();
}

void NvimMode::send_commands()
{
    if( !attached_ || command_names_.empty() ) {
        return;
    }
    JsonValue::Array names;
    names.reserve( command_names_.size() );
    for( const std::string &name : command_names_ ) {
        names.emplace_back( name );
    }
    static_cast<void>( nvim_.request(
        "nvim_exec_lua",
        { JsonValue( commands_lua ),
          JsonValue( JsonValue::Array{ channel_, JsonValue( std::move( names ) ) } ) } ) );
}

std::string completed_line( std::string_view line, std::string_view match )
{
    const auto lower = []( char c ) noexcept {
        return static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    };
    // The longest end of `line` that `match` begins with.
    for( std::size_t from = 0; from < line.size(); ++from ) {
        const std::string_view end = line.substr( from );
        if( end.size() <= match.size() &&
            std::ranges::equal( end, match.substr( 0, end.size() ), {}, lower, lower ) ) {
            return std::string( line.substr( 0, from ) ) + std::string( match );
        }
    }
    const std::size_t cut = line.find_last_of( " \t=&:,|!" );
    const std::size_t from = cut == std::string_view::npos ? 0 : cut + 1;
    return std::string( line.substr( 0, from ) ) + std::string( match );
}

std::optional<JsonValue> NvimMode::answer( std::uint32_t id )
{
    const auto found =
        std::ranges::find_if( answers_, [id]( const auto &a ) { return a.first == id; } );
    if( found == answers_.end() ) {
        return std::nullopt;
    }
    JsonValue value = std::move( found->second );
    answers_.erase( found );
    return value;
}

void NvimMode::poll( CodeView &view )
{
    const auto line_of = [&]( gui::TextPosition at ) {
        return text_ != nullptr ? text_->line( at.line ) : std::string_view();
    };
    for( const data::RpcMessage &m : nvim_.poll() ) {
        if( m.kind == data::RpcMessage::Kind::response && !attached_ && m.id == channel_asked_ ) {
            const JsonValue::Array *info = m.result.array_if();
            if( info != nullptr && !info->empty() ) {
                channel_ = ( *info )[0];
                static_cast<void>( nvim_.request(
                    "nvim_exec_lua",
                    { JsonValue( lua ), JsonValue( JsonValue::Array{ channel_ } ) } ) );
                attached_ = true;
                send_commands();
            }
            continue;
        }
        if( m.kind == data::RpcMessage::Kind::response ) {
            // Kept only when `evaluate` asked: other answers are not wanted.
            if( const auto asked = std::ranges::find( evaluating_, m.id );
                asked != evaluating_.end() ) {
                evaluating_.erase( asked );
                answers_.emplace_back( m.id, m.error.is_null() ? m.result : JsonValue( nullptr ) );
            }
            continue;
        }
        if( m.kind == data::RpcMessage::Kind::request ) {
            // Nothing is asked of us that needs an answer: none, so it does not wait.
            nvim_.respond( m.id, JsonValue( nullptr ), JsonValue( nullptr ) );
            continue;
        }
        if( m.kind != data::RpcMessage::Kind::notification ) {
            continue;
        }
        const JsonValue::Array *args = m.params.array_if();
        if( args == nullptr ) {
            continue;
        }
        if( m.method == "sq_lines" && args->size() >= 4 ) {
            EditText *lines_text = text_of( string_of( ( *args )[0] ) );
            if( lines_text == nullptr ) {
                continue; // a buffer whose file is not open
            }
            std::vector<std::string> lines;
            if( const JsonValue::Array *new_lines = ( *args )[3].array_if() ) {
                for( const JsonValue &l : *new_lines ) {
                    lines.push_back( string_of( l ) );
                }
            }
            lines_text->replace_lines(
                static_cast<std::size_t>( std::max<std::int64_t>( 0, integer_of( ( *args )[1] ) ) ),
                static_cast<std::size_t>( std::max<std::int64_t>( 0, integer_of( ( *args )[2] ) ) ),
                std::move( lines ) );
        } else if( m.method == "sq_cursor" && args->size() >= 5 ) {
            const std::string mode = string_of( ( *args )[2] );
            // Visual modes (v, V, ^V): a selection from the other end; V the
            // whole lines.
            std::optional<gui::TextPosition> anchor;
            gui::TextPosition at =
                position( integer_of( ( *args )[0] ), integer_of( ( *args )[1] ) );
            if( !mode.empty() && ( mode[0] == 'v' || mode[0] == 'V' || mode[0] == '\x16' ) ) {
                gui::TextPosition other =
                    position( integer_of( ( *args )[3] ), integer_of( ( *args )[4] ) );
                if( mode[0] == 'V' ) {
                    const bool down = other <= at;
                    other.column = down ? 0 : std::numeric_limits<std::size_t>::max();
                    at.column = down ? std::numeric_limits<std::size_t>::max() : 0;
                } else if( other <= at ) {
                    // The character under the cursor is selected too: all its bytes.
                    at.column = past_char( line_of( at ), at.column );
                } else {
                    other.column = past_char( line_of( other ), other.column );
                }
                anchor = other;
            }
            // nvim's window scrolled (Ctrl-D, zt, a jump): the view the same.
            if( args->size() >= 6 ) {
                const auto top = static_cast<std::size_t>(
                    std::max<std::int64_t>( 0, integer_of( ( *args )[5] ) ) );
                if( top != top_ ) {
                    top_ = top;
                    view.show_top_line( top );
                }
            }
            view.show_cursor( at, anchor );
            view.set_caret_shape( mode.starts_with( 'i' )   ? CaretShape::bar
                                  : mode.starts_with( 'R' ) ? CaretShape::underline
                                                            : CaretShape::block );
        } else if( m.method == "sq_written" && !args->empty() ) {
            std::string name = string_of( ( *args )[0] );
            if( EditText *written = text_of( name ) ) {
                written->mark_saved();
            }
            written_.push_back( std::move( name ) );
        } else if( m.method == "sq_command" && !args->empty() ) {
            commanded_.push_back( string_of( ( *args )[0] ) );
        } else if( m.method == "sq_buffer" && !args->empty() ) {
            const std::string name = string_of( ( *args )[0] );
            if( !name.empty() && name != path_ ) {
                switched_ = name;
            }
        }
    }
    fit( view );
}

bool NvimMode::key( app::Key key, app::KeyModifiers modifiers )
{
    const std::string keys = nvim::key_keys( key, modifiers );
    if( keys.empty() ) {
        return false;
    }
    nvim_.input( keys );
    return true;
}

bool NvimMode::text( std::string_view text, app::KeyModifiers modifiers )
{
    if( text == "\n" || text == "\r" ) {
        nvim_.input( "<CR>" );
        return true;
    }
    nvim_.input( nvim::text_keys( text, modifiers ) );
    return true;
}

bool NvimMode::cut()
{
    // The selection shown is visual mode's; leaving it keeps its marks, so gv
    // takes the same text back whatever mode nvim was in.
    nvim_.input( "<C-\\><C-n>gvd" );
    return true;
}

void NvimMode::tapped( gui::TextPosition at )
{
    nvim_.notify(
        "nvim_exec_lua",
        { JsonValue( std::string( tap_lua ) ),
          JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( at.line ) ),
                                       JsonValue( static_cast<std::int64_t>( at.column ) ) } ) } );
}

} // namespace sq::code
