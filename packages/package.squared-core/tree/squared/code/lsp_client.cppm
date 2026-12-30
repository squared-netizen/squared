export module sq.code:lsp_client;

import :edit_text;
import :json_stream;
import sq.data;
import sq.gui;
import sq.term;
import std;

export namespace sq::code
{

/** @brief A problem a language server found: where, how bad (1 error .. 4 hint), what. */
/** @brief An edit a server asks for (a format's, a rename's, a fix's): in which file. */
struct LspEdit
{
        std::string path;
        TextEdit edit;
};

/**
 * @brief A fix a server offers for a problem (a quick fix: clangd's "insert
 * ';'"): what it is called and the edits that make it, in the server's
 * order. `preferred` is the one the server would make (`isPreferred`).
 */
struct LspFix
{
        std::string title;
        std::vector<LspEdit> edits;
        bool preferred = false;
};

struct LspDiagnostic
{
        gui::TextPosition from;
        gui::TextPosition to;
        std::uint8_t severity = 1;
        std::string message;
        /**
         * @brief Its fixes, as the server sent them with it (clangd's
         * `codeActionsInline`); none when it has none, or the server sends
         * them only when asked (`LspClient::fixes_for`).
         */
        std::vector<LspFix> fixes;
};

/**
 * @brief One of a completion's items: what it shows, what it puts in, what it
 * is, and what typed text is matched against (`filterText`; empty when it is
 * the label, as it nearly always is).
 */
struct LspCompletion
{
        std::string label;
        std::string insert;
        std::string detail;
        std::string filter;
        /// `insert` is an LSP snippet (`for (${1:init}; ...) {\n$0\n}`):
        /// read it with parse_snippet; only when the client asks for them.
        bool snippet{ false };
        /** @brief What typed text is matched against. */
        [[nodiscard]] std::string_view matched() const noexcept
        {
            return filter.empty() ? std::string_view( label ) : std::string_view( filter );
        }
};

/**
 * @brief Whether `typed` still picks `name` from a server's completions, as
 * clangd's own matching does: its characters in order, any case, the first
 * at the name's start (`vec` and `VTR` pick `vector`; `ec` does not). For
 * what was typed after the list was asked for; the server's order is kept.
 */
[[nodiscard]] constexpr bool completion_matches( std::string_view typed,
                                                 std::string_view name ) noexcept
{
    const auto lower = []( char c ) noexcept {
        return c >= 'A' && c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c;
    };
    if( typed.empty() ) {
        return true;
    }
    if( name.empty() || lower( typed.front() ) != lower( name.front() ) ) {
        return false;
    }
    std::size_t at = 1;
    for( const char c : typed.substr( 1 ) ) {
        while( at < name.size() && lower( name[at] ) != lower( c ) ) {
            ++at;
        }
        if( at == name.size() ) {
            return false;
        }
        ++at;
    }
    return true;
}

/**
 * @brief Where completion stands at a caret: the name being typed (the word
 * of letters, digits and `_` just before it) and whether that name follows
 * a member or scope (`.`, `->` or `::`), where every member is offered.
 */
struct CompletionContext
{
        /** @brief The name typed so far, a view into the line given. */
        std::string_view word;
        /** @brief It follows `.`, `->` or `::`. */
        bool after_member = false;
        /**
         * @brief A list is worth showing: a name of two characters or more, or
         * anything after a member (`app.` lists `app`'s members at once).
         */
        [[nodiscard]] constexpr bool wanted() const noexcept
        {
            return word.size() >= 2 || after_member;
        }
        /**
         * @brief Worth asking the server for now: a name begun, or a member
         * just reached; what is asked early is ready when the list is wanted.
         */
        [[nodiscard]] constexpr bool asks() const noexcept { return !word.empty() || after_member; }
};

/**
 * @brief Completion's context at the end of `before`, a line's text up to
 * the caret. Pure and allocation free: every frame's question can ask it.
 */
[[nodiscard]] constexpr CompletionContext completion_context( std::string_view before ) noexcept
{
    const auto name_char = []( char c ) noexcept {
        return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) ||
               c == '_';
    };
    std::size_t start = before.size();
    while( start > 0 && name_char( before[start - 1] ) ) {
        --start;
    }
    const std::string_view head = before.substr( 0, start );
    return { .word = before.substr( start ),
             .after_member =
                 head.ends_with( '.' ) || head.ends_with( "->" ) || head.ends_with( "::" ) };
}

/** @brief A place in a file: a definition's. */
struct LspLocation
{
        std::string path;
        gui::TextPosition at;
};

/**
 * @brief A symbol a server named: a file's outline's, or one a workspace
 * search found. `kind` is LSP's SymbolKind (1 file .. 26 type parameter;
 * `symbol_kind_name` says it); `depth` is how deep in the outline (0 at the
 * top; a search's are all 0). `detail` is what the server adds: a
 * function's signature in an outline, the enclosing name in a search.
 */
struct LspSymbol
{
        std::string name;
        std::string detail;
        LspLocation place;
        std::uint8_t kind = 0;
        std::uint8_t depth = 0;
};

