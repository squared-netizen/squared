module sq.preferences;

import std;
import sq.cart;
import sq.data;
import sq.drive;
import sq.files;

namespace sq::preferences
{

namespace
{

using files::FileType;

using Code = PreferencesErrorCode;

std::unexpected<PreferencesError> fail( Code code, std::int32_t system = 0,
                                        std::uint32_t at = 0 ) noexcept
{
    return std::unexpected( PreferencesError{ code, system, at } );
}

/** @brief A file error as `code`, keeping its errno. */
std::unexpected<PreferencesError> fail( Code code, const files::FileError &error ) noexcept
{
    return fail( code, error.system );
}

/** @brief sqcart's refusal as `code`, keeping its code and `at`. */
std::unexpected<PreferencesError> fail( Code code, const cart::Error &error ) noexcept
{
    return fail( code, static_cast<std::int32_t>( error.code ), error.at );
}

/** @brief A std::filesystem failure as `code`, keeping its value. */
std::unexpected<PreferencesError> fail( Code code, const std::error_code &ec ) noexcept
{
    return fail( code, ec.value() );
}

/** @brief `name` as a path under the tree, or empty when it would leave it. */
std::string tree_relative( std::string_view name )
{
    if( name.empty() || name.front() == '/' || name.find( '\\' ) != std::string_view::npos ) {
        return {};
    }
    std::string out;
    std::size_t start = 0;
    while( start <= name.size() ) {
        const std::size_t slash = std::min( name.find( '/', start ), name.size() );
        const std::string_view part = name.substr( start, slash - start );
        if( part.empty() || part == "." || part == ".." || part == "SQ-INF" ) {
            return {};
        }
        out += ( out.empty() ? "" : "/" ) + std::string( part );
        start = slash + 1;
    }
    return out;
}

std::string text_of( const std::vector<std::byte> &bytes )
{
    return { reinterpret_cast<const char *>( bytes.data() ), bytes.size() };
}

std::span<const std::byte> bytes_of( std::string_view text )
{
    return std::as_bytes( std::span( text.data(), text.size() ) );
}

/** @brief A folder gone, with what is in it; true when it is not there after. */
bool clear( const std::filesystem::path &folder )
{
    std::error_code ec;
    std::filesystem::remove_all( folder, ec );
    return !std::filesystem::exists( folder, ec );
}

/** @brief A manifest's text field, or empty. */
std::string field( const data::JsonValue &manifest, std::string_view key )
{
    const data::JsonValue *v = manifest.find( key );
    return v != nullptr && v->string_if() != nullptr ? *v->string_if() : std::string{};
}

/** @brief settings.json under `root` (Local), or an empty object when it is not there. */
errors::Result<data::JsonValue, PreferencesErrorCode> read_settings( files::FileSystem &files,
                                                                     const std::string &root )
{
    const std::string at = root + "/tree/" + std::string( Preferences::settings_file );
    if( !files.exists( FileType::Local, at ) ) {
        return data::JsonValue( data::JsonValue::Object{} );
    }
    const files::FileReadResult s = files.read( FileType::Local, at );
    if( !s.has_value() ) {
        return fail( Code::SettingsReadFailed, s.error() );
    }
    data::JsonParseResult p = data::parse_json( text_of( *s ) );
    if( !p.has_value() ) {
        return fail( Code::InvalidSettings, static_cast<std::int32_t>( p.error().code ),
                     p.error().at );
    }
    if( p->object_if() == nullptr ) {
        return fail( Code::InvalidSettings );
    }
    return std::move( *p );
}

/** @brief An id fit to name a kept cartridge's folder: a-z, 0-9, '.', '-', '_', not only dots. */
bool cartridge_id( std::string_view id ) noexcept
{
    if( id.empty() || id.size() > 128 || id.find_first_not_of( '.' ) == std::string_view::npos ) {
        return false;
    }
    return std::ranges::all_of( id, []( char c ) {
        return ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '.' || c == '-' ||
               c == '_';
    } );
}

} // namespace

Preferences::Preferences( files::FileSystem &files, std::string id, std::string folder,
                          data::JsonValue settings )
    : files_( &files )
    , id_( std::move( id ) )
    , folder_( std::move( folder ) )
    , settings_( std::move( settings ) )
{}

errors::Result<Preferences, PreferencesErrorCode>
Preferences::open( files::FileSystem &files, std::string_view app_id, std::string_view folder )
{
    const std::string id = "preferences." + std::string( app_id );
    const std::string root( folder );
    const std::string manifest = root + "/SQ-INF/manifest.json";
    const std::string settings = root + "/tree/" + std::string( settings_file );

    if( !files.exists( FileType::Local, manifest ) ) {
        // Made, empty: the manifest sqcart 3.0 reads, and no settings.
        for( const std::string &dir : { root + "/SQ-INF", root + "/tree" } ) {
            if( const files::FileResult made = files.make_directories( FileType::Local, dir );
                !made.has_value() ) {
                return fail( Code::MakeFolderFailed, made.error() );
            }
        }
        data::JsonValue::Object m;
        m.emplace( "format", data::JsonValue( "squared-cartridge" ) );
        m.emplace( "format_version", data::JsonValue( std::int64_t{ 3 } ) );
        m.emplace( "kind", data::JsonValue( kind ) );
        m.emplace( "id", data::JsonValue( id ) );
        m.emplace( "version", data::JsonValue( schema ) );
        m.emplace( "tree", data::JsonValue( "tree/" ) );
        m.emplace( "title", data::JsonValue( std::string( app_id ) + " preferences" ) );
        const data::JsonWriteResult text = data::write_json(
            data::JsonValue( std::move( m ) ), { .pretty = true, .newline_at_end = true } );
        if( const files::FileResult written =
                files.write_atomically( FileType::Local, manifest, bytes_of( *text ) );
            !written.has_value() ) {
            return fail( Code::ManifestWriteFailed, written.error() );
        }
        return Preferences( files, id, root, data::JsonValue( data::JsonValue::Object{} ) );
    }

    const files::FileReadResult read = files.read( FileType::Local, manifest );
    if( !read.has_value() ) {
        return fail( Code::ManifestReadFailed, read.error() );
    }
    const data::JsonParseResult parsed = data::parse_json( text_of( *read ) );
    const data::JsonValue *k = parsed.has_value() ? parsed->find( "kind" ) : nullptr;
    if( k == nullptr || k->string_if() == nullptr || *k->string_if() != kind ) {
        return fail( Code::NotPreferences );
    }
    std::string found = id;
    if( const data::JsonValue *i = parsed->find( "id" ); i != nullptr && i->string_if() ) {
        found = *i->string_if();
    }

    auto values = read_settings( files, root );
    if( !values.has_value() ) {
        return std::unexpected( values.error() );
    }
    return Preferences( files, std::move( found ), root, std::move( *values ) );
}

// ---- settings -------------------------------------------------------------------------------------

const data::JsonValue *Preferences::find( std::string_view key ) const noexcept
{
    return settings_.find( key );
}

bool Preferences::get_bool( std::string_view key, bool fallback ) const noexcept
{
    const data::JsonValue *v = find( key );
    const bool *b = v != nullptr ? v->boolean_if() : nullptr;
    return b != nullptr ? *b : fallback;
}

std::int64_t Preferences::get_integer( std::string_view key, std::int64_t fallback ) const noexcept
{
    const data::JsonValue *v = find( key );
    if( v == nullptr ) {
        return fallback;
    }
    if( const std::int64_t *i = v->signed_integer_if() ) {
        return *i;
    }
    if( const std::uint64_t *u = v->unsigned_integer_if() ) {
        return *u <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() )
                   ? static_cast<std::int64_t>( *u )
                   : fallback;
    }
    if( const double *d = v->real_if() ) {
        return std::isfinite( *d ) && std::abs( *d ) < 9.0e18 ? static_cast<std::int64_t>( *d )
                                                              : fallback;
    }
    return fallback;
}

