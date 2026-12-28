// sq.text's words_match: every typed word starts a word in one of the texts.

#include <cstdio>
#include <cstdlib>

import std;
import sq.text;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "search_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

} // namespace

int main()
{
    using sq::text::words_match;
    const std::array<std::string_view, 3> tab{ "Tab width", "Code", "Columns a tab takes" };
    CHECK( words_match( "", tab ) && words_match( "   ", tab ) );
    CHECK( words_match( "tab", tab ) && words_match( "TAB WID", tab ) );
    CHECK( words_match( "code tab", tab ) );  // each word in any of the texts
    CHECK( words_match( "col", tab ) );       // the description is searched
    CHECK( !words_match( "idth", tab ) );     // only the start of a word
    CHECK( !words_match( "tab font", tab ) ); // every word, not any
    const std::array<std::string_view, 1> summary{ "Summarize notifications" };
    CHECK( words_match( "summar", summary ) && !words_match( "summaries", summary ) );
    const std::array<std::string_view, 1> dotted{ "ui.zoom.pinch" };
    CHECK( words_match( "pinch", dotted ) && words_match( "zoom-pi", dotted ) );
    CHECK( !words_match( "x", std::span<const std::string_view>() ) );
    // camelCase: a capital after a small letter starts a word.
    const std::array<std::string_view, 1> camel{ "SqgameRun" };
    CHECK( words_match( "run", camel ) && words_match( "sqgame", camel ) &&
           !words_match( "game", camel ) );
    std::puts( "search_test: ok" );
    return 0;
}
