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
        case Language::plain:
            break;
    }
    return TokenKind::text;
}

/// What a line comment starts with, and a block comment's ends; empty for none.
struct Comments
{
        std::string_view line;
        std::string_view open;
        std::string_view close;
};

[[nodiscard]] Comments comments_of( Language language ) noexcept
{
    switch( language ) {
        case Language::cpp:
            return { "//", "/*", "*/" };
        case Language::lua:
            return { "--", "--[[", "]]" };
        case Language::python:
        case Language::shell:
            return { "#", {}, {} };
        case Language::json:
        case Language::plain:
            break;
    }
    return {};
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
    return Language::plain;
}

void lex_line( Language language, std::string_view line, bool &in_comment,
               std::vector<TokenSpan> &out )
{
    const Comments comments = comments_of( language );
    const auto span = [&]( std::size_t begin, std::size_t end, TokenKind kind ) {
        if( end > begin ) {
            out.push_back(
                { static_cast<std::uint32_t>( begin ), static_cast<std::uint32_t>( end ), kind } );
        }
    };
    std::size_t i = 0;
    if( in_comment ) {
        const std::size_t close =
            comments.close.empty() ? std::string_view::npos : line.find( comments.close );
        if( close == std::string_view::npos ) {
            span( 0, line.size(), TokenKind::comment );
            return;
        }
        i = close + comments.close.size();
        span( 0, i, TokenKind::comment );
        in_comment = false;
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
        if( !comments.open.empty() && rest.starts_with( comments.open ) ) {
            const std::size_t close = line.find( comments.close, i + comments.open.size() );
            if( close == std::string_view::npos ) {
                span( i, line.size(), TokenKind::comment );
                in_comment = true;
                return;
            }
            span( i, close + comments.close.size(), TokenKind::comment );
            i = close + comments.close.size();
            continue;
        }
        // A shell's # starts a comment only at a word's start: $#, ${#x} and
        // a#b are not one.
        const bool word_begins = i == 0 || std::string_view( " \t;&|(" ).contains( line[i - 1] );
        if( !comments.line.empty() && rest.starts_with( comments.line ) &&
            ( language != Language::shell || word_begins ) ) {
            span( i, line.size(), TokenKind::comment );
            return;
        }
        const char c = line[i];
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
            TokenKind kind = word_kind( language, line.substr( i, end - i ) );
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
