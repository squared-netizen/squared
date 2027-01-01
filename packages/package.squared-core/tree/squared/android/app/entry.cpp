// squared's Android platform layer: how an app built with squared meets
// Android (docs/developer/platform-android.md). One copy, here, compiled into
// each app's own library by its build (sq/build/template.lua) with the app's
// flags, so a fix reaches every app at its next build. What is an app's own
// it says from outside:
//
//   build.lua            its name (SQUARED_APP_NAME: the log's tag), and
//                        `tool_api` (SQUARED_TOOL_API: it serves the API the
//                        sqterm-* commands ask Android through)
//   squared_main         its screens and its model (sq.stage)
//   squared_console      its commands on the debug build's Console, if it
//                        has any (sq.console)
//   sq::android::create_in  its activity run with its files elsewhere
//                        (sq.android: a game run in sqIDE's play window)
//
// A project with an entry.cpp in its own sq_android/ uses that one instead:
// the expert's way, and an older project's.
//
// What this file does:
//
//   * runs the android_native_app_glue event loop
//   * owns the sq::graphics::Context and its surface lifetime
//   * owns the file system and asset manager, and hands the application a
//     sq::app::Runtime referring to all three
//   * runs your app through sq::App, which lives as long as the process: an
//     activity Android makes again reattaches to it, and your model runs on
//   * translates NativeActivity lifecycle and input into sq::app::Event
//   * hides the system bars (immersive) unless the application says not to,
//     on Android's UI thread, which this file reaches without Java (below)
//   * measures what covers the window - a camera cut-out, the keyboard, the
//     bars when shown - and tells the application (sq::app::SafeArea), on
//     events only: a new window, a rotation, the bars hidden, the keyboard
//   * hands Android the application's screens to keep with the activity (its
//     saved instance state), and gives them back when Android brings it back
//   * sends the app to the background when it asks (back at its root screen)
//   * measures frame time and drives update() separately from render()
//   * shows the soft keyboard for a text field and turns key presses into
//     typed text (android_text.cpp: the Java side, through JNI)
//
// There is no longer an "is a renderer present" question. sq::graphics::Context
// always exists; which backend answers it is chosen at link time, and the null
// backend draws nothing rather than failing to link. A project with no GLES
// gets a black window and a log line, which is what the old __has_include
// guard was for.

#include "android_text.hpp"
#include "background.hpp"

#include <android/configuration.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/looper.h>
#include <android_native_app_glue.h>
#include <jni.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

import sq.android;
import sq.app;
import sq.assets;
import sq.files;
import sq.graphics;
import sq.stage;
import sq.version;
import std;

// Development builds only (`sqmake --debug`, SQUARED_DEV_LOG): every log line below is also sent
// to a UDP port on this device, a fatal signal sends a backtrace, and frames
// whose update() or render() allocate are reported. The value of
// SQUARED_DEV_LOG is the port. Nothing of this exists in a normal build.
#ifdef SQUARED_DEV_LOG
import sq.dev;
#endif

// The in-app Console (`sqmake --debug`, SQUARED_CONSOLE): drawn over the
// application's frame, and reachable from the terminal through its bridge
// (`sqmake console`; below), showing the log - with the dev log, every line of
// it on the main thread, the application's included; without, the lines below.
// Closed at start: three fingers or ` open it, and it opens itself for the
// last run's crash. Nothing of it exists in a release build.
#ifdef SQUARED_CONSOLE
import sq.console;
import sq.time;
#endif

#ifndef SQUARED_APP_NAME
#define SQUARED_APP_NAME "squared"
#endif

namespace
{

constexpr const char *kTag = SQUARED_APP_NAME;

#if defined( SQUARED_CONSOLE ) && defined( SQUARED_DEV_LOG )
/// The dev log's listener while the platform exists: every dev log line made
/// on this thread - these, the application's, the allocation reports - is
/// printed into the Console as well.
void console_listener( void *context, sq::dev::LogLevel level, std::string_view line ) noexcept
{
    static_cast<sq::console::Console *>( context )->print(
        line, level == sq::dev::LogLevel::Error     ? sq::console::Level::error
              : level == sq::dev::LogLevel::Warning ? sq::console::Level::warning
                                                    : sq::console::Level::info );
}
#elif defined( SQUARED_CONSOLE )
/// Without the dev log, the lines below go to the Console directly: the
/// platform's, while it exists. Lines logged before (the first one) or after
/// are not shown in it.
sq::console::Console *console_sink = nullptr;
#endif

#if defined( SQUARED_DEV_LOG ) || defined( SQUARED_CONSOLE )
/// Format a log line once, into the stack, and hand it to the dev log (whose
/// listener feeds the Console) or, without one, to the Console.
__attribute__( ( format( printf, 2, 3 ) ) ) void mirror( int priority, const char *format, ... )
{
    char line[512];
    va_list arguments;
    va_start( arguments, format );
    const int length = std::vsnprintf( line, sizeof( line ), format, arguments );
    va_end( arguments );
    if( length <= 0 ) {
        return;
    }
    const std::string_view text{ line, static_cast<std::size_t>( length ) < sizeof( line )
                                           ? static_cast<std::size_t>( length )
                                           : sizeof( line ) - 1 };
#ifdef SQUARED_DEV_LOG
    sq::dev::log_line( text, priority >= ANDROID_LOG_WARN ? sq::dev::LogLevel::Warning
                                                          : sq::dev::LogLevel::Info );
#else
    if( console_sink != nullptr ) {
        console_sink->print( text, priority >= ANDROID_LOG_WARN ? sq::console::Level::warning
                                                                : sq::console::Level::info );
    }
#endif
}
#define SQ_MIRROR( priority, ... ) mirror( priority, __VA_ARGS__ )
#else
#define SQ_MIRROR( ... ) ( ( void )0 )
#endif

#define SQ_LOGI( ... )                                                                             \
    ( __android_log_print( ANDROID_LOG_INFO, kTag, __VA_ARGS__ ),                                  \
      SQ_MIRROR( ANDROID_LOG_INFO, __VA_ARGS__ ) )
#define SQ_LOGW( ... )                                                                             \
    ( __android_log_print( ANDROID_LOG_WARN, kTag, __VA_ARGS__ ),                                  \
      SQ_MIRROR( ANDROID_LOG_WARN, __VA_ARGS__ ) )

#ifdef SQUARED_DEV_LOG
// Runs when the library loads, before any static initializer of ours, so a
// crash while the framework is starting up is still reported. Priority 101 is
// the earliest user-level slot.
__attribute__( ( constructor( 101 ) ) ) void open_dev_log()
{
    const auto status = sq::dev::open_log_sink( { .port = SQUARED_DEV_LOG } );
    if( status == sq::dev::LogSinkStatus::Opened ) {
        SQ_LOGI( "dev log: sending to 127.0.0.1:%d", static_cast<int>( SQUARED_DEV_LOG ) );
    } else {
        __android_log_print( ANDROID_LOG_WARN, kTag,
                             "dev log: socket refused; is INTERNET in the manifest?" );
    }
}
#endif

using Event = sq::app::Event;
using Key = sq::app::Key;
using Navigation = sq::app::Navigation;
using Clock = std::chrono::steady_clock;

/// Translate an Android keycode into squared's portable key.
///
/// Only the keys squared names. Everything else arrives as Key::unknown with
/// the Android code still in input_device_id, so an application that needs a
/// key squared does not name can still find it.
Key translate_key( std::int32_t code )
{
    switch( code ) {
        case AKEYCODE_DPAD_LEFT:
            return Key::left;
        case AKEYCODE_DPAD_RIGHT:
            return Key::right;
        case AKEYCODE_DPAD_UP:
            return Key::up;
        case AKEYCODE_DPAD_DOWN:
            return Key::down;
        case AKEYCODE_MOVE_HOME:
            return Key::home;
        case AKEYCODE_MOVE_END:
            return Key::end;
        case AKEYCODE_DEL:
            return Key::backspace;
        case AKEYCODE_FORWARD_DEL:
            return Key::delete_key;
        case AKEYCODE_ENTER:
        case AKEYCODE_NUMPAD_ENTER:
        case AKEYCODE_DPAD_CENTER:
            return Key::enter;
        case AKEYCODE_SPACE:
            return Key::space;
        case AKEYCODE_TAB:
            return Key::tab;
        case AKEYCODE_ESCAPE:
            return Key::escape;
        case AKEYCODE_PAGE_UP:
            return Key::page_up;
        case AKEYCODE_PAGE_DOWN:
            return Key::page_down;
        case AKEYCODE_INSERT:
            return Key::insert;
        case AKEYCODE_F1:
            return Key::f1;
        case AKEYCODE_F2:
            return Key::f2;
        case AKEYCODE_F3:
            return Key::f3;
        case AKEYCODE_F4:
            return Key::f4;
        case AKEYCODE_F5:
            return Key::f5;
        case AKEYCODE_F6:
            return Key::f6;
        case AKEYCODE_F7:
            return Key::f7;
        case AKEYCODE_F8:
            return Key::f8;
        case AKEYCODE_F9:
            return Key::f9;
        case AKEYCODE_F10:
            return Key::f10;
        case AKEYCODE_F11:
            return Key::f11;
        case AKEYCODE_F12:
            return Key::f12;
        default:
            return Key::unknown;
    }
}

/// Translate an Android keycode into a semantic navigation action.
///
/// A D-pad or a game controller drives focus movement without the application
/// having to know which key did it. This is what makes a squared GUI navigable
/// on a TV or with a gamepad attached.
Navigation translate_navigation( std::int32_t code )
{
    switch( code ) {
        case AKEYCODE_DPAD_LEFT:
            return Navigation::left;
        case AKEYCODE_DPAD_RIGHT:
            return Navigation::right;
        case AKEYCODE_DPAD_UP:
            return Navigation::up;
        case AKEYCODE_DPAD_DOWN:
            return Navigation::down;
        case AKEYCODE_TAB:
            return Navigation::next;
        case AKEYCODE_DPAD_CENTER:
        case AKEYCODE_ENTER:
            return Navigation::activate;
        case AKEYCODE_BACK:
        case AKEYCODE_ESCAPE:
            return Navigation::cancel;
        default:
            return Navigation::unknown;
    }
}

sq::app::KeyModifiers translate_modifiers( std::int32_t state )
{
    return { .shift = ( state & AMETA_SHIFT_ON ) != 0,
             .control = ( state & AMETA_CTRL_ON ) != 0,
             .alt = ( state & AMETA_ALT_ON ) != 0,
             .meta = ( state & AMETA_META_ON ) != 0 };
}

// ---------------------------------------------------------------------------
// Safe area: how far the status bar, the navigation bar and a camera cut-out
// reach into the window.
//
// Since Android 15 an application draws edge to edge, so those bars sit on top
// of the surface. NativeActivity offers no call for their size, so it is asked
// of the Java side: Activity -> Window -> decor view -> root window insets.
// Every step can fail (no window yet, a method missing on an old release), and
// every failure means "nothing is covering the window" - the application then
// behaves as it did before this existed.
// ---------------------------------------------------------------------------

/// Call an object-returning method that takes no arguments. Null on any failure.
jobject call_object( JNIEnv *env, jobject target, const char *name, const char *signature )
{
    if( target == nullptr ) {
        return nullptr;
    }
    jclass type = env->GetObjectClass( target );
    jmethodID method = type != nullptr ? env->GetMethodID( type, name, signature ) : nullptr;
    jobject result = method != nullptr ? env->CallObjectMethod( target, method ) : nullptr;
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
        return nullptr;
    }
    return result;
}

/// Call an int-returning method that takes no arguments. `fallback` on any failure.
jint call_int( JNIEnv *env, jobject target, const char *name, jint fallback )
{
    if( target == nullptr ) {
        return fallback;
    }
    jclass type = env->GetObjectClass( target );
    jmethodID method = type != nullptr ? env->GetMethodID( type, name, "()I" ) : nullptr;
    const jint result = method != nullptr ? env->CallIntMethod( target, method ) : fallback;
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
        return fallback;
    }
    return result;
}

/// Call a void method that takes one int. False on any failure.
bool call_void_int( JNIEnv *env, jobject target, const char *name, jint value )
{
    if( target == nullptr ) {
        return false;
    }
    jclass type = env->GetObjectClass( target );
    jmethodID method = type != nullptr ? env->GetMethodID( type, name, "(I)V" ) : nullptr;
    if( method != nullptr ) {
        env->CallVoidMethod( target, method, value );
    }
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
        return false;
    }
    return method != nullptr;
}

#ifdef SQUARED_CONSOLE
/// The boolean extra `name` of the intent that started the activity; false
/// when there is none or anything fails. An intent with the extra
/// squared.console_only set (`sqmake --debug console-start`) starts the
/// Console alone.
bool intent_flag( JNIEnv *env, jobject activity, const char *name )
{
    if( env == nullptr ) {
        return false;
    }
    jobject intent = call_object( env, activity, "getIntent", "()Landroid/content/Intent;" );
    if( intent == nullptr ) {
        return false;
    }
    jclass type = env->GetObjectClass( intent );
    jmethodID get = type != nullptr
                        ? env->GetMethodID( type, "getBooleanExtra", "(Ljava/lang/String;Z)Z" )
                        : nullptr;
    jstring key = env->NewStringUTF( name );
    const jboolean value = get != nullptr && key != nullptr
                               ? env->CallBooleanMethod( intent, get, key, JNI_FALSE )
                               : JNI_FALSE;
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
    }
    if( key != nullptr ) {
        env->DeleteLocalRef( key );
    }
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    env->DeleteLocalRef( intent );
    return value == JNI_TRUE;
}
#endif

std::int16_t to_pixels( jint value )
{
    return static_cast<std::int16_t>( std::clamp<jint>( value, 0, 4096 ) );
}

/// This process's name, such as "com.example.app" or "com.example.app:console":
/// the first string in /proc/self/cmdline, which Android sets to the process
/// name from the manifest. One open and one read, once, at start. Empty if
/// the file cannot be read.
void process_name( char *out, std::size_t size )
{
    out[0] = '\0';
    const int fd = open( "/proc/self/cmdline", O_RDONLY | O_CLOEXEC );
    if( fd < 0 ) {
        return;
    }
    const ssize_t got = read( fd, out, size - 1 );
    close( fd );
    out[got > 0 ? static_cast<std::size_t>( got ) : 0] = '\0';
}