double Preferences::get_number( std::string_view key, double fallback ) const noexcept
{
    const data::JsonValue *v = find( key );
    if( v == nullptr ) {
        return fallback;
    }
    if( const double *d = v->real_if() ) {
        return *d;
    }
    if( const std::int64_t *i = v->signed_integer_if() ) {
        return static_cast<double>( *i );
    }
    if( const std::uint64_t *u = v->unsigned_integer_if() ) {
        return static_cast<double>( *u );
    }
    return fallback;
}

std::string Preferences::get_text( std::string_view key, std::string_view fallback ) const
{
    const data::JsonValue *v = find( key );
    const std::string *s = v != nullptr ? v->string_if() : nullptr;
    return s != nullptr ? *s : std::string( fallback );
}

std::vector<std::string> Preferences::keys() const
{
    std::vector<std::string> out;
    if( const data::JsonValue::Object *o = settings_.object_if() ) {
        for( const auto &[key, value] : *o ) {
            out.push_back( key );
        }
    }
    return out;
}

namespace
{

/// Two settings the same scalar (a bool, a string, a whole or a real
/// number, null); a list or an object is never the same, so it is written.
[[nodiscard]] bool same_value( const data::JsonValue &a, const data::JsonValue &b ) noexcept
{
    if( a.is_null() && b.is_null() ) {
        return true;
    }
    if( const bool *x = a.boolean_if() ) {
        const bool *y = b.boolean_if();
        return y != nullptr && *x == *y;
    }
    if( const std::string *x = a.string_if() ) {
        const std::string *y = b.string_if();
        return y != nullptr && *x == *y;
    }
    if( const std::int64_t *x = a.signed_integer_if() ) {
        const std::int64_t *y = b.signed_integer_if();
        return y != nullptr && *x == *y;
    }
    if( const std::uint64_t *x = a.unsigned_integer_if() ) {
        const std::uint64_t *y = b.unsigned_integer_if();
        return y != nullptr && *x == *y;
    }
    if( const double *x = a.real_if() ) {
        const double *y = b.real_if();
        return y != nullptr && *x == *y;
    }
    return false;
}

} // namespace

