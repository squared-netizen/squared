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
constexpr std::string_view lua = R"lua(
local chan = ...
local group = vim.api.nvim_create_augroup('sq_code', { clear = true })
local attached = {}
local function cursor()
  local at = vim.api.nvim_win_get_cursor(0)
  local mode = vim.api.nvim_get_mode().mode
  local other = vim.fn.getpos('v')
  vim.rpcnotify(chan, 'sq_cursor', at[1] - 1, at[2], mode, other[2] - 1, math.max(other[3] - 1, 0))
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
vim.api.nvim_create_autocmd({ 'CursorMoved', 'CursorMovedI', 'ModeChanged' },
  { group = group, callback = cursor })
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
    // Small: its cells are not drawn; the command line, messages and the
    // completion menu come as events of their own.
    static_cast<void>( nvim_.attach(
        80, 4, { .tabline = false, .popupmenu = true, .cmdline = true, .messages = true } ) );
    // Our channel's id first: the Lua tells it.
    channel_asked_ = nvim_.request( "nvim_get_api_info", {} );
    attached_ = false;
    return {};
}

void NvimMode::follow( std::string path, EditText &text ) noexcept
{
    path_ = std::move( path );
    text_ = &text;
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
            view.show_cursor( at, anchor );
            view.set_caret_shape( mode.starts_with( 'i' )   ? CaretShape::bar
                                  : mode.starts_with( 'R' ) ? CaretShape::underline
                                                            : CaretShape::block );
        } else if( m.method == "sq_written" && !args->empty() ) {
            if( EditText *written = text_of( string_of( ( *args )[0] ) ) ) {
                written->mark_saved();
            }
        } else if( m.method == "sq_command" && !args->empty() ) {
            commanded_.push_back( string_of( ( *args )[0] ) );
        } else if( m.method == "sq_buffer" && !args->empty() ) {
            const std::string name = string_of( ( *args )[0] );
            if( !name.empty() && name != path_ ) {
                switched_ = name;
            }
        }
    }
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

void NvimMode::tapped( gui::TextPosition at )
{
    nvim_.notify(
        "nvim_win_set_cursor",
        { JsonValue( std::int64_t{ 0 } ),
          JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( at.line + 1 ) ),
                                       JsonValue( static_cast<std::int64_t>( at.column ) ) } ) } );
}

} // namespace sq::code
