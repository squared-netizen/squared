module sq.code;

import std;

namespace sq::code
{

namespace
{

constexpr std::array cpp_keywords = std::to_array<std::string_view>( {
    "alignas",       "alignof",     "and",       "asm",       "auto",      "break",
    "case",          "catch",       "class",     "co_await",  "co_return", "co_yield",
    "concept",       "const",       "consteval", "constexpr", "constinit", "const_cast",
    "continue",      "decltype",    "default",   "delete",    "do",        "dynamic_cast",
    "else",          "enum",        "explicit",  "export",    "extern",    "false",
    "final",         "for",         "friend",    "goto",      "if",        "import",
    "inline",        "module",      "mutable",   "namespace", "new",       "noexcept",
    "not",           "nullptr",     "operator",  "or",        "override",  "private",
    "protected",     "public",      "requires",  "return",    "sizeof",    "static",
    "static_assert", "static_cast", "struct",    "switch",    "template",  "this",
    "throw",         "true",        "try",       "typedef",   "typeid",    "typename",
    "union",         "using",       "virtual",   "volatile",  "while",     "reinterpret_cast",
} );

constexpr std::array cpp_types = std::to_array<std::string_view>( {
    "bool",     "char",     "char8_t",    "char16_t",   "char32_t",    "double",  "float",
    "int",      "long",     "short",      "signed",     "unsigned",    "void",    "wchar_t",
    "size_t",   "int8_t",   "int16_t",    "int32_t",    "int64_t",     "uint8_t", "uint16_t",
    "uint32_t", "uint64_t", "ptrdiff_t",  "string",     "string_view", "vector",  "array",
    "span",     "optional", "unique_ptr", "shared_ptr", "std",
} );

constexpr std::array lua_keywords = std::to_array<std::string_view>( {
    "and",      "break",  "do",   "else", "elseif", "end",   "false", "for",
    "function", "goto",   "if",   "in",   "local",  "nil",   "not",   "or",
    "repeat",   "return", "then", "true", "until",  "while",
} );

constexpr std::array python_keywords = std::to_array<std::string_view>( {
    "False", "None",     "True",  "and",    "as",   "assert", "async",  "await",    "break",
    "class", "continue", "def",   "del",    "elif", "else",   "except", "finally",  "for",
    "from",  "global",   "if",    "import", "in",   "is",     "lambda", "nonlocal", "not",
    "or",    "pass",     "raise", "return", "try",  "while",  "with",   "yield",
} );

constexpr std::array shell_keywords = std::to_array<std::string_view>( {
    "case",
    "do",
    "done",
    "elif",
    "else",
    "esac",
    "export",
    "fi",
    "for",
    "function",
    "if",
    "in",
    "local",
    "return",
    "set",
    "then",
    "until",
    "while",
} );

constexpr std::array json_keywords = std::to_array<std::string_view>( { "true", "false", "null" } );

template<std::size_t N>
[[nodiscard]] bool listed( const std::array<std::string_view, N> &words,
                           std::string_view word ) noexcept
{
    return std::ranges::find( words, word ) != words.end();
}

[[nodiscard]] bool word_start( char c ) noexcept
{
    const auto u = static_cast<unsigned char>( c );
    return std::isalpha( u ) != 0 || c == '_' || u >= 0x80U;
}

[[nodiscard]] bool word_byte( char c ) noexcept
{
    return word_start( c ) || std::isdigit( static_cast<unsigned char>( c ) ) != 0;
}

[[nodiscard]] TokenKind word_kind( Language language, std::string_view word ) noexcept
{
    switch( language ) {
        case Language::cpp:
            return listed( cpp_keywords, word ) ? TokenKind::keyword
                   : listed( cpp_types, word )  ? TokenKind::type
                                                : TokenKind::text;
        case Language::lua:
            return listed( lua_keywords, word ) ? TokenKind::keyword : TokenKind::text;
        case Language::python:
            return listed( python_keywords, word ) ? TokenKind::keyword : TokenKind::text;
        case Language::shell:
            return listed( shell_keywords, word ) ? TokenKind::keyword : TokenKind::text;
        case Language::json:
            return listed( json_keywords, word ) ? TokenKind::keyword : TokenKind::text;
        case Language::diff:
        case Language::peg:
        case Language::plain:
            break;
    }
    return TokenKind::text;
}

/// What a line comment starts with; empty for none.
[[nodiscard]] std::string_view line_comment( Language language ) noexcept
{
    switch( language ) {
        case Language::cpp:
            return "//";
        case Language::lua:
            return "--";
        case Language::python:
        case Language::shell:
            return "#";
        case Language::json:
        case Language::diff:
        case Language::peg:
        case Language::plain:
            break;
    }
    return {};
}

/// A raw string's delimiter, as LexState keeps it (FNV-1a).
[[nodiscard]] std::uint32_t delimiter_hash( std::string_view delimiter ) noexcept
{
    std::uint32_t hash = 2166136261U;
    for( const char c : delimiter ) {
        hash ^= static_cast<unsigned char>( c );
        hash *= 16777619U;
    }
    return hash;
}

/// Lua's long bracket at `at` (`[[`, `[=[`, ...): its level, and how long it is.
struct LongBracket
{
        std::uint8_t level = 0;
        std::size_t length = 0;
};

[[nodiscard]] std::optional<LongBracket> long_bracket( std::string_view line,
                                                       std::size_t at ) noexcept
{
    if( at >= line.size() || line[at] != '[' ) {
        return std::nullopt;
    }
    std::size_t j = at + 1;
    while( j < line.size() && line[j] == '=' ) {
        ++j;
    }
    const std::size_t level = j - at - 1;
    if( j >= line.size() || line[j] != '[' || level > 255 ) {
        return std::nullopt;
    }
    return LongBracket{ static_cast<std::uint8_t>( level ), level + 2 };
}

/// Just past where what `state` is inside closes on `line`, looking from
/// `from`; npos when it stays open past the line.
[[nodiscard]] std::size_t close_of( Language language, const LexState &state, std::string_view line,
                                    std::size_t from ) noexcept
{
    constexpr std::size_t none = std::string_view::npos;
    switch( language ) {
        case Language::cpp:
            if( state.inside == LexState::Inside::comment ) {
                const std::size_t close = line.find( "*/", from );
                return close == none ? none : close + 2;
            }
            // A raw string: `)`, its delimiter, `"`; no escapes.
            for( std::size_t j = line.find( ')', from ); j != none; j = line.find( ')', j + 1 ) ) {
                const std::size_t length = state.length;
                const std::size_t quote = j + 1 + length;
                if( quote < line.size() && line[quote] == '"' &&
                    delimiter_hash( line.substr( j + 1, length ) ) == state.delimiter ) {
                    return quote + 1;
                }
            }
            return none;
        case Language::lua:
            // `]`, as many `=` as it opened with, `]`.
            for( std::size_t j = line.find( ']', from ); j != none; j = line.find( ']', j + 1 ) ) {
                std::size_t k = j + 1;
                while( k < line.size() && line[k] == '=' ) {
                    ++k;
                }
                if( k < line.size() && line[k] == ']' && k - j - 1 == std::size_t{ state.level } ) {
                    return k + 1;
                }
            }
            return none;
        case Language::python:
        case Language::shell: {
            const auto quote = static_cast<char>( state.level );
            const bool triple = language == Language::python;
            for( std::size_t j = from; j < line.size(); ++j ) {
                if( line[j] == '\\' && ( triple || quote == '"' ) ) {
                    ++j; // the next escaped
                } else if( line[j] == quote &&
                           ( !triple || ( j + 2 < line.size() && line[j + 1] == quote &&
                                          line[j + 2] == quote ) ) ) {
                    return j + ( triple ? 3 : 1 );
                }
            }
            return none;
        }
        case Language::json:
        case Language::diff:
        case Language::peg:
        case Language::plain:
            break;
    }
    return none;
}

/// The words before `"` that make a C++ raw string.
[[nodiscard]] bool raw_prefix( std::string_view word ) noexcept
{
    return word == "R" || word == "u8R" || word == "uR" || word == "UR" || word == "LR";
}

} // namespace

Language language_for( std::string_view path ) noexcept
{
    const std::string_view name = path.substr( path.find_last_of( '/' ) + 1 );
    const std::size_t dot = name.find_last_of( '.' );
    const std::string_view ext =
        dot == std::string_view::npos ? std::string_view() : name.substr( dot );
    for( const std::string_view e : { ".cpp", ".cppm", ".cc", ".cxx", ".hpp", ".hh", ".h", ".c",
                                      ".ixx", ".java", ".kt", ".js", ".ts", ".rs", ".go" } ) {
        if( ext == e ) {
            return Language::cpp; // a C-like language: near enough for colours
        }
    }
    if( ext == ".lua" ) {
        return Language::lua;
    }
    if( ext == ".json" ) {
        return Language::json;
    }
    if( ext == ".py" ) {
        return Language::python;
    }
    if( ext == ".sh" || ext == ".bash" || name == "Makefile" || ext == ".mk" ) {
        return Language::shell;
    }
    if( ext == ".diff" || ext == ".patch" ) {
        return Language::diff;
    }
    if( ext == ".peg" ) {
        return Language::peg;
    }
    return Language::plain;
}

namespace
{

/// A unified diff's line, whole: its headers, its hunks' places, what it
/// adds and takes away, each in a colour the looks already have.
void lex_diff_line( std::string_view line, std::vector<TokenSpan> &out )
{
    const auto whole = [&]( TokenKind kind ) {
        if( !line.empty() ) {
            out.push_back( { 0, static_cast<std::uint32_t>( line.size() ), kind } );
        }
    };
    for( const std::string_view header :
         { "diff ", "index ", "--- a/", "+++ b/", "--- /dev/null", "+++ /dev/null", "new file",
           "deleted file", "similarity ", "rename ", "old mode", "new mode" } ) {
        if( line.starts_with( header ) ) {
            whole( TokenKind::type );
            return;
        }
    }
    if( line.starts_with( "@@" ) ) { // @@ -1,3 +1,4 @@ the function it is in
        const std::size_t close = line.find( "@@", 2 );
        const std::size_t end = close == std::string_view::npos ? line.size() : close + 2;
        out.push_back( { 0, static_cast<std::uint32_t>( end ), TokenKind::keyword } );
        return;
    }
    if( line.starts_with( '+' ) ) {
        whole( TokenKind::string ); // added: the looks' green
    } else if( line.starts_with( '-' ) ) {
        whole( TokenKind::preprocessor ); // taken away: the looks' red
    } else if( line.starts_with( '\\' ) ) {
        whole( TokenKind::comment ); // "\ No newline at end of file"
    }
}

/// A grammar's line (sq.text's patterns, LPeg's re): the rule it defines
/// as a name called, its quoted literals as strings, its [sets] as
/// numbers, its %classes and captures' names as types, <- -> and =name as
/// keywords, and -- to the end as a comment. Nothing runs on to the next line.
void lex_peg_line( std::string_view line, std::vector<TokenSpan> &out )
{
    const auto span = [&]( std::size_t begin, std::size_t end, TokenKind kind ) {
        if( end > begin ) {
            out.push_back(
                { static_cast<std::uint32_t>( begin ), static_cast<std::uint32_t>( end ), kind } );
        }
    };
    const auto word_end = [&line]( std::size_t at ) {
        while( at < line.size() && word_byte( line[at] ) ) {
            ++at;
        }
        return at;
    };
    std::size_t i = 0;
    // name <- ...: the rule this line defines.
    if( const std::size_t first = line.find_first_not_of( " \t" );
        first != std::string_view::npos && word_start( line[first] ) ) {
        const std::size_t end = word_end( first );
        const std::size_t next = line.find_first_not_of( " \t", end );
        if( next != std::string_view::npos && line.substr( next ).starts_with( "<-" ) ) {
            span( first, end, TokenKind::function );
            i = end;
        }
    }
    while( i < line.size() ) {
        const std::string_view rest = line.substr( i );
        const char c = line[i];
        if( rest.starts_with( "--" ) ) {
            span( i, line.size(), TokenKind::comment );
            return;
        }
        if( c == '\'' || c == '"' ) { // a literal is a literal: no escapes
            const std::size_t close = line.find( c, i + 1 );
            const std::size_t end = close == std::string_view::npos ? line.size() : close + 1;
            span( i, end, TokenKind::string );
            i = end;
            continue;
        }
        if( c == '[' ) { // [^]...]: a ']' first is a member
            std::size_t j = i + 1;
            j += j < line.size() && line[j] == '^' ? 1 : 0;
            j += j < line.size() && line[j] == ']' ? 1 : 0;
            const std::size_t close = line.find( ']', j );
            const std::size_t end = close == std::string_view::npos ? line.size() : close + 1;
            span( i, end, TokenKind::number );
            i = end;
            continue;
        }
        if( c == '%' ) {
            const std::size_t end = word_end( i + 1 );
            span( i, end, TokenKind::type );
            i = std::max( end, i + 1 );
            continue;
        }
        if( rest.starts_with( "<-" ) || rest.starts_with( "->" ) ) {
            span( i, i + 2, TokenKind::keyword );
            i += 2;
            continue;
        }
        if( c == '=' ) { // =name: a back reference
            const std::size_t end = word_end( i + 1 );
            span( i, end, TokenKind::keyword );
            i = std::max( end, i + 1 );
            continue;
        }
        if( rest.starts_with( "{:" ) ) { // {:name: a named capture
            std::size_t end = word_end( i + 2 );
            end += end < line.size() && line[end] == ':' ? 1 : 0;
            span( i, end, TokenKind::type );
            i = end;
            continue;
        }
        if( rest.starts_with( ":}" ) || rest.starts_with( "{~" ) || rest.starts_with( "~}" ) ) {
            span( i, i + 2, TokenKind::type );
            i += 2;
            continue;
        }
        if( word_start( c ) ) {
            i = word_end( i ); // a rule called: text
            continue;
        }
        ++i;
    }
}

} // namespace

void lex_line( Language language, std::string_view line, LexState &state,
               std::vector<TokenSpan> &out )
{
    if( language == Language::diff ) {
        state = {}; // nothing a diff's line leaves open
        lex_diff_line( line, out );
        return;
    }
    if( language == Language::peg ) {
        state = {};
        lex_peg_line( line, out );
        return;
    }
    const std::string_view to_end = line_comment( language );
    const auto span = [&]( std::size_t begin, std::size_t end, TokenKind kind ) {
        if( end > begin ) {
            out.push_back(
                { static_cast<std::uint32_t>( begin ), static_cast<std::uint32_t>( end ), kind } );
        }
    };
    std::size_t i = 0;
    // A comment or string opened at `begin`, its body from `body`: to its
    // close, or to the line's end and carried on (true: the line is done).
    const auto opened = [&]( std::size_t begin, std::size_t body, LexState inside ) {
        const TokenKind kind =
            inside.inside == LexState::Inside::comment ? TokenKind::comment : TokenKind::string;
        const std::size_t close = close_of( language, inside, line, body );
        if( close == std::string_view::npos ) {
            span( begin, line.size(), kind );
            state = inside;
            return true;
        }
        span( begin, close, kind );
        i = close;
        return false;
    };
    if( state.carried() ) {
        const LexState inside = state;
        state = {};
        if( opened( 0, 0, inside ) ) {
            return;
        }
    }
    if( language == Language::plain ) {
        return;
    }
    // A preprocessor line (C's #include, #define): the whole line.
    if( language == Language::cpp ) {
        const std::size_t first = line.find_first_not_of( " \t" );
        if( first != std::string_view::npos && line[first] == '#' && i == 0 ) {
            const std::size_t comment = line.find( "//", first );
            span( first, comment == std::string_view::npos ? line.size() : comment,
                  TokenKind::preprocessor );
            if( comment != std::string_view::npos ) {
                span( comment, line.size(), TokenKind::comment );
            }
            return;
        }
    }
    while( i < line.size() ) {
        const std::string_view rest = line.substr( i );
        // A block comment, before a line comment (Lua's --[[ starts with --).
        if( language == Language::cpp && rest.starts_with( "/*" ) ) {
            if( opened( i, i + 2, { .inside = LexState::Inside::comment } ) ) {
                return;
            }
            continue;
        }
        if( language == Language::lua && rest.starts_with( "--" ) ) {
            if( const auto bracket = long_bracket( line, i + 2 ) ) {
                if( opened( i, i + 2 + bracket->length,
                            { .inside = LexState::Inside::comment, .level = bracket->level } ) ) {
                    return;
                }
                continue;
            }
        }
        // Lua's long string ([[ ]], [==[ ]==]).
        if( language == Language::lua ) {
            if( const auto bracket = long_bracket( line, i ) ) {
                if( opened( i, i + bracket->length,
                            { .inside = LexState::Inside::string, .level = bracket->level } ) ) {
                    return;
                }
                continue;
            }
        }
        // A shell's # starts a comment only at a word's start: $#, ${#x} and
        // a#b are not one.
        const bool word_begins = i == 0 || std::string_view( " \t;&|(" ).contains( line[i - 1] );
        if( !to_end.empty() && rest.starts_with( to_end ) &&
            ( language != Language::shell || word_begins ) ) {
            span( i, line.size(), TokenKind::comment );
            return;
        }
        const char c = line[i];
        // Strings that may run on: Python's triple-quoted, a shell's quoted.
        const bool triple = language == Language::python && ( c == '"' || c == '\'' ) &&
                            rest.size() >= 3 && rest[1] == c && rest[2] == c;
        if( triple || ( language == Language::shell && ( c == '"' || c == '\'' ) ) ) {
            const LexState inside{ .inside = LexState::Inside::string,
                                   .level = static_cast<std::uint8_t>( c ) };
            if( opened( i, i + ( triple ? 3 : 1 ), inside ) ) {
                return;
            }
            continue;
        }
        if( c == '"' || c == '\'' || ( c == '`' && language == Language::shell ) ) {
            // To the same quote, past escaped ones; a string left open ends with the line.
            std::size_t end = i + 1;
            while( end < line.size() && line[end] != c ) {
                end += line[end] == '\\' ? 2 : 1;
            }
            end = std::min( end + 1, line.size() );
            span( i, end, TokenKind::string );
            i = end;
            continue;
        }
        if( std::isdigit( static_cast<unsigned char>( c ) ) != 0 ||
            ( c == '.' && i + 1 < line.size() &&
              std::isdigit( static_cast<unsigned char>( line[i + 1] ) ) != 0 ) ) {
            std::size_t end = i + 1;
            while( end < line.size() &&
                   ( word_byte( line[end] ) || line[end] == '.' || line[end] == '\'' ) ) {
                ++end;
            }
            span( i, end, TokenKind::number );
            i = end;
            continue;
        }
        if( word_start( c ) ) {
            std::size_t end = i + 1;
            while( end < line.size() && word_byte( line[end] ) ) {
                ++end;
            }
            const std::string_view word = line.substr( i, end - i );
            // A C++ raw string: R"end( ... )end", over as many lines as it takes.
            if( language == Language::cpp && end < line.size() && line[end] == '"' &&
                raw_prefix( word ) ) {
                const std::size_t paren = line.find( '(', end + 1 );
                const std::size_t length = paren == std::string_view::npos ? 0 : paren - end - 1;
                if( paren != std::string_view::npos && length <= 16 &&
                    line.substr( end + 1, length ).find_first_of( " \\)\t\"" ) ==
                        std::string_view::npos ) {
                    const std::string_view delimiter = line.substr( end + 1, length );
                    const LexState inside{ .inside = LexState::Inside::string,
                                           .length = static_cast<std::uint8_t>( length ),
                                           .delimiter = delimiter_hash( delimiter ) };
                    if( opened( i, paren + 1, inside ) ) {
                        return;
                    }
                    continue;
                }
            }
            TokenKind kind = word_kind( language, word );
            if( kind == TokenKind::text && language != Language::json ) {
                // A name called: followed by '(' (spaces between).
                const std::size_t next = line.find_first_not_of( ' ', end );
                if( next != std::string_view::npos && line[next] == '(' ) {
                    kind = TokenKind::function;
                }
            }
            if( kind != TokenKind::text ) {
                span( i, end, kind );
            }
            i = end;
            continue;
        }
        ++i;
    }
}

} // namespace sq::code
