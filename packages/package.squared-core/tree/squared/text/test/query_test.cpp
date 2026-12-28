// sq.text's Query: a search bar's line, words or sqedit's match.

#include <cstdio>
#include <cstdlib>

import std;
import sq.text;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "query_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using Kind = sq::text::Query::Kind;

[[nodiscard]] sq::text::Query q( std::string_view line )
{
    return sq::text::Query::parse( line );
}

} // namespace

int main()
{
    using sq::text::shell_words;
    // A shell's splitting.
    CHECK( shell_words( "match '\"tab\" %s'" ) ==
           std::vector<std::string>{ "match", "\"tab\" %s" } );
    CHECK( shell_words( "a\\ b \"c \\\" d\" e''f" ) ==
           std::vector<std::string>{ "a b", "c \" d", "ef" } );
    bool unclosed = false;
    CHECK( shell_words( "match '\"ta", &unclosed ).empty() && unclosed );

    // Empty: everything.
    CHECK( q( "" ).empty() && q( "  " ).matches( "anything" ) );

    // Words: Settings' rule, word starts.
    const std::array<std::string_view, 2> tab{ "Tab width", "Columns a tab takes" };
    CHECK( q( "tab wid" ).kind() == Kind::words && q( "tab wid" ).matches( tab ) );
    CHECK( !q( "idth" ).matches( tab ) );
    CHECK( q( "wrap long" ).kind() == Kind::words ); // another sqedit command is a word
    CHECK( q( "match" ).kind() == Kind::words );     // the word alone

    // match: a PEG found anywhere.
    const auto tabs = q( "match '\"tab\" %s+ \"w\"'" );
    CHECK( tabs.kind() == Kind::pattern && tabs.problem().empty() );
    CHECK( tabs.matches( "Tab width" ) == false ); // a literal is exact: case counts
    CHECK( tabs.matches( "the tab  width" ) );
    CHECK( q( "match '[Tt] \"ab\"'" ).matches( tab ) );
    CHECK( q( "match -v '\"zoom\"'" ).matches( tab ) );
    CHECK( !q( "match -v '\"tab\"'" ).matches( tab ) );
    // -x: the whole of one text; -F: literal.
    CHECK( q( "match -x '\"Tab\" .*'" ).matches( tab ) );
    CHECK( !q( "match -x '\"width\"'" ).matches( tab ) );
    CHECK( q( "match -F '%s'" ).matches( "100%s" ) && !q( "match -F '%s'" ).matches( "100 s" ) );
    // A line from the terminal, sqedit's output options with it.
    CHECK( q( "sqedit match -n '\".cppm\" !.'" ).matches( "query.cppm" ) );
    CHECK( !q( "sqedit match -n '\".cppm\" !.'" ).matches( "query.cpp" ) );

    // `match brackets` (no such rule): the words, and why.
    const auto words = q( "match brackets" );
    CHECK( words.kind() == Kind::words &&
           words.problem().starts_with( "read as words (pattern:1:1" ) );
    CHECK( words.matches( std::array<std::string_view, 1>{ "Match brackets as you type" } ) );
    // After sqedit, an error is an error.
    const auto bad = q( "sqedit match brackets" );
    CHECK( bad.kind() == Kind::broken && bad.problem().starts_with( "pattern:1:1: no rule" ) &&
           !bad.matches( "brackets" ) );
    CHECK( q( "sqedit sub a b" ).kind() == Kind::broken );
    CHECK( q( "sqedit match" ).problem() == "sqedit: match needs a PATTERN" );
    CHECK( q( "sqedit match '\"a\"' file.txt" ).kind() == Kind::broken );
    // A quote still open while a pattern is typed.
    CHECK( q( "match '\"ta" ).kind() == Kind::broken &&
           q( "match '\"ta" ).problem() == "a quote is not closed" );
    CHECK( q( "don't" ).kind() == Kind::words ); // an apostrophe in words is no pattern

    // A copy keeps its pattern.
    const sq::text::Query copy = tabs;
    CHECK( copy.matches( "a tab w" ) );
    std::puts( "query_test: ok" );
    return 0;
}
