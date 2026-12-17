// sq.tool's answer: each of the six shapes read from a result, a result
// without `shows` read as text, and a shape that lacks what it needs, or a
// `shows` nobody knows, refused rather than shown as something else.

#include <cstdio>

import std;
import sq.tool;

namespace
{

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

sq::tool::ToolResult<sq::tool::ToolAnswer> answer( std::string_view json )
{
    auto parsed = sq::data::parse_json( json );
    if( !parsed.has_value() ) {
        std::fprintf( stderr, "FAIL the test's JSON: %.*s\n", static_cast<int>( json.size() ),
                      json.data() );
        ++failures;
        return std::unexpected( sq::tool::ToolError{ .code = sq::tool::ToolErrorCode::NotJson } );
    }
    return sq::tool::answer_of( *parsed );
}

template<class T>
const T *shown( const sq::tool::ToolResult<sq::tool::ToolAnswer> &got )
{
    return got.has_value() ? std::get_if<T>( &*got ) : nullptr;
}

/// Not of a temporary: the pointer would outlive what it points into.
template<class T>
const T *shown( sq::tool::ToolResult<sq::tool::ToolAnswer> &&got ) = delete;

bool refused( const sq::tool::ToolResult<sq::tool::ToolAnswer> &got )
{
    return !got.has_value() && got.error().code == sq::tool::ToolErrorCode::NotAnswer;
}

} // namespace

int main()
{
    using namespace sq::tool;

    // Without `shows`: text for people, whatever the result is.
    const auto got_words = answer( R"("Three files checked.")" );
    const auto *words = shown<TextShown>( got_words );
    check( words != nullptr && words->text == "Three files checked.", "a string is its text" );
    const auto got_done = answer( "null" );
    const auto *done = shown<TextShown>( got_done );
    check( done != nullptr && done->text == "Done.", "null is Done." );
    const auto got_object = answer( R"({"count": 3})" );
    const auto *object = shown<TextShown>( got_object );
    check( object != nullptr && object->text == "{\n  \"count\": 3\n}",
           "an object is indented JSON" );

    const auto got_text = answer( R"({"shows": "text", "text": "hello"})" );
    const auto *text = shown<TextShown>( got_text );
    check( text != nullptr && text->text == "hello", "text" );
    check( refused( answer( R"({"shows": "text"})" ) ), "text without its text" );

    // Changes: sqedit's plan shape, a stamp per file, changes in order.
    const auto changes = answer( R"({"shows": "changes",
        "files": [{"path": "/w/a.cpp", "size": 10, "hash": "00000000000000ff",
                   "changes": [{"begin": 0, "end": 2, "new": "xy"}, {"begin": 4, "end": 4, "new": "z"}]}],
        "moves": [{"from": "/w/a.cpp", "to": "/w/b.cpp"}]})" );
    const auto *c = shown<ChangesShown>( changes );
    check( c != nullptr && c->files.size() == 1 && c->moves.size() == 1,
           "changes: a file, a move" );
    if( c != nullptr && c->files.size() == 1 && c->moves.size() == 1 ) {
        const FileChanges &f = c->files.front();
        check( f.path == "/w/a.cpp" && f.stamp.size == 10 && f.stamp.hash == 0xff,
               "changes: the file's stamp" );
        check( f.changes.size() == 2 && f.changes[0].text == "xy" && f.changes[1].begin == 4,
               "changes: in order" );
        check( c->moves.front().to == "/w/b.cpp", "changes: the move" );
    }
    const auto none = answer( R"({"shows": "changes"})" );
    check( shown<ChangesShown>( none ) != nullptr, "changes: none at all is nothing to do" );
    check( refused( answer( R"({"shows": "changes", "files": [{"path": "a", "size": 3,
        "hash": "1", "changes": [{"begin": 0, "end": 9, "new": ""}]}]})" ) ),
           "changes: past the file's end" );
    check( refused( answer( R"({"shows": "changes", "files": [{"path": "a", "size": 9,
        "hash": "1", "changes": [{"begin": 4, "end": 5, "new": ""}, {"begin": 1, "end": 2, "new": ""}]}]})" ) ),
           "changes: out of order" );
    check( refused( answer( R"({"shows": "changes", "files": [{"path": "a", "size": 9,
        "hash": "not hex", "changes": []}]})" ) ),
           "changes: a hash that is not hex" );

    // Problems: severity as BuildProblem counts it, error by default.
    const auto got_p = answer( R"({"shows": "problems", "problems": [
        {"path": "data/items.json", "line": 4, "column": 9, "severity": "warning", "message": "unused"},
        {"message": "no workspace"}]})" );
    const auto *p = shown<ProblemsShown>( got_p );
    check( p != nullptr && p->problems.size() == 2, "problems: two" );
    if( p != nullptr && p->problems.size() == 2 ) {
        check( p->problems[0].line == 4 && p->problems[0].column == 9 &&
                   p->problems[0].severity == 2,
               "problems: place and warning" );
        check( p->problems[1].path.empty() && p->problems[1].severity == 1 &&
                   p->problems[1].line == 0,
               "problems: a tool's own, an error" );
    }
    check( refused( answer(
               R"({"shows": "problems", "problems": [{"message": "x", "severity": "bad"}]})" ) ),
           "problems: an unknown severity" );
    check(
        refused( answer( R"({"shows": "problems", "problems": [{"message": "x", "line": -1}]})" ) ),
        "problems: a negative line" );

    const auto got_o = answer( R"({"shows": "open", "path": "src/map.cpp", "line": 12})" );
    const auto *o = shown<OpenShown>( got_o );
    check( o != nullptr && o->path == "src/map.cpp" && o->line == 12 && o->column == 0, "open" );
    check( refused( answer( R"({"shows": "open", "line": 12})" ) ), "open: no path" );

    const auto got_s = answer(
        R"({"shows": "screen", "screen": "tile-map", "args": {"path": "maps/town.json"}})" );
    const auto *s = shown<ScreenShown>( got_s );
    check( s != nullptr && s->screen == "tile-map" && s->args.find( "path" ) != nullptr, "screen" );
    check( refused( answer( R"({"shows": "screen", "screen": "tile-map", "args": [1]})" ) ),
           "screen: args not an object" );

    const auto got_r = answer(
        R"({"shows": "run", "program": "sqgame", "args": ["play", "town"], "folder": "/w"})" );
    const auto *r = shown<RunShown>( got_r );
    check( r != nullptr && r->program == "sqgame" && r->args.size() == 2 && r->folder == "/w",
           "run" );
    check( refused( answer( R"({"shows": "run", "program": "sqgame", "args": [1]})" ) ),
           "run: an argument that is not a string" );

    check( refused( answer( R"({"shows": "dance"})" ) ), "a shows nobody knows" );
    check( refused( answer( R"({"shows": 3})" ) ), "a shows that is not a word" );

    if( failures == 0 ) {
        std::puts( "answer_test ok" );
    }
    return failures == 0 ? 0 : 1;
}