PreferencesResult Preferences::set( std::string_view key, data::JsonValue value )
{
    if( key.empty() ) {
        return fail( Code::InvalidKey );
    }
    data::JsonValue::Object *o = settings_.object_if();
    const auto at = o->find( key );
    if( at != o->end() && same_value( at->second, value ) ) {
        return {}; // already kept: no write, and the generation stays (a slider held still)
    }
    ( *o )[std::string( key )] = std::move( value );
    return save();
}

PreferencesResult Preferences::reset( std::string_view key )
{
    data::JsonValue::Object *o = settings_.object_if();
    const auto at = o->find( key );
    if( at == o->end() ) {
        return {};
    }
    o->erase( at );
    return save();
}

PreferencesResult Preferences::reset_all()
{
    settings_ = data::JsonValue( data::JsonValue::Object{} );
    return save();
}

PreferencesResult Preferences::reset_prefix( std::string_view prefix )
{
    if( prefix.empty() ) {
        return fail( Code::InvalidKey );
    }
    data::JsonValue::Object *o = settings_.object_if();
    const std::size_t before = o->size();
    std::erase_if( *o, [prefix]( const auto &kept ) { return kept.first.starts_with( prefix ); } );
    if( o->size() == before ) {
        return {};
    }
    return save();
}

PreferencesResult Preferences::save()
{
    ++generation_;
    const data::JsonWriteResult text =
        data::write_json( settings_, { .pretty = true, .newline_at_end = true } );
    if( !text.has_value() ) {
        return fail( Code::SettingsNotJson, static_cast<std::int32_t>( text.error().code ) );
    }
    const std::string at = folder_ + "/tree/" + std::string( settings_file );
    if( const files::FileResult written =
            files_->write_atomically( FileType::Local, at, bytes_of( *text ) );
        !written.has_value() ) {
        return fail( Code::SettingsWriteFailed, written.error() );
    }
    return {};
}

// ---- the app's files ------------------------------------------------------------------------------

std::string Preferences::path( std::string_view name ) const
{
    const std::string relative = tree_relative( name );
    return relative.empty() ? std::string() : folder_ + "/tree/" + relative;
}

files::FileReadResult Preferences::read( std::string_view name ) const
{
    const std::string at = path( name );
    if( at.empty() ) {
        // not a name in the preferences' tree
        return std::unexpected( files::FileError{ .code = files::FileErrorCode::InvalidPath } );
    }
    return files_->read( FileType::Local, at );
}

PreferencesResult Preferences::write( std::string_view name, std::span<const std::byte> bytes )
{
    const std::string at = path( name );
    if( at.empty() ) {
        return fail( Code::InvalidName );
    }
    if( const std::size_t slash = at.rfind( '/' ); slash != std::string::npos ) {
        const std::string_view directory = std::string_view( at ).substr( 0, slash );
        if( const files::FileResult made = files_->make_directories( FileType::Local, directory );
            !made.has_value() ) {
            return fail( Code::FileWriteFailed, made.error() );
        }
    }
    if( const files::FileResult written = files_->write_atomically( FileType::Local, at, bytes );
        !written.has_value() ) {
        return fail( Code::FileWriteFailed, written.error() );
    }
    ++generation_;
    return {};
}

