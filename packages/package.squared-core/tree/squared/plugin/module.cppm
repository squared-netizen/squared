// sq.plugin: the boundary a plugin library crosses (docs/plans/extensions.md,
// Sprint 3). A library is compiled C++ an app loads into its own process
// (sqgame, sqtile). Only this module's types cross between the app and a
// library: abstract interfaces of `noexcept` functions changed only by
// appending, plain structs, and views valid for the call. Each side carries
// its own libc++ and its own squared, so no std container or squared type
// is handed across. docs/programmer/plugin.md says how a library is built.

export module sq.plugin;

export import :library;
export import :loader;