/// The releases the safe-area query needs. View.getRootWindowInsets() arrived
/// in API 23 and WindowInsets.getDisplayCutout() in API 28. Below 23 the bars
/// sit outside the window, so there is nothing to measure; asking anyway made
/// the method lookup fail, and Java build and throw an error, on every query.
constexpr int kInsetsApi = 23;
constexpr int kCutoutApi = 28;

/// The screen's density in dpi. A configuration without a number (default,
/// any, none) counts as 160.
int screen_dpi( AConfiguration *config )
{
    const std::int32_t dpi = config != nullptr ? AConfiguration_getDensity( config ) : 0;
    return dpi <= 0 || dpi >= ACONFIGURATION_DENSITY_ANY ? ACONFIGURATION_DENSITY_MEDIUM
                                                         : static_cast<int>( dpi );
}

#ifdef SQUARED_CONSOLE

/// The Console's character cell: 8 pixels for each 160 dpi, rounded, so the
/// 8-pixel font is only ever scaled by whole steps.
int console_cell( int dpi )
{
    return 8 * std::max( 1, ( dpi + 80 ) / 160 );
}
#endif

/// Whether the soft keyboard is on screen: WindowInsets.isVisible(ime()),
/// API 30 and later; std::nullopt below, or when it cannot be asked. Every
/// local reference made is deleted.
std::optional<bool> ime_visible( JNIEnv *env, jobject activity, int api_level )
{
    constexpr int kImeVisibilityApi = 30;
    if( env == nullptr || activity == nullptr || api_level < kImeVisibilityApi ) {
        return std::nullopt;
    }
    jobject window = call_object( env, activity, "getWindow", "()Landroid/view/Window;" );
    jobject decor = call_object( env, window, "getDecorView", "()Landroid/view/View;" );
    jobject insets =
        call_object( env, decor, "getRootWindowInsets", "()Landroid/view/WindowInsets;" );
    std::optional<bool> visible;
    jclass types = env->FindClass( "android/view/WindowInsets$Type" );
    jmethodID ime = types != nullptr ? env->GetStaticMethodID( types, "ime", "()I" ) : nullptr;
    if( insets != nullptr && ime != nullptr ) {
        const jint which = env->CallStaticIntMethod( types, ime );
        jclass insets_class = env->GetObjectClass( insets );
        jmethodID is_visible = env->GetMethodID( insets_class, "isVisible", "(I)Z" );
        if( is_visible != nullptr && env->ExceptionCheck() == JNI_FALSE ) {
            visible = env->CallBooleanMethod( insets, is_visible, which ) == JNI_TRUE;
        }
        env->DeleteLocalRef( insets_class );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
        visible.reset();
    }
    if( types != nullptr ) {
        env->DeleteLocalRef( types );
    }
    if( insets != nullptr ) {
        env->DeleteLocalRef( insets );
    }
    if( decor != nullptr ) {
        env->DeleteLocalRef( decor );
    }
    if( window != nullptr ) {
        env->DeleteLocalRef( window );
    }
    return visible;
}

/// Read the insets of the activity's window, in pixels, from API 23. Zero when
/// unavailable; below kInsetsApi, measure_visible_frame() answers instead.
///
/// The system-window insets already include a cut-out on current releases; the
/// cut-out's own safe insets are folded in with max() for the releases where
/// they do not. No allocation on our side. Each call makes a handful of JNI
/// calls and deletes every local reference it creates, so it is cheap enough
/// to repeat twice a second.
sq::app::SafeArea measure_safe_area( JNIEnv *env, jobject activity, int api_level )
{
    sq::app::SafeArea area;
    if( env == nullptr || activity == nullptr || api_level < kInsetsApi ) {
        return area;
    }

    jobject window = call_object( env, activity, "getWindow", "()Landroid/view/Window;" );
    jobject decor = call_object( env, window, "getDecorView", "()Landroid/view/View;" );
    jobject insets =
        call_object( env, decor, "getRootWindowInsets", "()Landroid/view/WindowInsets;" );
    if( insets != nullptr ) {
        jint left = call_int( env, insets, "getSystemWindowInsetLeft", 0 );
        jint top = call_int( env, insets, "getSystemWindowInsetTop", 0 );
        jint right = call_int( env, insets, "getSystemWindowInsetRight", 0 );
        jint bottom = call_int( env, insets, "getSystemWindowInsetBottom", 0 );

        jobject cutout = api_level >= kCutoutApi ? call_object( env, insets, "getDisplayCutout",
                                                                "()Landroid/view/DisplayCutout;" )
                                                 : nullptr;
        if( cutout != nullptr ) {
            left = std::max( left, call_int( env, cutout, "getSafeInsetLeft", 0 ) );
            top = std::max( top, call_int( env, cutout, "getSafeInsetTop", 0 ) );
            right = std::max( right, call_int( env, cutout, "getSafeInsetRight", 0 ) );
            bottom = std::max( bottom, call_int( env, cutout, "getSafeInsetBottom", 0 ) );
            env->DeleteLocalRef( cutout );
        }
        area = { to_pixels( left ), to_pixels( top ), to_pixels( right ), to_pixels( bottom ) };
        env->DeleteLocalRef( insets );
    }
    if( decor != nullptr ) {
        env->DeleteLocalRef( decor );
    }
    if( window != nullptr ) {
        env->DeleteLocalRef( window );
    }
    return area;
}

/// Below API 23: what the window shows, from View.getWindowVisibleDisplayFrame
/// (API 1), as insets against the decor view's size. Some older devices lay the
/// window out under translucent bars (the Android 5.1 tablet does: its status
/// and navigation bars draw over the app); there this is where the bars are,
/// and on the rest it is zero. It shrinks with the keyboard, as the newer
/// insets do.
///
/// The class, method and field ids and one Rect are looked up and made once,
/// on the first call, and kept: after that each measurement is five JNI calls
/// and allocates nothing on either side.
sq::app::SafeArea measure_visible_frame( JNIEnv *env, jobject activity )
{
    struct Ids
    {
            bool tried{ false };
            jobject rect{ nullptr }; // a global reference
            jmethodID visible{ nullptr };
            jmethodID width{ nullptr };
            jmethodID height{ nullptr };
            jfieldID left{ nullptr };
            jfieldID top{ nullptr };
            jfieldID right{ nullptr };
            jfieldID bottom{ nullptr };
    };
    static Ids ids;
    sq::app::SafeArea area;
    if( env == nullptr || activity == nullptr ) {
        return area;
    }
    if( !ids.tried ) {
        ids.tried = true;
        jclass rect_class = env->FindClass( "android/graphics/Rect" );
        jclass view_class = env->FindClass( "android/view/View" );
        if( rect_class != nullptr && view_class != nullptr ) {
            jmethodID make = env->GetMethodID( rect_class, "<init>", "()V" );
            jobject rect = make != nullptr ? env->NewObject( rect_class, make ) : nullptr;
            if( rect != nullptr ) {
                ids.rect = env->NewGlobalRef( rect );
                env->DeleteLocalRef( rect );
            }
            ids.left = env->GetFieldID( rect_class, "left", "I" );
            ids.top = env->GetFieldID( rect_class, "top", "I" );
            ids.right = env->GetFieldID( rect_class, "right", "I" );
            ids.bottom = env->GetFieldID( rect_class, "bottom", "I" );
            ids.visible = env->GetMethodID( view_class, "getWindowVisibleDisplayFrame",
                                            "(Landroid/graphics/Rect;)V" );
            ids.width = env->GetMethodID( view_class, "getWidth", "()I" );
            ids.height = env->GetMethodID( view_class, "getHeight", "()I" );
        }
        if( rect_class != nullptr ) {
            env->DeleteLocalRef( rect_class );
        }
        if( view_class != nullptr ) {
            env->DeleteLocalRef( view_class );
        }
        if( env->ExceptionCheck() != JNI_FALSE ) {
            env->ExceptionClear();
        }
    }
    if( ids.rect == nullptr || ids.visible == nullptr || ids.width == nullptr ||
        ids.height == nullptr || ids.left == nullptr || ids.top == nullptr ||
        ids.right == nullptr || ids.bottom == nullptr ) {
        return area;
    }

    jobject window = call_object( env, activity, "getWindow", "()Landroid/view/Window;" );
    jobject decor = call_object( env, window, "getDecorView", "()Landroid/view/View;" );
    if( decor != nullptr ) {
        env->CallVoidMethod( decor, ids.visible, ids.rect );
        const jint width = env->CallIntMethod( decor, ids.width );
        const jint height = env->CallIntMethod( decor, ids.height );
        if( env->ExceptionCheck() != JNI_FALSE ) {
            env->ExceptionClear();
        } else if( width > 0 && height > 0 ) {
            const jint left = env->GetIntField( ids.rect, ids.left );
            const jint top = env->GetIntField( ids.rect, ids.top );
            const jint right = env->GetIntField( ids.rect, ids.right );
            const jint bottom = env->GetIntField( ids.rect, ids.bottom );
            area = { to_pixels( left ), to_pixels( top ), to_pixels( width - right ),
                     to_pixels( height - bottom ) };
        }
        env->DeleteLocalRef( decor );
    }
    if( window != nullptr ) {
        env->DeleteLocalRef( window );
    }
    return area;
}

/// Tell an application about the safe area, if it has a use for it.
///
/// An application written before SafeArea existed has no such method; the
/// requires-expression lets it keep compiling rather than forcing an edit.
template<class Application>
void notify_safe_area( Application &application, const sq::app::SafeArea &area )
{
    if constexpr( requires { application.safe_area_changed( area ); } ) {
        application.safe_area_changed( area );
    }
}

/// Tell an application the screen's density (its size classes are measured
/// with it), if it has a use for it: as notify_safe_area, an application
/// written before it keeps compiling.
template<class Application>
void notify_density( Application &application, int dots_per_inch )
{
    if constexpr( requires { application.density_changed( dots_per_inch ); } ) {
        application.density_changed( dots_per_inch );
    }
}

/// Where the activity runs, when create_in said (below); else all empty.
struct Place
{
        bool given{ false };
        std::array<char, 512> files{};
        std::array<char, 512> assets{};
        std::uint16_t console_port{ 0 };
        std::array<char, 65> console_secret{};
};
Place place;

/// The app's own private files: Android's, or the place's.
const char *private_root( const ANativeActivity *activity )
{
    if( place.given && place.files[0] != '\0' ) {
        return place.files.data();
    }
    return activity->internalDataPath;
}

/// Storage roots from the activity.
///
/// Android's "internal storage" - internalDataPath - is squared's Local:
/// private, writable, no permission needed, removed on uninstall. squared's
/// Internal is the read-only asset bundle inside the APK, which the file
/// system reaches through the asset manager instead.
///
/// externalDataPath is null when external storage is not mounted. An empty
/// root makes every External path fail cleanly rather than resolve somewhere
/// unintended.
sq::files::AndroidStorageRoots storage_roots( const android_app *native )
{
    const ANativeActivity *activity = native->activity;
    return sq::files::AndroidStorageRoots{
        .local_root = private_root( activity ) != nullptr ? private_root( activity ) : "",
        .external_root = activity->externalDataPath != nullptr ? activity->externalDataPath : "",
        .assets_root = place.assets.data()
    };
}

// ---------------------------------------------------------------------------
// The UI thread: Android's main thread. A window's views belong to it, so the
// calls that hide the system bars must run there, while everything else in
// this file runs on the glue's thread. The manifest names squared_on_create
// (android.app.func_name) as the activity's entry: it runs on the UI thread,
// adds a pipe to that thread's looper, then starts the glue as its own entry
// would have. The glue's thread writes a byte into the pipe, a job; the UI
// thread runs it. No Java: a few JNI calls, on the thread they belong to.
// After the start, nothing is allocated: a job is one byte in a pipe.
// ---------------------------------------------------------------------------

enum class UiJob : std::uint8_t {
    hide_bars = 1,
    show_bars = 2,
    to_back = 3,
    /// What the App asked of the background service (sq_android::Background::apply).
    background = 4,
    /// The drawer tags the App keeps clear of the system gestures (gesture_exclusion).
    gesture_exclusion = 5,
    /// The keyboard up: the window turns as the phone is held (app.turn_to_type).
    turn_to_type = 6,
    /// The keyboard down: held again as the app asked.
    turn_back = 7,
};

/// One activity's way to its UI thread.
struct UiThread
{
        std::atomic<ANativeActivity *> activity{ nullptr };
        int read_fd{ -1 };
        int write_fd{ -1 };
        /// The orientation the app holds the window in, kept while it is typed in
        /// (ActivityInfo's; UI thread only). `unset`: not typed in.
        static constexpr jint unset = -1000;
        jint held{ unset };
};

/// Two: Android may make the next activity before the last one is destroyed.
std::array<UiThread, 2> ui_threads;

/// The rectangles the App keeps clear of the system gestures (a drawer's tag
/// on an edge, which the back gesture would take a pull on): written on the
/// App's thread, read on the UI thread when it is told (UiJob::gesture_exclusion).
struct GestureExclusion
{
        std::mutex lock;
        std::array<sq::app::PixelRect, 4> rects{};
        std::size_t count{ 0 };
};
GestureExclusion gesture_exclusion;

