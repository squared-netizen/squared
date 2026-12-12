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

PreferencesError io_error( const files::FileError &error )
{
    return { PreferencesErrorCode::io, error.message.empty() ? error.path : error.message };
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

PreferencesError cart_error( std::string_view doing, const cart::Error &error )
{
    return { PreferencesErrorCode::cartridge, std::string( doing ) + ": " + error.message };
}

PreferencesError fs_error( std::string_view doing, const std::filesystem::path &path,
                           const std::error_code &ec )
{
    return { PreferencesErrorCode::io,
             std::format( "{} {}: {}", doing, path.string(), ec.message() ) };
}

/** @brief A folder gone, with what is in it; true when it is not there after. */
bool clear( const std::filesystem::path &folder )
{
    std::error_code ec;
    std::filesystem::remove_all( folder, ec );
    return !std::filesystem::exists( folder, ec );
}

struct RemoveOnExit final
{
        explicit RemoveOnExit( std::filesystem::path target )
            : path( std::move( target ) )
        {}

        RemoveOnExit( const RemoveOnExit & ) = delete;
        RemoveOnExit &operator=( const RemoveOnExit & ) = delete;
        RemoveOnExit( RemoveOnExit && ) = delete;
        RemoveOnExit &operator=( RemoveOnExit && ) = delete;

        std::filesystem::path path;
        ~RemoveOnExit()
        {
            std::error_code ec;
            std::filesystem::remove_all( path, ec );
        }
};

/** @brief Only these relative tree paths can carry a portable look asset. */
std::string look_asset_relative( std::string_view name )
{
    std::string relative = tree_relative( name );
    if( relative.empty() || relative == Preferences::settings_file ||
        !( relative.starts_with( "fonts/" ) || relative.starts_with( "skins/" ) ) ) {
        return {};
    }
    return relative;
}

bool integer_is( const data::JsonValue *value, std::int64_t expected ) noexcept
{
    if( value == nullptr ) {
        return false;
    }
    if( const std::int64_t *number = value->signed_integer_if() ) {
        return *number == expected;
    }
    if( const std::uint64_t *number = value->unsigned_integer_if() ) {
        return expected >= 0 && *number == static_cast<std::uint64_t>( expected );
    }
    return false;
}

/** @brief A manifest's text field, or empty. */
std::string field( const data::JsonValue &manifest, std::string_view key )
{
    const data::JsonValue *v = manifest.find( key );
    return v != nullptr && v->string_if() != nullptr ? *v->string_if() : std::string{};
}

/** @brief settings.json under `root` (Local), or an empty object when it is not there. */
std::expected<data::JsonValue, PreferencesError> read_settings( files::FileSystem &files,
                                                                const std::string &root )
{
    const std::string at = root + "/tree/" + std::string( Preferences::settings_file );
    if( !files.exists( FileType::Local, at ) ) {
        return data::JsonValue( data::JsonValue::Object{} );
    }
    const files::FileReadResult s = files.read( FileType::Local, at );
    if( !s ) {
        return std::unexpected( io_error( s.error ) );
    }
    data::JsonParseResult p = data::parse_json( text_of( s.bytes ) );
    if( !p || p.value.object_if() == nullptr ) {
        return std::unexpected( PreferencesError{ PreferencesErrorCode::invalid_settings,
                                                  at + " is not one JSON object" } );
    }
    return std::move( p.value );
}

} // namespace

Preferences::Preferences( files::FileSystem &files, std::string id, std::string folder,
                          data::JsonValue settings )
    : files_( &files )
    , id_( std::move( id ) )
    , folder_( std::move( folder ) )
    , settings_( std::move( settings ) )
{}