PreferencesResult Preferences::remove( std::string_view name )
{
    const std::string at = path( name );
    if( at.empty() ) {
        return fail( Code::InvalidName );
    }
    if( const files::FileResult removed = files_->remove( FileType::Local, at );
        !removed.has_value() ) {
        return fail( Code::FileRemoveFailed, removed.error() );
    }
    ++generation_;
    return {};
}

std::vector<std::string> Preferences::list( std::string_view folder ) const
{
    std::string at = folder_ + "/tree";
    if( !folder.empty() ) {
        const std::string relative = tree_relative( folder );
        if( relative.empty() ) {
            return {};
        }
        at += "/" + relative;
    }
    std::vector<std::string> names;
    if( !files_->list( FileType::Local, at, names ).has_value() ) {
        return {};
    }
    std::ranges::sort( names );
    return names;
}

// ---- export and import ---------------------------------------------------------------------------

PreferencesResult Preferences::export_to( const std::filesystem::path &cartridge ) const
{
    const std::string root = files_->resolve_platform_path( FileType::Local, folder_ );
    if( root.empty() ) {
        return fail( Code::NoPlatformPath );
    }
    // Packed beside it, then renamed over it: a cartridge there already is
    // replaced only by a whole one (sq.drive's pack makes only a new one).
    std::filesystem::path part = cartridge;
    part += ".part";
    std::error_code ec;
    std::filesystem::remove( part, ec );
    if( const auto packed = drive::pack( root, part ); !packed.has_value() ) {
        std::filesystem::remove( part, ec );
        return fail( Code::PackFailed, packed.error() );
    }
    std::filesystem::rename( part, cartridge, ec );
    if( ec ) {
        const auto renamed = fail( Code::RenameFailed, ec );
        std::filesystem::remove( part, ec );
        return renamed;
    }
    return {};
}

PreferencesResult Preferences::import_from( const std::filesystem::path &cartridge,
                                            ImportMode mode )
{
    const std::string platform = files_->resolve_platform_path( FileType::Local, folder_ );
    if( platform.empty() ) {
        return fail( Code::NoPlatformPath );
    }
    const std::filesystem::path root( platform );
    // Exploded beside the folder (the same file system, so the swap is a
    // rename) and checked before anything here changes.
    const std::string staged = folder_ + ".import";
    const std::filesystem::path staging = files_->resolve_platform_path( FileType::Local, staged );
    if( staging.empty() || !clear( staging ) ) {
        return fail( Code::StagingNotCleared );
    }
    const auto discard = [&staging] { static_cast<void>( clear( staging ) ); };
    if( const auto exploded = drive::explode( cartridge, staging ); !exploded.has_value() ) {
        discard();
        return fail( Code::ExplodeFailed, exploded.error() );
    }
    const files::FileReadResult read =
        files_->read( FileType::Local, staged + "/SQ-INF/manifest.json" );
    const data::JsonParseResult manifest =
        read.has_value() ? data::parse_json( text_of( *read ) ) : data::JsonParseResult{};
    if( !manifest.has_value() || field( *manifest, "kind" ) != kind ) {
        discard();
        return fail( Code::NotPreferences );
    }
    if( const std::string from = field( *manifest, "id" ); from != id_ ) {
        discard();
        return fail( Code::AnotherApp );
    }
    auto incoming = read_settings( *files_, staged );
    if( !incoming.has_value() ) {
        discard();
        return std::unexpected( incoming.error() );
    }

    std::error_code ec;
    if( mode == ImportMode::replace ) {
        // The old folder aside, the new one in its place, the old one gone.
        std::filesystem::path old = root;
        old += ".old";
        if( !clear( old ) ) {
            discard();
            return fail( Code::MoveAsideFailed );
        }
        std::filesystem::rename( root, old, ec );
        if( ec ) {
            discard();
            return fail( Code::MoveAsideFailed, ec );
        }
        std::filesystem::rename( staging, root, ec );
        if( ec ) {
            std::error_code back;
            std::filesystem::rename( old, root, back );
            discard();
            return fail( Code::MoveInFailed, ec );
        }
        static_cast<void>( clear( old ) );
        settings_ = std::move( *incoming );
        ++generation_;
        return {};
    }

    // Merged: its files over these (settings.json among them, written
    // again below), then its settings over these.
    std::filesystem::copy( staging / "tree", root / "tree",
                           std::filesystem::copy_options::recursive |
                               std::filesystem::copy_options::overwrite_existing,
                           ec );
    discard();
    if( ec ) {
        return fail( Code::CopyInFailed, ec );
    }
    data::JsonValue::Object merged;
    if( const data::JsonValue::Object *mine = settings_.object_if(); mine != nullptr ) {
        merged = *mine;
    }
    for( const auto &[key, value] : *incoming->object_if() ) {
        merged.insert_or_assign( key, value );
    }
    settings_ = data::JsonValue( std::move( merged ) );
    return save();
}

