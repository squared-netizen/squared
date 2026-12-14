# assets

One place to ask for an asset. The manager loads it once, hands out shared
immutable references, records what each asset pulled in, and drops the lot on
unload.

Developer counterpart: [../developer/assets.md](../developer/assets.md)

| Type | Header | Purpose |
|---|---|---|
| `AssetManager` | `squared/assets/asset_manager.cppm` | Typed asset cache over one file system |
| `AssetManagerOptions` | `squared/assets/src/asset_manager_options.cppm` | Resource limits fixed for one AssetManager |
| `AssetHandle` | `squared/assets/src/asset_handle.cppm` | Shared immutable reference to one loaded asset |
| `AssetLoader` | `squared/assets/src/asset_loader.cppm` | Callback that turns a path into one asset of type T |
| `AssetLoadContext` | `squared/assets/src/asset_load_context.cppm` | The restricted view of the manager a loader is given |
| `AssetLoadResult` | `squared/assets/src/asset_load_result.cppm` | One loaded asset, or the AssetError that kept it from loading |
| `AssetTypeId` | `squared/assets/src/asset_type_id.cppm` | Stable per-type identifier used to key the loader and cache tables |
| `AssetError` | `squared/assets/src/asset_error.cppm` | What went wrong: sq.errors' shape, 12 bytes; also `AssetResult` and `AssetReadResult` |
| `AssetErrorCode` | `squared/assets/src/asset_error_code.cppm` | Stable error categories produced by asset loading |

## The shortest call site

```cpp
sq::assets::AssetManager manager{file_system};

if (auto made = manager.register_loader<Texture>(load_texture); !made) {
    report(made.error().what());
}

if (auto texture = manager.load<Texture>("art/hero.png")) {
    draw(**texture);
}
```

Every call that can fail returns `std::expected`, read the same way as every
other module's ([errors](../developer/errors.md)): `has_value()` when it worked,
`error().code` and `error().what()` when it did not. The path is the one you
asked for, so the error does not copy it in.

A second `load` of the same path and type returns the cached handle without
calling the loader again.

## Writing a loader

A loader gets an `AssetLoadContext`, not the manager. It can read bytes and ask
for typed dependencies, and nothing else:

```cpp
auto load_skin = [](sq::assets::AssetLoadContext& context,
                    std::string_view path) -> sq::assets::AssetLoadResult<Skin> {
    auto atlas = context.load<TextureAtlas>("skins/default.atlas");
    if (!atlas.has_value()) {
        return std::unexpected(atlas.error());
    }

    auto bytes = context.read_bytes(path);
    if (!bytes.has_value()) {
        return std::unexpected(bytes.error());   // SourceMissing, SourceTooLarge, ...
    }

    return std::make_shared<const Skin>(build(*bytes, *atlas));
};
```

`read_bytes` gives the asset's own codes (`SourceMissing`, `SourceTooLarge`,
`SourceUnavailable` with the system's number), so a loader returns every
failure as it came. A loader that returns a null handle fails the load with
`LoaderFailed`.

Every dependency asked for through the context is recorded, so unloading the
skin drops the atlas with it.

One loader per type. Registering a second for the same type returns
`LoaderAlreadyRegistered` rather than replacing it.

## Reload and unload

```cpp
manager.reload<Skin>("skins/default.json");   // re-reads the source
manager.unload<Skin>("skins/default.json");   // drops it and its dependencies
manager.clear();                              // drops everything, keeps loaders
```

**Reload does not disturb handles already handed out.** They keep pointing at
the old asset until their last holder drops them, which is what makes reload
safe to call while a frame is in flight.

**Unload cascades** to the dependencies the loader recorded. Anything still
held elsewhere &mdash; by another asset or by you &mdash; stays alive through
its handle; only the cache entry goes.

## Limits

```cpp
sq::assets::AssetManager manager{file_system, {
    .maximum_cached_assets = 512,
    .maximum_asset_bytes = 16U * 1024U * 1024U,
    .maximum_dependency_depth = 32
}};
```

Every limit is a precondition: zero is a programmer error and is asserted, not
reported. Exceeding one at run time is an ordinary failure &mdash; `CacheFull`,
`SourceTooLarge`, `DependencyTooDeep` &mdash; and comes back in the result.

An asset that depends on itself, directly or through a chain, returns
`DependencyCycle` rather than recursing until the stack runs out.
