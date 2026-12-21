// sq.declare: what cartridges declare (a plugin's commands, its settings),
// merged by kind and id in the order the sources come, each item knowing
// where it came from. Read from manifests, not asked of programs, so an app
// starts nothing to learn what its plugins add (docs/plans/extensions.md,
// Sprint 1).

export module sq.declare;

export import :declarations;
