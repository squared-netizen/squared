export module sq.assets:src.asset_load_result;

export import :src.asset_error;
export import :src.asset_handle;

export namespace sq::assets
{

/**
 * @brief One loaded asset, or the AssetError that kept it from loading.
 * @note A loader that returns a null handle as a success fails the load with
 * LoaderFailed.
 */
template<typename T>
using AssetLoadResult = errors::Result<AssetHandle<T>, AssetErrorCode>;

} // namespace sq::assets
