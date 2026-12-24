# android

What only an Android app has, shared by squared's apps instead of each
carrying a copy. Android only: a build for this machine has no `sq.android`.
Internals: [../developer/android.md](../developer/android.md).

Today one thing: the **tool API**, the socket the sqterm-* commands
(`sqterm-install`, `sqterm-uninstall`, `sqterm-launch`, `sqterm-open`, from
sqterm's `sqterm-tools` package) ask Android through. Any app with sqterm's
shell serves it: sqterm and sqIDE.

| Type or function | Header | Purpose |
|---|---|---|
| `start_tool_api(activity, ToolApiOptions)` | `squared/android/tool_api.cppm` | Once a process, from onCreate, before `ANativeActivity_onCreate`: serves `$PREFIX/var/run/<socket_name>` on a thread of its own. False when the socket could not be made (said in the log) |
| `watch_tool_api(activity)` | `squared/android/tool_api.cppm` | Each activity, after `ANativeActivity_onCreate`: follows onResume and onPause, since Android shows an install's prompt, or opens anything, only while the app is on screen |
| `ToolApiOptions` | `squared/android/tool_api.cppm` | `app_name`, as a person knows the app (in what the commands print, and the log's tag); `socket_name`, `sqterm.sock` by default |
| `tool_api_path()` | `squared/android/tool_api.cppm` | The socket's path; "" before start, or when it failed |

```cpp
import sq.android;

extern "C" JNIEXPORT void squared_on_create( ANativeActivity *activity, void *state, size_t size )
{
    static_cast<void>( sq::android::start_tool_api( activity, { .app_name = "sqIDE" } ) );
    ANativeActivity_onCreate( activity, state, size );
    sq::android::watch_tool_api( activity );
}
```

The app links it (`app.libraries = { ..., "android" }` in `build.lua`) and
declares squared's two shims in its manifest:

```xml
<receiver android:name="dev.squared.ResultReceiver" android:exported="false" />
<provider android:name="dev.squared.FileProvider"
          android:authorities="PACKAGE.files"
          android:exported="false"
          android:grantUriPermissions="true" />
```

`PACKAGE` is the app's package (`dev.squared.sqide`). Without the receiver,
install and uninstall answer `unavailable`; without the provider, open takes
links only. The rest works either way.

The commands, the requests and the answers are sqterm's
`docs/install-api.md`; the protocol is the SDK's
([sdk-tools.md](../developer/sdk-tools.md)).