/// View.setSystemGestureExclusionRects (API 29) on the decor view: those
/// rectangles are the App's, not the back gesture's. On the UI thread.
void set_gesture_exclusion( JNIEnv *env, jobject activity, int api_level )
{
    constexpr int kExclusionApi = 29;
    if( env == nullptr || activity == nullptr || api_level < kExclusionApi ) {
        return;
    }
    std::array<sq::app::PixelRect, 4> rects{};
    std::size_t count = 0;
    {
        const std::lock_guard<std::mutex> held( gesture_exclusion.lock );
        rects = gesture_exclusion.rects;
        count = gesture_exclusion.count;
    }
    jobject window = call_object( env, activity, "getWindow", "()Landroid/view/Window;" );
    jobject decor = call_object( env, window, "getDecorView", "()Landroid/view/View;" );
    jclass list_type = env->FindClass( "java/util/ArrayList" );
    jclass rect_type = env->FindClass( "android/graphics/Rect" );
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
    }
    if( decor != nullptr && list_type != nullptr && rect_type != nullptr ) {
        jmethodID make_list = env->GetMethodID( list_type, "<init>", "()V" );
        jmethodID add = env->GetMethodID( list_type, "add", "(Ljava/lang/Object;)Z" );
        jmethodID make_rect = env->GetMethodID( rect_type, "<init>", "(IIII)V" );
        jclass view_type = env->GetObjectClass( decor );
        jmethodID set = view_type != nullptr
                            ? env->GetMethodID( view_type, "setSystemGestureExclusionRects",
                                                "(Ljava/util/List;)V" )
                            : nullptr;
        jobject list = make_list != nullptr ? env->NewObject( list_type, make_list ) : nullptr;
        for( std::size_t i = 0;
             list != nullptr && add != nullptr && make_rect != nullptr && i < count; ++i ) {
            const sq::app::PixelRect &r = rects[i];
            jobject rect = env->NewObject( rect_type, make_rect, jint{ r.left }, jint{ r.top },
                                           jint{ r.left } + r.width, jint{ r.top } + r.height );
            if( rect != nullptr ) {
                static_cast<void>( env->CallBooleanMethod( list, add, rect ) );
                env->DeleteLocalRef( rect );
            }
        }
        if( set != nullptr && list != nullptr ) {
            env->CallVoidMethod( decor, set, list );
        }
        if( env->ExceptionCheck() != JNI_FALSE ) {
            env->ExceptionClear();
        }
        if( list != nullptr ) {
            env->DeleteLocalRef( list );
        }
        if( view_type != nullptr ) {
            env->DeleteLocalRef( view_type );
        }
    }
    if( rect_type != nullptr ) {
        env->DeleteLocalRef( rect_type );
    }
    if( list_type != nullptr ) {
        env->DeleteLocalRef( list_type );
    }
    if( decor != nullptr ) {
        env->DeleteLocalRef( decor );
    }
    if( window != nullptr ) {
        env->DeleteLocalRef( window );
    }
}

/// The glue's onDestroy, which squared_on_destroy calls first.
void ( *glue_on_destroy )( ANativeActivity * ) = nullptr;

/// The flags that hid the bars before API 30 (View.SYSTEM_UI_FLAG_*): hide
/// both, lay out as if they were hidden, and let a swipe show them a moment.
constexpr jint kLayoutStable = 0x100, kLayoutHideNavigation = 0x200, kLayoutFullscreen = 0x400;
constexpr jint kHideNavigation = 0x2, kFullscreen = 0x4, kImmersiveSticky = 0x1000;
constexpr jint kImmersiveFlags = kLayoutStable | kLayoutHideNavigation | kLayoutFullscreen |
                                 kHideNavigation | kFullscreen | kImmersiveSticky;
/// WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE (API 30).
constexpr jint kTransientBarsBySwipe = 2;
constexpr int kInsetsControllerApi = 30;
constexpr int kImmersiveApi = 19;

/// Hide or show the status and navigation bars. UI thread only.
void set_bars( JNIEnv *env, jobject activity, int api_level, bool hide )
{
    jobject window = call_object( env, activity, "getWindow", "()Landroid/view/Window;" );
    if( window == nullptr ) {
        return;
    }
    if( api_level >= kInsetsControllerApi ) {
        jobject controller = call_object( env, window, "getInsetsController",
                                          "()Landroid/view/WindowInsetsController;" );
        jclass types = env->FindClass( "android/view/WindowInsets$Type" );
        jmethodID bars =
            types != nullptr ? env->GetStaticMethodID( types, "systemBars", "()I" ) : nullptr;
        const jint which = bars != nullptr ? env->CallStaticIntMethod( types, bars ) : 0;
        if( env->ExceptionCheck() != JNI_FALSE ) {
            env->ExceptionClear();
        }
        if( controller != nullptr && which != 0 ) {
            call_void_int( env, controller, "setSystemBarsBehavior", kTransientBarsBySwipe );
            call_void_int( env, controller, hide ? "hide" : "show", which );
        }
        if( types != nullptr ) {
            env->DeleteLocalRef( types );
        }
        if( controller != nullptr ) {
            env->DeleteLocalRef( controller );
        }
    } else if( api_level >= kImmersiveApi ) {
        jobject decor = call_object( env, window, "getDecorView", "()Landroid/view/View;" );
        call_void_int( env, decor, "setSystemUiVisibility", hide ? kImmersiveFlags : 0 );
        if( decor != nullptr ) {
            env->DeleteLocalRef( decor );
        }
    }
    env->DeleteLocalRef( window );
}

/// Activity.moveTaskToBack(true): to the background, as Home does. Any thread.
void move_task_to_back( JNIEnv *env, jobject activity )
{
    if( env == nullptr || activity == nullptr ) {
        return;
    }
    jclass type = env->GetObjectClass( activity );
    jmethodID move = type != nullptr ? env->GetMethodID( type, "moveTaskToBack", "(Z)Z" ) : nullptr;
    if( move != nullptr ) {
        static_cast<void>( env->CallBooleanMethod( activity, move, JNI_TRUE ) );
    }
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
    }
}

/// A window held one way (the manifest's screenOrientation, or what the app's
/// host asked for) turned as the phone is held while it is typed in, and held
/// again after. FULL_USER: a rotation lock is respected. UI thread only.
void turn_to_type( UiThread &thread, JNIEnv *env, jobject activity, bool typing )
{
    constexpr jint full_user = 13; // ActivityInfo.SCREEN_ORIENTATION_FULL_USER
    if( env == nullptr || activity == nullptr || typing == ( thread.held != UiThread::unset ) ) {
        return;
    }
    jclass type = env->GetObjectClass( activity );
    jmethodID get =
        type != nullptr ? env->GetMethodID( type, "getRequestedOrientation", "()I" ) : nullptr;
    if( get != nullptr ) {
        const jint held = typing ? env->CallIntMethod( activity, get ) : UiThread::unset;
        call_void_int( env, activity, "setRequestedOrientation", typing ? full_user : thread.held );
        thread.held = held;
    }
    if( type != nullptr ) {
        env->DeleteLocalRef( type );
    }
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
    }
}

/// The looper's callback, on the UI thread: run each job waiting in the pipe.
int on_ui_jobs( int fd, int events, void *data )
{
    auto &thread = *static_cast<UiThread *>( data );
    ANativeActivity *activity = thread.activity.load( std::memory_order_acquire );
    std::array<UiJob, 8> jobs{};
    ssize_t got = 0;
    while( ( got = read( fd, jobs.data(), sizeof( jobs ) ) ) > 0 ) {
        for( ssize_t i = 0; i < got && activity != nullptr; ++i ) {
            switch( jobs[static_cast<std::size_t>( i )] ) {
                case UiJob::hide_bars:
                case UiJob::show_bars:
                    set_bars( activity->env, activity->clazz, activity->sdkVersion,
                              jobs[static_cast<std::size_t>( i )] == UiJob::hide_bars );
                    break;
                case UiJob::to_back:
                    move_task_to_back( activity->env, activity->clazz );
                    break;
                case UiJob::background:
                    sq_android::background().apply( activity->env );
                    break;
                case UiJob::gesture_exclusion:
                    set_gesture_exclusion( activity->env, activity->clazz, activity->sdkVersion );
                    break;
                case UiJob::turn_to_type:
                case UiJob::turn_back:
                    turn_to_type( thread, activity->env, activity->clazz,
                                  jobs[static_cast<std::size_t>( i )] == UiJob::turn_to_type );
                    break;
            }
        }
    }
    return ( events & ( ALOOPER_EVENT_HANGUP | ALOOPER_EVENT_ERROR ) ) != 0 ? 0 : 1;
}

/// Hand `job` to `activity`'s UI thread. False when it has none (the manifest
/// does not name squared_on_create), or the pipe is full.
bool post_ui_job( const ANativeActivity *activity, UiJob job )
{
    for( UiThread &thread : ui_threads ) {
        if( thread.activity.load( std::memory_order_acquire ) == activity &&
            thread.write_fd >= 0 ) {
            return write( thread.write_fd, &job, 1 ) == 1;
        }
    }
    return false;
}

/// The App's way to the system gestures: the rectangles kept for the UI
/// thread, which is told to hand them to the decor view.
struct SystemGestures final : sq::app::SystemGestureService
{
        const ANativeActivity *activity{ nullptr };
        void exclude_gestures( std::span<const sq::app::PixelRect> rects ) noexcept override
        {
            {
                const std::lock_guard<std::mutex> held( gesture_exclusion.lock );
                gesture_exclusion.count = std::min( rects.size(), gesture_exclusion.rects.size() );
                std::copy_n( rects.begin(), gesture_exclusion.count,
                             gesture_exclusion.rects.begin() );
            }
            static_cast<void>( post_ui_job( activity, UiJob::gesture_exclusion ) );
        }
};

/// sq_android::Background's way to the UI thread: the activity's pipe.
bool post_background( void *activity ) noexcept
{
    return post_ui_job( static_cast<const ANativeActivity *>( activity ), UiJob::background );
}

// ---------------------------------------------------------------------------
// Text a keyboard sends whole, on the UI thread. A keyboard that commits more
// than one character at once (a paste: CleverKeys' clipboard and paste keys,
// a clipboard strip) reaches a NativeActivity as one KeyEvent,
// ACTION_MULTIPLE with KEYCODE_UNKNOWN, whose characters the NDK cannot read;
// and a Paste key (KEYCODE_PASTE) has no character at all. on_key leaves both
// unhandled, so Android takes them on to the activity's dispatchKeyEvent.
// The activity is dev.squared.SquaredActivity (squared's shim dex), which
// declares that method native: this, which keeps those two for the glue's
// thread, wakes it, and hands every other event to NativeActivity's own.
// ---------------------------------------------------------------------------

/// What the UI thread took from the keyboard, until the glue's thread types it.
struct KeyboardText
{
        std::mutex lock;
        std::string text;    ///< Text sent whole, in the order it came.
        bool paste{ false }; ///< The Paste key: the clipboard.
};
KeyboardText keyboard_text;

/// NativeActivity and its dispatchKeyEvent: SquaredActivity's parent's, for
/// every event this does not take.
jclass native_activity_class = nullptr;
jmethodID native_dispatch_key_event = nullptr;

/// KeyEvent's constants.
constexpr jint kKeyActionDown = 0, kKeyActionMultiple = 2, kKeycodeUnknown = 0, kKeycodePaste = 279;

/// The glue's thread of the activity `self`, woken from its poll.
void wake_glue( JNIEnv *env, jobject self )
{
    for( UiThread &thread : ui_threads ) {
        ANativeActivity *activity = thread.activity.load( std::memory_order_acquire );
        if( activity == nullptr || env->IsSameObject( activity->clazz, self ) == JNI_FALSE ) {
            continue;
        }
        auto *glue = static_cast<android_app *>( activity->instance );
        if( glue != nullptr && glue->looper != nullptr ) {
            ALooper_wake( glue->looper );
        }
    }
}

/// SquaredActivity.dispatchKeyEvent(KeyEvent), on the UI thread.
jboolean JNICALL dispatch_key_event( JNIEnv *env, jobject self, jobject event )
{
    jclass type = env->GetObjectClass( event );
    const jint action = env->CallIntMethod( event, env->GetMethodID( type, "getAction", "()I" ) );
    const jint code = env->CallIntMethod( event, env->GetMethodID( type, "getKeyCode", "()I" ) );
    bool taken = false;
    if( action == kKeyActionMultiple && code == kKeycodeUnknown ) {
        auto chars = static_cast<jstring>( env->CallObjectMethod(
            event, env->GetMethodID( type, "getCharacters", "()Ljava/lang/String;" ) ) );
        if( chars != nullptr ) {
            const auto units = static_cast<std::size_t>( env->GetStringLength( chars ) );
            if( const jchar *utf16 = env->GetStringChars( chars, nullptr ); utf16 != nullptr ) {
                std::string utf8( units * 3, '\0' );
                utf8.resize( sq_android::utf16_to_utf8(
                    { reinterpret_cast<const char16_t *>( utf16 ), units }, utf8 ) );
                env->ReleaseStringChars( chars, utf16 );
                const std::lock_guard hold( keyboard_text.lock );
                keyboard_text.text += utf8;
                taken = true;
            }
            env->DeleteLocalRef( chars );
        }
    } else if( code == kKeycodePaste ) {
        if( action == kKeyActionDown ) {
            const std::lock_guard hold( keyboard_text.lock );
            keyboard_text.paste = true;
        }
        taken = true;
    }
    env->DeleteLocalRef( type );
    if( env->ExceptionCheck() != JNI_FALSE ) {
        env->ExceptionClear();
    }
    if( taken ) {
        wake_glue( env, self );
        return JNI_TRUE;
    }
    if( native_activity_class == nullptr || native_dispatch_key_event == nullptr ) {
        return JNI_FALSE;
    }
    return env->CallNonvirtualBooleanMethod( self, native_activity_class, native_dispatch_key_event,
                                             event );
}

/// Binds SquaredActivity.dispatchKeyEvent, on the activity's own class. A
/// manifest that names android.app.NativeActivity has nothing to bind, and
/// then nothing is: a paste does nothing, as before.
void attach_keyboard( ANativeActivity *activity )
{
    JNIEnv *env = activity->env;
    if( native_activity_class == nullptr ) {
        if( jclass base = env->FindClass( "android/app/NativeActivity" ); base != nullptr ) {
            native_dispatch_key_event =
                env->GetMethodID( base, "dispatchKeyEvent", "(Landroid/view/KeyEvent;)Z" );
            native_activity_class = static_cast<jclass>( env->NewGlobalRef( base ) );
            env->DeleteLocalRef( base );
        }
        if( env->ExceptionCheck() != JNI_FALSE ) {
            env->ExceptionClear();
        }
    }
    jclass type = env->GetObjectClass( activity->clazz );
    const JNINativeMethod method{ "dispatchKeyEvent", "(Landroid/view/KeyEvent;)Z",
                                  reinterpret_cast<void *>( &dispatch_key_event ) };
    if( env->RegisterNatives( type, &method, 1 ) != JNI_OK ) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef( type );
}

/// sq_android::Background's lines, on the glue thread: the Console's mirror
/// (Android's log has them already).
void background_log( const char *line ) noexcept
{
    static_cast<void>( line );
    SQ_MIRROR( ANDROID_LOG_INFO, "%s", line );
}

/// After the glue's own: its thread has ended, so nothing writes any more.
void squared_on_destroy( ANativeActivity *activity )
{
    if( glue_on_destroy != nullptr ) {
        glue_on_destroy( activity );
    }
    for( UiThread &thread : ui_threads ) {
        if( thread.activity.load( std::memory_order_acquire ) != activity ) {
            continue;
        }
        // Jobs the glue thread posted as it ended (a quit stops the
        // background service) run now, before the pipe closes.
        static_cast<void>( on_ui_jobs( thread.read_fd, ALOOPER_EVENT_INPUT, &thread ) );
        ALooper_removeFd( ALooper_forThread(), thread.read_fd );
        close( thread.read_fd );
        close( thread.write_fd );
        thread.read_fd = -1;
        thread.write_fd = -1;
        thread.activity.store( nullptr, std::memory_order_release );
    }
}

