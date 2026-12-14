export module sq.assets:src.asset_error;

export import :src.asset_error_code;
export import sq.errors;
import std;

export namespace sq::assets
{

/**
 * @brief What went wrong with an asset: sq.errors' shape (12 bytes, owns
 * nothing). The path is the one the caller asked for, so it is not copied in.
 */
using AssetError = errors::Error<AssetErrorCode>;

/** @brief Done (true), or the AssetError that says why not. */
using AssetResult = errors::Result<void, AssetErrorCode>;

/** @brief One source's bytes, or the AssetError that kept them from being read. */
using AssetReadResult = errors::Result<std::vector<std::byte>, AssetErrorCode>;

} // namespace sq::assets
