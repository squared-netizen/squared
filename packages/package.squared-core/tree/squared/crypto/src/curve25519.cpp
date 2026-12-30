module;

#include <monocypher-ed25519.h>
#include <monocypher.h>

#include <cassert>

module sq.crypto;

import std;

namespace sq::crypto
{

namespace
{

/**
 * @brief Whether a point's encoding is its one form: y, the low 255 bits
 * with the lowest byte first, below 2^255 - 19. Monocypher takes others.
 */
bool one_form( Bytes point ) noexcept
{
    if( ( point[31] & 0x7fU ) != 0x7f || point[0] < 0xed ) {
        return true;
    }
    return std::ranges::any_of( point.subspan( 1, 30 ),
                                []( std::uint8_t b ) { return b != 0xff; } );
}

/** @brief Monocypher's private key, wiped when it goes. */
struct LongKey
{
        LongKey( Bytes secret ) noexcept // NOLINT(google-explicit-constructor)
        {
            assert( secret.size() == 32 );
            std::array<std::uint8_t, 32> seed{};
            std::ranges::copy( secret, seed.begin() );
            crypto_ed25519_key_pair( store.data(), open.data(), seed.data() );
        }
        LongKey( const LongKey & ) = delete;
        LongKey &operator=( const LongKey & ) = delete;
        LongKey( LongKey && ) = delete;
        LongKey &operator=( LongKey && ) = delete;
        ~LongKey() { wipe( store ); }

        std::array<std::uint8_t, 64> store{};
        std::array<std::uint8_t, 32> open{};
};

} // namespace

bool ed25519_verify( Bytes key, Bytes message, Bytes signature ) noexcept
{
    return key.size() == 32 && signature.size() == 64 && one_form( key ) &&
           one_form( signature.first( 32 ) ) &&
           crypto_ed25519_check( signature.data(), key.data(), message.data(), message.size() ) ==
               0;
}

std::array<std::uint8_t, 32> ed25519_public( Bytes secret ) noexcept
{
    return LongKey( secret ).open;
}

std::array<std::uint8_t, 64> ed25519_sign( Bytes secret, Bytes message ) noexcept
{
    const LongKey key( secret );
    std::array<std::uint8_t, 64> out{};
    crypto_ed25519_sign( out.data(), key.store.data(), message.data(), message.size() );
    return out;
}

std::array<std::uint8_t, 32> x25519_public( Bytes secret ) noexcept
{
    assert( secret.size() == 32 );
    std::array<std::uint8_t, 32> out{};
    crypto_x25519_public_key( out.data(), secret.data() );
    return out;
}

CryptoResult<Secret> x25519( Bytes secret, Bytes other )
{
    if( secret.size() != 32 || other.size() != 32 ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    Secret out( 32 );
    crypto_x25519( out.data(), secret.data(), other.data() );
    static constexpr std::array<std::uint8_t, 32> nowhere{};
    if( same( out.bytes(), nowhere ) ) {
        return std::unexpected( CryptoError{ CryptoErrorCode::BadInput } );
    }
    return out;
}

} // namespace sq::crypto