/// The App: one for the whole process, made the first time it is asked for.
///
/// Not a member of Platform, which lives as long as one activity. Android can
/// destroy an activity and make another in the same process, and then the App,
/// its model's thread and its screens carry on; only the window's half (the
/// skin's textures, the widgets) is made again. A quit stops the model, so the
/// next launch, even in this process, starts afresh.
sq::App &process_app()
{
    static sq::App app;
    return app;
}

/// What the App says went wrong: the system log, and the Console when it is
/// built in, opened so the line is seen.
void report_line( void *context, std::string_view line ) noexcept;

/// Everything the platform layer owns for the lifetime of one activity.
///
/// Held in one struct rather than as globals so that the glue's userData
/// pointer is the only piece of shared state, and so ownership is obvious when
/// you come to change this file.
///
/// Member order is construction order, and it matters here: the asset manager
/// holds a reference to the file system, and the runtime holds references to
/// all three services, so each must be declared after what it refers to. The
/// application comes last, so everything it is handed already exists.
struct Platform
{
        explicit Platform( android_app *native )
            : files( *native->activity->assetManager, storage_roots( native ) )
            , assets( files )
            , runtime{ graphics, files, assets }
            , vm( native->activity->vm )
            , activity( native->activity->clazz )
            , native_activity( native->activity )
            , api_level( native->config != nullptr ? AConfiguration_getSdkVersion( native->config )
                                                   : 0 )
            , config( native->config )
        {
            // What Android kept for this activity. The glue frees it at the first
            // resume, before there is a window to start the App in: taken now,
            // and freed once the App has read it.
            main_looper = native->looper;
            saved_state.reset( native->savedState );
            saved_state_size = native->savedState != nullptr ? native->savedStateSize : 0;
            native->savedState = nullptr;
            native->savedStateSize = 0;
            if( !text.create( jni(), native->activity ) ) {
                SQ_LOGW( "text: the keyboard, key characters or the clipboard is not reachable" );
            }
#ifdef SQUARED_CONSOLE
            dpi = screen_dpi( native->config );
            console_cell_pixels = console_cell( dpi );
#ifdef SQUARED_DEV_LOG
            sq::dev::set_log_listener( console_listener, &console );
#else
            console_sink = &console;
#endif
            console.print(
                "console: the log, as it is written. Three fingers or ` open and close it;" );
            console.print( "tap it to type, drag it to scroll; paste: the clipboard" );
            // Closed at start: it opens itself only for a crash report from the
            // last run, or `sqmake --debug console-start`. Three fingers or ` open it.
            bool open_at_start = false;
            // Crash reports: the last run's is shown now; this run's is kept for
            // the next, in the app's private files.
            if( const char *private_files = private_root( native->activity );
                private_files != nullptr ) {
                std::snprintf( crash_path.data(), crash_path.size(), "%s/crash.txt",
                               private_files );
                std::snprintf( crash_previous_path.data(), crash_previous_path.size(),
                               "%s/crash-previous.txt", private_files );
                open_at_start = sq::console::show_crash_file( console, crash_path.data(),
                                                              crash_previous_path.data() );
                if( !sq::console::install_crash_file( crash_path.data(), &console ) ) {
                    SQ_LOGW( "console: crash reports will not be kept" );
                }
                // The end of every run is kept for the next, not only a crash's:
                // saved when the app stops (leaves the screen) and when it ends.
                // The app's data directory, where `ls` and `pull` start: files/'s parent.
                std::snprintf( data_path.data(), data_path.size(), "%s", private_files );
                if( char *slash = std::strrchr( data_path.data(), '/' ); slash != nullptr ) {
                    *slash = '\0';
                }
                std::snprintf( push_path.data(), push_path.size(), "%s", private_files );
                std::snprintf( log_path.data(), log_path.size(), "%s/log.txt", private_files );
                std::snprintf( log_previous_path.data(), log_previous_path.size(),
                               "%s/log-previous.txt", private_files );
                if( sq::console::keep_previous_log( log_path.data(), log_previous_path.data() ) ) {
                    console.print( "console: `log previous` shows how the last run ended" );
                }
            }
            add_console_commands();
            // `sqmake --debug console-start`: the Console runs, the App waits for `app start`,
            // so an App that crashes at start can still be reached.
            if( intent_flag( jni(), activity, "squared.console_only" ) ) {
                app_stopped = true;
                open_at_start = true;
                SQ_LOGI( "console only: your App is not started; app start starts it" );
            }
            // The app's own commands, when it has any.
            if( &squared_console != nullptr ) {
                squared_console( console );
            }
            if( open_at_start ) {
                console.show();
            }
#ifdef SQUARED_BRIDGE_PORT
            looper = native->looper;
            open_bridge();
#endif
#endif
        }

        Platform( const Platform & ) = delete;
        Platform &operator=( const Platform & ) = delete;
#ifdef SQUARED_CONSOLE
        ~Platform()
        {
#ifdef SQUARED_BRIDGE_PORT
            console.set_mirror( nullptr, nullptr );
            bridge.close();
#endif
            save_console_log();
            sq::console::remove_crash_file();
#ifdef SQUARED_DEV_LOG
            sq::dev::set_log_listener( nullptr, nullptr );
#else
            console_sink = nullptr;
#endif
        }
#endif

        sq::graphics::Context graphics;
        sq::files::AndroidAssetFileSystem files;
        sq::assets::AssetManager assets;
        sq::app::Runtime runtime;
        /// The process's App (process_app()), which outlives this Platform.
        sq::App &app = process_app();

        /// The keyboard, key characters and the clipboard, through JNI; and the
        /// text-input service the application's text fields use.
        sq_android::AndroidText text;
        sq_android::TextInput text_input{ text };
        sq_android::Clipboard clipboard{ text };
        /// The drawer tags kept clear of the system gestures (API 29 and later).
        SystemGestures gestures;

#ifdef SQUARED_CONSOLE
        /// The Console and what draws it, inside this object's one allocation
        /// (about 88 KB at the defaults). After graphics, so the renderer's GL
        /// objects are deleted before the context is.
        sq::console::Console console;
        sq::console::Renderer console_renderer;
        int dpi{ 160 };
        int console_cell_pixels{ 8 };
        /// Where a crash writes its report, and where the last one is kept once shown.
        std::array<char, 512> crash_path{};
        std::array<char, 512> crash_previous_path{};
        /// Where the end of this run's log is saved, and where the last run's is kept.
        std::array<char, 512> log_path{};
        std::array<char, 512> log_previous_path{};
        /// Where `ls` and `pull` start (the app's data directory), and where a push lands (files/).
        std::array<char, 512> data_path{};
        std::array<char, 512> push_path{};
        /// `telegraph` and `dispatcher`, of the app (about 15 KB, its table of
        /// names); `record` writes where a push lands.
        sq::console::TelegraphTools telegraph_tools{ app.dispatcher(), push_path.data() };
#ifdef SQUARED_BRIDGE_PORT
        /// The Console from a terminal: `sqmake console` (about 17 KB, no allocation).
        sq::console::Bridge bridge;
        ALooper *looper{ nullptr };
#endif
        /// Wrapped rows the view is moved back from the newest, by dragging.
        int console_scroll{ 0 };
        /// Typing goes to the Console: it was opened, or tapped, and not closed since.
        bool console_focused{ false };
        /// Frames until the keyboard is asked for again after Enter, which some
        /// keyboards take as "done" and hide themselves on; 0 when not waiting.
        int keyboard_reshow_frames{ 0 };
        /// The Console was over the window at the last frame: the next draws it whole.
        bool console_was_shown{ false };

        /// A gesture that started on the Console: all of it is the Console's.
        struct ConsoleTouch
        {
                std::int64_t pointer{ -1 }; ///< The finger, or -1 when none.
                float x{ 0 };
                float y{ 0 };
                int scroll{ 0 };     ///< console_scroll when it went down.
                bool moved{ false }; ///< Past the slop: a drag, not a tap.
        } console_touch;

        /// A three-finger tap, from the third finger down until every finger is up.
        struct ThreeFingers
        {
                bool active{ false };
                bool tap{ true }; ///< Still a tap: no fourth finger, nothing moved far.
                std::array<std::int64_t, 3> ids{};
                std::array<float, 3> x{};
                std::array<float, 3> y{};
        } three;

        /// Where `copy` writes: the clipboard, through `text`.
        sq::console::ClipboardWriter clipboard_writer{
            .context = &text,
            .begin =
                []( void *c ) noexcept {
                    return static_cast<sq_android::AndroidText *>( c )->clip_begin();
                },
            .append =
                []( void *c, std::string_view piece ) noexcept {
                    static_cast<sq_android::AndroidText *>( c )->clip_append( piece );
                },
            .end =
                []( void *c ) noexcept {
                    return static_cast<sq_android::AndroidText *>( c )->clip_end();
                }
        };

        /// How far a finger may move and still tap: 2 cells, about 3 mm.
        [[nodiscard]] float slop() const { return static_cast<float>( 2 * console_cell_pixels ); }

        void open_console()
        {
            console.show();
            console_scroll = 0;
            focus_console();
        }
        void focus_console()
        {
            console_focused = true;
            text.show_keyboard();
        }
        void close_console()
        {
            console.hide();
            console_focused = false;
            console_touch.pointer = -1;
            if( !text_input.active() ) {
                text.hide_keyboard();
            }
            SQ_LOGI( "console: closed" );
        }
        void toggle_console()
        {
            if( console.shown() ) {
                close_console();
            } else {
                open_console();
            }
        }

        /// The clipboard's text into the input line, newlines as spaces.
        void paste_into_console()
        {
            std::array<char, sq::console::input_bytes> pasted{};
            const std::size_t length = text.clip_text( pasted );
            for( std::size_t i = 0; i < length; ++i ) {
                if( pasted[i] == '\n' || pasted[i] == '\r' || pasted[i] == '\t' ) {
                    pasted[i] = ' ';
                }
            }
            console.text( { pasted.data(), length } );
        }

        /// A key while the Console has the keyboard, or backtick at any time.
        /// True when it was the Console's; then nothing of it reaches the
        /// application. Volume and other system keys are never taken.
        bool console_key( std::int32_t code, std::int32_t action, std::int32_t meta,
                          std::int32_t device, bool repeat )
        {
            const bool down = action == AKEY_EVENT_ACTION_DOWN;
            const bool plain = ( meta & ( AMETA_CTRL_ON | AMETA_ALT_ON | AMETA_META_ON ) ) == 0;
            if( code == AKEYCODE_GRAVE && plain ) {
                if( down && !repeat ) {
                    toggle_console();
                }
                return true;
            }
            if( !console_focused || !console.shown() ) {
                return false;
            }
            switch( code ) {
                case AKEYCODE_VOLUME_UP:
                case AKEYCODE_VOLUME_DOWN:
                case AKEYCODE_VOLUME_MUTE:
                case AKEYCODE_POWER:
                    return false;
                case AKEYCODE_BACK:
                    if( !down ) {
                        close_console();
                    }
                    return true;
                default:
                    break;
            }
            if( !down ) {
                return true;
            }
            if( code == AKEYCODE_V && ( meta & AMETA_CTRL_ON ) != 0 ) {
                paste_into_console();
                return true;
            }
            if( translate_key( code ) == Key::enter ) {
                keyboard_reshow_frames = 6; // about 100 ms
            }
            if( !console.key( translate_key( code ), translate_modifiers( meta ) ) ) {
                const char32_t typed = text.character( device, code, meta );
                if( typed >= 0x20 && typed != 0x7F ) {
                    std::array<char, 4> utf8{};
                    console.text( { utf8.data(), sq_android::encode_utf8( typed, utf8 ) } );
                }
            }
            console_scroll = 0;
            if( !console.shown() ) {
                close_console(); // the `close` command ran
            }
            return true;
        }

