// sq.tool's answer: a tool's result read into the shape it shows. Each
// shape's members are read strictly (a member that is there must have its
// type), so a tool that means one thing is never shown as another.

module sq.tool;

import std;

namespace sq::tool
{

namespace
{

using data::JsonValue;

ToolError not_answer() noexcept
{
    return ToolError{ .code = ToolErrorCode::NotAnswer };
}

/// Member `key` of `object` as a string: absent is `fallback`, another type is null.
const std::string *string_member( const JsonValue &object, std::string_view key,
                                  const std::string *fallback ) noexcept
{
    const JsonValue *member = object.find( key );
    return member == nullptr ? fallback : member->string_if();
}

/// Member `key` as a whole number of at most `most`: absent is 0, anything else nullopt.
std::optional<std::uint64_t> whole_member( const JsonValue &object, std::string_view key,
                                           std::uint64_t most ) noexcept
{
    const JsonValue *member = object.find( key );
    if( member == nullptr ) {
        return 0;
    }
    std::optional<std::uint64_t> n;
    if( const std::uint64_t *u = member->unsigned_integer_if() ) {
        n = *u;
    } else if( const std::int64_t *s = member->signed_integer_if(); s != nullptr && *s >= 0 ) {
        n = static_cast<std::uint64_t>( *s );
    }
    return n && *n <= most ? n : std::nullopt;
}

/// Member `key` as an array (absent is empty), or null when it is not one.
const JsonValue::Array *array_member( const JsonValue &object, std::string_view key ) noexcept
{
    static const JsonValue::Array none;
    const JsonValue *member = object.find( key );
    return member == nullptr ? &none : member->array_if();
}

constexpr std::uint64_t line_most = std::numeric_limits<std::uint32_t>::max();

ToolResult<ToolAnswer> text_shown( const JsonValue &result )
{
    const std::string *text = string_member( result, "text", nullptr );
    if( text == nullptr ) {
        return std::unexpected( not_answer() );
    }
    return TextShown{ .text = *text };
}

ToolResult<ToolAnswer> changes_shown( const JsonValue &result )
{
    const JsonValue::Array *files = array_member( result, "files" );
    const JsonValue::Array *moves = array_member( result, "moves" );
    if( files == nullptr || moves == nullptr ) {
        return std::unexpected( not_answer() );
    }
    ChangesShown shown;
    shown.files.reserve( files->size() );
    for( const JsonValue &file : *files ) {
        const std::string *path = string_member( file, "path", nullptr );
        const std::string *hash = string_member( file, "hash", nullptr );
        const JsonValue *size = file.find( "size" );
        const std::optional<std::uint64_t> bytes =
            size != nullptr
                ? whole_member( file, "size", std::numeric_limits<std::uint64_t>::max() )
                : std::nullopt;
        const JsonValue *listed = file.find( "changes" );
        const JsonValue::Array *changes = listed != nullptr ? listed->array_if() : nullptr;
        if( file.object_if() == nullptr || path == nullptr || path->empty() || hash == nullptr ||
            !bytes || changes == nullptr ) {
            return std::unexpected( not_answer() );
        }
        FileChanges &f = shown.files.emplace_back( FileChanges{ .path = *path } );
        f.stamp.size = *bytes;
        const auto [end, error] =
            std::from_chars( hash->data(), hash->data() + hash->size(), f.stamp.hash, 16 );
        if( error != std::errc{} || end != hash->data() + hash->size() ) {
            return std::unexpected( not_answer() );
        }
        f.changes.reserve( changes->size() );
        std::uint64_t after = 0;
        for( const JsonValue &c : *changes ) {
            const JsonValue *b = c.find( "begin" );
            const JsonValue *e = c.find( "end" );
            const std::uint64_t most = *bytes;
            const std::optional<std::uint64_t> begin =
                b != nullptr ? whole_member( c, "begin", most ) : std::nullopt;
            const std::optional<std::uint64_t> stop =
                e != nullptr ? whole_member( c, "end", most ) : std::nullopt;
            const std::string *put = string_member( c, "new", nullptr );
            if( c.object_if() == nullptr || !begin || !stop || put == nullptr || *begin > *stop ||
                *begin < after ) {
                return std::unexpected( not_answer() );
            }
            after = *stop;
            f.changes.push_back( { .begin = *begin, .end = *stop, .text = *put } );
        }
    }
    shown.moves.reserve( moves->size() );
    for( const JsonValue &m : *moves ) {
        const std::string *from = string_member( m, "from", nullptr );
        const std::string *to = string_member( m, "to", nullptr );
        if( m.object_if() == nullptr || from == nullptr || to == nullptr || from->empty() ||
            to->empty() ) {
            return std::unexpected( not_answer() );
        }
        shown.moves.push_back( { .from = *from, .to = *to } );
    }
    return shown;
}

/// "error", "warning" or "note" as 1, 2 or 3; absent is an error; else 0.
std::uint8_t severity_of( const std::string *word ) noexcept
{
    if( word == nullptr ) {
        return 0;
    }
    if( *word == "error" ) {
        return 1;
    }
    if( *word == "warning" ) {
        return 2;
    }
    return *word == "note" ? 3 : 0;
}

ToolResult<ToolAnswer> problems_shown( const JsonValue &result )
{
    const JsonValue::Array *problems = array_member( result, "problems" );
    if( problems == nullptr ) {
        return std::unexpected( not_answer() );
    }
    static const std::string error = "error";
    static const std::string none;
    ProblemsShown shown;
    shown.problems.reserve( problems->size() );
    for( const JsonValue &p : *problems ) {
        const std::string *path = string_member( p, "path", &none );
        const std::string *message = string_member( p, "message", nullptr );
        const std::uint8_t severity = severity_of( string_member( p, "severity", &error ) );
        const auto line = whole_member( p, "line", line_most );
        const auto column = whole_member( p, "column", line_most );
        if( p.object_if() == nullptr || path == nullptr || message == nullptr || severity == 0 ||
            !line || !column ) {
            return std::unexpected( not_answer() );
        }
        shown.problems.push_back( { .path = *path,
                                    .line = static_cast<std::uint32_t>( *line ),
                                    .column = static_cast<std::uint32_t>( *column ),
                                    .severity = severity,
                                    .message = *message } );
    }
    return shown;
}

ToolResult<ToolAnswer> open_shown( const JsonValue &result )
{
    const std::string *path = string_member( result, "path", nullptr );
    const auto line = whole_member( result, "line", line_most );
    const auto column = whole_member( result, "column", line_most );
    if( path == nullptr || path->empty() || !line || !column ) {
        return std::unexpected( not_answer() );
    }
    return OpenShown{ .path = *path,
                      .line = static_cast<std::uint32_t>( *line ),
                      .column = static_cast<std::uint32_t>( *column ) };
}

ToolResult<ToolAnswer> screen_shown( const JsonValue &result )
{
    const std::string *screen = string_member( result, "screen", nullptr );
    const JsonValue *args = result.find( "args" );
    if( screen == nullptr || screen->empty() ||
        ( args != nullptr && !args->is_null() && args->object_if() == nullptr ) ) {
        return std::unexpected( not_answer() );
    }
    return ScreenShown{ .screen = *screen, .args = args != nullptr ? *args : JsonValue{} };
}

ToolResult<ToolAnswer> run_shown( const JsonValue &result )
{
    static const std::string none;
    const std::string *program = string_member( result, "program", nullptr );
    const std::string *folder = string_member( result, "folder", &none );
    const JsonValue::Array *args = array_member( result, "args" );
    if( program == nullptr || program->empty() || folder == nullptr || args == nullptr ) {
        return std::unexpected( not_answer() );
    }
    RunShown shown{ .program = *program, .folder = *folder };
    shown.args.reserve( args->size() );
    for( const JsonValue &a : *args ) {
        const std::string *word = a.string_if();
        if( word == nullptr ) {
            return std::unexpected( not_answer() );
        }
        shown.args.push_back( *word );
    }
    return shown;
}

/// Any result without `shows`, as text for people.
ToolAnswer as_text( const JsonValue &result )
{
    if( const std::string *text = result.string_if() ) {
        return TextShown{ .text = *text };
    }
    if( result.is_null() ) {
        return TextShown{ .text = "Done." };
    }
    auto written = data::write_json( result, { .pretty = true } );
    return TextShown{ .text = written.has_value() ? std::move( *written ) : std::string{} };
}

} // namespace

ToolResult<ToolAnswer> answer_of( const JsonValue &result )
{
    const JsonValue *shows = result.object_if() != nullptr ? result.find( "shows" ) : nullptr;
    if( shows == nullptr ) {
        return as_text( result );
    }
    const std::string *kind = shows->string_if();
    if( kind == nullptr ) {
        return std::unexpected( not_answer() );
    }
    if( *kind == "text" ) {
        return text_shown( result );
    }
    if( *kind == "changes" ) {
        return changes_shown( result );
    }
    if( *kind == "problems" ) {
        return problems_shown( result );
    }
    if( *kind == "open" ) {
        return open_shown( result );
    }
    if( *kind == "screen" ) {
        return screen_shown( result );
    }
    if( *kind == "run" ) {
        return run_shown( result );
    }
    return std::unexpected( not_answer() );
}

} // namespace sq::tool
