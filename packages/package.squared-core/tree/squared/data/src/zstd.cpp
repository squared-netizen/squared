module;

#include <zstd.h>

module sq.data;

import std;

namespace sq::data
{

namespace
{

struct DecompressFree
{
        void operator()( ZSTD_DCtx *context ) const noexcept { ZSTD_freeDCtx( context ); }
};

std::uint32_t saturated( std::size_t n ) noexcept
{
    return static_cast<std::uint32_t>( std::min<std::size_t>( n, 0xFFFF'FFFFU ) );
}

std::unexpected<ZstdError> failed( ZstdErrorCode code, std::size_t at = 0,
                                   std::size_t zstd_result = 0 ) noexcept
{
    const auto system =
        zstd_result == 0 ? 0 : static_cast<std::int32_t>( ZSTD_getErrorCode( zstd_result ) );
    return std::unexpected( ZstdError{ code, system, saturated( at ) } );
}

} // namespace

ZstdResult compress( std::span<const std::byte> bytes, int level ) noexcept
{
    level = std::clamp( level, ZSTD_minCLevel(), ZSTD_maxCLevel() );
    std::vector<std::byte> out;
    out.resize( ZSTD_compressBound( bytes.size() ) );
    const std::size_t made =
        ZSTD_compress( out.data(), out.size(), bytes.data(), bytes.size(), level );
    if( ZSTD_isError( made ) != 0U ) {
        return failed( ZSTD_getErrorCode( made ) == ZSTD_error_memory_allocation
                           ? ZstdErrorCode::OutOfMemory
                           : ZstdErrorCode::Refused,
                       0, made );
    }
    out.resize( made );
    return out;
}

ZstdResult decompress( std::span<const std::byte> frames, std::size_t limit ) noexcept
{
    const std::unique_ptr<ZSTD_DCtx, DecompressFree> context( ZSTD_createDCtx() );
    if( context == nullptr ) {
        return failed( ZstdErrorCode::OutOfMemory );
    }
    constexpr std::size_t first = std::size_t{ 64 } << 10U;
    std::vector<std::byte> r;
    ZSTD_inBuffer in{ frames.data(), frames.size(), 0 };
    std::size_t used = 0;
    std::size_t hint = 1; // what zstd still wants: 0 at the end of a frame
    for( ;; ) {
        if( used == r.size() ) {
            if( in.pos == in.size && hint == 0 ) {
                break; // filled exactly, at the end of the last frame
            }
            if( used >= limit ) {
                return failed( ZstdErrorCode::TooLarge, limit );
            }
            r.resize( std::min( limit, std::max( used * 2, first ) ) );
        }
        ZSTD_outBuffer out{ r.data() + used, r.size() - used, 0 };
        const std::size_t before = in.pos;
        hint = ZSTD_decompressStream( context.get(), &out, &in );
        if( ZSTD_isError( hint ) != 0U ) {
            return failed( ZSTD_getErrorCode( hint ) == ZSTD_error_memory_allocation
                               ? ZstdErrorCode::OutOfMemory
                               : ZstdErrorCode::Refused,
                           in.pos, hint );
        }
        used += out.pos;
        const bool full = out.pos == out.size;
        if( in.pos == in.size && !full ) {
            if( hint != 0 ) {
                return failed( ZstdErrorCode::Truncated, in.size );
            }
            break;
        }
        if( !full && out.pos == 0 && in.pos == before ) {
            return failed( ZstdErrorCode::Stalled, in.pos );
        }
    }
    r.resize( used );
    return r;
}

} // namespace sq::data