        /// A touch, before the application sees it: the three-finger tap, and any
        /// gesture that starts on the Console. True when it was the Console's.
        bool console_motion( AInputEvent *input, std::int32_t action, std::size_t index )
        {
            const std::size_t count = AMotionEvent_getPointerCount( input );
            if( three.active ) {
                if( action == AMOTION_EVENT_ACTION_POINTER_DOWN ) {
                    three.tap = false;
                }
                if( action == AMOTION_EVENT_ACTION_MOVE ) {
                    for( std::size_t i = 0; i < count; ++i ) {
                        const std::int64_t id = AMotionEvent_getPointerId( input, i );
                        for( std::size_t f = 0; f < three.ids.size(); ++f ) {
                            if( three.ids[f] == id &&
                                ( std::abs( AMotionEvent_getX( input, i ) - three.x[f] ) > slop() ||
                                  std::abs( AMotionEvent_getY( input, i ) - three.y[f] ) >
                                      slop() ) ) {
                                three.tap = false;
                            }
                        }
                    }
                }
                if( action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL ) {
                    constexpr std::int64_t tap_nanoseconds = 500'000'000;
                    if( three.tap && action == AMOTION_EVENT_ACTION_UP &&
                        AMotionEvent_getEventTime( input ) - AMotionEvent_getDownTime( input ) <
                            tap_nanoseconds ) {
                        toggle_console();
                    }
                    three.active = false;
                }
                return true;
            }
            if( action == AMOTION_EVENT_ACTION_POINTER_DOWN && count == 3 ) {
                // The gesture becomes the Console's. The two fingers already down
                // are released far off screen, so the application ends their
                // presses without a click; nothing more of it reaches the app.
                three = { .active = true, .tap = true };
                for( std::size_t i = 0; i < count; ++i ) {
                    const std::int64_t id = AMotionEvent_getPointerId( input, i );
                    three.ids[i] = id;
                    three.x[i] = AMotionEvent_getX( input, i );
                    three.y[i] = AMotionEvent_getY( input, i );
                    if( i == index ) {
                        continue;
                    }
                    if( id == console_touch.pointer ) {
                        console_touch.pointer = -1;
                        continue;
                    }
                    Event released;
                    released.type = Event::Type::PointerUp;
                    released.pointer_id = id;
                    released.x = -1.0e6F;
                    released.y = -1.0e6F;
                    send( released );
                }
                return true;
            }

            const float x = AMotionEvent_getX( input, index );
            const float y = AMotionEvent_getY( input, index );
            const std::int64_t id = AMotionEvent_getPointerId( input, index );
            const sq::console::Frame frame = console_frame();
            if( action == AMOTION_EVENT_ACTION_DOWN && console.shown() &&
                x >= static_cast<float>( frame.x ) &&
                x < static_cast<float>( frame.x + frame.width ) &&
                y >= static_cast<float>( frame.y ) &&
                y < static_cast<float>( frame.y + frame.height ) ) {
                console_touch = { .pointer = id, .x = x, .y = y, .scroll = console_scroll };
                return true;
            }
            if( console_touch.pointer < 0 ) {
                return false;
            }

            if( action == AMOTION_EVENT_ACTION_MOVE ) {
                for( std::size_t i = 0; i < count; ++i ) {
                    if( AMotionEvent_getPointerId( input, i ) != console_touch.pointer ) {
                        continue;
                    }
                    const float dx = AMotionEvent_getX( input, i ) - console_touch.x;
                    const float dy = AMotionEvent_getY( input, i ) - console_touch.y;
                    if( std::abs( dx ) > slop() || std::abs( dy ) > slop() ) {
                        console_touch.moved = true;
                    }
                    if( console_touch.moved ) {
                        // Drag down to see older lines.
                        const int rows = static_cast<int>( dy ) / std::max( 1, frame.cell );
                        console_scroll = std::clamp( console_touch.scroll + rows, 0,
                                                     sq::console::scroll_limit( console, frame ) );
                    }
                }
                // The other fingers' moves still go to the application.
                for( std::size_t i = 0; i < count; ++i ) {
                    if( AMotionEvent_getPointerId( input, i ) == console_touch.pointer ) {
                        continue;
                    }
                    Event moved;
                    moved.type = Event::Type::PointerMove;
                    moved.x = AMotionEvent_getX( input, i );
                    moved.y = AMotionEvent_getY( input, i );
                    moved.pointer_id = AMotionEvent_getPointerId( input, i );
                    moved.input_device_id = AInputEvent_getDeviceId( input );
                    send( moved );
                }
                return true;
            }
            const bool lifted =
                action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL ||
                ( action == AMOTION_EVENT_ACTION_POINTER_UP && id == console_touch.pointer );
            if( !lifted ) {
                return false; // another finger, the application's
            }
            if( !console_touch.moved && action != AMOTION_EVENT_ACTION_CANCEL ) {
                const int sx = static_cast<int>( console_touch.x );
                const int sy = static_cast<int>( console_touch.y );
                if( sq::console::touches_close( frame, sx, sy ) ) {
                    close_console();
                } else {
                    focus_console();
                }
            }
            console_touch.pointer = -1;
            return true;
        }

        /// The built-in commands: the system's, `gl`, `display`, and `alloc`
        /// with the dev log; and their `dump` groups. A table too small for them
        /// says so once.
        void add_console_commands()
        {
            using Added = sq::console::Commands::AddResult;
            std::size_t refused = sq::console::add_system_commands( console );
            refused += sq::console::add_gl_command( console ) != Added::added ? 1 : 0;
            refused +=
                sq::console::add_copy_command( console, clipboard_writer ) != Added::added ? 1 : 0;
            refused += crash_previous_path[0] != '\0' &&
                               sq::console::add_crash_command(
                                   console, crash_previous_path.data() ) != Added::added
                           ? 1
                           : 0;
            if( data_path[0] != '\0' ) {
#ifdef SQUARED_BRIDGE_PORT
                refused += sq::console::add_file_commands( console, data_path.data(), &bridge );
#else
                refused += sq::console::add_file_commands( console, data_path.data(), nullptr );
#endif
            }
            refused += telegraph_tools.add_commands( console );
            refused +=
                console.add( "logcat", "logcat [lines]: the app's own system log, the newest 200",
                             logcat_command ) != Added::added
                    ? 1
                    : 0;
            refused += log_previous_path[0] != '\0' &&
                               sq::console::add_log_command( console, log_previous_path.data() ) !=
                                   Added::added
                           ? 1
                           : 0;
            refused += console.add(
                           "app", "app [stop | start | restart]: the application, in this process",
                           app_command, this ) != Added::added
                           ? 1
                           : 0;
            refused +=
                console.add( "models", "models [stop]: the app's models; stop: they save and end",
                             models_command, this ) != Added::added
                    ? 1
                    : 0;
            refused +=
                console.add( "screens",
                             "screens [read | low-memory]: the screen stack, its panes and what "
                             "each keeps; read: the words on screen and where, in pixels; "
                             "low-memory: what the system sends when memory is short",
                             screens_command, this ) != Added::added
                    ? 1
                    : 0;
            refused +=
                console.add(
                    "paste", "paste: the clipboard into the input line, to read before Enter",
                    []( sq::console::Console &, const sq::console::Args &, void *self ) {
                        static_cast<Platform *>( self )->paste_into_console();
                    },
                    this ) != Added::added
                    ? 1
                    : 0;
            refused += console.add(
                           "quit", "quit: close the application and the console",
                           []( sq::console::Console &, const sq::console::Args &, void *self ) {
                               static_cast<Platform *>( self )->quit_asked = true;
                           },
                           this ) != Added::added
                           ? 1
                           : 0;
            refused +=
                console.add( "display",
                             "display: pixels, density, the console's cells and the safe area",
                             display_command, this ) != Added::added
                    ? 1
                    : 0;
#ifdef SQUARED_DEV_LOG
            refused +=
                console.add( "alloc", "alloc: heap allocations made in frames, and where",
                             []( sq::console::Console &, const sq::console::Args &, void * ) {
                                 sq::dev::report_allocations();
                             } ) != Added::added
                    ? 1
                    : 0;
#endif
            if( refused != 0 ) {
                SQ_LOGW( "console: %zu built-in commands did not fit; raise CONSOLE_COMMANDS",
                         refused );
            }

            // `dump` groups for the template's own commands; `sys` and `memory`
            // came with the system's. `dump crash` reads how the last run ended.
            using Grouped = sq::console::Groups::AddResult;
            std::size_t ungrouped =
                console.add_group( "sys", { "gl", "display" } ) != Grouped::added ? 1 : 0;
            if( crash_previous_path[0] != '\0' ) {
                ungrouped += console.add_to_group( "crash", "crash" ) != Grouped::added ? 1 : 0;
            }
            if( log_previous_path[0] != '\0' ) {
                ungrouped +=
                    console.add_to_group( "crash", "log previous" ) != Grouped::added ? 1 : 0;
            }
            ungrouped += console.add_to_group( "crash", "logcat 100" ) != Grouped::added ? 1 : 0;
            ungrouped += console.add_to_group( "app", "screens" ) != Grouped::added ? 1 : 0;
#ifdef SQUARED_DEV_LOG
            ungrouped += console.add_to_group( "memory", "alloc" ) != Grouped::added ? 1 : 0;
#endif
            if( ungrouped != 0 ) {
                SQ_LOGW( "console: %zu dump group lines did not fit; raise CONSOLE_GROUP_LINES",
                         ungrouped );
            }
        }

        /// Stop the application: its surface and its dispose(), then a fresh,
        /// uncreated object in its place, so a later start is a first start. The
        /// process, the window, the graphics context and the Console stay.
        void stop_app()
        {
            if( !created ) {
                app_stopped = true;
                return;
            }
            if( surface_ready ) {
                app.surface_destroyed();
            }
            unwatch_wake();
            app.stop(); // the models go on, if the notification shows
            app.dispose();
            if( text_input.active() ) {
                text_input.stop();
            }
#ifdef SQUARED_CONSOLE
            telegraph_tools.attach(); // the dispatcher may be a new one
#endif
            created = false;
            app_stopped = true;
            SQ_LOGI( "app: stopped" );
            if( console_focused ) {
                text.show_keyboard();
            }
        }

        /// Start it again: create(), the surface, the size. Waits for a window if
        /// there is none.
        void start_stopped_app()
        {
            if( created ) {
                SQ_LOGI( "app: already running" );
                return;
            }
            app_stopped = false;
            if( !surface_ready ) {
                SQ_LOGI( "app: starts when the window returns" );
                return;
            }
            if( !start_app() ) {
                app_stopped = true;
                return;
            }
            app.surface_created( graphics );
            sync_size( true );
            SQ_LOGI( "app: started" );
        }

        /// `models`: what runs, and where; `models stop`: all of them save and end.
        static void models_command( sq::console::Console &out, const sq::console::Args &args,
                                    void *context ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            if( args.text( 1 ) == "stop" ) {
                self.app.stop_models();
                out.print( "models: saved and ended" );
                return;
            }
            if( !args.text( 1 ).empty() ) {
                out.print( "models: models, or models stop", sq::console::Level::error );
                return;
            }
            const sq::messaging::TelegraphUi &ui = self.app.telegraph();
            for( std::size_t i = 0; i < ui.models(); ++i ) {
                const std::string_view type = ui.model_stats( i ).type;
                out.printf( sq::console::Level::info, "  %.*s", static_cast<int>( type.size() ),
                            type.data() );
            }
            out.printf( sq::console::Level::info, "models: %zu running; they %s", ui.models(),
                        self.app.keeps_running() ? "go on when the app closes"
                                                 : "end when the app closes" );
        }

        static void app_command( sq::console::Console &out, const sq::console::Args &args,
                                 void *context ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            const std::string_view verb = args.text( 1 );
            if( verb == "stop" ) {
                self.stop_app();
            } else if( verb == "start" ) {
                self.start_stopped_app();
            } else if( verb == "restart" ) {
                self.stop_app();
                self.start_stopped_app();
            } else if( verb.empty() ) {
                out.printf( sq::console::Level::info, "app: %s",
                            self.created ? "running" : "stopped" );
            } else {
                out.print( "app: app, app stop, app start or app restart",
                           sq::console::Level::error );
            }
        }

        /// `screens`: the App's stack, a line a screen from the root, the panes
        /// over the top, and what each keeps (scrolls, an unfinished edit), as
        /// the background would write it. `screens low-memory`: Android's
        /// low-memory event, through the App, as the system sends it.
        static void screens_command( sq::console::Console &out, const sq::console::Args &args,
                                     void *context ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            if( !self.created ) {
                out.print( "screens: the app is not running (app start)",
                           sq::console::Level::error );
                return;
            }
            const std::string_view verb = args.text( 1 );
            if( verb == "low-memory" ) {
                self.app.low_memory();
                out.print( "screens: low memory sent: the Stage let go of what it keeps warm, the "
                           "model hears of it at its next turn" );
            } else if( !verb.empty() && verb != "read" ) {
                out.print( "screens: screens, screens read, or screens low-memory",
                           sq::console::Level::error );
                return;
            }
            const auto line = []( void *console, std::string_view text ) noexcept {
                static_cast<sq::console::Console *>( console )->print( text );
            };
            if( verb == "read" ) {
                self.app.stage.read( { .write = line, .context = &out } );
                return;
            }
            self.app.stage.describe( { .write = line, .context = &out } );
        }

        /// `logcat [lines]`: Android's log as this app may read it, which is its
        /// own lines only (a library that failed to load, a Java exception, the
        /// crash summary among them). `logcat -d` dumps and exits.
        static void logcat_command( sq::console::Console &out, const sq::console::Args &args,
                                    void * ) noexcept
        {
            const long long wanted = args.size() > 1 ? args.integer( 1, 200 ) : 200;
            const long long lines = std::clamp<long long>( wanted, 1, 2000 );
            std::array<char, 8> count{};
            std::snprintf( count.data(), count.size(), "%lld", lines );
            const char *const argv[] = {
                "/system/bin/logcat", "-d", "-t", count.data(), "-v", "brief", nullptr
            };
            if( !sq::console::run_program( out, argv, static_cast<std::size_t>( lines ) + 8 ) ) {
                out.print( "logcat: /system/bin/logcat could not be run",
                           sq::console::Level::error );
            }
        }

        /// The newest 200 lines, for the next run's `log previous`. One small
        /// file write; when the app leaves the screen, and when it ends.
        void save_console_log()
        {
            if( log_path[0] == '\0' ) {
                return;
            }
            if( !sq::console::save_log( console, log_path.data(), 200 ) ) {
                __android_log_print( ANDROID_LOG_WARN, kTag, "console: could not save the log" );
            }
        }

#ifdef SQUARED_BRIDGE_PORT
        /// Listen for sqconsole on this project's port (the build
        /// makes the port and the secret; build/dev/bridge.conf holds them), and
        /// mirror every Console line to it. Its sockets are watched by this
        /// thread's looper, so it costs nothing while nobody talks to it.
        void open_bridge()
        {
            std::array<char, 65> secret{};
            std::snprintf( secret.data(), secret.size(), "%016llx%016llx",
                           static_cast<unsigned long long>( SQUARED_BRIDGE_SECRET_HIGH ),
                           static_cast<unsigned long long>( SQUARED_BRIDGE_SECRET_LOW ) );
            std::uint16_t port = SQUARED_BRIDGE_PORT;
            // Run in a place: its own port and secret (sqIDE's, for a game's run).
            if( place.console_port != 0 ) {
                port = place.console_port;
                std::snprintf( secret.data(), secret.size(), "%s", place.console_secret.data() );
            }
            const sq::console::BridgeStatus status = bridge.open(
                { .port = port, .secret = secret.data(), .push_directory = push_path.data() },
                { .watch = bridge_watch,
                  .command = bridge_command,
                  .connected = bridge_connected,
                  .note = bridge_note,
                  .context = this } );
            std::fill( secret.begin(), secret.end(), '\0' );
            if( status == sq::console::BridgeStatus::listening ) {
                console.set_mirror(
                    []( void *b, sq::console::Level level, std::string_view line ) noexcept {
                        static_cast<sq::console::Bridge *>( b )->send( level, line );
                    },
                    &bridge );
                SQ_LOGI( "bridge: listening on 127.0.0.1:%d; sqmake console reaches it",
                         static_cast<int>( bridge.port() ) );
            } else {
                SQ_LOGW( "bridge: not open (%s)",
                         status == sq::console::BridgeStatus::refused
                             ? "the port is taken, or the INTERNET permission is missing"
                             : "the build's secret is malformed" );
            }
        }