/** @brief LSP's SymbolKind, said in a word ("function", "class"); "symbol" for one it does not know. */
[[nodiscard]] constexpr std::string_view symbol_kind_name( std::uint8_t kind ) noexcept
{
    constexpr std::array<std::string_view, 27> names{
        "symbol",   "file",     "module",        "namespace",   "package",     "class",
        "method",   "property", "field",         "constructor", "enum",        "interface",
        "function", "variable", "constant",      "string",      "number",      "boolean",
        "array",    "object",   "key",           "null",        "enum member", "struct",
        "event",    "operator", "type parameter"
    };
    return kind < names.size() ? names[kind] : names[0];
}

/**
 * @brief A language server (clangd) driven over its stdin and stdout:
 * JSON-RPC in Content-Length frames (a JsonStream), through sq.data's JSON.
 *
 * The stream's two threads move the bytes and parse them. Everything else is the UI
 * thread's, and nothing on it waits: requests are queued, `poll` (each
 * frame) takes what has come. Positions are bytes in a line (the client asks
 * for UTF-8 positions, as clangd gives them), as the views' are.
 *
 * Documents are given whole once (`open`), then by their changes, as
 * EditText's edits are made (`change`). Until the server has answered
 * `initialize`, what is sent waits.
 */
class LspClient final
{
    public:
        struct Options
        {
                std::string program = "clangd";
                std::vector<std::string> arguments;
                /// The workspace: its root, where the server starts.
                std::string root;
                std::vector<std::string> environment;
                /// Completions as snippets, where the server has them: a
                /// call's arguments and a loop's parts as stops (clangd's
                /// `for` forms come only then). Off: names alone.
                bool snippets{ false };
        };

        LspClient() = default;
        ~LspClient();
        LspClient( const LspClient & ) = delete;
        LspClient &operator=( const LspClient & ) = delete;
        LspClient( LspClient && ) = delete;
        LspClient &operator=( LspClient && ) = delete;

        /**
         * @brief The server started and asked to initialize: true when it did,
         * else why not (sq.term's `PtyError`, as `Pty::spawn` gives it).
         */
        [[nodiscard]] term::PtyResult start( const Options &options );
        /** @brief The server is running (it may not have answered yet). */
        [[nodiscard]] bool running() noexcept;
        /**
         * @brief Why the server stopped, once `running` has said it has: how
         * it ended (an exit code, or the signal that ended it) and the last
         * few lines it wrote to stderr. Empty while it runs.
         */
        [[nodiscard]] std::string stopped_why();
        /** @brief It answered `initialize`: what is sent goes straight on. */
        [[nodiscard]] bool ready() const noexcept { return ready_; }
        /**
         * @brief The server ended (its stdin closed, then signals) and the threads with it.
         * It can wait (a server slow to go is given a moment, then signals):
         * from the UI thread, `stop_later`.
         */
        void stop() noexcept;
        /**
         * @brief `client` stopped on a thread of its own, then let go: the
         * caller waits for nothing. Its threads are told at once; a server
         * slow to go waits there, not on the caller.
         */
        static void stop_later( std::unique_ptr<LspClient> client ) noexcept;

        void open( std::string_view path, std::string_view language_id, std::string_view text );
        /** @brief Text from `from` up to `to` (as it was) replaced by `text`. */
        void change( std::string_view path, gui::TextPosition from, gui::TextPosition to,
                     std::string_view text );
        void saved( std::string_view path );
        void close( std::string_view path );

        /** @brief Completions at `at` asked for: the request's id (`completed_id` once answered). */
        std::int64_t complete( std::string_view path, gui::TextPosition at );
        /** @brief Where what is at `at` is defined, asked for: the request's id. */
        std::int64_t define( std::string_view path, gui::TextPosition at );
        /** @brief The whole file formatted, asked for (`edited_id`, `edits`). */
        std::int64_t format( std::string_view path, std::uint8_t tab_width, bool tabs );
        /** @brief What is at `at` renamed `name` wherever it is used (`edited_id`, `edits`). */
        std::int64_t rename( std::string_view path, gui::TextPosition at, std::string_view name );
        /** @brief What is at `at`, described (`hovered_id`, `hover`). */
        std::int64_t hover( std::string_view path, gui::TextPosition at );
        /** @brief Where what is at `at` is used, its declaration too (`referenced_id`, `references`). */
        std::int64_t references( std::string_view path, gui::TextPosition at );
        /**
         * @brief The quick fixes for the problems in `path` from `from` up to
         * `to`, asked for (`fixed_id`, `fixes`): for a server that does not
         * send them with its diagnostics. The problems kept for that range go
         * with the request, as the protocol asks.
         */
        std::int64_t fixes_for( std::string_view path, gui::TextPosition from,
                                gui::TextPosition to );

        /** @brief The symbols in `path`, outermost first, each followed by those inside it (`outlined_id`, `outline`). */
        std::int64_t outline( std::string_view path );
        /** @brief The workspace's symbols whose names match `query` (the server's fuzzy match) (`found_id`, `found_symbols`). */
        std::int64_t find_symbols( std::string_view query );

