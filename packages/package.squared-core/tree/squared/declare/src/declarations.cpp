// sq.declare's merge: items found by kind and id in a vector (a plugin
// declares tens, not thousands), patched field by field.

module sq.declare;

import std;

namespace sq::declare
{

namespace
{

using data::JsonValue;

/// `field` of `item`, true when it is `true`.
bool flag( const JsonValue::Object &item, std::string_view field ) noexcept
{
    const auto at = item.find( field );
    if( at == item.end() ) {
        return false;
    }
    const bool *value = at->second.boolean_if();
    return value != nullptr && *value;
}

/// `item`'s fields: all but the merge's own.
JsonValue::Object fields_of( const JsonValue::Object &item )
{
    JsonValue::Object fields;
    for( const auto &[name, value] : item ) {
        if( name != "id" && name != "overwrite" && name != "disable" ) {
            fields.emplace( name, value );
        }
    }
    return fields;
}

} // namespace

void Declarations::add( std::string_view source, const JsonValue &declares )
{
    const JsonValue::Object *kinds = declares.object_if();
    if( kinds == nullptr ) {
        problems_.push_back( { .source = std::string( source ),
                               .kind = {},
                               .id = {},
                               .why = "declares is not an object of kinds" } );
        return;
    }
    for( const auto &[kind, list] : *kinds ) {
        const JsonValue::Array *entries = list.array_if();
        if( !valid_id( kind ) || entries == nullptr ) {
            problems_.push_back(
                { .source = std::string( source ),
                  .kind = kind,
                  .id = {},
                  .why = entries == nullptr ? "not a list of items" : "not a kind's name" } );
            continue;
        }
        for( const JsonValue &entry : *entries ) {
            const JsonValue::Object *item = entry.object_if();
            const JsonValue *id_value = item != nullptr ? entry.find( "id" ) : nullptr;
            const std::string *id = id_value != nullptr ? id_value->string_if() : nullptr;
            if( id == nullptr || !valid_id( *id ) ) {
                problems_.push_back( { .source = std::string( source ),
                                       .kind = kind,
                                       .id = id != nullptr ? *id : std::string(),
                                       .why = item == nullptr ? "not an object"
                                              : id == nullptr ? "no id"
                                                              : "not an id" } );
                continue;
            }
            const auto there = std::ranges::find_if(
                items_, [&]( const Item &i ) { return i.kind == kind && i.id == *id; } );
            if( flag( *item, "disable" ) ) {
                if( there == items_.end() ) {
                    problems_.push_back( { .source = std::string( source ),
                                           .kind = kind,
                                           .id = *id,
                                           .why = "disables nothing" } );
                } else {
                    items_.erase( there );
                }
                continue;
            }
            if( there == items_.end() || flag( *item, "overwrite" ) ) {
                Item made{ .kind = kind,
                           .id = *id,
                           .fields = JsonValue( fields_of( *item ) ),
                           .source = std::string( source ),
                           .patched_by = {} };
                if( there == items_.end() ) {
                    items_.push_back( std::move( made ) );
                } else {
                    *there = std::move( made ); // its place kept
                }
                continue;
            }
            JsonValue::Object *fields = there->fields.object_if();
            for( auto &[name, value] : fields_of( *item ) ) {
                ( *fields )[name] = std::move( value );
            }
            there->patched_by.emplace_back( source );
        }
    }
}

std::vector<const Item *> Declarations::items( std::string_view kind ) const
{
    std::vector<const Item *> of;
    for( const Item &item : items_ ) {
        if( item.kind == kind ) {
            of.push_back( &item );
        }
    }
    return of;
}

const Item *Declarations::find( std::string_view kind, std::string_view id ) const noexcept
{
    const auto there = std::ranges::find_if(
        items_, [&]( const Item &i ) { return i.kind == kind && i.id == id; } );
    return there == items_.end() ? nullptr : &*there;
}

void Declarations::clear() noexcept
{
    items_.clear();
    problems_.clear();
}

bool valid_id( std::string_view id ) noexcept
{
    if( id.empty() || id.size() > 64 ) {
        return false;
    }
    const auto plain = []( char c ) noexcept {
        return ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' );
    };
    if( !plain( id.front() ) ) {
        return false;
    }
    return std::ranges::all_of(
        id, [&]( char c ) noexcept { return plain( c ) || c == '.' || c == '-' || c == '_'; } );
}

const data::JsonValue *declares_of( const data::JsonValue &manifest ) noexcept
{
    const data::JsonValue *consumers = manifest.find( "consumers" );
    const data::JsonValue *squared = consumers != nullptr ? consumers->find( "squared" ) : nullptr;
    return squared != nullptr ? squared->find( "declares" ) : nullptr;
}

} // namespace sq::declare