        /// Android's looper calls this when a bridge socket is ready.
        static int bridge_ready( int fd, int events, void *data )
        {
            auto &self = *static_cast<Platform *>( data );
            static_cast<void>( self.bridge.ready(
                fd,
                ( events & ( ALOOPER_EVENT_INPUT | ALOOPER_EVENT_HANGUP | ALOOPER_EVENT_ERROR ) ) !=
                    0,
                ( events & ALOOPER_EVENT_OUTPUT ) != 0 ) );
            return 1; // the bridge stops watching a socket itself, through bridge_watch
        }
        static void bridge_watch( void *context, int fd, bool read, bool write ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            if( self.looper == nullptr ) {
                return;
            }
            if( !read && !write ) {
                ALooper_removeFd( self.looper, fd );
                return;
            }
            ALooper_addFd( self.looper, fd, ALOOPER_POLL_CALLBACK,
                           ( read ? ALOOPER_EVENT_INPUT : 0 ) |
                               ( write ? ALOOPER_EVENT_OUTPUT : 0 ),
                           bridge_ready, &self );
        }
        static void bridge_note( void *context, sq::console::Level level,
                                 std::string_view line ) noexcept
        {
            static_cast<Platform *>( context )->console.print( line, level );
        }
        static void bridge_command( void *context, std::string_view line ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            self.console.run( line );
            // A `dump` goes on after its command returns: its end mark waits
            // until the dump is done, so `sqmake console` with `dump sys` prints
            // every line before it exits.
            self.bridge.set_busy( self.console.busy() );
        }
        static void bridge_connected( void *context, bool replay ) noexcept
        {
            auto &self = *static_cast<Platform *>( context );
            // A scripted client (sqconsole with a command) asks for no replay, and
            // gets only its command's lines: no note of its coming either.
            if( !replay ) {
                return;
            }
            const sq::console::Scrollback &lines = self.console.lines();
            for( auto at = lines.last( 200 ); at != lines.end(); ++at ) {
                self.bridge.send( ( *at ).level, ( *at ).text );
            }
            SQ_LOGI( "bridge: a console connected" );
        }
#endif

        static void display_command( sq::console::Console &out, const sq::console::Args &,
                                     void *context ) noexcept
        {
            const auto &self = *static_cast<const Platform *>( context );
            const sq::console::GridSize cells = sq::console::grid( self.console_frame() );
            out.printf( sq::console::Level::info,
                        "display: %dx%d px, %d dpi; console cell %d px, %d by %d; safe area (px): "
                        "left %d top %d right %d bottom %d",
                        self.reported_width, self.reported_height, self.dpi,
                        self.console_cell_pixels, cells.columns, cells.rows,
                        self.reported_area.left, self.reported_area.top, self.reported_area.right,
                        self.reported_area.bottom );
        }
#endif

        /// The Java side, for the safe-area query. Both are owned by Android and
        /// outlive the platform object.
        JavaVM *vm;
        jobject activity;
        /// The activity, for its UI thread (post_ui_job).
        const ANativeActivity *native_activity;

        /// What Android kept for this activity (malloc'd by the glue): until the
        /// App's first create().
        struct Free
        {
                void operator()( void *bytes ) const noexcept { std::free( bytes ); }
        };
        std::unique_ptr<void, Free> saved_state;
        std::size_t saved_state_size{ 0 };

        /// The bars as last asked of the UI thread; asked again on each focus.
        bool bars_hidden{ false };
        bool bars_asked{ false };
        /// The keyboard was up at the last frame: measured while it is.
        bool keyboard_up{ false };
        /// Fingers on the screen now: the keyboard a widget asks for waits for none.
        int fingers{ 0 };

        /// The device's API level, read once from the configuration NativeActivity
        /// already holds. What the device lacks is decided from this, by comparing
        /// numbers, not by calling and catching the failure.
        int api_level;
        JNIEnv *env{ nullptr };
        bool env_attached{ false };
        sq::app::SafeArea reported_area{};
        /// The glue's configuration (it refreshes it in place on CONFIG_CHANGED),
        /// and the density last told to the application; 0: not yet.
        AConfiguration *config = nullptr;
        int reported_dpi = 0;
        /// When the safe area was last measured while the keyboard is up.
        Clock::time_point last_measure{};
        int fast_measure_frames{ 0 };

        /// This thread's looper, and the App's wake descriptor watched on it
        /// (-1: none): what the model sends from its own thread wakes the wait.
        ALooper *main_looper{ nullptr };
        int watched_wake_fd{ -1 };

        bool has_focus{ false };
        bool surface_ready{ false };

        /// Set once the application has asked to quit and ANativeActivity_finish
        /// has been called. From then on nothing is drawn, and the loop only waits
        /// for Android to tear the activity down.
        bool finishing{ false };
        Clock::time_point last_frame{ Clock::now() };

        /// The drawable size the application was last told about.
        int reported_width{ 0 };
        int reported_height{ 0 };

        /// The application has been created and not stopped since: only then is
        /// any of its methods but create() called.
        bool created{ false };
        /// The Console stopped it (`app stop`), or its create() failed in a
        /// Console build: a new window does not start it again; `app start` does.
        bool app_stopped{ false };
        /// The Console's `quit`: finish the activity, as the application's own
        /// quit_requested() does.
        bool quit_asked{ false };

        void send( const Event &event )
        {
            if( created ) {
                app.handle_event( event );
            }
        }

        /// Text for the application's text field that asked for the keyboard, as
        /// one TextInput event. The Console is not the application's: while it
        /// has the keyboard, nothing (its own `paste` command reads the clipboard).
        void type_text( std::string_view typed )
        {
            if( typed.empty() ) {
                return;
            }
#ifdef SQUARED_CONSOLE
            if( console_focused && console.shown() ) {
                return;
            }
#endif
            if( !text_input.active() ) {
                return;
            }
            Event event;
            event.type = Event::Type::TextInput;
            event.text.assign( typed );
            send( event );
        }

        /// The clipboard, where typing goes: Ctrl+V and the Paste key. Read
        /// whole, into a string made for it and gone after (sized again if the
        /// clip changed between the two reads).
        void paste()
        {
            std::string pasted;
            for( int read = 0; read < 3; ++read ) {
                const std::size_t whole = text.clip_read( pasted );
                if( whole <= pasted.size() ) {
                    pasted.resize( whole );
                    type_text( pasted );
                    return;
                }
                pasted.assign( whole, '\0' );
            }
        }

        /// What the UI thread took from the keyboard (dispatch_key_event), typed.
        void take_keyboard_text()
        {
            std::string typed;
            bool paste_asked = false;
            {
                const std::lock_guard hold( keyboard_text.lock );
                typed.swap( keyboard_text.text );
                paste_asked = std::exchange( keyboard_text.paste, false );
            }
            type_text( typed );
            if( paste_asked ) {
                paste();
            }
        }

        /// Create the application and hand it the text-input service. False, and
        /// logged, if its create() failed.
        bool start_app()
        {
            app.set_report( { .write = report_line, .context = this } );
            // Once: an `app start` later in this activity is a new launch.
            app.set_saved_state(
                { static_cast<const std::byte *>( saved_state.get() ), saved_state_size } );
            // Before create: squared_main may ask to keep running at once.
            static_cast<void>( jni() ); // attached: the App asks Android about its notification
            app.set_background_service( &sq_android::background() );
            const bool made = app.create( runtime );
            app.set_saved_state( {} );
            saved_state.reset();
            saved_state_size = 0;
            if( !made ) {
                SQ_LOGW( "app: create() failed" );
                return false;
            }
            created = true;
            sync_density();
            last_frame = Clock::now();
            watch_wake();
            app.set_text_input_service( &text_input );
            app.set_clipboard_service( &clipboard );
            gestures.activity = native_activity;
            app.set_system_gesture_service( &gestures );
            return true;
        }

        /// The JNI environment for this thread. Attached once on first use and
        /// kept: attaching and detaching around every query would allocate a Java
        /// thread object each time.
        JNIEnv *jni()
        {
            if( env != nullptr || vm == nullptr ) {
                return env;
            }
            if( vm->GetEnv( reinterpret_cast<void **>( &env ), JNI_VERSION_1_6 ) == JNI_OK ) {
                return env;
            }
            if( vm->AttachCurrentThread( &env, nullptr ) == JNI_OK ) {
                env_attached = true;
            } else {
                env = nullptr;
            }
            return env;
        }

        /// Release the attachment taken by jni(). Must run on the same thread,
        /// before android_main returns.
        void release_jni()
        {
            if( env_attached && vm != nullptr ) {
                vm->DetachCurrentThread();
            }
            env = nullptr;
            env_attached = false;
        }

        /// Measure the bars and tell the application if they changed.
        ///
        /// The numbers are not available at the first frame - the window has not
        /// been laid out yet - and change on rotation, when the bars are hidden or
        /// shown, and with the keyboard, so this runs on the frames after each of
        /// those (fast_measure_frames) and, while the keyboard is up, twice a
        /// second (the user can close it without telling us). Never otherwise.
        /// An unchanged answer costs the JNI calls and nothing else.
        void sync_safe_area()
        {
            last_measure = Clock::now();
            // The keyboard as Android has it: put away with Back is no longer up.
            if( const auto ime = ime_visible( jni(), activity, api_level ) ) {
                text_input.seen( *ime );
            }
            const sq::app::SafeArea measured = api_level >= kInsetsApi
                                                   ? measure_safe_area( jni(), activity, api_level )
                                                   : measure_visible_frame( jni(), activity );
            if( measured == reported_area ) {
                return;
            }
            reported_area = measured;
            SQ_LOGI( "safe area (px): left %d top %d right %d bottom %d",
                     static_cast<int>( measured.left ), static_cast<int>( measured.top ),
                     static_cast<int>( measured.right ), static_cast<int>( measured.bottom ) );
            if( created ) {
                notify_safe_area( app, measured );
            }
        }

        /// Tell the application the screen's density when it is new: at start,
        /// and after a configuration change (a move to another display).
        void sync_density()
        {
            const int now = screen_dpi( config );
            if( now == reported_dpi || !created ) {
                return;
            }
            reported_dpi = now;
            SQ_LOGI( "density: %d dpi", now );
            notify_density( app, now );
        }

        /// Re-measure the surface, and tell the application if its size changed.
        ///
        /// Called on every frame, not only when Android says the window changed.
        /// On rotation Android sends WINDOW_RESIZED and CONFIG_CHANGED before the
        /// surface has its new size - EGL still reports the old one until a
        /// buffer has been swapped at the new size. Measuring only on those
        /// commands caught the stale size and kept it: the viewport stayed at the
        /// previous orientation and the picture landed in part of the screen.
        ///
        /// Cost per frame: two eglQuerySurface calls and a glViewport. Nothing is
        /// allocated, and the application hears about a size only when it changes.
        void sync_size( bool always )
        {
            graphics.refresh_viewport();
            const int width = graphics.pixel_width();
            const int height = graphics.pixel_height();
            if( !always && width == reported_width && height == reported_height ) {
                return;
            }
            reported_width = width;
            reported_height = height;
            if( created ) {
                app.resize( width, height );
            }

            Event resized;
            resized.type = Event::Type::Resize;
            resized.width = width;
            resized.height = height;
            send( resized );

            // The bars are different in the other orientation, and Android reports
            // the new ones a few frames after the new size. Ask again on each of
            // the next frames rather than waiting out the slow poll, which left
            // the interface laid out for the old orientation for half a second.
            fast_measure_frames = 12;
            sync_safe_area();
        }

        /// Bring the rendering surface up. Called when Android hands us a window,
        /// which happens more than once in a process — on rotation, and after the
        /// app returns from the background. The window is a different one each
        /// time, which is why set_native_window() exists.
        void attach( ANativeWindow *window )
        {
            graphics.set_native_window( window );

            const bool ready = created
                                   ? graphics.resume()
                                   : graphics.create( sq::graphics::ContextConfig{
                                         .native_window = window,
                                         .title = kTag,
                                         .logical_width = ANativeWindow_getWidth( window ),
                                         .logical_height = ANativeWindow_getHeight( window ) } );

            if( !ready ) {
                SQ_LOGW( "graphics: surface not available" );
                surface_ready = false;
                return;
            }

            surface_ready = true;
            SQ_LOGI( "graphics: %dx%d, generation %llu, resources %s", graphics.pixel_width(),
                     graphics.pixel_height(),
                     static_cast<unsigned long long>( graphics.generation() ),
                     graphics.resources_preserved() ? "preserved" : "lost" );
            if( !created ) {
                log_driver();
            }
#ifdef SQUARED_CONSOLE
            // Before the application: the Console is for when that goes wrong.
            if( !graphics.resources_preserved() ) {
                console_renderer.invalidate();
            }
            if( !console_renderer.valid() && !console_renderer.create() ) {
                SQ_LOGW( "console: renderer not available" );
            }
#endif

            if( !created && !app_stopped && !start_app() ) {
#ifdef SQUARED_CONSOLE
                // The Console stays up to say so; `app start` tries again.
                app_stopped = true;
                console.show();
#else
                surface_ready = false;
                return;
#endif
            }

            if( created ) {
                app.surface_created( graphics );
            }

            // Always, even at an unchanged size: a new surface is a new
            // application state, and the application re-lays out from here.
            sync_size( true );
        }

#ifdef SQUARED_CONSOLE
        /// Where the Console is drawn: the upper half of the screen, inside the
        /// safe area.
        sq::console::Frame console_frame() const
        {
            const int left = reported_area.left;
            const int top = reported_area.top;
            return { .x = left,
                     .y = top,
                     .width = reported_width - left - reported_area.right,
                     .height = ( reported_height - top - reported_area.bottom ) / 2,
                     .cell = console_cell_pixels,
                     .scroll = console_scroll };
        }
#endif

        /// Hide or show the system bars as the application wants: asked of the UI
        /// thread when that changes, and again after each focus (a dialog or the
        /// keyboard may have brought them back). Then measured for a while: the
        /// bars slide.
        void sync_bars()
        {
            if( !created ) {
                return;
            }
            const bool hide = app.hides_bars();
            if( bars_asked && hide == bars_hidden ) {
                return;
            }
            bars_asked = true;
            bars_hidden = hide;
            if( post_ui_job( native_activity, hide ? UiJob::hide_bars : UiJob::show_bars ) ) {
                fast_measure_frames = std::max( fast_measure_frames, 24 );
            }
        }

