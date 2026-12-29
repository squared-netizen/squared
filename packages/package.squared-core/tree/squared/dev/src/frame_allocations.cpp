module;

#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h> // NOLINT(modernize-deprecated-headers): clock_gettime is POSIX
#include <unistd.h>
#include <unwind.h>

module sq.dev;

import sq.memory;
import std;

namespace sq::dev
{
namespace
{

// Which thread is being counted, and whether counting is on. Every allocation
// in the process reads these two, so they are atomics; only the counted thread
// writes the tallies below, so those are plain.
std::atomic<bool> g_armed{ false };
std::atomic<pthread_t> g_thread{};

FrameAllocations g_frame{};

// Reporting state, touched only by the thread that calls frame_end().
constexpr std::uint64_t kSummaryFrames = 120;
std::uint64_t g_frames = 0;
bool g_reported_first = false;
std::uint64_t g_window_frames = 0;
std::uint64_t g_window_allocating = 0;
FrameAllocations g_window{};
std::uint64_t g_window_worst = 0;

// What operator new holds now, on every thread, by the allocator's own
// measure of each block (malloc_usable_size): what squared and the application
// keep on the heap, told apart from the GPU driver's and the C library's
// direct malloc. Relaxed atomics: a figure to read, not to synchronise on.
std::atomic<std::uint64_t> g_live_bytes{ 0 };
std::atomic<std::uint64_t> g_live_blocks{ 0 };
std::atomic<std::uint64_t> g_peak_bytes{ 0 };

// Since the start, for report_allocations().
std::uint64_t g_allocating_frames = 0;
FrameAllocations g_total{};
std::uint64_t g_worst = 0;

// The budget, and frames over it: in this window, and since the start.
// Touched only by the counted thread, as the tallies above.
// NOLINTNEXTLINE(bugprone-throwing-static-initialization): constinit, so made at compile time
constinit FrameBudget g_budget{};
std::int64_t g_frame_started_ns = 0;
struct Over
{
        std::uint64_t time = 0;    ///< Frames over the time budget.
        std::uint64_t scratch = 0; ///< Frames over the scratch budget.
        std::chrono::nanoseconds worst_time{};
        std::uint64_t worst_scratch = 0;
};
Over g_window_over{};
Over g_over{};
bool g_reported_first_over = false;
std::uint64_t g_scratch_most = 0; ///< The most scratch any frame held.

/// This thread's CPU time: the frame's own work. A wait is not in it: the
/// GL driver blocking until a buffer is free (it does in render, before
/// present), a lock, a sleep. Wall time made every frame of a 60 Hz app
/// look 17 ms long, whatever it did.
std::int64_t thread_cpu_ns() noexcept
{
    timespec now{};
    static_cast<void>( ::clock_gettime( CLOCK_THREAD_CPUTIME_ID, &now ) );
    return ( static_cast<std::int64_t>( now.tv_sec ) * 1'000'000'000 ) + now.tv_nsec;
}

// Call sites. An allocation's site is the four innermost frames of the stack
// that called operator new, starting at its direct caller: enough to name
// both the container that grew and the code that grew it. Sites live in a
// fixed table, because recording them must not allocate either.
constexpr std::size_t kSiteFrames = 4;
constexpr std::size_t kSites = 128;
constexpr std::size_t kSkipLimit = 16;

struct Site
{
        std::array<std::uintptr_t, kSiteFrames> pcs{};
        std::uint64_t window_count = 0; ///< Allocations in the current window.
        std::uint64_t first_frame = 0;  ///< The frame it was first seen in.
        std::uint64_t last_frame = 0;   ///< The last frame it allocated in.
        std::uint64_t frames = 0;       ///< In how many frames it allocated.
        bool used = false;
        bool named = false; ///< Its "new site" line has been sent.
};

std::array<Site, kSites> g_sites{};
std::uint64_t g_unnamed = 0; ///< Allocations from sites that did not fit.
bool g_reported_full = false;
bool g_capturing = false; ///< Guards against an unwinder that allocates.

struct Capture
{
        std::uintptr_t caller;
        std::array<std::uintptr_t, kSiteFrames> pcs{};
        std::size_t found = 0;
        std::size_t skipped = 0;
};

// Walks outwards from here, skips this file's own frames (they end where
// operator new returns to its caller), then keeps the next kSiteFrames.
_Unwind_Reason_Code capture_step( _Unwind_Context *context, void *argument ) noexcept
{
    auto *capture = static_cast<Capture *>( argument );
    const std::uintptr_t pc = _Unwind_GetIP( context );
    if( capture->found == 0 && pc != capture->caller ) {
        return ++capture->skipped < kSkipLimit ? _URC_NO_REASON : _URC_END_OF_STACK;
    }
    capture->pcs[capture->found++] = pc;
    return capture->found < kSiteFrames ? _URC_NO_REASON : _URC_END_OF_STACK;
}

void record_site( std::uintptr_t caller ) noexcept
{
    if( g_capturing ) {
        return;
    }
    g_capturing = true;
    Capture capture{ caller };
    _Unwind_Backtrace( capture_step, &capture );
    if( capture.found == 0 ) {
        // The unwinder could not see the caller's frame: keep what is known.
        capture.pcs[0] = caller;
    }
    // Linear search: a frame allocates a handful of times, from a handful of
    // sites, and only in a development build.
    const std::uint64_t now = g_frames + 1;
    const auto start = [&]( Site &site ) {
        site = Site{};
        site.used = true;
        site.pcs = capture.pcs;
        site.window_count = 1;
        site.first_frame = now;
        site.last_frame = now;
        site.frames = 1;
        g_capturing = false;
    };
    for( Site &site : g_sites ) {
        if( site.used && site.pcs == capture.pcs ) {
            ++site.window_count;
            if( site.last_frame != now ) {
                site.last_frame = now;
                ++site.frames;
            }
            g_capturing = false;
            return;
        }
        if( !site.used ) {
            start( site );
            return;
        }
    }
    // The table is full: a site quiet in this window gives its place to the
    // new one, so a long play names what allocates now and not only what
    // allocated first (a start-up's one-off sites fill the table at once).
    for( Site &site : g_sites ) {
        if( site.window_count == 0 ) {
            start( site );
            return;
        }
    }
    ++g_unnamed;
    g_capturing = false;
}

/** @brief Count one allocation, and its site, if it comes from the counted thread. */
inline void count( std::size_t bytes, std::uintptr_t caller ) noexcept
{
    if( g_armed.load( std::memory_order_relaxed ) &&
        pthread_equal( g_thread.load( std::memory_order_relaxed ), pthread_self() ) != 0 ) {
        ++g_frame.count;
        g_frame.bytes += bytes;
        record_site( caller );
    }
}

// The caller of the function this is expanded in, as an integer. A macro and
// not a function: __builtin_return_address( 0 ) names the frame it is written
// in, so it has to be written in each operator new. #undef at the end of file.
#define SQ_DEV_CALLER reinterpret_cast<std::uintptr_t>( __builtin_return_address( 0 ) )

// Function names for a phone's log. dladdr reads only the dynamic symbol
// table, and the build hides every symbol it need not export, so it names
// almost nothing; the library file's own table (.symtab) names every
// function. The file is mapped once, on the first site in it, and kept for
// the process: a development build's cost. A library loaded straight from an
// APK (`base.apk!/lib/arm64-v8a/libgame.so`) is found inside the APK, where
// it is stored uncompressed. Reporting runs after frame_end(), so the little
// it allocates (the C library's, for the demangled name) is not counted.

std::uint16_t read16( const unsigned char *at ) noexcept
{
    std::uint16_t value = 0;
    std::memcpy( &value, at, sizeof( value ) );
    return value;
}

std::uint32_t read32( const unsigned char *at ) noexcept
{
    std::uint32_t value = 0;
    std::memcpy( &value, at, sizeof( value ) );
    return value;
}

/// The whole file, mapped read-only; null when it will not open.
const unsigned char *map_file( const char *path, std::size_t &size ) noexcept
{
    const int fd = ::open( path, O_RDONLY | O_CLOEXEC );
    if( fd < 0 ) {
        return nullptr;
    }
    struct stat info{};
    if( ::fstat( fd, &info ) != 0 || info.st_size <= 0 ) {
        ::close( fd );
        return nullptr;
    }
    size = static_cast<std::size_t>( info.st_size );
    void *mapped = ::mmap( nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0 );
    ::close( fd );
    return mapped == MAP_FAILED ? nullptr : static_cast<const unsigned char *>( mapped );
}

/// A stored (uncompressed) entry of a zip, by its name; null when absent.
const unsigned char *zip_entry( const unsigned char *zip, std::size_t size, std::string_view name,
                                std::size_t &entry_size ) noexcept
{
    constexpr std::size_t end_record = 22;
    if( size < end_record ) {
        return nullptr;
    }
    // The end record is the last 22 bytes, unless a comment (at most 64 KB) follows it.
    const std::size_t lowest = size > end_record + 65535 ? size - end_record - 65535 : 0;
    const unsigned char *end = nullptr;
    for( std::size_t at = size - end_record + 1; at-- > lowest; ) {
        if( read32( zip + at ) == 0x06054b50U ) {
            end = zip + at;
            break;
        }
    }
    if( end == nullptr ) {
        return nullptr;
    }
    const std::size_t entries = read16( end + 10 );
    std::size_t at = read32( end + 16 );
    for( std::size_t entry = 0; entry < entries; ++entry ) {
        if( at + 46 > size || read32( zip + at ) != 0x02014b50U ) {
            return nullptr;
        }
        const unsigned char *header = zip + at;
        const std::size_t name_size = read16( header + 28 );
        const std::size_t skip = name_size + read16( header + 30 ) + read16( header + 32 );
        if( at + 46 + name_size > size ) {
            return nullptr;
        }
        const std::string_view entry_name( reinterpret_cast<const char *>( header + 46 ),
                                           name_size );
        if( entry_name == name ) {
            const std::size_t local = read32( header + 42 );
            if( read16( header + 10 ) != 0 || local + 30 > size ||
                read32( zip + local ) != 0x04034b50U ) {
                return nullptr; // compressed, or not where it says
            }
            const std::size_t data =
                local + 30 + read16( zip + local + 26 ) + read16( zip + local + 28 );
            entry_size = read32( header + 20 );
            return data + entry_size <= size ? zip + data : nullptr;
        }
        at += 46 + skip;
    }
    return nullptr;
}

/// A library's .symtab and its names, found in its ELF image.
struct Symbols
{
        const char *path = nullptr; ///< dladdr's dli_fname, which stays put.
        const unsigned char *table = nullptr;
        std::size_t count = 0;
        const char *names = nullptr;
        std::size_t names_size = 0;
};

std::array<Symbols, 8> g_libraries{};

void read_symbols( const unsigned char *image, std::size_t size, Symbols &out ) noexcept
{
#if UINTPTR_MAX == UINT64_MAX
    Elf64_Ehdr header{};
    if( size < sizeof( header ) ) {
        return;
    }
    std::memcpy( &header, image, sizeof( header ) );
    if( std::memcmp( header.e_ident, ELFMAG, SELFMAG ) != 0 ||
        header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_shentsize != sizeof( Elf64_Shdr ) ||
        header.e_shoff + std::uint64_t{ header.e_shnum } * sizeof( Elf64_Shdr ) > size ) {
        return;
    }
    const auto section = [&]( std::size_t index ) {
        Elf64_Shdr result{};
        std::memcpy( &result, image + header.e_shoff + index * sizeof( Elf64_Shdr ),
                     sizeof( result ) );
        return result;
    };
    for( std::size_t index = 0; index < header.e_shnum; ++index ) {
        const Elf64_Shdr table = section( index );
        if( table.sh_type != SHT_SYMTAB || table.sh_link >= header.e_shnum ||
            table.sh_offset + table.sh_size > size ) {
            continue;
        }
        const Elf64_Shdr names = section( table.sh_link );
        if( names.sh_offset + names.sh_size > size ) {
            continue;
        }
        out.table = image + table.sh_offset;
        out.count = table.sh_size / sizeof( Elf64_Sym );
        out.names = reinterpret_cast<const char *>( image + names.sh_offset );
        out.names_size = names.sh_size;
        return;
    }
#else
    static_cast<void>( image );
    static_cast<void>( size );
    static_cast<void>( out );
#endif
}

/// The symbols of the library at `path`, read on first use; null when it has none.
const Symbols *symbols_of( const char *path ) noexcept
{
    for( Symbols &library : g_libraries ) {
        if( library.path == path ||
            ( library.path != nullptr && std::strcmp( library.path, path ) == 0 ) ) {
            return library.table != nullptr ? &library : nullptr;
        }
        if( library.path != nullptr ) {
            continue;
        }
        library.path = path; // tried, whether or not it has a table
        const std::string_view whole( path );
        const std::size_t bang = whole.find( "!/" );
        std::size_t size = 0;
        if( bang == std::string_view::npos ) {
            if( const unsigned char *image = map_file( path, size ) ) {
                read_symbols( image, size, library );
            }
        } else if( bang < 4096 ) {
            std::array<char, 4097> apk{};
            std::memcpy( apk.data(), path, bang );
            if( const unsigned char *zip = map_file( apk.data(), size ) ) {
                std::size_t image_size = 0;
                if( const unsigned char *image =
                        zip_entry( zip, size, whole.substr( bang + 2 ), image_size ) ) {
                    read_symbols( image, image_size, library );
                }
            }
        }
        return library.table != nullptr ? &library : nullptr;
    }
    return nullptr; // more libraries than the table holds
}

/// The function holding `offset` in the library, and where it starts; false when none.
bool function_at( const Symbols &library, std::uintptr_t offset, std::string_view &name,
                  std::uintptr_t &start ) noexcept
{
#if UINTPTR_MAX == UINT64_MAX
    for( std::size_t index = 0; index < library.count; ++index ) {
        Elf64_Sym symbol{};
        std::memcpy( &symbol, library.table + index * sizeof( symbol ), sizeof( symbol ) );
        if( ELF64_ST_TYPE( symbol.st_info ) != STT_FUNC || symbol.st_size == 0 ||
            offset < symbol.st_value || offset - symbol.st_value >= symbol.st_size ||
            symbol.st_name >= library.names_size ) {
            continue;
        }
        const char *text = library.names + symbol.st_name;
        name = std::string_view( text, ::strnlen( text, library.names_size - symbol.st_name ) );
        start = static_cast<std::uintptr_t>( symbol.st_value );
        return true;
    }
#else
    static_cast<void>( library );
    static_cast<void>( offset );
    static_cast<void>( name );
    static_cast<void>( start );
#endif
    return false;
}

/// A demangled name made short: no arguments, no template arguments, the
/// last two parts (`PlayView::draw_cell_thing`); at most 63 characters.
std::size_t short_name( std::string_view name, std::span<char> out ) noexcept
{
    // Demangling allocates with malloc, which is not counted; a name that
    // does not demangle (C, or not mangled) is shown as it is.
    std::array<char, 512> mangled{};
    const std::size_t take = std::min( name.size(), mangled.size() - 1 );
    std::memcpy( mangled.data(), name.data(), take );
    int status = 0;
    char *demangled = abi::__cxa_demangle( mangled.data(), nullptr, nullptr, &status );
    const std::string_view full = demangled != nullptr ? std::string_view( demangled )
                                                       : std::string_view( mangled.data(), take );
    // Strip template arguments, "(anonymous namespace)::" and a template's
    // return type, and stop at the argument list, at depth 0.
    std::array<char, 512> plain{};
    std::size_t length = 0;
    int depth = 0;
    constexpr std::string_view anonymous = "(anonymous namespace)::";
    for( std::size_t at = 0; at < full.size(); ++at ) {
        const char c = full[at];
        if( full.substr( at ).starts_with( anonymous ) ) {
            at += anonymous.size() - 1;
            continue;
        }
        if( c == ' ' && depth == 0 &&
            !std::string_view( plain.data(), length ).ends_with( "operator" ) ) {
            length = 0; // what came before was the return type
            continue;
        }
        if( c == '<' &&
            !( length >= 8 && std::string_view( plain.data(), length ).ends_with( "operator" ) ) ) {
            ++depth;
            continue;
        }
        if( c == '>' && depth > 0 ) {
            --depth;
            continue;
        }
        if( depth > 0 ) {
            continue;
        }
        if( c == '(' && length > 0 ) {
            break;
        }
        if( length + 1 < plain.size() ) {
            plain[length++] = c;
        }
    }
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): __cxa_demangle's buffer is the C library's
    std::free( demangled );
    // The last two parts.
    std::string_view kept( plain.data(), length );
    const std::size_t last = kept.rfind( "::" );
    if( last != std::string_view::npos && last > 0 ) {
        const std::size_t before = kept.rfind( "::", last - 1 );
        if( before != std::string_view::npos ) {
            kept.remove_prefix( before + 2 );
        }
    }
    const std::size_t size = std::min( kept.size(), out.size() );
    std::memcpy( out.data(), kept.data(), size );
    return size;
}

/** @brief A short line built in place: integers through to_chars, no allocation. */
struct Report
{
        char text[1024];
        std::size_t length = 0;

