export module sq.assets:src.asset_error_code;

import std;

export namespace sq::assets
{

/** @brief Stable error categories produced by asset loading. */
enum class AssetErrorCode : std::uint8_t {
    None,
    NoLoader,
    LoaderAlreadyRegistered,
    InvalidArgument,
    /// The source could not be read; `system` holds the system's number when it gave one.
    SourceUnavailable,
    /// The source is over AssetManagerOptions::maximum_asset_bytes.
    SourceTooLarge,
    CacheFull,
    DependencyTooDeep,
    DependencyCycle,
    LoaderFailed,
    NotLoaded,
    /// No source at that path.
    SourceMissing
};

/** @brief Fixed text for `code` (what `AssetError::what()` gives). */
[[nodiscard]] constexpr const char *describe( AssetErrorCode code ) noexcept
{
    switch( code ) {
        case AssetErrorCode::None:
            return "no error";
        case AssetErrorCode::NoLoader:
            return "no loader is registered for this asset type";
        case AssetErrorCode::LoaderAlreadyRegistered:
            return "a loader is already registered for this asset type";
        case AssetErrorCode::InvalidArgument:
            return "invalid argument (an empty path or an empty loader)";
        case AssetErrorCode::SourceUnavailable:
            return "the source could not be read";
        case AssetErrorCode::SourceTooLarge:
            return "the source is over the manager's byte limit";
        case AssetErrorCode::CacheFull:
            return "the cache is at its configured maximum";
        case AssetErrorCode::DependencyTooDeep:
            return "dependency nesting is over the configured maximum";
        case AssetErrorCode::DependencyCycle:
            return "the asset depends on itself, directly or through a cycle";
        case AssetErrorCode::LoaderFailed:
            return "the loader failed or produced no asset";
        case AssetErrorCode::NotLoaded:
            return "the asset is not cached";
        case AssetErrorCode::SourceMissing:
            return "no source at that path";
    }
    return "unknown asset error";
}

} // namespace sq::assets
