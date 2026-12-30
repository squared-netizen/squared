module;

#include <sys/random.h>

#include <cerrno>

module sq.crypto;

import std;

namespace sq::crypto
{

void wipe( MutableBytes bytes ) noexcept
{
    std::ranges::fill( bytes, std::uint8_t{ 0 } );
    // The compiler must take it that the zeroes are read.
    __asm__ __volatile__( "" : : "r"( bytes.data() ) : "memory" );
}

bool same( Bytes a, Bytes b ) noexcept
{
    if( a.size() != b.size() ) {
        return false;
    }
    std::uint8_t differs = 0;
    for( std::size_t i = 0; i < a.size(); ++i ) {
        differs = static_cast<std::uint8_t>( differs | ( a[i] ^ b[i] ) );
    }
    return differs == 0;
}

CryptoResult<void> random( MutableBytes out ) noexcept
{
    while( !out.empty() ) {
        const auto made = ::getrandom( out.data(), out.size(), 0 );
        if( made < 0 ) {
            if( errno == EINTR ) {
                continue;
            }
            return std::unexpected( CryptoError{ CryptoErrorCode::NoRandom, errno, 0 } );
        }
        out = out.subspan( static_cast<std::size_t>( made ) );
    }
    return {};
}

} // namespace sq::crypto
