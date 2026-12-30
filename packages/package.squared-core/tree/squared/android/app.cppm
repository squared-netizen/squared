// sq.android's place: an app's activity run with its files somewhere else
// than its own (docs/developer/platform-android.md). What runs it is
// squared's platform layer, android/app/entry.cpp, compiled into the app.

export module sq.android:app;

import std;
import :tool_api;

export namespace sq::android
{

/** @brief Where create_in runs an activity: what is empty is as Android gives it. */
struct RunPlace final
{
        /// The app's private files (squared's Local), a folder that exists.
        std::string_view files{};
        /// The app's own assets, a folder: read before the APK's, which is
        /// another app's when a library is run in that app's window.
        std::string_view assets{};
        /// The debug build's Console bridge: the port and secret of this run
        /// (16 to 64 letters and digits), in place of the build's; 0: the build's.
        std::uint16_t console_port = 0;
        std::string_view console_secret{};
};

/**
 * @brief Run the app on `activity` in `where`, in place of the entry the
 * manifest names: for a library another app loads and runs in a window and a
 * process of its own (sq.plugin's Play; sqgame in sqIDE's play window). On
 * Android's UI thread, from the activity's onCreate, once a process.
 */
extern "C++" void create_in( ANativeActivity *activity, const void *saved_state,
                             std::size_t saved_state_size, const RunPlace &where ) noexcept;

} // namespace sq::android