        void add( std::string_view part ) noexcept
        {
            for( const char c : part ) {
                if( length == sizeof( text ) ) {
                    return;
                }
                text[length++] = c;
            }
        }
        void add( std::uint64_t value, int base = 10 ) noexcept
        {
            char digits[24];
            const auto result = std::to_chars( digits, digits + sizeof( digits ), value, base );
            add( std::string_view( digits, static_cast<std::size_t>( result.ptr - digits ) ) );
        }
        /// A program counter as `name+0xoffset` within its function, or
        /// `0xoffset` in its library (the form addr2line takes) when no
        /// name is known; the library's file name before it when it is not
        /// `library`, the line's first, which the caller names once.
        void add_frame( std::uintptr_t pc, const char *library ) noexcept
        {
            Dl_info info{};
            // NOLINTNEXTLINE(performance-no-int-to-ptr): a program counter is an address held as an integer
            if( ::dladdr( reinterpret_cast<const void *>( pc ), &info ) == 0 ||
                info.dli_fbase == nullptr || info.dli_fname == nullptr ) {
                add( "? 0x" );
                add( pc, 16 );
                return;
            }
            if( library == nullptr || std::strcmp( library, info.dli_fname ) != 0 ) {
                add( file_name( info.dli_fname ) );
                add( " " );
            }
            const std::uintptr_t offset = pc - reinterpret_cast<std::uintptr_t>( info.dli_fbase );
            std::string_view name;
            std::uintptr_t start = 0;
            if( const Symbols *symbols = symbols_of( info.dli_fname );
                symbols != nullptr && function_at( *symbols, offset, name, start ) ) {
                add_name( name, offset - start );
                return;
            }
            // The nearest exported symbol, when the library exports one.
            if( info.dli_sname != nullptr && info.dli_saddr != nullptr ) {
                add_name( info.dli_sname, pc - reinterpret_cast<std::uintptr_t>( info.dli_saddr ) );
                return;
            }
            add( "0x" );
            add( offset, 16 );
        }
        void add_name( std::string_view name, std::uintptr_t within ) noexcept
        {
            std::array<char, 63> shortened{};
            add( std::string_view( shortened.data(), short_name( name, shortened ) ) );
            add( "+0x" );
            add( within, 16 );
        }
        static std::string_view file_name( std::string_view path ) noexcept
        {
            const std::size_t slash = path.rfind( '/' );
            return slash == std::string_view::npos ? path : path.substr( slash + 1 );
        }
        void send() const noexcept { log_line( std::string_view( text, length ) ); }
};

/** @brief The "site" line for g_sites[index]. */
void report_site( std::size_t index ) noexcept
{
    const Site &site = g_sites[index];
    Report line;
    line.add( "alloc: site " );
    line.add( index + 1 );
    line.add( " (frame " );
    line.add( site.first_frame );
    line.add( "):" );
    // The innermost frame's library is named once, in front.
    Dl_info first{};
    // NOLINTNEXTLINE(performance-no-int-to-ptr): a program counter is an address held as an integer
    const char *library = ::dladdr( reinterpret_cast<const void *>( site.pcs[0] ), &first ) != 0
                              ? first.dli_fname
                              : nullptr;
    if( library != nullptr ) {
        line.add( " " );
        line.add( Report::file_name( library ) );
        line.add( ":" );
    }
    for( std::size_t frame = 0; frame < kSiteFrames && site.pcs[frame] != 0; ++frame ) {
        line.add( frame == 0 ? " " : " < " );
        line.add_frame( site.pcs[frame], library );
    }
    line.send();
}

/** @brief "new site" lines for sites first seen since the last call. */
void report_new_sites() noexcept
{
    for( std::size_t index = 0; index < kSites; ++index ) {
        Site &site = g_sites[index];
        // Named once it allocates in a second frame: a start-up's one-off
        // sites are counted, not each given a line.
        if( !site.used || site.named || site.frames < 2 ) {
            continue;
        }
        site.named = true;
        report_site( index );
    }
    if( g_unnamed != 0 && !g_reported_full ) {
        g_reported_full = true;
        Report line;
        line.add( "alloc: the site table is full (" );
        line.add( kSites );
        line.add( "); a new site takes the place of one quiet this window" );
        line.send();
    }
}

/** @brief The window's busiest sites, most allocations first: "site:count". */
void report_window_sites() noexcept
{
    Report line;
    line.add( "alloc: by site:" );
    std::uint64_t ceiling = UINT64_MAX;
    // At most eight entries, each found by a pass for the next-largest count:
    // no sort and no copy of the table.
    for( int shown = 0; shown < 8; ++shown ) {
        std::size_t best = kSites;
        for( std::size_t index = 0; index < kSites; ++index ) {
            const Site &site = g_sites[index];
            if( site.used && site.named && site.window_count != 0 && site.window_count < ceiling &&
                ( best == kSites || site.window_count > g_sites[best].window_count ) ) {
                best = index;
            }
        }
        if( best == kSites ) {
            break;
        }
        ceiling = g_sites[best].window_count;
        // Every site with this count, in table order.
        for( std::size_t index = 0; index < kSites; ++index ) {
            if( g_sites[index].used && g_sites[index].named &&
                g_sites[index].window_count == ceiling ) {
                line.add( " " );
                line.add( index + 1 );
                line.add( ":" );
                line.add( ceiling );
            }
        }
    }
    // Sites that allocated in one frame only, so far: start-up work.
    std::uint64_t once = 0;
    for( const Site &site : g_sites ) {
        once += site.used && !site.named ? site.window_count : 0;
    }
    if( once != 0 ) {
        line.add( " once:" );
        line.add( once );
    }
    if( g_unnamed != 0 ) {
        line.add( " unnamed:" );
        line.add( g_unnamed );
    }
    line.send();
}

void report( const FrameAllocations &frame ) noexcept
{
    ++g_window_frames;
    if( frame.count != 0 ) {
        ++g_allocating_frames;
        g_total.count += frame.count;
        g_total.bytes += frame.bytes;
        g_worst = frame.count > g_worst ? frame.count : g_worst;
        ++g_window_allocating;
        g_window.count += frame.count;
        g_window.bytes += frame.bytes;
        if( frame.count > g_window_worst ) {
            g_window_worst = frame.count;
        }
        if( !g_reported_first ) {
            g_reported_first = true;
            Report line;
            line.add( "alloc: frame " );
            line.add( g_frames );
            line.add( ": " );
            line.add( frame.count );
            line.add( " allocations, " );
            line.add( frame.bytes );
            line.add( " bytes (the first frame that allocated)" );
            line.send();
        }
    }
    if( g_window_frames < kSummaryFrames ) {
        return;
    }
    if( g_window_allocating != 0 ) {
        Report line;
        line.add( "alloc: " );
        line.add( g_window_allocating );
        line.add( " of the last " );
        line.add( g_window_frames );
        line.add( " frames allocated: " );
        line.add( g_window.count );
        line.add( " allocations, " );
        line.add( g_window.bytes );
        line.add( " bytes; most in one frame: " );
        line.add( g_window_worst );
        line.send();
        report_window_sites();
    }
    for( Site &site : g_sites ) {
        site.window_count = 0;
    }
    g_unnamed = 0;
    g_window_frames = 0;
    g_window_allocating = 0;
    g_window = {};
    g_window_worst = 0;
}

/// A duration in whole milliseconds, and tenths under ten.
void add_milliseconds( Report &line, std::chrono::nanoseconds time ) noexcept
{
    const auto tenths = static_cast<std::uint64_t>( time.count() / 100'000 );
    line.add( tenths / 10 );
    if( tenths < 100 ) {
        line.add( "." );
        line.add( tenths % 10 );
    }
    line.add( " ms" );
}

void add_over( Report &line, const Over &over ) noexcept
{
    line.add( over.time );
    line.add( " on time (most " );
    add_milliseconds( line, over.worst_time );
    line.add( "), " );
    line.add( over.scratch );
    line.add( " on scratch (most " );
    line.add( over.worst_scratch / 1024 );
    line.add( " KB)" );
}

/** @brief Frames over the budget: the first at once, then a summary a window. */
void report_budget( const FrameAllocations &frame ) noexcept
{
    g_scratch_most = std::max( g_scratch_most, frame.scratch );
    const bool slow = frame.time > g_budget.time;
    const bool big = frame.scratch > g_budget.scratch;
    for( Over *over : { &g_window_over, &g_over } ) {
        if( slow ) {
            ++over->time;
            over->worst_time = std::max( over->worst_time, frame.time );
        }
        if( big ) {
            ++over->scratch;
            over->worst_scratch = std::max( over->worst_scratch, frame.scratch );
        }
    }
    if( ( slow || big ) && !g_reported_first_over ) {
        g_reported_first_over = true;
        Report line;
        line.add( "budget: frame " );
        line.add( g_frames );
        line.add( ": " );
        add_milliseconds( line, frame.time );
        line.add( ", " );
        line.add( frame.scratch / 1024 );
        line.add( " KB scratch (the first frame over its budget of " );
        add_milliseconds( line, g_budget.time );
        line.add( ", " );
        line.add( g_budget.scratch / 1024 );
        line.add( " KB)" );
        line.send();
    }
    // report() has just closed a window: this one closes with it.
    if( g_window_frames != 0 ) {
        return;
    }
    if( g_window_over.time != 0 || g_window_over.scratch != 0 ) {
        Report line;
        line.add( "budget: over in the last " );
        line.add( kSummaryFrames );
        line.add( " frames: " );
        add_over( line, g_window_over );
        line.send();
    }
    g_window_over = {};
}

/** @brief What operator new does when malloc fails: the new handler, then bad_alloc. */
[[noreturn]] void out_of_memory()
{
#if defined( __cpp_exceptions )
    throw std::bad_alloc();
#else
    std::abort();
#endif
}

// The replacements below allocate with malloc and posix_memalign and release
// with free: the one place in squared that does, because a replacement
// operator new is where the heap is reached at all. Rules and checks that
// forbid it elsewhere are suppressed here, and only here.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

/// Count a block operator new hands out; returns it.
void *hold( void *memory ) noexcept
{
    if( memory != nullptr ) {
        const std::uint64_t size = ::malloc_usable_size( memory );
        const std::uint64_t now = g_live_bytes.fetch_add( size, std::memory_order_relaxed ) + size;
        g_live_blocks.fetch_add( 1, std::memory_order_relaxed );
        std::uint64_t peak = g_peak_bytes.load( std::memory_order_relaxed );
        while( now > peak &&
               !g_peak_bytes.compare_exchange_weak( peak, now, std::memory_order_relaxed ) ) {
        }
    }
    return memory;
}

void *allocate( std::size_t bytes, std::uintptr_t caller )
{
    count( bytes, caller );
    const std::size_t asked = bytes == 0 ? 1 : bytes;
    for( ;; ) {
        if( void *memory = std::malloc( asked ) ) {
            return hold( memory );
        }
        const std::new_handler handler = std::get_new_handler();
        if( handler == nullptr ) {
            out_of_memory();
        }
        handler();
    }
}

void *allocate( std::size_t bytes, std::size_t alignment, std::uintptr_t caller )
{
    count( bytes, caller );
    const std::size_t asked = bytes == 0 ? 1 : bytes;
    const std::size_t align = alignment < sizeof( void * ) ? sizeof( void * ) : alignment;
    for( ;; ) {
        void *memory = nullptr;
        if( ::posix_memalign( &memory, align, asked ) == 0 ) {
            return hold( memory );
        }
        const std::new_handler handler = std::get_new_handler();
        if( handler == nullptr ) {
            out_of_memory();
        }
        handler();
    }
}

void *allocate_nothrow( std::size_t bytes, std::uintptr_t caller ) noexcept
{
    count( bytes, caller );
    return hold( std::malloc( bytes == 0 ? 1 : bytes ) );
}

void *allocate_nothrow( std::size_t bytes, std::size_t alignment, std::uintptr_t caller ) noexcept
{
    count( bytes, caller );
    void *memory = nullptr;
    const std::size_t align = alignment < sizeof( void * ) ? sizeof( void * ) : alignment;
    return hold( ::posix_memalign( &memory, align, bytes == 0 ? 1 : bytes ) == 0 ? memory
                                                                                 : nullptr );
}

void release( void *memory ) noexcept
{
    if( memory != nullptr ) {
        g_live_bytes.fetch_sub( ::malloc_usable_size( memory ), std::memory_order_relaxed );
        g_live_blocks.fetch_sub( 1, std::memory_order_relaxed );
    }
    std::free( memory );
}

// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

} // namespace

void set_frame_budget( const FrameBudget &budget ) noexcept
{
    g_budget = budget;
}

FrameBudget frame_budget() noexcept
{
    return g_budget;
}

void frame_begin() noexcept
{
    g_frame = {};
    g_frame_started_ns = thread_cpu_ns();
    g_thread.store( pthread_self(), std::memory_order_relaxed );
    g_armed.store( true, std::memory_order_release );
}

FrameAllocations frame_end() noexcept
{
    if( !g_armed.load( std::memory_order_acquire ) ||
        pthread_equal( g_thread.load( std::memory_order_relaxed ), pthread_self() ) == 0 ) {
        return {};
    }
    g_armed.store( false, std::memory_order_release );
    FrameAllocations frame = g_frame;
    frame.time = std::chrono::nanoseconds( thread_cpu_ns() - g_frame_started_ns );
    // The frame's scratch: taken back when it started (App::update), so its
    // peak is this frame's.
    frame.scratch = scratch().peak();
    ++g_frames;
    report_new_sites();
    report( frame );
    report_budget( frame );
    return frame;
}

void report_allocations() noexcept
{
    Report line;
    line.add( "alloc: " );
    line.add( g_frames );
    line.add( " frames counted, " );
    line.add( g_allocating_frames );
    line.add( " allocated: " );
    line.add( g_total.count );
    line.add( " allocations, " );
    line.add( g_total.bytes );
    line.add( " bytes; most in one frame: " );
    line.add( g_worst );
    line.send();
    Report held;
    held.add( "alloc: operator new holds " );
    held.add( g_live_bytes.load( std::memory_order_relaxed ) / 1024 );
    held.add( " KB in " );
    held.add( g_live_blocks.load( std::memory_order_relaxed ) );
    held.add( " blocks now (peak " );
    held.add( g_peak_bytes.load( std::memory_order_relaxed ) / 1024 );
    held.add( " KB), every thread" );
    held.send();
    Report scratch_line;
    scratch_line.add( "scratch: a frame held " );
    scratch_line.add( g_scratch_most / 1024 );
    scratch_line.add( " KB at most; this thread's holds " );
    scratch_line.add( scratch().committed() / 1024 );
    scratch_line.add( " KB of memory now" );
    scratch_line.send();
    Report budget;
    budget.add( "budget: " );
    add_milliseconds( budget, g_budget.time );
    budget.add( " and " );
    budget.add( g_budget.scratch / 1024 );
    budget.add( " KB of scratch a frame; frames over since the start: " );
    add_over( budget, g_over );
    budget.send();
    for( std::size_t index = 0; index < kSites; ++index ) {
        if( g_sites[index].used ) {
            report_site( index );
        }
    }
}

} // namespace sq::dev

// Replacement allocation functions ([new.delete]). Default visibility, because
// the build hides symbols by default and these have to reach the whole
// process: a shared libc++ resolves its own calls to operator new to these.
// extern "C++": they replace the global ones, so they belong to the global
// module, not to sq.dev, in whose unit they are written.
extern "C++" {

[[gnu::visibility( "default" )]] void *operator new( std::size_t bytes )
{
    return sq::dev::allocate( bytes, SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new[]( std::size_t bytes )
{
    return sq::dev::allocate( bytes, SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new( std::size_t bytes, std::align_val_t alignment )
{
    return sq::dev::allocate( bytes, static_cast<std::size_t>( alignment ), SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new[]( std::size_t bytes,
                                                       std::align_val_t alignment )
{
    return sq::dev::allocate( bytes, static_cast<std::size_t>( alignment ), SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new( std::size_t bytes,
                                                     const std::nothrow_t & ) noexcept
{
    return sq::dev::allocate_nothrow( bytes, SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new[]( std::size_t bytes,
                                                       const std::nothrow_t & ) noexcept
{
    return sq::dev::allocate_nothrow( bytes, SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *operator new( std::size_t bytes, std::align_val_t alignment,
                                                     const std::nothrow_t & ) noexcept
{
    return sq::dev::allocate_nothrow( bytes, static_cast<std::size_t>( alignment ), SQ_DEV_CALLER );
}
[[gnu::visibility( "default" )]] void *
operator new[]( std::size_t bytes, std::align_val_t alignment, const std::nothrow_t & ) noexcept
{
    return sq::dev::allocate_nothrow( bytes, static_cast<std::size_t>( alignment ), SQ_DEV_CALLER );
}

[[gnu::visibility( "default" )]] void operator delete( void *memory ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete( void *memory, std::size_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory, std::size_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete( void *memory, std::align_val_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory, std::align_val_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete( void *memory, std::size_t,
                                                       std::align_val_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory, std::size_t,
                                                         std::align_val_t ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete( void *memory,
                                                       const std::nothrow_t & ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory,
                                                         const std::nothrow_t & ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete( void *memory, std::align_val_t,
                                                       const std::nothrow_t & ) noexcept
{
    sq::dev::release( memory );
}
[[gnu::visibility( "default" )]] void operator delete[]( void *memory, std::align_val_t,
                                                         const std::nothrow_t & ) noexcept
{
    sq::dev::release( memory );
}

#undef SQ_DEV_CALLER

} // extern "C++"