        /** @brief What came since, handled: diagnostics kept, answers noted. UI thread. */
        void poll();
        /** @brief One message handled, as `poll` does each (a test's, too). */
        void handle( const data::JsonValue &message );

        [[nodiscard]] std::span<const LspDiagnostic> diagnostics( std::string_view path ) const;
        /** @brief The files that have diagnostics now, in path order (a Problems list's). */
        [[nodiscard]] std::vector<std::string_view> diagnosed() const;
        /** @brief Moves on whenever any file's diagnostics do. */
        [[nodiscard]] std::uint64_t diagnostics_version() const noexcept
        {
            return diagnostics_version_;
        }
        [[nodiscard]] std::int64_t completed_id() const noexcept { return completed_id_; }
        [[nodiscard]] const std::vector<LspCompletion> &completions() const noexcept
        {
            return completions_;
        }
        [[nodiscard]] std::int64_t defined_id() const noexcept { return defined_id_; }
        [[nodiscard]] const std::optional<LspLocation> &definition() const noexcept
        {
            return definition_;
        }
        /** @brief The last format's or rename's edits, each file's in the server's order. */
        [[nodiscard]] std::int64_t edited_id() const noexcept { return edited_id_; }
        [[nodiscard]] const std::vector<LspEdit> &edits() const noexcept { return edits_; }
        /** @brief The last hover's text (plain, or the server's Markdown); empty: nothing there. */
        [[nodiscard]] std::int64_t hovered_id() const noexcept { return hovered_id_; }
        [[nodiscard]] const std::string &hover() const noexcept { return hover_; }
        /** @brief The last `fixes_for`'s fixes, in the server's order. */
        [[nodiscard]] std::int64_t fixed_id() const noexcept { return fixed_id_; }
        [[nodiscard]] const std::vector<LspFix> &fixes() const noexcept { return fixes_; }
        [[nodiscard]] std::int64_t referenced_id() const noexcept { return referenced_id_; }
        [[nodiscard]] const std::vector<LspLocation> &references() const noexcept
        {
            return references_;
        }
        [[nodiscard]] std::int64_t outlined_id() const noexcept { return outlined_id_; }
        [[nodiscard]] const std::vector<LspSymbol> &outline() const noexcept { return outline_; }
        [[nodiscard]] std::int64_t found_id() const noexcept { return found_id_; }
        [[nodiscard]] const std::vector<LspSymbol> &found_symbols() const noexcept
        {
            return found_symbols_;
        }
        /** @brief Why the last format, rename, hover, references, fixes, outline or symbol search answer was an error; empty: it was not. */
        [[nodiscard]] const std::string &refused() const noexcept { return refused_; }
        /** @brief What went wrong last (a message the server's output broke on). */
        [[nodiscard]] const std::string &broken() const noexcept { return broken_; }

        /** @brief `message` framed: Content-Length, a blank line, the JSON (JsonStream's). */
        [[nodiscard]] static std::string frame( const data::JsonValue &message )
        {
            return JsonStream::frame( message );
        }
        /** @brief The whole frames at the front of `bytes`, taken off it and parsed (JsonStream's). */
        [[nodiscard]] static std::vector<data::JsonValue> unframe( std::string &bytes )
        {
            return JsonStream::unframe( bytes );
        }
        /** @brief A path as a file: URI, and back. */
        [[nodiscard]] static std::string uri_of( std::string_view path );
        [[nodiscard]] static std::string path_of( std::string_view uri );

    private:
        void send( data::JsonValue message );
        std::int64_t request( std::string_view method, data::JsonValue params );
        void notify( std::string_view method, data::JsonValue params );

        JsonStream stream_;

        std::int64_t next_id_ = 1;
        std::int64_t initialize_id_ = 0;
        bool ready_ = false;
        bool snippets_ = false;
        /// Sent before the server answered initialize: sent then, in order.
        std::vector<data::JsonValue> waiting_;
        std::map<std::string, std::int64_t> versions_;
        std::map<std::string, std::vector<LspDiagnostic>, std::less<>> diagnostics_;
        std::uint64_t diagnostics_version_ = 0;
        /// The requests asked, and which answer each wants.
        std::map<std::int64_t, std::string> asked_;
        std::int64_t completed_id_ = 0;
        std::vector<LspCompletion> completions_;
        std::int64_t defined_id_ = 0;
        std::optional<LspLocation> definition_;
        /// A format's file, by its request (the answer's edits name none).
        std::map<std::int64_t, std::string> formatting_;
        std::int64_t edited_id_ = 0;
        std::vector<LspEdit> edits_;
        std::int64_t hovered_id_ = 0;
        std::string hover_;
        std::int64_t referenced_id_ = 0;
        std::vector<LspLocation> references_;
        std::int64_t fixed_id_ = 0;
        std::vector<LspFix> fixes_;
        /// An outline's file, by its request (DocumentSymbols name none).
        std::map<std::int64_t, std::string> outlining_;
        std::int64_t outlined_id_ = 0;
        std::vector<LspSymbol> outline_;
        std::int64_t found_id_ = 0;
        std::vector<LspSymbol> found_symbols_;
        std::string refused_;
        std::string broken_;
};

} // namespace sq::code