// ---- kept cartridges -----------------------------------------------------------------------------

errors::Result<std::string, PreferencesErrorCode>
Preferences::keep_cartridge( const std::filesystem::path &cartridge, std::string_view wanted,
                             std::string_view folder )
{
    const std::string within = tree_relative( folder );
    if( within.empty() ) {
        return fail( Code::InvalidName );
    }
    const std::string platform = files_->resolve_platform_path( FileType::Local, folder_ );
    if( platform.empty() ) {
        return fail( Code::NoPlatformPath );
    }
    // Exploded beside the folder, as an import is, and checked before
    // anything here changes; then its tree is renamed into place.
    const std::string staged = folder_ + ".keep";
    const std::filesystem::path staging = files_->resolve_platform_path( FileType::Local, staged );
    if( staging.empty() || !clear( staging ) ) {
        return fail( Code::StagingNotCleared );
    }
    const auto discard = [&staging] { static_cast<void>( clear( staging ) ); };
    if( const auto exploded = drive::explode( cartridge, staging ); !exploded.has_value() ) {
        discard();
        return fail( Code::ExplodeFailed, exploded.error() );
    }
    const files::FileReadResult read =
        files_->read( FileType::Local, staged + "/SQ-INF/manifest.json" );
    const data::JsonParseResult manifest =
        read.has_value() ? data::parse_json( text_of( *read ) ) : data::JsonParseResult{};
    if( !manifest.has_value() || field( *manifest, "kind" ) != wanted ) {
        discard();
        return fail( Code::WrongKind );
    }
    std::string id = field( *manifest, "id" );
    if( !cartridge_id( id ) ) {
        discard();
        return fail( Code::InvalidId );
    }

    const std::filesystem::path target = std::filesystem::path( platform ) / "tree" / within / id;
    std::error_code ec;
    if( !clear( target ) ) {
        discard();
        return fail( Code::MoveAsideFailed );
    }
    std::filesystem::create_directories( target.parent_path(), ec );
    if( ec ) {
        discard();
        return fail( Code::MakeFolderFailed, ec );
    }
    if( std::filesystem::exists( staging / "tree", ec ) ) {
        std::filesystem::rename( staging / "tree", target, ec );
    } else {
        std::filesystem::create_directory( target, ec );
    }
    if( !ec ) {
        std::filesystem::rename( staging / "SQ-INF" / "manifest.json", target / "manifest.json",
                                 ec );
    }
    discard();
    if( ec ) {
        static_cast<void>( clear( target ) );
        return fail( Code::MoveInFailed, ec );
    }
    ++generation_;
    return id;
}

std::vector<std::string> Preferences::kept( std::string_view folder ) const
{
    std::vector<std::string> ids = list( folder );
    std::erase_if( ids, []( const std::string &id ) { return !cartridge_id( id ); } );
    return ids;
}

PreferencesResult Preferences::forget_cartridge( std::string_view folder, std::string_view id )
{
    const std::string within = tree_relative( folder );
    if( within.empty() || !cartridge_id( id ) ) {
        return fail( Code::InvalidName );
    }
    const std::string platform = files_->resolve_platform_path( FileType::Local, folder_ );
    if( platform.empty() ) {
        return fail( Code::NoPlatformPath );
    }
    if( !clear( std::filesystem::path( platform ) / "tree" / within / std::string( id ) ) ) {
        return fail( Code::FileRemoveFailed );
    }
    ++generation_;
    return {};
}

} // namespace sq::preferences
