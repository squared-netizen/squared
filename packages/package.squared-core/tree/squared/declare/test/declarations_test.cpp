// sq.declare: declarations merged in the order their sources come (added,
// patched, replaced, removed), each item's source kept, and a bad item
// skipped with its source, kind and id while the rest of its source stays.

#include <cstdio>

import std;
import sq.data;
import sq.declare;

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

sq::data::JsonValue json( std::string_view text )
{
    auto parsed = sq::data::parse_json( text );
    check( parsed.has_value(), text );
    return parsed.has_value() ? std::move( *parsed ) : sq::data::JsonValue();
}

std::string text_of( const sq::declare::Item *item, std::string_view field )
{
    const sq::data::JsonValue *value = item != nullptr ? item->field( field ) : nullptr;
    const std::string *s = value != nullptr ? value->string_if() : nullptr;
    return s != nullptr ? *s : std::string();
}

} // namespace

int main()
{
    using sq::declare::Declarations;
    Declarations d;
    d.add( "app", json( R"({"command": [{"id": "build", "summary": "Build it"},
                                        {"id": "run", "summary": "Run it"}]})" ) );
    d.add( "plugin.sqgame", json( R"({"command": [{"id": "map.open", "summary": "Open a map",
                                   "arguments": [{"name": "map", "type": "string", "required": true}]},
                                  {"id": "run", "summary": "Run the game"}],
                     "setting": [{"id": "tile_size", "type": "integer", "default": 32}]})" ) );

    // Added in order; a later source patches the fields it names.
    check( d.items().size() == 4, "four items" );
    check( d.items( "command" ).size() == 3 && d.items( "setting" ).size() == 1, "by kind" );
    const sq::declare::Item *run = d.find( "command", "run" );
    check( text_of( run, "summary" ) == "Run the game", "patched summary" );
    check( run != nullptr && run->source == "app" && run->patched_by.size() == 1 &&
               run->patched_by[0] == "plugin.sqgame",
           "patch keeps the source, records who patched" );
    check( d.items( "command" )[1]->id == "run", "patched item keeps its place" );
    const sq::declare::Item *open = d.find( "command", "map.open" );
    check( open != nullptr && open->source == "plugin.sqgame", "new item's source" );
    check( open != nullptr && open->field( "id" ) == nullptr, "id is not a field" );
    check( d.find( "setting", "run" ) == nullptr, "kinds apart" );

    // Overwrite replaces whole, in its place; disable removes.
    d.add( "workspace", json( R"({"command": [{"id": "build", "overwrite": true, "title": "Make"},
                                              {"id": "map.open", "disable": true}]})" ) );
    const sq::declare::Item *build = d.find( "command", "build" );
    check( build != nullptr && build->source == "workspace" &&
               build->field( "summary" ) == nullptr && text_of( build, "title" ) == "Make" &&
               build->field( "overwrite" ) == nullptr,
           "overwrite replaces" );
    check( d.items( "command" ).front()->id == "build", "overwrite keeps its place" );
    check( d.find( "command", "map.open" ) == nullptr && d.items().size() == 3, "disable removes" );
    check( d.problems().empty(), "no problems yet" );

    // Bad items skipped and told; the rest of their source kept.
    d.add( "plugin.bad", json( R"({"command": [{"summary": "no id"}, {"id": "Bad Id"}, 3,
                                              {"id": "ok"}, {"id": "gone", "disable": true}],
                                  "setting": {"id": "x"}})" ) );
    d.add( "plugin.worse", json( R"([1, 2])" ) );
    check( d.find( "command", "ok" ) != nullptr, "good item kept beside bad ones" );
    const auto problems = d.problems();
    check( problems.size() == 6, "six problems" );
    if( problems.size() == 6 ) {
        check( problems[0].source == "plugin.bad" && problems[0].kind == "command" &&
                   problems[0].why == "no id",
               "no id" );
        check( problems[1].id == "Bad Id" && problems[1].why == "not an id", "bad id" );
        check( problems[2].why == "not an object", "not an object" );
        check( problems[3].id == "gone" && problems[3].why == "disables nothing",
               "disables nothing" );
        check( problems[4].kind == "setting" && problems[4].why == "not a list of items",
               "not a list" );
        check( problems[5].source == "plugin.worse" && problems[5].kind.empty(),
               "not an object of kinds" );
    }

    // Ids.
    check( sq::declare::valid_id( "map.open" ) && sq::declare::valid_id( "a_b-1" ), "ids" );
    check( !sq::declare::valid_id( "" ) && !sq::declare::valid_id( ".x" ) &&
               !sq::declare::valid_id( "A" ) && !sq::declare::valid_id( std::string( 65, 'a' ) ),
           "not ids" );

    // A manifest's declarations.
    const sq::data::JsonValue manifest =
        json( R"({"kind": "plugin", "consumers": {"squared": {"declares": {"command": []}}}})" );
    check( sq::declare::declares_of( manifest ) != nullptr, "declares_of" );
    check( sq::declare::declares_of( json( R"({"kind": "plugin"})" ) ) == nullptr,
           "none declared" );

    d.clear();
    check( d.items().empty() && d.problems().empty(), "clear" );

    if( failures == 0 ) {
        std::puts( "declarations_test: ok" );
    }
    return failures == 0 ? 0 : 1;
}