        /// The application asked to go to the background (back at its root):
        /// the task moves back, as Home does. Through the UI thread; from here
        /// when there is none (the manifest without squared_on_create).
        /// Android's word for it: the activity ends for good (closed, or swiped
        /// from the recent apps), not to be made again, as for a rotation.
        [[nodiscard]] bool is_finishing() noexcept
        {
            JNIEnv *java = jni();
            if( java == nullptr ) {
                return false;
            }
            jclass type = java->GetObjectClass( activity );
            jmethodID ask = java->GetMethodID( type, "isFinishing", "()Z" );
            const bool is = ask != nullptr && java->CallBooleanMethod( activity, ask ) == JNI_TRUE;
            java->ExceptionClear();
            java->DeleteLocalRef( type );
            return is;
        }

        void to_background()
        {
            if( !post_ui_job( native_activity, UiJob::to_back ) ) {
                move_task_to_back( jni(), activity );
            }
        }

        /// Android asks what to keep with the activity: the App's bytes, copied
        /// with malloc into the glue's savedState, which hands them to Android
        /// and frees them. 8 KB on this thread's stack, for the asking.
        void save_state( android_app *native )
        {
            if( !created ) {
                return;
            }
            std::array<std::byte, sq::app::Application::saved_state_bytes> out{};
            const std::size_t length = app.save_state( out );
            if( length == 0 ) {
                return;
            }
            void *copy = std::malloc( length );
            if( copy == nullptr ) {
                return;
            }
            std::memcpy( copy, out.data(), length );
            native->savedState = copy;
            native->savedStateSize = length;
            SQ_LOGI( "saved state: %zu bytes, for Android to keep with the activity", length );
        }

        /// Name the GL driver once, after the first context is current: what a
        /// report from a device needs, and three calls.
        ///
        /// Through dlsym rather than a direct call, so this file does not link GL
        /// itself: the graphics backend decides that, and under the null backend
        /// there is no GL to ask and the line is simply not printed.
        static void log_driver()
        {
            using GetString = const unsigned char *( * )( unsigned int );
            // Already loaded by the backend; NOLOAD finds it and never loads it.
            // Either name: on some releases one is a link to the other.
            void *gles = dlopen( "libGLESv3.so", RTLD_NOW | RTLD_NOLOAD );
            if( gles == nullptr ) {
                gles = dlopen( "libGLESv2.so", RTLD_NOW | RTLD_NOLOAD );
            }
            if( gles == nullptr ) {
                return;
            }
            const auto get = reinterpret_cast<GetString>( dlsym( gles, "glGetString" ) );
            if( get != nullptr ) {
                constexpr unsigned int kVendor = 0x1F00, kRenderer = 0x1F01, kVersion = 0x1F02;
                const auto text = [&]( unsigned int name ) {
                    const unsigned char *value = get( name );
                    return value != nullptr ? reinterpret_cast<const char *>( value ) : "?";
                };
                SQ_LOGI( "driver: %s; %s; %s", text( kVersion ), text( kRenderer ),
                         text( kVendor ) );
            }
            dlclose( gles );
        }

        /// The window is going away. Suspend rather than destroy: the context and
        /// its GPU objects often survive, and resume() is what finds out.
        void detach()
        {
            if( surface_ready && created ) {
                app.surface_destroyed();
            }
            graphics.suspend();
            surface_ready = false;
        }

        /// The looper calls this when the model sends while this thread sleeps.
        static int on_wake( int fd, int events, void *data )
        {
            static_cast<void>( fd );
            static_cast<void>( events );
            static_cast<Platform *>( data )->app.woke();
            return 1; // watched until unwatch_wake
        }

        void watch_wake()
        {
            const int fd = app.wake_fd();
            if( fd < 0 || main_looper == nullptr || watched_wake_fd == fd ) {
                return;
            }
            unwatch_wake();
            if( ALooper_addFd( main_looper, fd, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_wake,
                               this ) == 1 ) {
                watched_wake_fd = fd;
            }
        }

        void unwatch_wake()
        {
            if( watched_wake_fd >= 0 && main_looper != nullptr ) {
                ALooper_removeFd( main_looper, watched_wake_fd );
            }
            watched_wake_fd = -1;
        }

        /// After a sleep, before the input that ended it: the App is told the
        /// time that passed (real, up to a minute), so what it timed while
        /// asleep (a tooltip, a double tap's gap, a fling's samples) counts it,
        /// and what the input starts (a long press) starts from now.
        void catch_up()
        {
            if( !created || !surface_ready ) {
                return;
            }
            const Clock::time_point now = Clock::now();
            auto delta = std::chrono::duration_cast<std::chrono::nanoseconds>( now - last_frame );
            last_frame = now;
            constexpr auto maximum_delta = std::chrono::seconds( 60 );
            if( delta > maximum_delta ) {
                delta = maximum_delta;
            }
            app.update( delta );
        }

        /// How long the loop may wait for an event before the next frame, in
        /// milliseconds: 0 for a frame at once, -1 for until something happens.
        /// The App says (Application::idle_wait); the platform's own needs come
        /// first: the safe area measured while the keyboard slides, the Console.
        int wait_milliseconds()
        {
            if( !created || fast_measure_frames > 0 ) {
                return 0;
            }
#ifdef SQUARED_CONSOLE
            if( console.shown() || keyboard_reshow_frames > 0 ) {
                return 0;
            }
#endif
            const std::chrono::nanoseconds wait = app.idle_wait();
            if( wait <= std::chrono::nanoseconds::zero() ) {
                return 0;
            }
            int milliseconds = -1;
            if( wait != std::chrono::nanoseconds::max() ) {
                const auto rounded = std::chrono::ceil<std::chrono::milliseconds>( wait ).count();
                milliseconds =
                    static_cast<int>( std::min<std::int64_t>( rounded, 60 * 60 * 1000 ) );
            }
            // The keyboard up: the safe area is measured twice a second, since
            // the user can close it without telling us.
            constexpr int keyboard_check = 500;
            if( keyboard_up && ( milliseconds < 0 || milliseconds > keyboard_check ) ) {
                milliseconds = keyboard_check;
            }
            return milliseconds;
        }

        /// One frame. Does nothing without a surface, which is the normal state
        /// while backgrounded — drawing then is wasted work at best.
        void frame()
        {
            if( !surface_ready ) {
                return;
            }

            const Clock::time_point now = Clock::now();
            auto delta = std::chrono::duration_cast<std::chrono::nanoseconds>( now - last_frame );
            last_frame = now;

            // A frame after a long pause would otherwise hand the simulation a
            // delta measured in seconds, and anything integrating over it jumps.
            // A sleep's time was given before its input (catch_up), so this is
            // the time since then.
            constexpr auto maximum_delta = std::chrono::milliseconds( 100 );
            if( delta > maximum_delta ) {
                delta = maximum_delta;
            }

            sync_size( false );
            sync_bars();
            // The keyboard a text widget asked for, once every finger is up.
            text_input.frame( fingers > 0 );
            // The keyboard shown or hidden: it slides, so measure for a while.
            bool keyboard = text_input.active() && text_input.keyboard_shown();
#ifdef SQUARED_CONSOLE
            keyboard = keyboard || ( console_focused && console.shown() );
#endif
            if( keyboard != keyboard_up ) {
                keyboard_up = keyboard;
                fast_measure_frames = std::max( fast_measure_frames, 24 );
#ifdef SQUARED_TURN_TO_TYPE
                static_cast<void>( post_ui_job( native_activity, keyboard ? UiJob::turn_to_type
                                                                          : UiJob::turn_back ) );
#endif
            }
            constexpr auto measure_interval = std::chrono::milliseconds( 500 );
            if( fast_measure_frames > 0 ) {
                --fast_measure_frames;
                sync_safe_area();
            } else if( keyboard_up && now - last_measure >= measure_interval ) {
                sync_safe_area();
            }
#ifdef SQUARED_DEV_LOG
            // Count the heap allocations update() and render() make. Frames that
            // allocate are reported over the log sink: the first at once, then a
            // summary every 120 frames. A frame should allocate nothing.
            sq::dev::frame_begin();
#endif
            // The Console over the window, or just gone from it: the App draws all of it.
            bool over = false;
#ifdef SQUARED_CONSOLE
            over = over || console.shown() || console_was_shown;
            console_was_shown = console.shown();
#endif
            bool drawn = true;
            if( created ) {
                app.update( delta );
                if( over ) {
                    app.redraw_all();
                }
                // Nothing changed: no render, no swap; the screen keeps the last.
                drawn = app.needs_render();
                if( drawn ) {
                    app.render( graphics );
                }
            } else {
                // Nothing else draws: a plain background under the Console.
                graphics.clear( { 0.0F, 0.0F, 0.0F, 1.0F } );
            }
#ifdef SQUARED_CONSOLE
            if( keyboard_reshow_frames > 0 && --keyboard_reshow_frames == 0 && console_focused &&
                console.shown() ) {
                text.show_keyboard();
            }
            if( console.shown() ) {
                console_renderer.draw( console, console_frame(), graphics.pixel_width(),
                                       graphics.pixel_height() );
            }
#endif
#ifdef SQUARED_DEV_LOG
            sq::dev::frame_end();
#endif

            // present() returns false when the surface has been lost, which is
            // normal rather than exceptional: it happens every time the app is
            // backgrounded. The only correct response is to stop drawing and wait
            // for a new window. Ignoring it spins, rendering into nothing, until
            // Android kills the process.
            if( drawn && !graphics.present() ) {
                SQ_LOGI( "graphics: surface lost during present" );
                if( created ) {
                    app.surface_destroyed();
                }
                surface_ready = false;
            }
        }
};

Platform &platform_of( android_app *app )
{
    return *static_cast<Platform *>( app->userData );
}

void report_line( void *context, std::string_view line ) noexcept
{
    SQ_LOGW( "%.*s", static_cast<int>( line.size() ), line.data() );
#ifdef SQUARED_CONSOLE
    static_cast<Platform *>( context )->console.show();
#else
    static_cast<void>( context );
#endif
}

void on_command( android_app *app, int32_t command )
{
    Platform &platform = platform_of( app );

    switch( command ) {
        case APP_CMD_INIT_WINDOW:
            SQ_LOGI( "window created" );
            if( app->window != nullptr ) {
                platform.attach( app->window );
            }
            if( platform.created ) {
                platform.app.redraw_all();
            }
            break;

        case APP_CMD_TERM_WINDOW:
            SQ_LOGI( "window destroyed" );
            platform.detach();
            break;

        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            // Rotation changes the drawable size without destroying the
            // window, so the surface has to be re-measured even though it is
            // still valid.
            // The size may not have changed yet; frame() re-measures every
            // frame and catches it when it does.
            if( platform.surface_ready ) {
                platform.sync_size( false );
            }
            platform.sync_density();
            // The new size may come a few frames later: drawn whole, and
            // measured each frame, until it has.
            platform.fast_measure_frames = std::max( platform.fast_measure_frames, 24 );
            if( platform.created ) {
                platform.app.redraw_all();
            }
            break;

        case APP_CMD_WINDOW_REDRAW_NEEDED:
            if( platform.created ) {
                platform.app.redraw_all();
            }
            break;

        case APP_CMD_GAINED_FOCUS: {
            platform.has_focus = true;
            platform.bars_asked = false; // asked again at the next frame
            if( platform.created ) {
                platform.app.resume();
            }
            // The keyboard Android put away when the app left, back if it was up.
            platform.text_input.resumed();
            // The clock stopped meaning anything while backgrounded.
            platform.last_frame = Clock::now();
            if( platform.created ) {
                platform.app.redraw_all();
            }
            Event event;
            event.type = Event::Type::Resume;
            platform.send( event );
            break;
        }

        case APP_CMD_LOST_FOCUS: {
            platform.has_focus = false;
            if( platform.created ) {
                platform.app.pause();
            }
            Event event;
            event.type = Event::Type::Pause;
            platform.send( event );
            break;
        }

        case APP_CMD_SAVE_STATE:
            // What comes back if Android ends the process and brings the app
            // back; nothing does after a swipe from the recent apps or a quit.
            platform.save_state( app );
            break;

        case APP_CMD_DESTROY:
            SQ_LOGI( "destroy" );
            break;

        case APP_CMD_START:
            // On the screen again: the model hears how long it was away.
            if( platform.created ) {
                platform.app.foreground();
            }
            break;

        case APP_CMD_STOP:
            // Off the screen: it may never come back (swiped away, killed for
            // memory), so the model saves now, and the log is kept for the
            // next run.
            if( platform.created ) {
                platform.app.background();
            }
#ifdef SQUARED_CONSOLE
            platform.save_console_log();
#endif
            break;

        case APP_CMD_LOW_MEMORY:
            SQ_LOGI( "low memory" );
            if( platform.created ) {
                platform.app.low_memory();
            }
            break;

        default:
            break;
    }
}

int32_t on_motion( Platform &platform, AInputEvent *input )
{
    const std::int32_t action = AMotionEvent_getAction( input ) & AMOTION_EVENT_ACTION_MASK;
    const std::size_t index = static_cast<std::size_t>(
        ( AMotionEvent_getAction( input ) & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK ) >>
        AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT );

    Event event;
    event.x = AMotionEvent_getX( input, index );
    event.y = AMotionEvent_getY( input, index );
    // The pointer id, not the index: an index is a slot in this event and is
    // reused as fingers lift, while the id follows one finger from down to up.
    // Tracking by index is how multi-touch drags end up on the wrong widget.
    event.pointer_id = AMotionEvent_getPointerId( input, index );
    event.input_device_id = AInputEvent_getDeviceId( input );

    // Fingers down, counted before anything takes the touch.
    switch( action ) {
        case AMOTION_EVENT_ACTION_DOWN:
            platform.fingers = 1;
            break;
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            ++platform.fingers;
            break;
        case AMOTION_EVENT_ACTION_POINTER_UP:
            platform.fingers = platform.fingers > 1 ? platform.fingers - 1 : 0;
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_CANCEL:
            platform.fingers = 0;
            break;
        default:
            break;
    }

#ifdef SQUARED_CONSOLE
    // The Console first: the three-finger tap, and gestures that start on it.
    if( platform.console_motion( input, action, index ) ) {
        return 1;
    }
#endif

    switch( action ) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            event.type = Event::Type::PointerDown;
            break;
        case AMOTION_EVENT_ACTION_MOVE:
            event.type = Event::Type::PointerMove;
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
        case AMOTION_EVENT_ACTION_CANCEL:
            event.type = Event::Type::PointerUp;
            break;
        default:
            return 0;
    }

    // A MOVE carries every active pointer, not just one. Sending only the
    // first loses the others, and a two-finger gesture then reads as a
    // one-finger drag.
    if( event.type == Event::Type::PointerMove ) {
        const std::size_t count = AMotionEvent_getPointerCount( input );
        for( std::size_t i = 0; i < count; ++i ) {
            Event moved = event;
            moved.x = AMotionEvent_getX( input, i );
            moved.y = AMotionEvent_getY( input, i );
            moved.pointer_id = AMotionEvent_getPointerId( input, i );
            platform.send( moved );
        }
        return 1;
    }

    platform.send( event );
    return 1;
}

