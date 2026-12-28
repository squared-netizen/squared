// sq.android's tool API: the socket the sqterm-* commands ask Android through
// (docs/developer/android.md; the protocol is the SDK's, docs/developer/
// sdk-tools.md).
//
// A Unix socket in the app's prefix, $PREFIX/var/run/sqterm.sock, which only
// the app's own Linux user can reach: the user every shell and program in it
// runs as, and nothing else on the phone. One JSON request and one JSON
// response a connection:
//
//   {"sq": 1, "command": "status", "args": {}}
//   {"sq": 1, "command": "launch", "args": {"package": "dev.me.game"}}
//   {"sq": 1, "command": "launch", "args": {"package": "dev.me.game", "console_only": true}}
//     (a CONSOLE build started again with only its Console: its App waits
//     for `app start`, so a crash at start can still be read)
//   {"sq": 1, "command": "install", "args": {"apk": "/abs/path/game.apk"}}
//   {"sq": 1, "command": "uninstall", "args": {"package": "dev.me.game"}}
//   {"sq": 1, "command": "open", "args": {"target": "/abs/path/a.pdf"}}
//   {"sq": 1, "command": "activity", "args": {"class": "dev.squared.PlayActivity"}}
//
// A request with "progress": true gets, before its response, a line for each
// step a person would want to see, {"sq": 1, "progress": "..."}: what an
// install is waiting on, so it never waits in silence.
//
// What the app's manifest must declare: dev.squared.ResultReceiver (install
// and uninstall) and dev.squared.FileProvider, authority "<package>.files"
// (open hands files to other apps); both squared's shims
// (docs/developer/shims.md). Without one, its commands say so and the rest
// still work.

export module sq.android:tool_api;

import std;

export extern "C++"
{
    struct ANativeActivity;
} // extern "C++"

export namespace sq::android
{

/** @brief What differs between the apps that serve the tool API. */
struct ToolApiOptions final
{
        /// The app's name, as a person knows it: in what the commands print
        /// ("allow sqIDE in Settings, Install unknown apps") and the log's tag.
        std::string app_name;
        /// The socket's name in the prefix's var/run/: what the commands
        /// connect to (sqterm-tools' sqterm-api).
        std::string socket_name{ "sqterm.sock" };
};

/**
 * @brief Starts serving: once a process, from the activity's onCreate
 * (Android's UI thread), before ANativeActivity_onCreate.
 *
 * Keeps the application's context, registers the shims' natives the manifest
 * declares, and serves the socket on a thread of its own. False when the
 * socket could not be made (said in the log; the app runs on without it). A
 * second call does nothing and says whether the first served.
 */
bool start_tool_api( ANativeActivity *activity, const ToolApiOptions &options ) noexcept;

/**
 * @brief Follows the activity's onResume and onPause: each time an activity
 * is made, after the glue has set its callbacks (after
 * ANativeActivity_onCreate). Android shows an install's confirmation, or
 * opens anything, only while the app is on screen.
 */
void watch_tool_api( ANativeActivity *activity ) noexcept;

/** @brief The socket's path; "" before start_tool_api, or when it failed. */
[[nodiscard]] std::string tool_api_path();

} // namespace sq::android
