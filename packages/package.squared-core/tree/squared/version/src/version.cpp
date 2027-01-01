// sq.version: the stamp, read through a weak symbol, and the build id, read
// from the library's own ELF notes.

module;

#include <link.h>
#include <stdio.h>

// What build/version.lua writes (its source() says the same, field for field;
// version_stamped_test builds one and reads it back). Declared weak, so a
// library linked without the stamp still links: its address is then null.
extern "C" {
struct sq_version_stamp_v1
{
        int format;
        const char *app;
        const char *app_version;
        const char *stage;
        const char *app_commit;
        const char *squared_version;
        const char *squared_commit;
        const char *sqmake;
        const char *mode;
};
[[gnu::weak, gnu::visibility( "hidden" )]] extern const sq_version_stamp_v1 sq_version_stamp_data;
}

module sq.version;

import std;

namespace sq::version
{
namespace
{

constexpr int stamp_format = 1;

const sq_version_stamp_v1 *data() noexcept
{
    const sq_version_stamp_v1 *d = &sq_version_stamp_data;
    return d != nullptr && d->format == stamp_format ? d : nullptr;
}

std::string_view text( const char *s ) noexcept
{
    return s != nullptr && s[0] != '\0' ? std::string_view( s ) : std::string_view( "?" );
}

// The build id: the NT_GNU_BUILD_ID note of the object this function is in.
struct BuildId
{
        std::array<char, 129> hex{}; // up to 64 bytes of id
        std::size_t size = 0;
};

struct Search
{
        std::uintptr_t address = 0;
        BuildId *out = nullptr;
};

void read_note( const ElfW( Phdr ) & segment, std::uintptr_t base, BuildId &out ) noexcept
{
    // NOLINTNEXTLINE(performance-no-int-to-ptr): the loader gives a library's base as an integer
    const auto *at = reinterpret_cast<const unsigned char *>( base + segment.p_vaddr );
    const unsigned char *const end = at + segment.p_memsz;
    while( end - at >= static_cast<std::ptrdiff_t>( sizeof( ElfW( Nhdr ) ) ) ) {
        ElfW( Nhdr ) note{};
        std::memcpy( &note, at, sizeof( note ) );
        const unsigned char *const name = at + sizeof( ElfW( Nhdr ) );
        const unsigned char *const desc = name + ( ( note.n_namesz + 3U ) & ~3U );
        const unsigned char *const next = desc + ( ( note.n_descsz + 3U ) & ~3U );
        if( next > end ) {
            return;
        }
        if( note.n_type == NT_GNU_BUILD_ID && note.n_namesz == 4 &&
            std::memcmp( name, "GNU", 4 ) == 0 ) {
            constexpr std::string_view digits = "0123456789abcdef";
            const std::size_t count =
                std::min<std::size_t>( note.n_descsz, ( out.hex.size() - 1 ) / 2 );
            for( std::size_t i = 0; i < count; ++i ) {
                out.hex[i * 2] = digits[desc[i] >> 4U];
                out.hex[( i * 2 ) + 1] = digits[desc[i] & 0xFU];
            }
            out.size = count * 2;
            return;
        }
        at = next;
    }
}

int visit( dl_phdr_info *info, std::size_t /*size*/, void *context ) noexcept
{
    auto &search = *static_cast<Search *>( context );
    bool mine = false;
    for( ElfW( Half ) i = 0; i < info->dlpi_phnum && !mine; ++i ) {
        const ElfW( Phdr ) &segment = info->dlpi_phdr[i];
        const std::uintptr_t start = info->dlpi_addr + segment.p_vaddr;
        mine = segment.p_type == PT_LOAD && search.address >= start &&
               search.address < start + segment.p_memsz;
    }
    if( !mine ) {
        return 0;
    }
    for( ElfW( Half ) i = 0; i < info->dlpi_phnum && search.out->size == 0; ++i ) {
        if( info->dlpi_phdr[i].p_type == PT_NOTE ) {
            read_note( info->dlpi_phdr[i], info->dlpi_addr, *search.out );
        }
    }
    return 1;
}

BuildId read_build_id() noexcept
{
    BuildId id{};
    Search search{ .address = reinterpret_cast<std::uintptr_t>( &read_note ), .out = &id };
    ::dl_iterate_phdr( visit, &search );
    return id;
}

// A commit or an id cut to `n` characters for a line; "?" stays "?".
std::string_view first( std::string_view s, std::size_t n ) noexcept
{
    return s.substr( 0, std::min( s.size(), n ) );
}

int length( std::string_view s ) noexcept
{
    return static_cast<int>( std::min<std::size_t>( s.size(), 256 ) );
}

} // namespace

bool stamped() noexcept
{
    return data() != nullptr;
}

Stamp stamp() noexcept
{
    const sq_version_stamp_v1 *d = data();
    if( d == nullptr ) {
        return {};
    }
    return { .app = text( d->app ),
             .app_version = text( d->app_version ),
             .stage = text( d->stage ),
             .app_commit = text( d->app_commit ),
             .squared_version = text( d->squared_version ),
             .squared_commit = text( d->squared_commit ),
             .sqmake = text( d->sqmake ),
             .mode = text( d->mode ) };
}

std::string_view build_id() noexcept
{
    static const BuildId id = read_build_id();
    return { id.hex.data(), id.size };
}

std::string_view line( std::size_t index, std::span<char> out ) noexcept
{
    if( index >= line_count || out.empty() ) {
        return {};
    }
    const Stamp s = stamp();
    const std::string_view id =
        build_id().empty() ? std::string_view( "none" ) : first( build_id(), 12 );
    int written = 0;
    if( index == 0 && !stamped() ) {
        written = std::snprintf(
            out.data(), out.size(),
            "version: not stamped (built without squared's build/version.lua), build %.*s",
            length( id ), id.data() );
    } else if( index == 0 ) {
        const std::string_view commit = first( s.app_commit, 7 );
        // An app whose manifest names no stage has none to say: not a "?".
        const std::string_view stage = s.stage == "?" ? std::string_view() : s.stage;
        written = std::snprintf(
            out.data(), out.size(), "version: %.*s %.*s%s%.*s, %.*s, commit %.*s, build %.*s",
            length( s.app ), s.app.data(), length( s.app_version ), s.app_version.data(),
            stage.empty() ? "" : " ", length( stage ), stage.data(), length( s.mode ),
            s.mode.data(), length( commit ), commit.data(), length( id ), id.data() );
    } else {
        const std::string_view commit = first( s.squared_commit, 7 );
        written = std::snprintf(
            out.data(), out.size(), "version: squared %.*s, commit %.*s; sqmake %.*s",
            length( s.squared_version ), s.squared_version.data(), length( commit ), commit.data(),
            length( s.sqmake ), s.sqmake.data() );
    }
    if( written <= 0 ) {
        return {};
    }
    return { out.data(), std::min( static_cast<std::size_t>( written ), out.size() - 1 ) };
}

} // namespace sq::version