int32_t on_key( Platform &platform, AInputEvent *input )
{
    const std::int32_t code = AKeyEvent_getKeyCode( input );
    const std::int32_t action = AKeyEvent_getAction( input );
    const std::int32_t meta = AKeyEvent_getMetaState( input );
    const std::int32_t device = AInputEvent_getDeviceId( input );

    // Text a keyboard sends whole (a paste) and the Paste key: the NDK cannot
    // read the one and has no character for the other. Left unhandled, both
    // go on to SquaredActivity.dispatchKeyEvent, which takes them (above).
    if( action == AKEY_EVENT_ACTION_MULTIPLE || code == AKEYCODE_PASTE ) {
        return 0;
    }

#ifdef SQUARED_CONSOLE
    if( platform.console_key( code, action, meta, device,
                              AKeyEvent_getRepeatCount( input ) > 0 ) ) {
        return 1;
    }
#endif

    Event event;
    event.key = translate_key( code );
    event.modifiers = translate_modifiers( meta );
    event.input_device_id = code; // the raw code, for keys squared does not name
    event.repeat = AKeyEvent_getRepeatCount( input ) > 0;

    if( action == AKEY_EVENT_ACTION_DOWN ) {
        event.type = Event::Type::KeyDown;
    } else if( action == AKEY_EVENT_ACTION_UP ) {
        event.type = Event::Type::KeyUp;
    } else {
        return 0;
    }

    platform.send( event );

    // What the key types, for a text field that asked for the keyboard. With
    // Ctrl, Alt or Meta held, a key that types a character (c, with Ctrl)
    // sends that character, without them, and the modifiers: a text field
    // leaves it, a terminal makes Ctrl-C of it (Widget::key_text). A key that
    // types something else with them held (AltGr's @ on a German keyboard)
    // sends that, as plain text.
    // Ctrl+V pastes (Ctrl+Shift+V too), in a terminal as everywhere else: the
    // clipboard as typed text, not the ^V a terminal would otherwise send.
    constexpr std::int32_t ctrl_held = AMETA_CTRL_ON | AMETA_CTRL_LEFT_ON | AMETA_CTRL_RIGHT_ON;
    constexpr std::int32_t alt_meta_held = AMETA_ALT_ON | AMETA_ALT_LEFT_ON | AMETA_ALT_RIGHT_ON |
                                           AMETA_META_ON | AMETA_META_LEFT_ON | AMETA_META_RIGHT_ON;
    const bool paste_keys =
        code == AKEYCODE_V && ( meta & ctrl_held ) != 0 && ( meta & alt_meta_held ) == 0;
    if( event.type == Event::Type::KeyDown && platform.text_input.active() && paste_keys ) {
        platform.paste();
    } else if( event.type == Event::Type::KeyDown && platform.text_input.active() ) {
        if( event.key == Key::enter ) {
            platform.text_input.entered();
        }
        constexpr std::int32_t held = AMETA_CTRL_ON | AMETA_CTRL_LEFT_ON | AMETA_CTRL_RIGHT_ON |
                                      AMETA_ALT_ON | AMETA_ALT_LEFT_ON | AMETA_ALT_RIGHT_ON |
                                      AMETA_META_ON | AMETA_META_LEFT_ON | AMETA_META_RIGHT_ON;
        const char32_t typed = platform.text.character( device, code, meta );
        const char32_t bare =
            ( meta & held ) != 0 ? platform.text.character( device, code, meta & ~held ) : typed;
        const auto printable = []( char32_t c ) { return c >= 0x20 && c != 0x7F; };
        Event text;
        text.type = Event::Type::TextInput;
        char32_t sent = 0;
        if( ( meta & held ) != 0 && ( typed == 0 || typed == bare ) && printable( bare ) ) {
            sent = bare;
            text.modifiers = event.modifiers;
        } else if( printable( typed ) ) {
            sent = typed;
            text.modifiers.shift = event.modifiers.shift;
        }
        if( sent != 0 ) {
            std::array<char, 4> utf8{};
            text.text.assign( utf8.data(), sq_android::encode_utf8( sent, utf8 ) );
            platform.send( text );
        }
    }

    // Back is a navigation action and also a request to leave. Send both and
    // let the application decide: a dialog consumes it, a main screen exits.
    const Navigation navigation = translate_navigation( code );
    if( navigation != Navigation::unknown && event.type == Event::Type::KeyDown ) {
        Event nav;
        nav.type = Event::Type::NavigationInput;
        nav.navigation = navigation;
        nav.modifiers = event.modifiers;
        platform.send( nav );
    }

    if( code == AKEYCODE_BACK && action == AKEY_EVENT_ACTION_UP ) {
        Event back;
        back.type = Event::Type::BackRequested;
        platform.send( back );
    }

    // Returning 1 for BACK stops Android closing the activity behind our back;
    // the application decides, through quit_requested(), and android_main
    // then finishes the activity. The volume keys are the system's: 0 lets
    // Android change the volume, which returning 1 for every key prevented.
    switch( code ) {
        case AKEYCODE_VOLUME_UP:
        case AKEYCODE_VOLUME_DOWN:
        case AKEYCODE_VOLUME_MUTE:
            return 0;
        default:
            return 1;
    }
}

int32_t on_input( android_app *app, AInputEvent *input )
{
    Platform &platform = platform_of( app );

    switch( AInputEvent_getType( input ) ) {
        case AINPUT_EVENT_TYPE_MOTION:
            return on_motion( platform, input );
        case AINPUT_EVENT_TYPE_KEY:
            return on_key( platform, input );
        default:
            return 0;
    }
}

} // namespace

/// The glue's entry point. Named by android_native_app_glue, not by us.
void android_main( android_app *app )
{
    SQ_LOGI( "starting" );

    // Heap-allocated because the glue's userData is a void*, and because
    // Platform holds the graphics context, which must be destroyed before this
    // function returns.
    auto platform = std::make_unique<Platform>( app );
    app->userData = platform.get();
    char process[128];
    process_name( process, sizeof( process ) );
    // Which build this is (sq.version): the app's and squared's versions and
    // commits as the build stamped them, and the library's build id, first in
    // every build's log, release too.
    {
        std::array<char, 160> line{};
        for( std::size_t i = 0; i < sq::version::line_count; ++i ) {
            const std::string_view text = sq::version::line( i, line );
            SQ_LOGI( "%.*s", static_cast<int>( text.size() ), text.data() );
        }
    }
    SQ_LOGI( "device: API %d, process %s", platform->api_level, process );
    if( platform->saved_state_size != 0 ) {
        SQ_LOGI( "saved state: %zu bytes: Android brings the activity back",
                 platform->saved_state_size );
    } else {
        SQ_LOGI( "saved state: none: a new launch" );
    }
    app->onAppCmd = on_command;
    app->onInputEvent = on_input;
    // Exit in the background service's notification wakes this thread.
    sq_android::background().set_glue( app->looper, &post_background, app->activity );

    // Releases everything the platform owns, once, on the way out. One place
    // rather than two copies in the loop below, so they cannot drift apart.
    const auto shut_down = [&] {
        SQ_LOGI( "shutting down" );
        platform->detach();
        platform->unwatch_wake();
        if( platform->created ) {
            if( platform->is_finishing() ) {
                platform->app.closing(); // for good: a swipe, not a new window to come
            }
            platform->app.dispose();
        }
        // After dispose: a quit stops the background service, through the pipe.
        sq_android::background().set_glue( nullptr, nullptr, nullptr );
        platform->text.destroy();
        platform->release_jni();
        app->userData = nullptr;
    };

    while( true ) {
        int events = 0;
        android_poll_source *source = nullptr;

        // Quitting does not happen by returning from android_main. That only
        // ends this thread: the activity stays on screen, frozen on its last
        // frame, and the back button appears to have done nothing.
        //
        // ANativeActivity_finish asks Android to close the activity. Android
        // then runs the ordinary teardown - pause, window gone, stop, destroy -
        // and the glue reports destroyRequested at the end of it. Only then is
        // it safe to return. Called once; finishing guards it.
        sq_android::background().drain_log( &background_log );
        // Exit, tapped in the background service's notification: a quit.
        if( sq_android::background().take_exit() && platform->created ) {
            Event quit;
            quit.type = Event::Type::QuitRequested;
            platform->send( quit );
        }
        if( !platform->finishing &&
            ( platform->quit_asked || ( platform->created && platform->app.quit_requested() ) ) ) {
            SQ_LOGI( "finishing" );
            platform->finishing = true;
            ANativeActivity_finish( app->activity );
        }
        if( !platform->finishing && platform->created && platform->app.take_background_request() ) {
            SQ_LOGI( "to the background" );
            platform->to_background();
        }

        // Block only when there is nothing to draw. With a live surface we
        // poll with a zero timeout and render continuously; without one - or
        // once finishing - we wait, so a closing or backgrounded app costs no
        // battery.
        // With a surface, the App says how long nothing will change
        // (Application::idle_wait): an idle screen sleeps until a touch, a
        // timer it asked for, or the model wakes it.
        int timeout = -1;
        bool sleeping = false;
        if( platform->surface_ready && !platform->finishing ) {
            timeout = platform->wait_milliseconds();
            sleeping = timeout != 0;
        }
#ifdef SQUARED_CONSOLE
        // A `dump` still running (from a terminal, the app idle or in the
        // background): wake for its next line every 16 ms, then sleep again.
        if( ( timeout < 0 || timeout > 16 ) && !platform->finishing &&
            platform->console.dumping() ) {
            timeout = 16;
            sleeping = platform->surface_ready;
        }
#endif

        // The destroy check sits outside the poll loop as well as inside it.
        // Inside alone is enough while ALooper_pollOnce blocks on a -1 timeout,
        // which it does on a device - but if it ever returns immediately with
        // nothing to report, an inside-only check never runs and the outer
        // loop spins at full CPU without ever noticing a destroy request.
        if( app->destroyRequested != 0 ) {
            shut_down();
            return;
        }

        while( ALooper_pollOnce( timeout, nullptr, &events,
                                 reinterpret_cast<void **>( &source ) ) >= 0 ) {
            if( sleeping ) {
                sleeping = false;
                platform->app.woke(); // the model no longer wakes this thread
                platform->catch_up();
            }
            if( source != nullptr ) {
                source->process( app, source );
            }

            if( app->destroyRequested != 0 ) {
                shut_down();
                return;
            }
            if( platform->surface_ready && !platform->finishing ) {
                break;
            }
        }
        if( sleeping ) {
            platform->app.woke();
            platform->catch_up(); // before a paste is typed, below
        }

#ifdef SQUARED_CONSOLE
        // One line of a `dump` a turn, drawn or not: the bridge sends what it
        // printed before the next, and no frame waits on a long group.
        platform->console.update();
        platform->telegraph_tools.update( sq::time::now() );
#ifdef SQUARED_BRIDGE_PORT
        platform->bridge.set_busy( platform->console.busy() );
#endif
#endif

        // A paste the UI thread took (SquaredActivity.dispatchKeyEvent),
        // typed before the frame that shows it.
        platform->take_keyboard_text();

        // Nothing is drawn once finishing: the application has said it is
        // done, and its last frame should be the one it chose.
        if( !platform->finishing ) {
            platform->frame();
        }
    }
}

/// The activity's entry, named in the manifest (android.app.func_name), on
/// Android's UI thread: the way to that thread for the glue's (UiThread,
/// above), then the glue's own entry, which starts android_main.
extern "C" JNIEXPORT void squared_on_create( ANativeActivity *activity, void *saved_state,
                                             size_t saved_state_size )
{
    for( UiThread &thread : ui_threads ) {
        if( thread.activity.load( std::memory_order_acquire ) != nullptr ) {
            continue;
        }
        std::array<int, 2> fds{};
        ALooper *looper = ALooper_forThread();
        if( looper == nullptr || pipe2( fds.data(), O_NONBLOCK | O_CLOEXEC ) != 0 ) {
            break;
        }
        thread.read_fd = fds[0];
        thread.write_fd = fds[1];
        if( ALooper_addFd( looper, thread.read_fd, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT,
                           on_ui_jobs, &thread ) != 1 ) {
            close( fds[0] );
            close( fds[1] );
            thread.read_fd = -1;
            thread.write_fd = -1;
            break;
        }
        thread.held = UiThread::unset;
        thread.activity.store( activity, std::memory_order_release );
        break;
    }
    // Running in the background (build.lua: background = true): the service's natives, once
    // a process, through this activity's class loader.
    static_cast<void>( sq_android::background().attach( activity ) );
    sq_android::background().set_last_exit( []() noexcept { process_app().exit(); } );
    // A paste, and the Paste key: SquaredActivity's dispatchKeyEvent.
    attach_keyboard( activity );
#ifdef SQUARED_TOOL_API
    // The tool API the sqterm-* commands ask Android through (sq.android),
    // once a process: installing, launching and opening from the shell.
    static_cast<void>( sq::android::start_tool_api( activity, { .app_name = SQUARED_TOOL_API } ) );
#endif
    ANativeActivity_onCreate( activity, saved_state, saved_state_size );
#ifdef SQUARED_TOOL_API
    // It follows onResume and onPause: Android shows an install's
    // confirmation only while the app is on screen.
    sq::android::watch_tool_api( activity );
#endif
    glue_on_destroy = activity->callbacks->onDestroy;
    activity->callbacks->onDestroy = squared_on_destroy;
}

/// sq::android::create_in (app.cppm): the place kept for the process, then
/// the activity's entry, as the manifest's.
void sq::android::create_in( ANativeActivity *activity, const void *saved_state,
                             std::size_t saved_state_size, const RunPlace &where ) noexcept
{
    const auto keep = []( std::span<char> into, std::string_view text ) {
        const std::size_t length = std::min( text.size(), into.size() - 1 );
        std::copy_n( text.begin(), length, into.begin() );
        into[length] = '\0';
    };
    keep( place.files, where.files );
    keep( place.assets, where.assets );
    keep( place.console_secret, where.console_secret );
    place.console_port = where.console_port;
    place.given = true;
    squared_on_create( activity, const_cast<void *>( saved_state ), saved_state_size );
}
