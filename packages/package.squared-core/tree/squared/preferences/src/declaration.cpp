// Declared settings: a Setting's value read and kept, and Preferences'
// declarations, read by key alone (declaration.cppm and preferences.cppm say
// what is here).

module;

#include <assert.h>

module sq.preferences;

import std;
import sq.data;

namespace sq::preferences
{

namespace
{

/// The app's preferences for its code (`current()`).
Preferences *the_preferences = nullptr;

/// A key read as `type` that is not declared as it: a mistake in the app.
void undeclared( [[maybe_unused]] std::string_view key, [[maybe_unused]] SettingType type ) noexcept
{
#ifndef NDEBUG
    std::println( std::cerr, "sq.preferences: {} is not a declared {} setting", key,
                  type == SettingType::toggle   ? "toggle"
                  : type == SettingType::number ? "number"
                  : type == SettingType::choice ? "choice"
                                                : "text" );
    assert( false && "a setting read by its key is declared, as that type" );
#endif
}

/// A declared setting's key: what the declarations are sorted by.
std::string_view key_of( const Setting *entry ) noexcept
{
    return entry->key;
}

/// Two declarations of a key say the same thing (the same file read twice).
bool same( const Setting &a, const Setting &b ) noexcept
{
    return a.key == b.key && a.type == b.type && a.least == b.least && a.most == b.most &&
           a.step == b.step && a.fallback == b.fallback && a.text_fallback == b.text_fallback &&
           std::ranges::equal( a.choices, b.choices );
}

} // namespace

// A setting's value, read and kept: what the screen and the app both use.

bool Setting::get_bool( const Preferences *preferences ) const noexcept
{
    const bool start = fallback != 0.0;
    return preferences != nullptr ? preferences->get_bool( key, start ) : start;
}

double Setting::get_number( const Preferences *preferences ) const noexcept
{
    const double kept =
        preferences != nullptr ? preferences->get_number( key, fallback ) : fallback;
    // A kept NaN would pass through clamp: it reads as the default.
    return std::isnan( kept ) ? fallback : std::clamp( kept, least, std::max( least, most ) );
}

std::string_view Setting::get_choice( const Preferences *preferences ) const noexcept
{
    const data::JsonValue *kept = preferences != nullptr ? preferences->find( key ) : nullptr;
    const std::string *text = kept != nullptr ? kept->string_if() : nullptr;
    if( text != nullptr ) {
        const auto at = std::ranges::find( choices, std::string_view( *text ) );
        if( at != choices.end() ) {
            return *at;
        }
    }
    return text_fallback;
}

std::string Setting::get_text( const Preferences *preferences ) const
{
    return preferences != nullptr ? preferences->get_text( key, text_fallback )
                                  : std::string( text_fallback );
}

PreferencesResult Setting::set_bool( Preferences &preferences, bool on ) const
{
    if( on == ( fallback != 0.0 ) ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( on ) );
}

PreferencesResult Setting::set_number( Preferences &preferences, double value ) const
{
    if( std::isnan( value ) ) {
        return preferences.reset( key );
    }
    double kept = std::clamp( value, least, std::max( least, most ) );
    if( step >= 1.0 ) {
        kept = std::round( kept );
    }
    if( kept == fallback ) {
        return preferences.reset( key );
    }
    if( step >= 1.0 ) {
        return preferences.set( key, data::JsonValue( static_cast<std::int64_t>( kept ) ) );
    }
    return preferences.set( key, data::JsonValue( kept ) );
}

PreferencesResult Setting::set_choice( Preferences &preferences, std::size_t index ) const
{
    if( index >= choices.size() || choices[index] == text_fallback ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( std::string( choices[index] ) ) );
}

PreferencesResult Setting::set_text( Preferences &preferences, std::string_view text ) const
{
    if( text == text_fallback ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( std::string( text ) ) );
}

// Declarations.

bool Preferences::declare( const SettingCard &card )
{
    // Checked whole first, so a card is declared all or not at all.
    std::size_t adding = 0;
    for( const Setting &entry : card.entries ) {
        if( entry.type == SettingType::action ) {
            continue;
        }
        if( !card.owns( entry.key ) ) {
            return false;
        }
        const Setting *there = declared( entry.key );
        if( there != nullptr && there != &entry && !same( *there, entry ) ) {
            return false;
        }
        // A key twice in the card itself.
        for( const Setting &other : card.entries ) {
            if( &other == &entry ) {
                break;
            }
            if( other.type != SettingType::action && other.key == entry.key ) {
                return false;
            }
        }
        adding += there == nullptr ? 1U : 0U;
    }
    declared_.reserve( declared_.size() + adding );
    for( const Setting &entry : card.entries ) {
        if( entry.type == SettingType::action || declared( entry.key ) != nullptr ) {
            continue;
        }
        const auto at = std::ranges::lower_bound( declared_, entry.key, {}, key_of );
        declared_.insert( at, &entry );
    }
    return true;
}

void Preferences::undeclare( const SettingCard &card ) noexcept
{
    std::erase_if( declared_, [&card]( const Setting *entry ) {
        return !card.entries.empty() && entry >= card.entries.data() &&
               entry < card.entries.data() + card.entries.size();
    } );
}

const Setting *Preferences::declared( std::string_view key ) const noexcept
{
    const auto at = std::ranges::lower_bound( declared_, key, {}, key_of );
    return at != declared_.end() && ( *at )->key == key ? *at : nullptr;
}

bool Preferences::get_bool( std::string_view key ) const noexcept
{
    const Setting *entry = declared( key );
    if( entry == nullptr || entry->type != SettingType::toggle ) {
        undeclared( key, SettingType::toggle );
        return false;
    }
    return entry->get_bool( this );
}

double Preferences::get_number( std::string_view key ) const noexcept
{
    const Setting *entry = declared( key );
    if( entry == nullptr || entry->type != SettingType::number ) {
        undeclared( key, SettingType::number );
        return 0.0;
    }
    return entry->get_number( this );
}

std::string_view Preferences::get_choice( std::string_view key ) const noexcept
{
    const Setting *entry = declared( key );
    if( entry == nullptr || entry->type != SettingType::choice ) {
        undeclared( key, SettingType::choice );
        return {};
    }
    return entry->get_choice( this );
}

std::string Preferences::get_text( std::string_view key ) const
{
    const Setting *entry = declared( key );
    if( entry == nullptr || entry->type != SettingType::text ) {
        undeclared( key, SettingType::text );
        return {};
    }
    return entry->get_text( this );
}

Preferences *current() noexcept
{
    return the_preferences;
}

void set_current( Preferences *preferences ) noexcept
{
    the_preferences = preferences;
}

} // namespace sq::preferences
