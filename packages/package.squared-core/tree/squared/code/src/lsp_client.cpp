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

std::string LspClient::frame( const JsonValue &message )
{
    const data::JsonWriteResult written = data::write_json( message );
    const std::string_view text =
        written.has_value() ? std::string_view( *written ) : std::string_view();
    return "Content-Length: " + std::to_string( text.size() ) + "\r\n\r\n" + std::string( text );
}

std::vector<JsonValue> LspClient::unframe( std::string &bytes )
{
    std::vector<JsonValue> out;
    std::size_t at = 0;
    for( ;; ) {
        const std::size_t end = bytes.find( "\r\n\r\n", at );
        if( end == std::string::npos ) {
            break;
        }
        // The headers: Content-Length is the one that counts.
        std::size_t length = 0;
        bool found = false;
        const std::string_view headers( bytes.data() + at, end - at );
        constexpr std::string_view name = "Content-Length:";
        if( const std::size_t h = headers.find( name ); h != std::string_view::npos ) {
            std::string_view digits = headers.substr( h + name.size() );
            digits.remove_prefix( std::min( digits.find_first_not_of( ' ' ), digits.size() ) );
            found = std::from_chars( digits.data(), digits.data() + digits.size(), length ).ec ==
                    std::errc{};
        }
        const std::size_t body = end + 4;
        if( !found ) {
            at = body; // not a frame: skipped
            continue;
        }
        if( bytes.size() - body < length ) {
            break; // the rest has not come
        }
        data::JsonParseResult parsed =
            data::parse_json( std::string_view( bytes.data() + body, length ) );
        if( parsed.has_value() ) {
            out.push_back( std::move( *parsed ) );
        }
        at = body + length;
    }
    bytes.erase( 0, at );
    return out;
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
    if( reader_.joinable() ) {
        return std::unexpected( term::PtyError{ .code = term::PtyErrorCode::already_running } );
    }
    std::vector<std::string_view> arguments( options.arguments.begin(), options.arguments.end() );
    std::vector<std::string_view> environment( options.environment.begin(),
                                               options.environment.end() );
    term::PtyConfig config;
    config.program = options.program;
    config.arguments = arguments;
    config.environment = environment;
    config.directory = options.root;
    if( term::PtyResult started = process_.spawn( config ); !started.has_value() ) {
        return started;
    }
    stopping_ = false;
    ready_ = false;
    reader_ = std::thread( [this] { read_loop(); } );
    writer_ = std::thread( [this] { write_loop(); } );
    // Positions as bytes (UTF-8), as the views keep them.
    JsonValue::Object capabilities{
        { "general",
          JsonValue( JsonValue::Object{
              { "positionEncodings", JsonValue( JsonValue::Array{ JsonValue( "utf-8" ) } ) } } ) },
        { "textDocument",
          JsonValue( JsonValue::Object{
              { "publishDiagnostics", JsonValue( JsonValue::Object{} ) },
              { "completion",
                JsonValue( JsonValue::Object{
                    { "completionItem", JsonValue( JsonValue::Object{
                                            { "snippetSupport", JsonValue( false ) } } ) } } ) },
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
    const std::string bytes = frame( JsonValue( JsonValue::Object{
        { "jsonrpc", JsonValue( "2.0" ) },
        { "id", JsonValue( id ) },
        { "method", JsonValue( "initialize" ) },
        { "params", JsonValue( JsonValue::Object{
                        { "processId", JsonValue( nullptr ) },
                        { "rootUri", JsonValue( uri_of( options.root ) ) },
                        { "capabilities", JsonValue( std::move( capabilities ) ) },
                        { "offsetEncoding",
                          JsonValue( JsonValue::Array{ JsonValue( "utf-8" ) } ) } } ) } } ) );
    {
        const std::lock_guard lock( mutex_ );
        outbox_ += bytes;
    }
    wake_.notify_all();
    return {};
}

bool LspClient::running() noexcept
{
    return reader_.joinable() && !process_.poll_exit();
}

void LspClient::stop() noexcept
{
    {
        const std::lock_guard lock( mutex_ );
        stopping_ = true;
    }
    wake_.notify_all();
    if( writer_.joinable() ) {
        writer_.join();
    }
    if( reader_.joinable() ) {
        reader_.join();
    }
    process_.end();
    ready_ = false;
}

void LspClient::stop_later( std::unique_ptr<LspClient> client ) noexcept
{
    if( client == nullptr ) {
        return;
    }
    {
        const std::lock_guard lock( client->mutex_ );
        client->stopping_ = true;
    }
    client->wake_.notify_all();
    std::thread( [held = std::move( client )]() mutable { held.reset(); } ).detach();
}

void LspClient::send( JsonValue message )
{
    if( !ready_ ) {
        waiting_.push_back( std::move( message ) );
        return;
    }
    const std::string bytes = frame( message );
    {
        const std::lock_guard lock( mutex_ );
        outbox_ += bytes;
    }
    wake_.notify_all();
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
    std::vector<JsonValue> messages;
    {
        const std::lock_guard lock( mutex_ );
        messages.swap( inbox_ );
    }
    for( const JsonValue &message : messages ) {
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
                    found.push_back(
                        { .from =
                              position_of( range != nullptr ? range->find( "start" ) : nullptr ),
                          .to = position_of( range != nullptr ? range->find( "end" ) : nullptr ),
                          .severity = static_cast<std::uint8_t>( std::clamp<std::int64_t>(
                              number_of( item.find( "severity" ), 1 ), 1, 4 ) ),
                          .message = text_of( item.find( "message" ) ) } );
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
        if( items != nullptr ) {
            for( const JsonValue &item : *items ) {
                LspCompletion c{ .label = text_of( item.find( "label" ) ),
                                 .insert = text_of( item.find( "insertText" ) ),
                                 .detail = text_of( item.find( "detail" ) ) };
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
                completions_.push_back( std::move( c ) );
            }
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
        if( result != nullptr ) {
            if( const JsonValue *changes = result->find( "changes" ) ) {
                if( const JsonValue::Object *files = changes->object_if() ) {
                    for( const auto &[uri, list] : *files ) {
                        edits_of( &list, path_of( uri ), edits_ );
                    }
                }
            }
            if( const JsonValue *changes = result->find( "documentChanges" ) ) {
                if( const JsonValue::Array *files = changes->array_if() ) {
                    for( const JsonValue &file : *files ) {
                        const JsonValue *doc = file.find( "textDocument" );
                        if( doc != nullptr ) {
                            edits_of( file.find( "edits" ),
                                      path_of( text_of( doc->find( "uri" ) ) ), edits_ );
                        }
                    }
                }
            }
        }
        refused_ = refused;
        edited_id_ = answered;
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

void LspClient::read_loop()
{
    std::array<std::byte, 16384> buffer{};
    std::string pending;
    for( ;; ) {
        {
            const std::lock_guard lock( mutex_ );
            if( stopping_ ) {
                return;
            }
        }
        static_cast<void>( process_.wait_readable( 50 ) );
        const std::size_t got = process_.read( buffer );
        if( got == 0 ) {
            static_cast<void>( process_.read_errors( buffer ) ); // its log: not kept
        }
        if( got > 0 ) {
            pending.append( reinterpret_cast<const char *>( buffer.data() ), got );
            // Framed and parsed here, off the UI thread.
            std::vector<JsonValue> messages = unframe( pending );
            if( !messages.empty() ) {
                const std::lock_guard lock( mutex_ );
                for( JsonValue &m : messages ) {
                    inbox_.push_back( std::move( m ) );
                }
            }
        }
        if( process_.closed() ) {
            return;
        }
    }
}

void LspClient::write_loop()
{
    for( ;; ) {
        std::string bytes;
        {
            std::unique_lock lock( mutex_ );
            wake_.wait( lock, [this] { return stopping_ || !outbox_.empty(); } );
            if( stopping_ && outbox_.empty() ) {
                return;
            }
            bytes.swap( outbox_ );
        }
        std::string_view rest = bytes;
        while( !rest.empty() ) {
            const std::size_t wrote = process_.write( rest, 200 );
            if( wrote == 0 ) {
                const std::lock_guard lock( mutex_ );
                if( stopping_ || process_.closed() ) {
                    return;
                }
            }
            rest.remove_prefix( wrote );
        }
    }
}

} // namespace sq::code
