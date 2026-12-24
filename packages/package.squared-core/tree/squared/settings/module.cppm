// sq::Settings and sq::SettingsScreen: every app's Settings screen, its
// sections bound to the app's preferences (docs/design/preferences.md in the
// squared repository). Not part of `import squared;`: `import sq.settings;`
// where an app has the screen.

export module sq.settings;

export import :settings;
export import :settings_file;
export import :settings_error;
export import :plugin_health;
