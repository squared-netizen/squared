module sq.code;

import sq.data;
import sq.gui;
import sq.term;
import std;

namespace sq::code
{

using data::JsonValue;

namespace
{

[[nodiscard]] JsonValue position( gui::TextPosition at )
{
    return JsonValue(
        JsonValue::Object{ { "line", JsonValue( static_cast<std::int64_t>( at.line ) ) },
                           { "character", JsonValue( static_cast<std::int64_t>( at.column ) ) } } );
}

[[nodiscard]] std::int64_t number_of( const JsonValue *value, std::int64_t fallback = 0 ) noexcept
{
    if( value == nullptr ) {
        return fallback;
    }
    if( const std::int64_t *n = value->signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = value->unsigned_integer_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    if( const double *n = value->real_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    return fallback;
}

[[nodiscard]] std::string text_of( const JsonValue *value )
{
    const std::string *text = value != nullptr ? value->string_if() : nullptr;
    return text != nullptr ? *text : std::string();
}

[[nodiscard]] gui::TextPosition position_of( const JsonValue *value ) noexcept
{
    if( value == nullptr ) {
        return {};
    }
    return { static_cast<std::size_t>(
                 std::max<std::int64_t>( 0, number_of( value->find( "line" ) ) ) ),
             static_cast<std::size_t>(
                 std::max<std::int64_t>( 0, number_of( value->find( "character" ) ) ) ) };
}

[[nodiscard]] JsonValue document( std::string_view path )
{
    return JsonValue( JsonValue::Object{ { "uri", JsonValue( LspClient::uri_of( path ) ) } } );
}

/// A list of TextEdits (`[{range, newText}]`), each into `out` as `path`'s.
void edits_of( const JsonValue *list, const std::string &path, std::vector<LspEdit> &out )
{
    const JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
    if( items == nullptr ) {
        return;
    }
    for( const JsonValue &item : *items ) {
        const JsonValue *range = item.find( "range" );
        out.push_back(
            { .path = path,
              .edit = { .from = position_of( range != nullptr ? range->find( "start" ) : nullptr ),
                        .to = position_of( range != nullptr ? range->find( "end" ) : nullptr ),
                        .text = text_of( item.find( "newText" ) ) } } );
    }
}

/// A WorkspaceEdit's text edits: { changes: { uri: edits } } or {
/// documentChanges: [{ textDocument: { uri }, edits }] } (file operations
/// skipped), each file's in the server's order.
void workspace_edits_of( const JsonValue *edit, std::vector<LspEdit> &out )
{
    if( edit == nullptr ) {
        return;
    }
    if( const JsonValue *changes = edit->find( "changes" ) ) {
        if( const JsonValue::Object *files = changes->object_if() ) {
            for( const auto &[uri, list] : *files ) {
                edits_of( &list, LspClient::path_of( uri ), out );
            }
        }
    }
    if( const JsonValue *changes = edit->find( "documentChanges" ) ) {
        if( const JsonValue::Array *files = changes->array_if() ) {
            for( const JsonValue &file : *files ) {
                const JsonValue *doc = file.find( "textDocument" );
                if( doc != nullptr ) {
                    edits_of( file.find( "edits" ),
                              LspClient::path_of( text_of( doc->find( "uri" ) ) ), out );
                }
            }
        }
    }
}

/// The fixes in a list of CodeActions: each one's title and edits. A
/// Command, or an action with no edit (one the server would run itself),
/// is left out: a fix here is edits the editor makes.
void fixes_of( const JsonValue *actions, std::vector<LspFix> &out )
{
    const JsonValue::Array *items = actions != nullptr ? actions->array_if() : nullptr;
    if( items == nullptr ) {
        return;
    }
    for( const JsonValue &action : *items ) {
        LspFix fix{ .title = text_of( action.find( "title" ) ), .edits = {}, .preferred = false };
        workspace_edits_of( action.find( "edit" ), fix.edits );
        if( fix.edits.empty() ) {
            continue;
        }
        if( const JsonValue *preferred = action.find( "isPreferred" ) ) {
            const bool *on = preferred->boolean_if();
            fix.preferred = on != nullptr && *on;
        }
        out.push_back( std::move( fix ) );
    }
}

/// clangd's note that a problem has a fix, said in its message: not kept
/// once the fix itself is (sqIDE offers it).
constexpr std::string_view fix_note = " (fix available)";

/// A hover's contents: MarkupContent, a MarkedString (a string or
/// {language, value}), or a list of MarkedStrings (one after another).
[[nodiscard]] std::string hover_of( const JsonValue *contents )
{
    if( contents == nullptr ) {
        return {};
    }
    if( const std::string *text = contents->string_if() ) {
        return *text;
    }
    if( const JsonValue::Array *parts = contents->array_if() ) {
        std::string out;
        for( const JsonValue &part : *parts ) {
            const std::string one = hover_of( &part );
            if( !one.empty() ) {
                out += out.empty() ? one : "\n\n" + one;
            }
        }
        return out;
    }
    return text_of( contents->find( "value" ) );
}

[[nodiscard]] std::uint8_t kind_of( const JsonValue *value ) noexcept
{
    return static_cast<std::uint8_t>( std::clamp<std::int64_t>( number_of( value ), 0, 255 ) );
}

/** @brief DocumentSymbols, and what is inside each, in order: `depth` deep. */
void outline_of( const JsonValue::Array &symbols, const std::string &path, std::uint8_t depth,
                 std::vector<LspSymbol> &out )
{
    for( const JsonValue &symbol : symbols ) {
        const JsonValue *range = symbol.find( "selectionRange" ) != nullptr
                                     ? symbol.find( "selectionRange" )
                                     : symbol.find( "range" );
        out.push_back(
            { .name = text_of( symbol.find( "name" ) ),
              .detail = text_of( symbol.find( "detail" ) ),
              .place = { .path = path,
                         .at = position_of( range != nullptr ? range->find( "start" ) : nullptr ) },
              .kind = kind_of( symbol.find( "kind" ) ),
              .depth = depth } );
        const JsonValue *children = symbol.find( "children" );
        if( children != nullptr && children->array_if() != nullptr && depth < 255 ) {
            outline_of( *children->array_if(), path, static_cast<std::uint8_t>( depth + 1 ), out );
        }
    }
}

/** @brief A SymbolInformation or WorkspaceSymbol (its location may name only the file). */
[[nodiscard]] LspSymbol symbol_of( const JsonValue &symbol )
{
    const JsonValue *location = symbol.find( "location" );
    const JsonValue *range = location != nullptr ? location->find( "range" ) : nullptr;
    return { .name = text_of( symbol.find( "name" ) ),
             .detail = text_of( symbol.find( "containerName" ) ),
             .place = { .path = LspClient::path_of(
                            text_of( location != nullptr ? location->find( "uri" ) : nullptr ) ),
                        .at = position_of( range != nullptr ? range->find( "start" ) : nullptr ) },
             .kind = kind_of( symbol.find( "kind" ) ),
             .depth = 0 };
}

} // namespace

LspClient::~LspClient()
{
    stop();
}

std::string LspClient::uri_of( std::string_view path )
{
    std::string out = "file://";
    for( const char c : path ) {
        const auto u = static_cast<unsigned char>( c );
        if( std::isalnum( u ) != 0 || c == '/' || c == '-' || c == '_' || c == '.' || c == '~' ) {
            out += c;
        } else {
            constexpr std::string_view hex = "0123456789ABCDEF";
            out += '%';
            out += hex[u >> 4U];
            out += hex[u & 0x0FU];
        }
    }
    return out;
}

std::string LspClient::path_of( std::string_view uri )
{
    constexpr std::string_view scheme = "file://";
    if( uri.starts_with( scheme ) ) {
        uri.remove_prefix( scheme.size() );
    }
    std::string out;
    for( std::size_t i = 0; i < uri.size(); ++i ) {
        unsigned value = 0;
        if( uri[i] == '%' && i + 2 < uri.size() &&
            std::from_chars( uri.data() + i + 1, uri.data() + i + 3, value, 16 ).ec ==
                std::errc{} ) {
            out += static_cast<char>( value );
            i += 2;
        } else {
            out += uri[i];
        }
    }
    return out;
}

term::PtyResult LspClient::start( const Options &options )
{
    if( term::PtyResult started = stream_.start( { .program = options.program,
                                                   .arguments = options.arguments,
                                                   .directory = options.root,
                                                   .environment = options.environment } );
        !started.has_value() ) {
        return started;
    }
    ready_ = false;
    snippets_ = options.snippets;
    // Positions as bytes (UTF-8), as the views keep them.
    JsonValue::Object capabilities{
        { "general",
          JsonValue( JsonValue::Object{
              { "positionEncodings", JsonValue( JsonValue::Array{ JsonValue( "utf-8" ) } ) } } ) },
        { "textDocument",
          JsonValue( JsonValue::Object{
              // clangd's extension: each diagnostic's fixes sent with it.
              { "publishDiagnostics",
                JsonValue( JsonValue::Object{ { "codeActionsInline", JsonValue( true ) } } ) },
              { "codeAction",
                JsonValue( JsonValue::Object{
                    { "codeActionLiteralSupport",
                      JsonValue( JsonValue::Object{
                          { "codeActionKind",
                            JsonValue( JsonValue::Object{
                                { "valueSet", JsonValue( JsonValue::Array{
                                                  JsonValue( "quickfix" ) } ) } } ) } } ) } } ) },
              { "completion", JsonValue( JsonValue::Object{
                                  { "completionItem",
                                    JsonValue( JsonValue::Object{
                                        { "snippetSupport", JsonValue( snippets_ ) } } ) } } ) },
              { "definition", JsonValue( JsonValue::Object{} ) },
              { "formatting", JsonValue( JsonValue::Object{} ) },
              { "rename", JsonValue( JsonValue::Object{} ) },
              { "references", JsonValue( JsonValue::Object{} ) },
              { "documentSymbol",
                JsonValue( JsonValue::Object{
                    { "hierarchicalDocumentSymbolSupport", JsonValue( true ) } } ) },
              { "hover", JsonValue( JsonValue::Object{
                             { "contentFormat",
                               JsonValue( JsonValue::Array{ JsonValue( "plaintext" ),
                                                            JsonValue( "markdown" ) } ) } } ) },
              { "synchronization",
                JsonValue( JsonValue::Object{ { "didSave", JsonValue( true ) } } ) } } ) },
        { "workspace",
          JsonValue( JsonValue::Object{ { "symbol", JsonValue( JsonValue::Object{} ) } } ) }
    };
    const std::int64_t id = next_id_++;
    initialize_id_ = id;
    asked_[id] = "initialize";
    // Straight out: what else is sent waits for its answer.
    stream_.send( JsonValue( JsonValue::Object{
        { "jsonrpc", JsonValue( "2.0" ) },
        { "id", JsonValue( id ) },
        { "method", JsonValue( "initialize" ) },
        { "params", JsonValue( JsonValue::Object{
                        { "processId", JsonValue( nullptr ) },
                        { "rootUri", JsonValue( uri_of( options.root ) ) },
                        { "capabilities", JsonValue( std::move( capabilities ) ) },
                        { "offsetEncoding",
                          JsonValue( JsonValue::Array{ JsonValue( "utf-8" ) } ) } } ) } } ) );
    return {};
}

bool LspClient::running() noexcept
{
    return stream_.running();
}

std::string LspClient::stopped_why()
{
    const std::optional<term::ProcessExit> exit = stream_.ended();
    if( !exit.has_value() ) {
        return {};
    }
    std::string out = exit->signal != 0
                          ? std::format( "it was ended by signal {}{}", exit->signal,
                                         exit->signal == 9    ? " (SIGKILL: Android ends a program "
                                                                "this way when memory is short)"
                                         : exit->signal == 11 ? " (SIGSEGV: it crashed)"
                                         : exit->signal == 6  ? " (SIGABRT: it stopped itself)"
                                                              : "" )
                          : std::format( "it exited with {}", exit->code );
    // Its last three lines, each cut at 240 bytes.
    const std::string errors = stream_.errors();
    std::vector<std::string_view> lines;
    std::string_view rest( errors );
    while( !rest.empty() ) {
        const std::size_t end = std::min( rest.find( '\n' ), rest.size() );
        std::string_view line = rest.substr( 0, end );
        while( !line.empty() && ( line.back() == '\r' || line.back() == ' ' ) ) {
            line.remove_suffix( 1 );
        }
        if( !line.empty() ) {
            lines.push_back( line.substr( 0, 240 ) );
        }
        rest.remove_prefix( std::min( end + 1, rest.size() ) );
    }
    if( !lines.empty() ) {
        out += ". It said last:";
        for( std::size_t i = lines.size() > 3 ? lines.size() - 3 : 0; i < lines.size(); ++i ) {
            out += '\n';
            out += lines[i];
        }
    }
    return out;
}

void LspClient::stop() noexcept
{
    stream_.stop();
    ready_ = false;
}

void LspClient::stop_later( std::unique_ptr<LspClient> client ) noexcept
{
    if( client == nullptr ) {
        return;
    }
    client->stream_.let_go();
    std::thread( [held = std::move( client )]() mutable { held.reset(); } ).detach();
}

void LspClient::send( JsonValue message )
{
    if( !ready_ ) {
        waiting_.push_back( std::move( message ) );
        return;
    }
    stream_.send( message );
}

std::int64_t LspClient::request( std::string_view method, JsonValue params )
{
    const std::int64_t id = next_id_++;
    asked_[id] = std::string( method );
    send( JsonValue( JsonValue::Object{ { "jsonrpc", JsonValue( "2.0" ) },
                                        { "id", JsonValue( id ) },
                                        { "method", JsonValue( method ) },
                                        { "params", std::move( params ) } } ) );
    return id;
}

void LspClient::notify( std::string_view method, JsonValue params )
{
    send( JsonValue( JsonValue::Object{ { "jsonrpc", JsonValue( "2.0" ) },
                                        { "method", JsonValue( method ) },
                                        { "params", std::move( params ) } } ) );
}

void LspClient::open( std::string_view path, std::string_view language_id, std::string_view text )
{
    std::int64_t &version = versions_[std::string( path )];
    version = 1;
    notify( "textDocument/didOpen",
            JsonValue( JsonValue::Object{
                { "textDocument",
                  JsonValue( JsonValue::Object{ { "uri", JsonValue( uri_of( path ) ) },
                                                { "languageId", JsonValue( language_id ) },
                                                { "version", JsonValue( version ) },
                                                { "text", JsonValue( text ) } } ) } } ) );
}

void LspClient::change( std::string_view path, gui::TextPosition from, gui::TextPosition to,
                        std::string_view text )
{
    std::int64_t &version = versions_[std::string( path )];
    ++version;
    JsonValue::Object range{ { "start", position( from ) }, { "end", position( to ) } };
    notify( "textDocument/didChange",
            JsonValue( JsonValue::Object{
                { "textDocument",
                  JsonValue( JsonValue::Object{ { "uri", JsonValue( uri_of( path ) ) },
                                                { "version", JsonValue( version ) } } ) },
                { "contentChanges", JsonValue( JsonValue::Array{ JsonValue( JsonValue::Object{
                                        { "range", JsonValue( std::move( range ) ) },
                                        { "text", JsonValue( text ) } } ) } ) } } ) );
}

void LspClient::saved( std::string_view path )
{
    notify( "textDocument/didSave",
            JsonValue( JsonValue::Object{ { "textDocument", document( path ) } } ) );
}

void LspClient::close( std::string_view path )
{
    versions_.erase( std::string( path ) );
    notify( "textDocument/didClose",
            JsonValue( JsonValue::Object{ { "textDocument", document( path ) } } ) );
}

std::int64_t LspClient::complete( std::string_view path, gui::TextPosition at )
{
    return request( "textDocument/completion",
                    JsonValue( JsonValue::Object{ { "textDocument", document( path ) },
                                                  { "position", position( at ) } } ) );
}

std::int64_t LspClient::define( std::string_view path, gui::TextPosition at )
{
    return request( "textDocument/definition",
                    JsonValue( JsonValue::Object{ { "textDocument", document( path ) },
                                                  { "position", position( at ) } } ) );
}

std::int64_t LspClient::format( std::string_view path, std::uint8_t tab_width, bool tabs )
{
    const std::int64_t id = request(
        "textDocument/formatting",
        JsonValue( JsonValue::Object{
            { "textDocument", document( path ) },
            { "options", JsonValue( JsonValue::Object{
                             { "tabSize", JsonValue( static_cast<std::int64_t>( tab_width ) ) },
                             { "insertSpaces", JsonValue( !tabs ) } } ) } } ) );
    formatting_[id] = std::string( path );
    return id;
}

std::int64_t LspClient::rename( std::string_view path, gui::TextPosition at, std::string_view name )
{
    return request( "textDocument/rename",
                    JsonValue( JsonValue::Object{ { "textDocument", document( path ) },
                                                  { "position", position( at ) },
                                                  { "newName", JsonValue( name ) } } ) );
}

std::int64_t LspClient::hover( std::string_view path, gui::TextPosition at )
{
    return request( "textDocument/hover",
                    JsonValue( JsonValue::Object{ { "textDocument", document( path ) },
                                                  { "position", position( at ) } } ) );
}

std::int64_t LspClient::fixes_for( std::string_view path, gui::TextPosition from,
                                   gui::TextPosition to )
{
    // The problems kept that touch the range: the context the server's
    // quick fixes are for.
    JsonValue::Array problems;
    for( const LspDiagnostic &d : diagnostics( path ) ) {
        if( d.to < from || to < d.from ) {
            continue;
        }
        problems.emplace_back( JsonValue::Object{
            { "range", JsonValue( JsonValue::Object{ { "start", position( d.from ) },
                                                     { "end", position( d.to ) } } ) },
            { "severity", JsonValue( static_cast<std::int64_t>( d.severity ) ) },
            // As the server said it: clangd finds a problem's fixes by its
            // message, and only clangd's inline fixes took its note off.
            { "message",
              JsonValue( d.fixes.empty() ? d.message : d.message + std::string( fix_note ) ) } } );
    }
    return request(
        "textDocument/codeAction",
        JsonValue( JsonValue::Object{
            { "textDocument", document( path ) },
            { "range", JsonValue( JsonValue::Object{ { "start", position( from ) },
                                                     { "end", position( to ) } } ) },
            { "context",
              JsonValue( JsonValue::Object{
                  { "diagnostics", JsonValue( std::move( problems ) ) },
                  { "only", JsonValue( JsonValue::Array{ JsonValue( "quickfix" ) } ) } } ) } } ) );
}

std::int64_t LspClient::references( std::string_view path, gui::TextPosition at )
{
    return request( "textDocument/references",
                    JsonValue( JsonValue::Object{
                        { "textDocument", document( path ) },
                        { "position", position( at ) },
                        { "context", JsonValue( JsonValue::Object{
                                         { "includeDeclaration", JsonValue( true ) } } ) } } ) );
}

std::int64_t LspClient::outline( std::string_view path )
{
    const std::int64_t id =
        request( "textDocument/documentSymbol",
                 JsonValue( JsonValue::Object{ { "textDocument", document( path ) } } ) );
    outlining_[id] = std::string( path ); // a DocumentSymbol names no file
    return id;
}

std::int64_t LspClient::find_symbols( std::string_view query )
{
    return request( "workspace/symbol",
                    JsonValue( JsonValue::Object{ { "query", JsonValue( query ) } } ) );
}

void LspClient::poll()
{
    for( const JsonValue &message : stream_.take() ) {
        handle( message );
    }
}

void LspClient::handle( const JsonValue &message )
{
    const JsonValue *method = message.find( "method" );
    const JsonValue *id = message.find( "id" );
    if( method != nullptr && id != nullptr ) {
        // The server asks (a progress token, a configuration): answered
        // with nothing, so it does not wait.
        send( JsonValue( JsonValue::Object{ { "jsonrpc", JsonValue( "2.0" ) },
                                            { "id", *id },
                                            { "result", JsonValue( nullptr ) } } ) );
        return;
    }
    if( method != nullptr ) {
        if( text_of( method ) != "textDocument/publishDiagnostics" ) {
            return;
        }
        const JsonValue *params = message.find( "params" );
        if( params == nullptr ) {
            return;
        }
        std::vector<LspDiagnostic> found;
        if( const JsonValue *list = params->find( "diagnostics" ) ) {
            if( const JsonValue::Array *items = list->array_if() ) {
                for( const JsonValue &item : *items ) {
                    const JsonValue *range = item.find( "range" );
                    LspDiagnostic d{
                        .from = position_of( range != nullptr ? range->find( "start" ) : nullptr ),
                        .to = position_of( range != nullptr ? range->find( "end" ) : nullptr ),
                        .severity = static_cast<std::uint8_t>( std::clamp<std::int64_t>(
                            number_of( item.find( "severity" ), 1 ), 1, 4 ) ),
                        .message = text_of( item.find( "message" ) ),
                        .fixes = {}
                    };
                    fixes_of( item.find( "codeActions" ), d.fixes );
                    if( !d.fixes.empty() && d.message.ends_with( fix_note ) ) {
                        d.message.resize( d.message.size() - fix_note.size() );
                    }
                    found.push_back( std::move( d ) );
                }
            }
        }
        diagnostics_[path_of( text_of( params->find( "uri" ) ) )] = std::move( found );
        ++diagnostics_version_;
        return;
    }
    if( id == nullptr ) {
        return;
    }
    const std::int64_t answered = number_of( id, -1 );
    const auto asked = asked_.find( answered );
    if( asked == asked_.end() ) {
        return;
    }
    const std::string what = std::move( asked->second );
    asked_.erase( asked );
    const JsonValue *result = message.find( "result" );
    const JsonValue *error = message.find( "error" );
    const std::string refused =
        error != nullptr ? text_of( error->find( "message" ) ) : std::string();
    if( what == "initialize" ) {
        ready_ = true;
        notify( "initialized", JsonValue( JsonValue::Object{} ) );
        std::vector<JsonValue> waiting = std::move( waiting_ );
        waiting_.clear();
        for( JsonValue &m : waiting ) {
            send( std::move( m ) );
        }
        return;
    }
    if( what == "textDocument/completion" ) {
        completions_.clear();
        // A list, or { isIncomplete, items }.
        const JsonValue::Array *items = result != nullptr ? result->array_if() : nullptr;
        if( items == nullptr && result != nullptr ) {
            if( const JsonValue *inner = result->find( "items" ) ) {
                items = inner->array_if();
            }
        }
        // In the server's rank (`sortText`, where it gives one), as it is shown.
        std::vector<std::pair<std::string, std::size_t>> ranks;
        if( items != nullptr ) {
            completions_.reserve( items->size() );
            ranks.reserve( items->size() );
            for( const JsonValue &item : *items ) {
                ranks.emplace_back( text_of( item.find( "sortText" ) ), ranks.size() );
                LspCompletion c{ .label = text_of( item.find( "label" ) ),
                                 .insert = text_of( item.find( "insertText" ) ),
                                 .detail = text_of( item.find( "detail" ) ),
                                 .filter = text_of( item.find( "filterText" ) ) };
                // 2: a snippet (1, or none given, plain text).
                if( const JsonValue *format = item.find( "insertTextFormat" ) ) {
                    const std::uint64_t *u = format->unsigned_integer_if();
                    const std::int64_t *i = format->signed_integer_if();
                    c.snippet = ( u != nullptr && *u == 2 ) || ( i != nullptr && *i == 2 );
                }
                if( const JsonValue *edit = item.find( "textEdit" ) ) {
                    if( const std::string *text = edit->find( "newText" ) != nullptr
                                                      ? edit->find( "newText" )->string_if()
                                                      : nullptr ) {
                        c.insert = *text;
                    }
                }
                if( c.insert.empty() ) {
                    c.insert = c.label;
                }
                // clangd puts a space or a bullet before a label: not the name.
                const std::size_t start = c.label.find_first_not_of( " \xE2\x80\xA2" );
                c.label = start == std::string::npos ? c.label : c.label.substr( start );
                if( c.filter == c.label ) {
                    c.filter.clear(); // the label's: not kept twice
                }
                completions_.push_back( std::move( c ) );
            }
        }
        if( std::ranges::any_of( ranks, []( const auto &r ) { return !r.first.empty(); } ) ) {
            std::ranges::stable_sort( ranks, {}, &std::pair<std::string, std::size_t>::first );
            std::vector<LspCompletion> ranked;
            ranked.reserve( completions_.size() );
            for( const auto &[rank, at] : ranks ) {
                ranked.push_back( std::move( completions_[at] ) );
            }
            completions_ = std::move( ranked );
        }
        completed_id_ = answered;
        return;
    }
    if( what == "textDocument/definition" ) {
        definition_.reset();
        // A location, or a list of them (or of links).
        const JsonValue *first = result;
        if( result != nullptr ) {
            if( const JsonValue::Array *list = result->array_if() ) {
                first = list->empty() ? nullptr : &list->front();
            }
        }
        if( first != nullptr && !first->is_null() ) {
            const JsonValue *uri =
                first->find( "uri" ) != nullptr ? first->find( "uri" ) : first->find( "targetUri" );
            const JsonValue *range = first->find( "range" ) != nullptr
                                         ? first->find( "range" )
                                         : first->find( "targetSelectionRange" );
            if( uri != nullptr ) {
                definition_ = LspLocation{
                    .path = path_of( text_of( uri ) ),
                    .at = position_of( range != nullptr ? range->find( "start" ) : nullptr )
                };
            }
        }
        defined_id_ = answered;
        return;
    }
    if( what == "textDocument/formatting" ) {
        edits_.clear();
        const auto file = formatting_.find( answered );
        if( file != formatting_.end() ) {
            edits_of( result, file->second, edits_ );
            formatting_.erase( file );
        }
        refused_ = refused;
        edited_id_ = answered;
        return;
    }
    if( what == "textDocument/rename" ) {
        // A WorkspaceEdit: { changes: { uri: edits } } or { documentChanges:
        // [{ textDocument: { uri }, edits }] } (file operations skipped).
        edits_.clear();
        workspace_edits_of( result, edits_ );
        refused_ = refused;
        edited_id_ = answered;
        return;
    }
    if( what == "textDocument/codeAction" ) {
        fixes_.clear();
        fixes_of( result, fixes_ );
        refused_ = refused;
        fixed_id_ = answered;
        return;
    }
    if( what == "textDocument/hover" ) {
        hover_ = result != nullptr && !result->is_null() ? hover_of( result->find( "contents" ) )
                                                         : std::string();
        refused_ = refused;
        hovered_id_ = answered;
        return;
    }
    if( what == "textDocument/references" ) {
        references_.clear();
        if( const JsonValue::Array *list = result != nullptr ? result->array_if() : nullptr ) {
            for( const JsonValue &place : *list ) {
                const JsonValue *range = place.find( "range" );
                references_.push_back(
                    { .path = path_of( text_of( place.find( "uri" ) ) ),
                      .at = position_of( range != nullptr ? range->find( "start" ) : nullptr ) } );
            }
        }
        refused_ = refused;
        referenced_id_ = answered;
        return;
    }
    if( what == "textDocument/documentSymbol" ) {
        // DocumentSymbols, nested; or SymbolInformations, flat (an older server's).
        outline_.clear();
        if( const JsonValue::Array *list = result != nullptr ? result->array_if() : nullptr ) {
            const bool nested = !list->empty() && list->front().find( "location" ) == nullptr;
            if( nested ) {
                const auto file = outlining_.find( answered );
                outline_of( *list, file != outlining_.end() ? file->second : std::string(), 0,
                            outline_ );
            } else {
                for( const JsonValue &symbol : *list ) {
                    outline_.push_back( symbol_of( symbol ) );
                }
            }
        }
        outlining_.erase( answered );
        refused_ = refused;
        outlined_id_ = answered;
        return;
    }
    if( what == "workspace/symbol" ) {
        found_symbols_.clear();
        if( const JsonValue::Array *list = result != nullptr ? result->array_if() : nullptr ) {
            found_symbols_.reserve( list->size() );
            for( const JsonValue &symbol : *list ) {
                found_symbols_.push_back( symbol_of( symbol ) );
            }
        }
        refused_ = refused;
        found_id_ = answered;
    }
}

std::span<const LspDiagnostic> LspClient::diagnostics( std::string_view path ) const
{
    const auto found = diagnostics_.find( path );
    return found == diagnostics_.end() ? std::span<const LspDiagnostic>() : found->second;
}

std::vector<std::string_view> LspClient::diagnosed() const
{
    std::vector<std::string_view> paths;
    for( const auto &[path, found] : diagnostics_ ) {
        if( !found.empty() ) {
            paths.emplace_back( path ); // a file cleared (an empty list) has none
        }
    }
    return paths;
}

} // namespace sq::code
