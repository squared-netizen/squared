module;

#include <monocypher.h>
#include <sys/sysinfo.h>

module sq.crypto;

import std;

namespace sq::crypto
{

namespace
{

/** @brief Memory the system says it can give, in KiB (MemAvailable; what is free if it doesn't say). */
std::uint64_t available_kibibytes()
{
    std::ifstream in( "/proc/meminfo" );
    std::string name;
    std::uint64_t value = 0;
    std::string rest;
    while( in >> name >> value ) {
        if( name == "MemAvailable:" ) {
            return value;
        }
        std::getline( in, rest );
    }
    struct sysinfo info{};
    return ::sysinfo( &info ) == 0 ? std::uint64_t{ info.freeram } * info.mem_unit / 1024 : 0;
}

struct FreeMemory
{
        void operator()( void *at ) const noexcept
        {
            // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
            std::free( at );
        }
};

} // namespace

void hkdf( HashKind kind, Bytes secret, Bytes salt, Bytes info, MutableBytes out ) noexcept
{
    Hmac extract( kind, salt );
    extract.update( secret );
    Digest key = extract.finish();
    Digest last;
    std::uint8_t count = 1;
    while( !out.empty() ) {
        Hmac expand( kind, key.bytes() );
        expand.update( last.bytes() );
        expand.update( info );
        expand.update( count++ );
        last = expand.finish();
        const std::size_t size = std::min( out.size(), last.size );
        std::ranges::copy( last.bytes().first( size ), out.begin() );
        out = out.subspan( size );
    }
    wipe_object( key );
    wipe_object( last );
}

CryptoResult<void> argon2id( Bytes passphrase, Bytes salt, Argon2Cost cost, MutableBytes out )
{
    if( cost.passes == 0 || cost.lanes == 0 || cost.kibibytes < 8 * cost.lanes ||
        salt.size() < 8 ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    // malloc, not a vector: a vector would write every page before Argon2 does.
    const std::size_t size = std::size_t{ cost.kibibytes } * 1024;
    // NOLINTNEXTLINE(clang-analyzer-unix.Malloc): FreeMemory frees it
    const std::unique_ptr<void, FreeMemory> work(
        cost.kibibytes < available_kibibytes()
            ? std::malloc( size ) // NOLINT(cppcoreguidelines-no-malloc)
            : nullptr );
    if( work == nullptr ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::OutOfMemory } );
    }
    const crypto_argon2_config config{ .algorithm = CRYPTO_ARGON2_ID,
                                       .nb_blocks = cost.kibibytes,
                                       .nb_passes = cost.passes,
                                       .nb_lanes = cost.lanes };
    const crypto_argon2_inputs inputs{ .pass = passphrase.data(),
                                       .salt = salt.data(),
                                       .pass_size = static_cast<std::uint32_t>( passphrase.size() ),
                                       .salt_size = static_cast<std::uint32_t>( salt.size() ) };
    crypto_argon2( out.data(), static_cast<std::uint32_t>( out.size() ), work.get(), config, inputs,
                   crypto_argon2_no_extras );
    return {};
}

} // namespace sq::crypto
