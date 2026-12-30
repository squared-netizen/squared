// sq.android: what only an Android app has, shared by squared's apps instead
// of each carrying its own copy (docs/developer/android.md). Built for
// Android alone: a build for this machine (platform "host") has no sq.android.
//
// Today, the tool API: the socket the sqterm-* commands (sqterm-install,
// sqterm-open, sqterm-launch) ask Android through, in any app that has
// sqterm's shell (sqterm, sqIDE). And create_in: an app's activity run with
// its files elsewhere (a game in sqIDE's play window). The platform layer
// itself is android/app/, compiled into each app.

export module sq.android;

export import :app;
export import :tool_api;
