module;

#include <assert.h>

module sq.assets;

import sq.files;
import std;

namespace sq::assets
{

namespace
{

std::unexpected<AssetError> fail( AssetErrorCode code, std::int32_t system = 0 ) noexcept
{
    return std::unexpected( AssetError{ .code = code, .system = system } );
}

/** @brief The asset's word for a file system's failure; the system's number goes with it. */
AssetErrorCode from_file( files::FileErrorCode code ) noexcept
{
    switch( code ) {
        case files::FileErrorCode::NotFound:
            return AssetErrorCode::SourceMissing;
        case files::FileErrorCode::TooLarge:
            return AssetErrorCode::SourceTooLarge;
        default:
            return AssetErrorCode::SourceUnavailable;
    }
}

/** @brief One cached asset plus the edges its loader recorded. */
struct CacheEntry final
{
        std::shared_ptr<const void> asset;
        std::vector<std::pair<AssetTypeId, std::string>> dependencies;
};

using PathTable = std::unordered_map<std::string, CacheEntry>;

} // namespace

class AssetManager::Implementation final
{
    public:
        Implementation( files::FileSystem &bound, AssetManagerOptions policy )
            : file_system( bound )
            , options( policy )
        {}

        files::FileSystem &file_system;
        AssetManagerOptions options;

        std::unordered_map<AssetTypeId, ErasedLoader> loaders;
        std::unordered_map<AssetTypeId, PathTable> cache;

        /** @brief Nesting depth of the load currently in progress. */
        std::size_t depth{ 0 };

        /** @brief Edges recorded for the load at each depth, innermost last. */
        std::vector<std::vector<std::pair<AssetTypeId, std::string>>> pending;

        /** @brief Keys of the loads in progress, used to detect a cycle. */
        std::vector<std::pair<AssetTypeId, std::string>> in_progress;

        [[nodiscard]] std::size_t cached_count() const noexcept
        {
            std::size_t total = 0;
            for( const auto &[type, paths] : cache ) {
                total += paths.size();
            }
            return total;
        }

        [[nodiscard]] const CacheEntry *find( AssetTypeId type,
                                              std::string_view path ) const noexcept
        {
            const auto type_entry = cache.find( type );
            if( type_entry == cache.end() ) {
                return nullptr;
            }
            const auto path_entry = type_entry->second.find( std::string{ path } );
            if( path_entry == type_entry->second.end() ) {
                return nullptr;
            }
            return &path_entry->second;
        }
};

AssetManager::AssetManager( files::FileSystem &file_system, AssetManagerOptions options )
    : implementation_( std::make_unique<Implementation>( file_system, options ) )
{
    // Preconditions, not recoverable failures: a zero limit is a bug at the
    // call site, and the framework's rule is assert for programmer error.
    assert( options.maximum_cached_assets > 0 );
    assert( options.maximum_asset_bytes > 0 );
    assert( options.maximum_dependency_depth > 0 );
}

AssetManager::~AssetManager() = default;

AssetResult AssetManager::register_loader_erased( AssetTypeId type, ErasedLoader loader )
{
    auto &loaders = implementation_->loaders;
    if( loaders.find( type ) != loaders.end() ) {
        return fail( AssetErrorCode::LoaderAlreadyRegistered );
    }
    loaders.emplace( type, std::move( loader ) );
    return {};
}

AssetManager::ErasedResult AssetManager::load_erased( AssetTypeId type, std::string_view path,
                                                      bool force_reload )
{
    Implementation &state = *implementation_;

    if( path.empty() ) {
        return fail( AssetErrorCode::InvalidArgument );
    }

    const std::pair<AssetTypeId, std::string> key{ type, std::string{ path } };

    if( !force_reload ) {
        if( const CacheEntry *entry = state.find( type, path ) ) {
            if( state.depth > 0 ) {
                state.pending.back().push_back( key );
            }
            return entry->asset;
        }
    }

    const auto loader = state.loaders.find( type );
    if( loader == state.loaders.end() ) {
        return fail( AssetErrorCode::NoLoader );
    }

    if( state.depth >= state.options.maximum_dependency_depth ) {
        return fail( AssetErrorCode::DependencyTooDeep );
    }

    for( const auto &active : state.in_progress ) {
        if( active == key ) {
            return fail( AssetErrorCode::DependencyCycle );
        }
    }

    if( !force_reload && state.cached_count() >= state.options.maximum_cached_assets ) {
        return fail( AssetErrorCode::CacheFull );
    }

    state.in_progress.push_back( key );
    state.pending.emplace_back();
    ++state.depth;

    AssetLoadContext context{ *this };
    ErasedResult produced = loader->second( context, path );

    auto recorded = std::move( state.pending.back() );
    state.pending.pop_back();
    --state.depth;
    state.in_progress.pop_back();

    if( !produced.has_value() ) {
        return produced;
    }
    if( *produced == nullptr ) {
        return fail( AssetErrorCode::LoaderFailed );
    }

    state.cache[type][std::string{ path }] =
        CacheEntry{ .asset = *produced, .dependencies = std::move( recorded ) };

    if( state.depth > 0 ) {
        state.pending.back().push_back( key );
    }
    return produced;
}

AssetResult AssetManager::unload_erased( AssetTypeId type, std::string_view path )
{
    Implementation &state = *implementation_;

    const auto type_entry = state.cache.find( type );
    if( type_entry == state.cache.end() ) {
        return fail( AssetErrorCode::NotLoaded );
    }

    const auto path_entry = type_entry->second.find( std::string{ path } );
    if( path_entry == type_entry->second.end() ) {
        return fail( AssetErrorCode::NotLoaded );
    }

    // Copy the edges before erasing: the entry owns them.
    const auto dependencies = path_entry->second.dependencies;
    type_entry->second.erase( path_entry );

    // Dependencies leave the cache with their dependent. Anything still held
    // elsewhere stays alive through its handle.
    for( const auto &[dependency_type, dependency_path] : dependencies ) {
        static_cast<void>( unload_erased( dependency_type, dependency_path ) );
    }
    return {};
}

bool AssetManager::contains_erased( AssetTypeId type, std::string_view path ) const noexcept
{
    return implementation_->find( type, path ) != nullptr;
}

AssetReadResult AssetManager::read_bytes( std::string_view path )
{
    Implementation &state = *implementation_;

    files::FileHandle handle = state.file_system.internal( path );
    if( handle.length() > state.options.maximum_asset_bytes ) {
        return fail( AssetErrorCode::SourceTooLarge );
    }
    files::FileReadResult read = handle.read_bytes();
    if( !read.has_value() ) {
        return fail( from_file( read.error().code ), read.error().system );
    }
    return std::move( *read );
}

void AssetManager::clear() noexcept
{
    implementation_->cache.clear();
}

std::size_t AssetManager::cached_count() const noexcept
{
    return implementation_->cached_count();
}

const AssetManagerOptions &AssetManager::options() const noexcept
{
    return implementation_->options;
}

AssetReadResult AssetLoadContext::read_bytes( std::string_view path )
{
    return manager_->read_bytes( path );
}

} // namespace sq::assets
