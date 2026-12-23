# declare

What cartridges declare, merged: a plugin's commands and settings, read
from its manifest when it is imported, so an app learns what its plugins add
without starting them ([../plans/extensions.md](../plans/extensions.md),
Sprint 1).

| Type or function | Header | Purpose |
|---|---|---|
| `Declarations` | `squared/declare/declarations.cppm` | Sources added in merge order; items by kind, by kind and id, and the problems met |
| `Item` | `squared/declare/declarations.cppm` | Kind, id, its fields as merged, the source that added it, the sources that patched it |
| `Problem` | `squared/declare/declarations.cppm` | A skipped item (or a source's declarations as a whole): source, kind, id, why |
| `valid_id`, `declares_of` | `squared/declare/declarations.cppm` | An id as declarations take one; a manifest's `consumers.squared.declares` |

A cartridge's manifest declares one list per kind:

```json
"consumers": {"squared": {"declares": {
  "command": [{"id": "map.open", "summary": "Open a map",
               "arguments": [{"name": "map", "type": "string", "required": true}]}],
  "setting": [{"id": "tile_size", "type": "integer", "default": 32}]
}}}
```

```cpp
import sq.declare;

sq::declare::Declarations d;
d.add( "app", app_own );                  // the app's own first,
for( const Plugin &p : installed ) {      // then installed cartridges,
    if( const auto *declares = sq::declare::declares_of( p.manifest ) ) {
        d.add( p.id, *declares );
    }
}
d.add( "workspace", workspace_own );      // then the workspace's.
for( const sq::declare::Item *c : d.items( "command" ) ) { /* c->id, c->field( "summary" ), c->source */ }
for( const sq::declare::Problem &p : d.problems() ) { /* p.source, p.kind, p.id, p.why */ }
```

- **Merge order is add order.** An item new by kind and id is added. The
  same kind and id from a later source patches the fields it names, and
  keeps its place and its first source (`patched_by` lists the rest).
  `"overwrite": true` replaces it whole, in its place; `"disable": true`
  removes it.
- **A bad item stays alone.** No id, an id that is not one (1 to 64 of
  a-z, 0-9, '.', '-', '_', starting with a letter or a digit), an item that
  is not an object, a kind that is not a list, or a disable of nothing:
  skipped and told in `problems()`. The rest of its source is kept.
- **Kinds are the app's to know.** Any kind is kept; the app reads the ones
  it uses and may say the others are unused.
- **Kinds squared reads:** `command` (sq.tool's `describe` shape),
  `setting` (sq.settings draws them in the plugin's row) and `file`
  (`{"id", "extension", "title"}`: the kinds of file a plugin makes; when it
  is removed, `Settings::removed_kind` names it for a file of that kind).
- **Small by design.** Items are kept in a vector and found by a scan: a
  plugin declares tens of items, not thousands.