std::expected<Preferences, PreferencesError>
Preferences::open( files::FileSystem &files, std::string_view app_id, std::string_view folder )
{
    const std::string id = "preferences." + std::string( app_id );
    const std::string root( folder );
    const std::string manifest = root + "/SQ-INF/manifest.json";
    const std::string settings = root + "/tree/" + std::string( settings_file );

    if( !files.exists( FileType::Local, manifest ) ) {
        // Made, empty: the manifest sqcart 3.0 reads, and no settings.
        for( const std::string &dir : { root + "/SQ-INF", root + "/tree" } ) {
            if( const files::FileError e = files.make_directories( FileType::Local, dir ) ) {
                return std::unexpected( io_error( e ) );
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
        if( const files::FileError e =
                files.write_atomically( FileType::Local, manifest, bytes_of( text.text ) ) ) {
            return std::unexpected( io_error( e ) );
        }
        return Preferences( files, id, root, data::JsonValue( data::JsonValue::Object{} ) );
    }

    const files::FileReadResult read = files.read( FileType::Local, manifest );
    if( !read ) {
        return std::unexpected( io_error( read.error ) );
    }
    const data::JsonParseResult parsed = data::parse_json( text_of( read.bytes ) );
    const data::JsonValue *k = parsed ? parsed.value.find( "kind" ) : nullptr;
    if( k == nullptr || k->string_if() == nullptr || *k->string_if() != kind ) {
        return std::unexpected(
            PreferencesError{ PreferencesErrorCode::not_preferences,
                              manifest + " is not a preferences cartridge's manifest" } );
    }
    std::string found = id;
    if( const data::JsonValue *i = parsed.value.find( "id" ); i != nullptr && i->string_if() ) {
        found = *i->string_if();
    }

    auto values = read_settings( files, root );
    if( !values ) {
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

PreferencesError Preferences::set( std::string_view key, data::JsonValue value )
{
    if( key.empty() ) {
        return { PreferencesErrorCode::invalid_key, "a setting's key is empty" };
    }
    data::JsonValue::Object *o = settings_.object_if();
    ( *o )[std::string( key )] = std::move( value );
    return save();
}

PreferencesError Preferences::reset( std::string_view key )
{
    data::JsonValue::Object *o = settings_.object_if();
    const auto at = o->find( key );
    if( at == o->end() ) {
        return {};
    }
    o->erase( at );
    return save();
}

PreferencesError Preferences::reset_all()
{
    settings_ = data::JsonValue( data::JsonValue::Object{} );
    return save();
}

PreferencesError Preferences::save()
{
    ++generation_;
    const data::JsonWriteResult text =
        data::write_json( settings_, { .pretty = true, .newline_at_end = true } );
    if( text.error ) {
        return { PreferencesErrorCode::invalid_settings, text.error.message };
    }
    const std::string at = folder_ + "/tree/" + std::string( settings_file );
    if( const files::FileError e =
            files_->write_atomically( FileType::Local, at, bytes_of( text.text ) ) ) {
        return io_error( e );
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
        files::FileReadResult r;
        r.error = { files::FileErrorCode::InvalidPath, "not a name in the preferences' tree",
                    std::string( name ) };
        return r;
    }
    return files_->read( FileType::Local, at );
}

PreferencesError Preferences::write( std::string_view name, std::span<const std::byte> bytes )
{
    const std::string at = path( name );
    if( at.empty() ) {
        return { PreferencesErrorCode::invalid_name,
                 std::string( name ) + ": not a name in the preferences' tree" };
    }
    if( const std::size_t slash = at.rfind( '/' ); slash != std::string::npos ) {
        if( const files::FileError e =
                files_->make_directories( FileType::Local, at.substr( 0, slash ) ) ) {
            return io_error( e );
        }
    }
    if( const files::FileError e = files_->write_atomically( FileType::Local, at, bytes ) ) {
        return io_error( e );
    }
    ++generation_;
    return {};
}

PreferencesError Preferences::remove( std::string_view name )
{
    const std::string at = path( name );
    if( at.empty() ) {
        return { PreferencesErrorCode::invalid_name,
                 std::string( name ) + ": not a name in the preferences' tree" };
    }
    if( const files::FileError e = files_->remove( FileType::Local, at ) ) {
        return io_error( e );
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
    if( files_->list( FileType::Local, at, names ) ) {
        return {};
    }
    std::ranges::sort( names );
    return names;
}

// ---- export and import ---------------------------------------------------------------------------

PreferencesError Preferences::export_to( const std::filesystem::path &cartridge ) const
{
    const std::string root = files_->resolve_platform_path( FileType::Local, folder_ );
    if( root.empty() ) {
        return { PreferencesErrorCode::io, folder_ + " has no path on this platform" };
    }
    // Packed beside it, then renamed over it: a cartridge there already is
    // replaced only by a whole one (sq.drive's pack makes only a new one).
    std::filesystem::path part = cartridge;
    part += ".part";
    std::error_code ec;
    std::filesystem::remove( part, ec );
    if( const auto packed = drive::pack( root, part ); !packed ) {
        std::filesystem::remove( part, ec );
        return cart_error( "packing " + cartridge.string(), packed.error() );
    }
    std::filesystem::rename( part, cartridge, ec );
    if( ec ) {
        const PreferencesError e = fs_error( "renaming over", cartridge, ec );
        std::filesystem::remove( part, ec );
        return e;
    }
    return {};
}

PreferencesError Preferences::import_from( const std::filesystem::path &cartridge, ImportMode mode )
{
    const std::string platform = files_->resolve_platform_path( FileType::Local, folder_ );
    if( platform.empty() ) {
        return { PreferencesErrorCode::io, folder_ + " has no path on this platform" };
    }
    const std::filesystem::path root( platform );
    // Exploded beside the folder (the same file system, so the swap is a
    // rename) and checked before anything here changes.
    const std::string staged = folder_ + ".import";
    const std::filesystem::path staging = files_->resolve_platform_path( FileType::Local, staged );
    if( staging.empty() || !clear( staging ) ) {
        return { PreferencesErrorCode::io, "cannot clear " + staging.string() };
    }
    const auto discard = [&staging] { static_cast<void>( clear( staging ) ); };
    if( const auto exploded = drive::explode( cartridge, staging ); !exploded ) {
        discard();
        return cart_error( "reading " + cartridge.string(), exploded.error() );
    }
    const files::FileReadResult read =
        files_->read( FileType::Local, staged + "/SQ-INF/manifest.json" );
    const data::JsonParseResult manifest =
        read ? data::parse_json( text_of( read.bytes ) ) : data::JsonParseResult{};
    if( !manifest || field( manifest.value, "kind" ) != kind ) {
        discard();
        return { PreferencesErrorCode::not_preferences,
                 cartridge.string() + " is not a preferences cartridge" };
    }
    if( const std::string from = field( manifest.value, "id" ); from != id_ ) {
        discard();
        return { PreferencesErrorCode::another_app,
                 std::format( "{} is {}, not {}", cartridge.string(), from, id_ ) };
    }
    auto incoming = read_settings( *files_, staged );
    if( !incoming ) {
        discard();
        return incoming.error();
    }

    std::error_code ec;
    if( mode == ImportMode::replace ) {
        // The old folder aside, the new one in its place, the old one gone.
        std::filesystem::path old = root;
        old += ".old";
        if( !clear( old ) ) {
            discard();
            return { PreferencesErrorCode::io, "cannot clear " + old.string() };
        }
        std::filesystem::rename( root, old, ec );
        if( ec ) {
            discard();
            return fs_error( "moving aside", root, ec );
        }
        std::filesystem::rename( staging, root, ec );
        if( ec ) {
            std::error_code back;
            std::filesystem::rename( old, root, back );
            discard();
            return fs_error( "moving in", root, ec );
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
        return fs_error( "copying into", root / "tree", ec );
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

PreferencesError Preferences::export_profile( const std::filesystem::path &cartridge,
                                               PortableProfile selected ) const
{
    const std::string staging_name = folder_ + ".profile-export";
    const std::filesystem::path staging =
        files_->resolve_platform_path( FileType::Local, staging_name );
    const std::string root_name = files_->resolve_platform_path( FileType::Local, folder_ );
    if( staging.empty() || root_name.empty() ) {
        return { PreferencesErrorCode::io, folder_ + " has no path on this platform" };
    }
    if( !clear( staging ) ) {
        return { PreferencesErrorCode::io, "cannot clear " + staging.string() };
    }
    const RemoveOnExit cleanup{ staging };
    for( const std::string &directory :
         { staging_name + "/SQ-INF", staging_name + "/tree" } ) {
        if( const files::FileError error =
                files_->make_directories( FileType::Local, directory ) ) {
            return io_error( error );
        }
    }

    data::JsonValue::Object values;
    for( const std::string_view key : selected.keys ) {
        if( key.empty() ) {
            return { PreferencesErrorCode::invalid_key, "a portable setting key is empty" };
        }
        if( const data::JsonValue *value = find( key ); value != nullptr ) {
            values.insert_or_assign( std::string( key ), *value );
        }
    }
    const data::JsonWriteResult settings_text =
        data::write_json( data::JsonValue( std::move( values ) ),
                          { .pretty = true, .newline_at_end = true } );
    if( settings_text.error ) {
        return { PreferencesErrorCode::invalid_settings, settings_text.error.message };
    }
    if( const files::FileError error = files_->write_atomically(
            FileType::Local, staging_name + "/tree/" + std::string( settings_file ),
            bytes_of( settings_text.text ) ) ) {
        return io_error( error );
    }

    const std::filesystem::path source_tree = std::filesystem::path( root_name ) / "tree";
    const std::filesystem::path profile_tree = staging / "tree";
    for( const std::string_view asset : selected.assets ) {
        const std::string relative = look_asset_relative( asset );
        if( relative.empty() ) {
            return { PreferencesErrorCode::invalid_name,
                     std::string( asset ) + ": not a supported look asset" };
        }
        const std::filesystem::path source = source_tree / relative;
        std::error_code ec;
        const std::filesystem::file_status status = std::filesystem::symlink_status( source, ec );
        if( ec || !std::filesystem::is_regular_file( status ) ) {
            return { PreferencesErrorCode::io,
                     std::format( "portable look asset {} is not a regular file",
                                  source.string() ) };
        }
        const std::filesystem::path destination = profile_tree / relative;
        std::filesystem::create_directories( destination.parent_path(), ec );
        if( ec ) {
            return fs_error( "making", destination.parent_path(), ec );
        }
        std::filesystem::copy_file( source, destination,
                                    std::filesystem::copy_options::overwrite_existing, ec );
        if( ec ) {
            return fs_error( "copying", source, ec );
        }
    }

    data::JsonValue::Object manifest;
    manifest.emplace( "format", data::JsonValue( "squared-cartridge" ) );
    manifest.emplace( "format_version", data::JsonValue( std::int64_t{ 3 } ) );
    manifest.emplace( "kind", data::JsonValue( kind ) );
    manifest.emplace( "id", data::JsonValue( portable_id ) );
    manifest.emplace( "profile", data::JsonValue( portable_profile ) );
    manifest.emplace( "version", data::JsonValue( portable_schema ) );
    manifest.emplace( "tree", data::JsonValue( "tree/" ) );
    manifest.emplace( "title", data::JsonValue( "Squared preferences" ) );
    const data::JsonWriteResult manifest_text =
        data::write_json( data::JsonValue( std::move( manifest ) ),
                          { .pretty = true, .newline_at_end = true } );
    if( manifest_text.error ) {
        return { PreferencesErrorCode::invalid_settings, manifest_text.error.message };
    }
    if( const files::FileError error = files_->write_atomically(
            FileType::Local, staging_name + "/SQ-INF/manifest.json",
            bytes_of( manifest_text.text ) ) ) {
        return io_error( error );
    }

    std::filesystem::path part = cartridge;
    part += ".part";
    std::error_code ec;
    std::filesystem::remove( part, ec );
    if( const auto packed = drive::pack( staging, part ); !packed ) {
        std::filesystem::remove( part, ec );
        return cart_error( "packing " + cartridge.string(), packed.error() );
    }
    std::filesystem::rename( part, cartridge, ec );
    if( ec ) {
        const PreferencesError error = fs_error( "renaming over", cartridge, ec );
        std::filesystem::remove( part, ec );
        return error;
    }
    return {};
}

PreferencesError Preferences::import_profile( const std::filesystem::path &cartridge,
                                               PortableProfile supported )
{
    for( const std::string_view key : supported.keys ) {
        if( key.empty() ) {
            return { PreferencesErrorCode::invalid_key, "a supported setting key is empty" };
        }
    }
    for( const std::string_view asset : supported.assets ) {
        if( look_asset_relative( asset ).empty() ) {
            return { PreferencesErrorCode::invalid_name,
                     std::string( asset ) + ": not a supported look asset" };
        }
    }

    const std::string staging_name = folder_ + ".profile-import";
    const std::filesystem::path staging =
        files_->resolve_platform_path( FileType::Local, staging_name );
    const std::filesystem::path root =
        files_->resolve_platform_path( FileType::Local, folder_ );
    const std::string next_name = folder_ + ".profile-next";
    const std::filesystem::path next =
        files_->resolve_platform_path( FileType::Local, next_name );
    if( staging.empty() || root.empty() || next.empty() ) {
        return { PreferencesErrorCode::io, folder_ + " has no path on this platform" };
    }
    if( !clear( staging ) || !clear( next ) ) {
        return { PreferencesErrorCode::io, "cannot clear profile import staging folders" };
    }
    const RemoveOnExit cleanup_staging{ staging };
    const RemoveOnExit cleanup_next{ next };
    if( const auto exploded = drive::explode( cartridge, staging ); !exploded ) {
        return cart_error( "reading " + cartridge.string(), exploded.error() );
    }

    const files::FileReadResult read =
        files_->read( FileType::Local, staging_name + "/SQ-INF/manifest.json" );
    const data::JsonParseResult manifest =
        read ? data::parse_json( text_of( read.bytes ) ) : data::JsonParseResult{};
    if( !manifest || field( manifest.value, "format" ) != "squared-cartridge" ||
        !integer_is( manifest.value.find( "format_version" ), 3 ) ||
        field( manifest.value, "kind" ) != kind ||
        field( manifest.value, "id" ) != portable_id ||
        field( manifest.value, "profile" ) != portable_profile ||
        field( manifest.value, "tree" ) != "tree/" ) {
        return { PreferencesErrorCode::not_preferences,
                 cartridge.string() + " is not a portable squared preferences profile" };
    }
    if( field( manifest.value, "version" ) != portable_schema ) {
        return { PreferencesErrorCode::unsupported_schema,
                 cartridge.string() + " has an unsupported preferences profile schema" };
    }

    auto incoming = read_settings( *files_, staging_name );
    if( !incoming ) {
        return incoming.error();
    }
    data::JsonValue::Object merged;
    if( const data::JsonValue::Object *mine = settings_.object_if(); mine != nullptr ) {
        merged = *mine;
    }
    const data::JsonValue::Object *values = incoming->object_if();
    for( const std::string_view key : supported.keys ) {
        if( const auto found = values->find( key ); found != values->end() ) {
            merged.insert_or_assign( std::string( key ), found->second );
        }
    }
    const data::JsonWriteResult settings_text =
        data::write_json( data::JsonValue( merged ),
                          { .pretty = true, .newline_at_end = true } );
    if( settings_text.error ) {
        return { PreferencesErrorCode::invalid_settings, settings_text.error.message };
    }

    std::error_code ec;
    std::filesystem::copy( root, next,
                           std::filesystem::copy_options::recursive |
                               std::filesystem::copy_options::overwrite_existing,
                           ec );
    if( ec ) {
        return fs_error( "staging preferences in", next, ec );
    }
    if( const files::FileError error = files_->make_directories( FileType::Local,
                                                                  next_name + "/tree" ) ) {
        return io_error( error );
    }
    if( const files::FileError error = files_->write_atomically(
            FileType::Local, next_name + "/tree/" + std::string( settings_file ),
            bytes_of( settings_text.text ) ) ) {
        return io_error( error );
    }

    const std::filesystem::path profile_tree = staging / "tree";
    const std::filesystem::path next_tree = next / "tree";
    for( const std::string_view asset : supported.assets ) {
        const std::string relative = look_asset_relative( asset );
        const std::filesystem::path source = profile_tree / relative;
        const std::filesystem::file_status status = std::filesystem::symlink_status( source, ec );
        if( ec == std::errc::no_such_file_or_directory ||
            ( !ec && status.type() == std::filesystem::file_type::not_found ) ) {
            ec.clear();
            continue;
        }
        if( ec || !std::filesystem::is_regular_file( status ) ) {
            return { PreferencesErrorCode::invalid_name,
                     source.string() + " is not a regular profile asset" };
        }
        const std::filesystem::path destination = next_tree / relative;
        std::filesystem::create_directories( destination.parent_path(), ec );
        if( ec ) {
            return fs_error( "making", destination.parent_path(), ec );
        }
        std::filesystem::copy_file( source, destination,
                                    std::filesystem::copy_options::overwrite_existing, ec );
        if( ec ) {
            return fs_error( "copying", source, ec );
        }
    }

    std::filesystem::path old = root;
    old += ".profile-old";
    if( !clear( old ) ) {
        return { PreferencesErrorCode::io, "cannot clear " + old.string() };
    }
    std::filesystem::rename( root, old, ec );
    if( ec ) {
        return fs_error( "moving aside", root, ec );
    }
    std::filesystem::rename( next, root, ec );
    if( ec ) {
        std::error_code back;
        std::filesystem::rename( old, root, back );
        return fs_error( "moving in", root, ec );
    }
    static_cast<void>( clear( old ) );
    settings_ = data::JsonValue( std::move( merged ) );
    ++generation_;
    return {};
}

} // namespace sq::preferences
